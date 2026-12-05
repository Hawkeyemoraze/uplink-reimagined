// ReImagined: crash-safe file writes (Batch 6, 6.2). See atomicfile.h.

#include "reimagined/platform/atomicfile.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <io.h>
#else
#  include <fcntl.h>
#  include <unistd.h>
#endif

#ifdef _WIN32
static std::wstring Wide ( const char *utf8 )
{
    if ( !utf8 || !*utf8 ) return std::wstring ();
    int n = MultiByteToWideChar ( CP_UTF8, 0, utf8, -1, NULL, 0 );
    if ( n <= 0 ) n = MultiByteToWideChar ( CP_ACP, 0, utf8, -1, NULL, 0 );
    if ( n <= 0 ) return std::wstring ();
    std::wstring w ( (size_t) n, L'\0' );
    if ( MultiByteToWideChar ( CP_UTF8, 0, utf8, -1, &w [0], n ) <= 0 )
        MultiByteToWideChar ( CP_ACP, 0, utf8, -1, &w [0], n );
    w.resize ( (size_t) n - 1 );
    return w;
}
#endif

bool RiFlushToDisk ( FILE *file )
{
    if ( !file ) return false;
    if ( fflush ( file ) != 0 ) return false;
#ifdef _WIN32
    return _commit ( _fileno ( file ) ) == 0;
#else
    return fsync ( fileno ( file ) ) == 0;
#endif
}

bool RiSyncPath ( const char *path )
{
    if ( !path ) return false;
#ifdef _WIN32
    HANDLE h = CreateFileW ( Wide ( path ).c_str (), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if ( h == INVALID_HANDLE_VALUE ) return false;
    bool ok = FlushFileBuffers ( h ) != 0;
    CloseHandle ( h );
    return ok;
#else
    int fd = open ( path, O_RDONLY );
    if ( fd < 0 ) return false;
    bool ok = fsync ( fd ) == 0;
    close ( fd );
    return ok;
#endif
}

bool RiReplaceFile ( const char *tmp, const char *dst )
{
    if ( !tmp || !dst ) return false;
#ifdef _WIN32
    bool ok = MoveFileExW ( Wide ( tmp ).c_str (), Wide ( dst ).c_str (), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) != 0;
#else
    bool ok = rename ( tmp, dst ) == 0;
    if ( ok ) {
        // make the rename itself durable: sync the folder (best effort)
        std::string dir ( dst );
        size_t slash = dir.find_last_of ( '/' );
        dir = slash == std::string::npos ? "." : ( slash == 0 ? "/" : dir.substr ( 0, slash ) );
        int fd = open ( dir.c_str (), O_RDONLY );
        if ( fd >= 0 ) { fsync ( fd ); close ( fd ); }
    }
#endif
    return ok;
}

std::string RiTempPathFor ( const std::string &path )
{
    return path + ".tmp";
}

bool RiAtomicWrite ( const std::string &path, const void *data, size_t size )
{
    std::string tmp = RiTempPathFor ( path );
    FILE *f = fopen ( tmp.c_str (), "wb" );
    if ( !f ) return false;
    bool ok = size == 0 || fwrite ( data, 1, size, f ) == size;
    ok = ok && RiFlushToDisk ( f );
    ok = ( fclose ( f ) == 0 ) && ok;
    if ( !ok ) { remove ( tmp.c_str () ); return false; }
    if ( RiReplaceFile ( tmp.c_str (), path.c_str () ) ) return true;
    remove ( tmp.c_str () );
    return false;
}

bool RiAtomicWriteText ( const std::string &path, const std::string &text )
{
    return RiAtomicWrite ( path, text.data (), text.size () );
}

bool RiNoteLeftoverTemp ( const std::string &tmpPath, const std::string &realPath )
{
    FILE *f = fopen ( tmpPath.c_str (), "rb" );
    if ( !f ) return false;
    fclose ( f );
    printf ( "ReImagined: ignoring leftover %s (an earlier write was interrupted); %s is used as it is\n",
             tmpPath.c_str (), realPath.c_str () );
    return true;
}

bool RiNoteLeftoverTemp ( const std::string &path )
{
    return RiNoteLeftoverTemp ( RiTempPathFor ( path ), path );
}
