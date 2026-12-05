// ReImagined: save slot and backup files (task A3). See slotfiles.h.

#include "reimagined/saveslots/slotfiles.h"
#include "reimagined/platform/atomicfile.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

static fs::path Root ( const char *userdir ) { return fs::path ( userdir ? userdir : "" ); }

static fs::path LivePath ( const char *userdir, const char *handle )
{
    return Root ( userdir ) / ( std::string ( handle ) + ".usr" );
}

static bool CopyAtomic ( const fs::path &from, const fs::path &to )
{
    std::error_code ec;
    fs::create_directories ( to.parent_path (), ec );
    fs::path tmp = to;
    tmp += ".part";
    fs::copy_file ( from, tmp, fs::copy_options::overwrite_existing, ec );
    if ( ec ) return false;
    fs::rename ( tmp, to, ec );
    if ( ec ) {
        // rename over an existing file can fail on some platforms: fall back to overwrite copy
        std::error_code ec2;
        fs::copy_file ( tmp, to, fs::copy_options::overwrite_existing, ec2 );
        fs::remove ( tmp, ec );
        return !ec2;
    }
    return true;
}

// Windows treats these as devices whatever the extension ("CON.usr" opens the console).
static bool IsReservedDeviceName ( const std::string &name )
{
    std::string up;
    for ( size_t i = 0; i < name.size (); ++i ) up += (char) std::toupper ( (unsigned char) name [i] );
    if ( up == "CON" || up == "PRN" || up == "AUX" || up == "NUL" ) return true;
    return up.size () == 4 && ( up.compare ( 0, 3, "COM" ) == 0 || up.compare ( 0, 3, "LPT" ) == 0 ) && up [3] >= '0' && up [3] <= '9';
}

// A name that arrives from outside the sanitizer must still stay inside its folder.
static bool NameOk ( const char *name )
{
    if ( !name || !*name || strlen ( name ) > 200 ) return false;
    if ( strstr ( name, ".." ) ) return false;
    for ( const char *p = name; *p; ++p )
        if ( strchr ( ":/\\?\"<>|*", *p ) || (unsigned char) *p < 32 ) return false;
    return true;
}

// Never overwrite: "a.usr" becomes "a-1.usr", "a-2.usr", ...
static fs::path UniquePath ( const fs::path &want )
{
    std::error_code ec;
    if ( !fs::exists ( want, ec ) ) return want;
    for ( int i = 1; i < 10000; ++i ) {
        fs::path p = want.parent_path () / ( want.stem ().string () + "-" + std::to_string ( i ) + want.extension ().string () );
        if ( !fs::exists ( p, ec ) ) return p;
    }
    return want;
}

bool RiSlotSanitizeName ( const char *in, std::string &out )
{
    out.clear ();
    if ( !in ) return false;
    for ( const char *p = in; *p && out.size () < RI_SLOT_NAME_MAX; ++p ) {
        unsigned char c = (unsigned char) *p;
        if ( ( c < 128 && std::isalnum ( c ) ) || c == ' ' || c == '-' || c == '_' )
            out += (char) c;
    }
    size_t b = out.find_first_not_of ( ' ' );
    if ( b == std::string::npos ) { out.clear (); return false; }
    size_t e = out.find_last_not_of ( ' ' );
    out = out.substr ( b, e - b + 1 );
    if ( IsReservedDeviceName ( out ) ) out += "_";
    return !out.empty ();
}

bool RiSlotHandleOk ( const char *handle )
{
    if ( !handle || !*handle ) return false;
    if ( strlen ( handle ) > 100 ) return false;
    for ( const char *p = handle; *p; ++p )
        if ( strchr ( ":/\\?.,\"<>|*", *p ) || (unsigned char) *p < 32 ) return false;
    return true;
}

std::string RiSlotDir ( const char *userdir, const char *handle, RiSlotKind kind )
{
    fs::path p = Root ( userdir ) / ( kind == RI_SLOTS_NAMED ? "slots" : "backups" ) / handle;
    return p.string () + "/";
}

std::vector<RiSlotInfo> RiSlotList ( const char *userdir, const char *handle, RiSlotKind kind )
{
    std::vector<RiSlotInfo> out;
    if ( !RiSlotHandleOk ( handle ) ) return out;
    std::error_code ec;
    for ( fs::directory_iterator it ( RiSlotDir ( userdir, handle, kind ), ec ), end; !ec && it != end; it.increment ( ec ) ) {
        if ( !it->is_regular_file ( ec ) ) continue;
        fs::path p = it->path ();
        if ( p.extension () != ".usr" ) continue;
        RiSlotInfo info;
        info.name = p.stem ().string ();
        auto ft = fs::last_write_time ( p, ec );
        // convert file_time to time_t portably (C++17: via system_clock offset)
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration> (
            ft - fs::file_time_type::clock::now () + std::chrono::system_clock::now () );
        info.mtime = std::chrono::system_clock::to_time_t ( sctp );
        info.size = (long long) fs::file_size ( p, ec );
        out.push_back ( info );
    }
    std::sort ( out.begin (), out.end (), [] ( const RiSlotInfo &a, const RiSlotInfo &b ) {
        if ( a.mtime != b.mtime ) return a.mtime > b.mtime;
        return a.name < b.name;
    } );
    return out;
}

bool RiSlotExists ( const char *userdir, const char *handle, RiSlotKind kind, const char *name )
{
    if ( !RiSlotHandleOk ( handle ) || !NameOk ( name ) ) return false;
    std::error_code ec;
    return fs::exists ( fs::path ( RiSlotDir ( userdir, handle, kind ) ) / ( std::string ( name ) + ".usr" ), ec );
}

static bool TrashFile ( const char *userdir, const char *handle, const char *name, const fs::path &file, std::time_t now )
{
    std::error_code ec;
    if ( !fs::exists ( file, ec ) ) return false;
    fs::path dest = UniquePath ( Root ( userdir ) / "trash" /
        ( std::string ( handle ) + "-" + name + "-" + std::to_string ( (long long) now ) + ".usr" ) );
    fs::create_directories ( dest.parent_path (), ec );
    fs::rename ( file, dest, ec );
    if ( ec ) {
        if ( !CopyAtomic ( file, dest ) ) return false;
        fs::remove ( file, ec );
    }
    return true;
}

bool RiSlotSave ( const char *userdir, const char *handle, const char *name )
{
    if ( !RiSlotHandleOk ( handle ) ) return false;
    std::string clean;
    if ( !RiSlotSanitizeName ( name, clean ) ) return false;
    std::error_code ec;
    fs::path live = LivePath ( userdir, handle );
    if ( !fs::exists ( live, ec ) ) return false;
    fs::path dest = fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_NAMED ) ) / ( clean + ".usr" );
    if ( fs::exists ( dest, ec ) )                       // overwrite keeps the old copy
        if ( !CopyAtomic ( dest, UniquePath ( Root ( userdir ) / "trash" /
                           ( std::string ( handle ) + "-" + clean + "-" + std::to_string ( (long long) std::time ( NULL ) ) + ".usr" ) ) ) )
            return false;
    return CopyAtomic ( live, dest );
}

static void PruneBackups ( const char *userdir, const char *handle, int keep )
{
    std::vector<RiSlotInfo> all = RiSlotList ( userdir, handle, RI_SLOTS_BACKUPS );
    std::error_code ec;
    size_t seen = 0;
    for ( size_t i = 0; i < all.size (); ++i ) {
        if ( all [i].name.compare ( 0, 5, "auto-" ) != 0 ) continue;      // only automatic ones are ever pruned or counted
        if ( ++seen > (size_t) keep )
            fs::remove ( fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_BACKUPS ) ) / ( all [i].name + ".usr" ), ec );
    }
}

static bool BackupNow ( const char *userdir, const char *handle, std::time_t now )
{
    std::error_code ec;
    fs::path live = LivePath ( userdir, handle );
    if ( !fs::exists ( live, ec ) ) return false;
    fs::path dest = fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_BACKUPS ) ) /
                    ( "auto-" + std::to_string ( (long long) now ) + ".usr" );
    return CopyAtomic ( live, dest );
}

bool RiBackupMaybe ( const char *userdir, const char *handle, int minIntervalSeconds, int keep, std::time_t now )
{
    if ( !RiSlotHandleOk ( handle ) ) return false;
    std::vector<RiSlotInfo> all = RiSlotList ( userdir, handle, RI_SLOTS_BACKUPS );
    // the age of the newest automatic backup comes from its name, which tests and clocks control
    // (the newest by that number, not by file time: copies and restores change file times)
    long long newest = -1;
    for ( const RiSlotInfo &s : all ) {
        if ( s.name.compare ( 0, 5, "auto-" ) != 0 ) continue;
        long long t = atoll ( s.name.c_str () + 5 );
        if ( t > newest ) newest = t;
    }
    if ( newest >= 0 && now - (std::time_t) newest < minIntervalSeconds ) return false;
    bool ok = BackupNow ( userdir, handle, now );
    if ( ok ) PruneBackups ( userdir, handle, keep );
    return ok;
}

bool RiSlotRestore ( const char *userdir, const char *handle, RiSlotKind kind, const char *name )
{
    if ( !RiSlotHandleOk ( handle ) || !NameOk ( name ) ) return false;
    std::error_code ec;
    fs::path src = fs::path ( RiSlotDir ( userdir, handle, kind ) ) / ( std::string ( name ) + ".usr" );
    if ( !fs::exists ( src, ec ) ) return false;
    fs::path live = LivePath ( userdir, handle );
    if ( fs::exists ( live, ec ) ) {
        // keep the current live save so the restore can be undone; the name must be unique
        fs::path undo = UniquePath ( fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_BACKUPS ) ) /
                        ( "before-restore-" + std::to_string ( (long long) std::time ( NULL ) ) + ".usr" ) );
        if ( !CopyAtomic ( live, undo ) ) return false;
    }
    // a stale .tmp (written by SaveGame before it copies to .usr) would take precedence on load
    fs::remove ( Root ( userdir ) / ( std::string ( handle ) + ".tmp" ), ec );
    return CopyAtomic ( src, live );
}

bool RiSlotTrash ( const char *userdir, const char *handle, const char *name )
{
    if ( !RiSlotHandleOk ( handle ) || !NameOk ( name ) ) return false;
    fs::path src = fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_NAMED ) ) / ( std::string ( name ) + ".usr" );
    return TrashFile ( userdir, handle, name, src, std::time ( NULL ) );
}

void RiHardcoreMarkWrite ( const char *userdir, const char *handle, bool hardcore )
{
    if ( !RiSlotHandleOk ( handle ) ) return;
    std::error_code ec;
    fs::path mark = fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_NAMED ) ) / "hardcore.flag";
    if ( hardcore ) {
        fs::create_directories ( mark.parent_path (), ec );
        RiAtomicWriteText ( mark.string (), "hardcore\n" );
    }
    else
        fs::remove ( mark, ec );
}

bool RiHardcoreMarkRead ( const char *userdir, const char *handle )
{
    if ( !RiSlotHandleOk ( handle ) ) return false;
    std::error_code ec;
    return fs::exists ( fs::path ( RiSlotDir ( userdir, handle, RI_SLOTS_NAMED ) ) / "hardcore.flag", ec );
}
