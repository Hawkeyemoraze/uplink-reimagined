// ReImagined (Batch 6, 6.1 and 6.2): smoke mode "savefixtures".
//
//   tools/ci/smoke-linux.sh build/linux/bin build/smoke savefixtures
//
// 6.1  Golden save fixtures. tests/reimagined/fixtures/saveblocks/ holds one tiny file per save-extension block
//      version that has ever shipped, named "<tag>.v<version>.rixc". Each is a complete extension chunk (RIXC ...
//      RIXE) with one block in it, in the exact byte layout that version wrote. This mode checks that
//        - every registered block has a fixture for every version 1..current (bumping a block's version fails
//          here until the fixtures exist: that is the point),
//        - every fixture loads through the real chunk reader without a failure and every byte of its payload is
//          consumed by the block's loader,
//        - what the loader accepted saves back and reloads to the same bytes (round trip).
//      Make or extend the fixtures with tools/dev/gen-save-fixtures.sh (docs/reimagined/SAVES.md). Existing
//      fixtures are never overwritten: an old version stays exactly as it shipped.
//
// 6.2  Crash-safe save: with the real App::SaveGame, a leftover <handle>.tmp (truncated, garbage, empty) never
//      changes the live <handle>.usr, the next save replaces it, and after the harness's own save / log out / load
//      round trip a planted garbage .tmp is still not used as the save.

#include "stdafx.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "eclipse.h"
#include "redshirt.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "game/scriptlibrary.h"
#include "mainmenu/mainmenu.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/core/saveext.h"
#include "reimagined/platform/atomicfile.h"
#include "reimagined/smoketest/smoketest.h"

namespace fs = std::filesystem;

namespace {

typedef std::vector<unsigned char> Bytes;

// Older layouts, derived from the current one by dropping the bytes a later version appended (the blocks only ever
// grow at the end). The generator writes these once; the loader must still read them whole.
struct Legacy { const char *tag; int version; int dropTail; };
const Legacy kLegacy [] = {
    { "C3.taps",        1, 4 },     // v2 appended the scripted-capture count
    { "C7.extort.resp", 1, 4 },     // v2 appended the boosted list
    { "C1.defense",     1, 4 },     // v2 appended bountyHunted
    { "HW.state",       1, 28 },    // v2 appended 3 ints and 2 doubles after the arrange flag
};

bool ReadAll ( const std::string &path, Bytes &out )
{
    out.clear ();
    FILE *f = fopen ( path.c_str (), "rb" );
    if ( !f ) return false;
    unsigned char buf [4096];
    size_t n;
    while ( ( n = fread ( buf, 1, sizeof ( buf ), f ) ) > 0 ) out.insert ( out.end (), buf, buf + n );
    fclose ( f );
    return true;
}

void PutInt ( Bytes &b, int32_t v ) { const unsigned char *p = (const unsigned char *) &v; b.insert ( b.end (), p, p + 4 ); }

// A scratch file in the temp folder (MSVC's tmpfile() wants the root of the system drive, which a normal user cannot write).
struct TempFile
{
    FILE       *f;
    std::string path;
    TempFile () : f ( NULL )
    {
        static int counter = 0;
        std::error_code ec;
        path = ( fs::temp_directory_path ( ec ) / ( "ri_savefix_" + std::to_string ( (long long) rand () ) + "_" + std::to_string ( ++counter ) + ".bin" ) ).string ();
        f = fopen ( path.c_str (), "w+b" );
    }
    ~TempFile () { if ( f ) fclose ( f ); remove ( path.c_str () ); }
};

// What the block's save() writes now, whether or not it would be saved in a new game.
bool PayloadOf ( const RiSaveExtension &ext, Bytes &out )
{
    TempFile t;
    FILE *f = t.f;
    if ( !f ) return false;
    ext.save ( f );
    fflush ( f );
    long size = ftell ( f );
    bool ok = size >= 0;
    out.assign ( ok ? (size_t) size : 0, 0 );
    if ( ok && size > 0 ) { rewind ( f ); ok = fread ( &out [0], 1, (size_t) size, f ) == (size_t) size; }
    return ok;
}

Bytes ChunkOf ( const char *tag, int version, const Bytes &payload )
{
    Bytes b;
    b.insert ( b.end (), { 'R', 'I', 'X', 'C' } );
    PutInt ( b, RI_SAVEEXT_FORMAT );
    PutInt ( b, (int32_t) strlen ( tag ) );
    b.insert ( b.end (), tag, tag + strlen ( tag ) );
    PutInt ( b, version );
    PutInt ( b, (int32_t) payload.size () );
    b.insert ( b.end (), payload.begin (), payload.end () );
    PutInt ( b, 0 );
    b.insert ( b.end (), { 'R', 'I', 'X', 'E' } );
    return b;
}

std::string FixtureName ( const std::string &tag, int version ) { return tag + ".v" + std::to_string ( version ) + ".rixc"; }

std::string FindDir ()
{
    const char *env = getenv ( "RI_SAVE_FIXTURES" );
    if ( env && *env ) return env;
    const char *guess [] = { "../../../tests/reimagined/fixtures/saveblocks", "../../tests/reimagined/fixtures/saveblocks",
                             "tests/reimagined/fixtures/saveblocks", NULL };
    for ( int i = 0; guess [i]; ++i ) { std::error_code ec; if ( fs::is_directory ( guess [i], ec ) ) return guess [i]; }
    return "";
}

// Writes the fixtures that are missing (never overwrites).
bool Generate ( const std::string &dir, std::string &error )
{
    std::error_code ec;
    fs::create_directories ( dir, ec );
    int made = 0;
    for ( int i = 0; i < RiSaveExtensionCount (); ++i ) {
        const RiSaveExtension *ext = RiGetSaveExtension ( i );
        Bytes payload;
        if ( !PayloadOf ( *ext, payload ) ) { error = std::string ( "could not save block " ) + ext->tag; return false; }
        for ( int v = 1; v <= ext->version; ++v ) {
            std::string path = ( fs::path ( dir ) / FixtureName ( ext->tag, v ) ).string ();
            if ( fs::exists ( path, ec ) ) continue;
            Bytes use = payload;
            if ( v < ext->version ) {
                const Legacy *l = NULL;
                for ( size_t k = 0; k < sizeof ( kLegacy ) / sizeof ( kLegacy [0] ); ++k )
                    if ( strcmp ( kLegacy [k].tag, ext->tag ) == 0 && kLegacy [k].version == v ) l = &kLegacy [k];
                if ( !l || (int) payload.size () <= l->dropTail ) {
                    error = std::string ( "no way to derive " ) + FixtureName ( ext->tag, v ) + ": add it to kLegacy in savefixtures_smoke.cpp "
                            "(or write the file by hand from the old version's layout)";
                    return false;
                }
                use.resize ( payload.size () - (size_t) l->dropTail );
            }
            Bytes chunk = ChunkOf ( ext->tag, v, use );
            FILE *f = fopen ( path.c_str (), "wb" );
            if ( !f || fwrite ( &chunk [0], 1, chunk.size (), f ) != chunk.size () ) { if ( f ) fclose ( f ); error = "cannot write " + path; return false; }
            fclose ( f );
            RiSmokeLog ( "savefixtures: wrote %s (%d payload bytes)", path.c_str (), (int) use.size () );
            ++made;
        }
    }
    RiSmokeLog ( "savefixtures: %d fixture(s) written", made );
    return true;
}

bool CheckOne ( const std::string &path, std::string &error )
{
    std::string name = fs::path ( path ).filename ().string ();
    Bytes file;
    if ( !ReadAll ( path, file ) ) { error = name + ": cannot read"; return false; }

    // header, by hand: the fixture must be exactly one block
    size_t pos = 0;
    auto rd = [&] ( int32_t &v ) { if ( pos + 4 > file.size () ) return false; memcpy ( &v, &file [pos], 4 ); pos += 4; return true; };
    int32_t format = 0, taglen = 0, version = 0, size = 0;
    if ( file.size () < 8 || memcmp ( &file [0], "RIXC", 4 ) != 0 ) { error = name + ": not an extension chunk"; return false; }
    pos = 4;
    if ( !rd ( format ) || !rd ( taglen ) || taglen < 1 || taglen > RI_SAVEEXT_MAX_TAG || pos + (size_t) taglen > file.size () ) { error = name + ": bad header"; return false; }
    std::string tag ( (const char *) &file [pos], (size_t) taglen );
    pos += (size_t) taglen;
    if ( !rd ( version ) || !rd ( size ) || size < 0 || pos + (size_t) size + 8 != file.size () ) { error = name + ": block size does not match the file"; return false; }
    size_t payloadStart = pos, payloadEnd = pos + (size_t) size;

    if ( name != FixtureName ( tag, version ) ) { error = name + ": file name does not match its content (" + FixtureName ( tag, version ) + ")"; return false; }
    const RiSaveExtension *ext = RiFindSaveExtension ( tag.c_str () );
    if ( !ext ) { error = name + ": no block '" + tag + "' is registered (tags are never renamed or removed; delete the fixture only if the block is gone for good)"; return false; }
    if ( version > ext->version ) { error = name + ": newer than the code (block is at v" + std::to_string ( ext->version ) + ")"; return false; }

    // 1. through the real chunk reader
    RiSaveExtResetAll ();
    FILE *f = fopen ( path.c_str (), "rb" );
    if ( !f ) { error = name + ": cannot open"; return false; }
    bool chunkOk = RiSaveExtReadChunk ( f );
    fclose ( f );
    const RiSaveExtLoadStats &st = RiSaveExtLastLoadStats ();
    if ( !chunkOk || st.loaded != 1 || st.failed || st.tooNew || st.unknown ) {
        error = name + ": the chunk reader did not load it clean (loaded " + std::to_string ( st.loaded ) + ", failed " + std::to_string ( st.failed ) +
                ", too new " + std::to_string ( st.tooNew ) + ", unknown " + std::to_string ( st.unknown ) + ")";
        ext->reset ? ext->reset () : (void) 0;
        return false;
    }

    // 2. the loader takes every byte of the payload
    ext->reset ? ext->reset () : (void) 0;
    f = fopen ( path.c_str (), "rb" );
    bool loaded = f && fseek ( f, (long) payloadStart, SEEK_SET ) == 0 && ext->load ( f, version );
    long at = f ? ftell ( f ) : -1;
    if ( f ) fclose ( f );
    if ( !loaded || at != (long) payloadEnd ) {
        error = name + ": the v" + std::to_string ( version ) + " loader " + ( loaded ? "stopped at byte " + std::to_string ( at - (long) payloadStart ) + " of " + std::to_string ( size ) : std::string ( "failed" ) );
        return false;
    }

    // 3. round trip: save what was loaded, load that, save again: identical bytes
    Bytes a, b;
    if ( !PayloadOf ( *ext, a ) ) { error = name + ": save after load failed"; return false; }
    ext->reset ? ext->reset () : (void) 0;
    {
        TempFile t;
        if ( !t.f ) { error = "cannot make a temp file"; return false; }
        if ( !a.empty () ) fwrite ( &a [0], 1, a.size (), t.f );
        rewind ( t.f );
        loaded = ext->load ( t.f, ext->version );
        at = ftell ( t.f );
    }
    if ( !loaded || at != (long) a.size () ) { error = name + ": what the current version saves does not load back whole"; return false; }
    if ( !PayloadOf ( *ext, b ) || a != b ) { error = name + ": save -> load -> save changed the bytes (the block does not round trip)"; return false; }
    ext->reset ? ext->reset () : (void) 0;
    return true;
}

bool CheckAll ( std::string &error )
{
    std::string dir = FindDir ();
    if ( dir.empty () ) { error = "fixture folder not found (set RI_SAVE_FIXTURES, default tests/reimagined/fixtures/saveblocks)"; return false; }
    RiSmokeLog ( "savefixtures: folder %s", dir.c_str () );

    const char *w = getenv ( "RI_SAVE_FIXTURES_WRITE" );
    if ( w && *w && strcmp ( w, "0" ) != 0 && !Generate ( dir, error ) ) return false;

    // every shipped version of every registered block has a fixture
    std::string missing;
    int expected = 0;
    for ( int i = 0; i < RiSaveExtensionCount (); ++i ) {
        const RiSaveExtension *ext = RiGetSaveExtension ( i );
        for ( int v = 1; v <= ext->version; ++v ) {
            ++expected;
            std::error_code ec;
            if ( !fs::exists ( fs::path ( dir ) / FixtureName ( ext->tag, v ), ec ) ) missing += "\n  " + FixtureName ( ext->tag, v );
        }
    }
    if ( !missing.empty () ) {
        error = "missing golden save fixture(s):" + missing + "\nRun tools/dev/gen-save-fixtures.sh for a new block or version (an OLD version's fixture must come from the code that wrote it, see docs/reimagined/SAVES.md)";
        return false;
    }

    std::vector<std::string> files;
    std::error_code ec;
    for ( fs::directory_iterator it ( dir, ec ), end; !ec && it != end; it.increment ( ec ) )
        if ( it->path ().extension () == ".rixc" ) files.push_back ( it->path ().string () );
    std::sort ( files.begin (), files.end () );
    int ok = 0;
    for ( size_t i = 0; i < files.size (); ++i ) {
        if ( !CheckOne ( files [i], error ) ) return false;
        ++ok;
    }
    RiSaveExtResetAll ();
    RiSmokeLog ( "savefixtures: %d fixture(s) load clean and round-trip (%d registered block versions)", ok, expected );
    return true;
}


// ---- 6.2: a leftover .tmp never damages the live save --------------------------------------------------------------

bool Exists ( const std::string &p ) { std::error_code ec; return fs::exists ( p, ec ); }

bool WriteBytes ( const std::string &p, const Bytes &b )
{
    FILE *f = fopen ( p.c_str (), "wb" );
    if ( !f ) return false;
    if ( !b.empty () ) fwrite ( &b [0], 1, b.size (), f );
    fclose ( f );
    return true;
}

bool CheckTmp ( std::string &error )
{
    std::string handle = game->GetWorld ()->GetPlayer ()->handle;
    std::string usr = std::string ( app->userpath ) + handle + ".usr";
    std::string tmp = std::string ( app->userpath ) + handle + ".tmp";

    app->SaveGame ( (char *) handle.c_str () );
    Bytes good;
    if ( !ReadAll ( usr, good ) || good.size () < 1024 ) { error = "the save was not written"; return false; }
    if ( Exists ( tmp ) ) { error = "a save left its .tmp behind (it must be renamed over the .usr)"; return false; }
    if ( !RsFileEncrypted ( (char *) usr.c_str () ) ) { error = "the save is not encrypted"; return false; }

    Bytes truncated ( good.begin (), good.begin () + good.size () / 3 );
    Bytes garbage ( 5000, 0 );
    for ( size_t i = 0; i < garbage.size (); ++i ) garbage [i] = (unsigned char) ( ( i * 131 + 17 ) & 0xff );
    const Bytes *kinds [] = { &truncated, &garbage };
    const char *names [] = { "truncated", "garbage" };
    for ( int k = 0; k < 2; ++k ) {
        if ( !WriteBytes ( tmp, *kinds [k] ) ) { error = "cannot plant a .tmp"; return false; }
        Bytes now;
        if ( !ReadAll ( usr, now ) || now != good || !RsFileEncrypted ( (char *) usr.c_str () ) ) { error = std::string ( "a " ) + names [k] + " .tmp changed the live save"; return false; }
    }
    app->SaveGame ( (char *) handle.c_str () );             // the next save replaces the leftover
    Bytes after;
    if ( Exists ( tmp ) || !ReadAll ( usr, after ) || after.size () < 1024 || !RsFileEncrypted ( (char *) usr.c_str () ) ) { error = "the save after a leftover .tmp is damaged"; return false; }
    RiSmokeLog ( "savefixtures: leftover .tmp (truncated, garbage) never changed the live save (%d bytes); the next save replaced it", (int) after.size () );
    return true;
}

int Stage ( int stage, std::string & /*shot*/, std::string &error )
{
    if ( stage == 0 ) { if ( !CheckAll ( error ) ) return -1; return 200; }
    if ( stage == 1 ) { if ( !CheckTmp ( error ) ) return -1; return 0; }
    return 0;
}

// After the harness's save / log out / load: plant garbage as <handle>.tmp and log in again. The load must use
// the .usr (the old loader preferred a .tmp when the .usr was not valid, and trusted it whatever it held).
bool AfterLoad ( std::string &error )
{
    Player *player = game->GetWorld ()->GetPlayer ();
    std::string handle = player->handle;
    int balance = player->GetBalance ();
    std::string tmp = std::string ( app->userpath ) + handle + ".tmp";
    Bytes garbage ( 3000, 0 );
    for ( size_t i = 0; i < garbage.size (); ++i ) garbage [i] = (unsigned char) ( ( i * 97 + 5 ) & 0xff );
    if ( !WriteBytes ( tmp, garbage ) ) { error = "cannot plant a .tmp"; return false; }

    game->SetGameSpeed ( GAMESPEED_PAUSED );
    EclReset ( app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
    app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );
    app->GetMainMenu ()->RunScreen ( MAINMENU_LOADING );
    app->SetNextLoadGame ( (char *) handle.c_str () );
    ScriptLibrary::RunScript ( 91 );
    if ( !game->IsRunning () ) { error = "the game did not load with a garbage .tmp present"; return false; }
    if ( handle != game->GetWorld ()->GetPlayer ()->handle || balance != game->GetWorld ()->GetPlayer ()->GetBalance () ) {
        error = "loading with a garbage .tmp present gave a different agent or balance";
        return false;
    }
    remove ( tmp.c_str () );
    RiSmokeLog ( "savefixtures: loading with a garbage .tmp present used the .usr" );
    return true;
}

const RiSmokeMode kMode = { "savefixtures", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
