// ReImagined (Batch 6, 6.2): crash-safe writes. A leftover or corrupt .tmp never damages the real file.

#include <stdio.h>
#include <string.h>

#include <string>
#include <filesystem>

#include "reimagined/platform/atomicfile.h"
#include "reimagined/stats/lifestats.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static std::string Slurp ( const std::string &path )
{
    std::string s;
    FILE *f = fopen ( path.c_str (), "rb" );
    if ( !f ) return "<missing>";
    char buf [256]; size_t n;
    while ( ( n = fread ( buf, 1, sizeof ( buf ), f ) ) > 0 ) s.append ( buf, n );
    fclose ( f );
    return s;
}

static void Put ( const std::string &path, const std::string &data )
{
    FILE *f = fopen ( path.c_str (), "wb" );
    if ( f ) { fwrite ( data.data (), 1, data.size (), f ); fclose ( f ); }
}

static bool Exists ( const std::string &path ) { std::error_code ec; return fs::exists ( path, ec ); }

int main ()
{
    std::error_code ec;
    fs::path dir = fs::temp_directory_path ( ec ) / "ri_atomic_test";
    fs::remove_all ( dir, ec );
    fs::create_directories ( dir, ec );
    std::string real = ( dir / "agent.usr" ).string ();

    // write, replace, no temp left behind
    CHECK ( RiAtomicWriteText ( real, "first save" ) );
    CHECK ( Slurp ( real ) == "first save" && !Exists ( real + ".tmp" ) );
    CHECK ( RiAtomicWriteText ( real, "second save, longer than the first" ) );
    CHECK ( Slurp ( real ) == "second save, longer than the first" && !Exists ( real + ".tmp" ) );
    CHECK ( RiAtomicWriteText ( real, "x" ) && Slurp ( real ) == "x" );                      // shrinking works
    CHECK ( RiAtomicWrite ( real, "", 0 ) && Slurp ( real ).empty () );                       // empty is a valid write

    // a leftover .tmp (truncated, garbage, empty, huge) never touches the real file or is read as it
    const std::string good = "GOOD SAVE CONTENT";
    CHECK ( RiAtomicWriteText ( real, good ) );
    const std::string tmp = RiTempPathFor ( real );
    const std::string kinds [] = { good.substr ( 0, 5 ), std::string ( "\xff\x00\x13garbage\x7f", 11 ), std::string (), std::string ( 100000, 'Z' ) };
    for ( size_t i = 0; i < sizeof ( kinds ) / sizeof ( kinds [0] ); ++i ) {
        Put ( tmp, kinds [i] );
        CHECK ( RiNoteLeftoverTemp ( real ) );                  // reported ...
        CHECK ( Slurp ( real ) == good );                       // ... and the real file is as it was
        CHECK ( Slurp ( tmp ) == kinds [i] );                   // ... and not deleted by the check (the next write replaces it)
    }
    CHECK ( RiAtomicWriteText ( real, "after the crash" ) );    // the next save replaces both
    CHECK ( Slurp ( real ) == "after the crash" && !Exists ( tmp ) );
    CHECK ( !RiNoteLeftoverTemp ( real ) );

    // a replace that cannot happen leaves the real file alone
    std::string blocked = ( dir / "blocked.usr" ).string ();
    fs::create_directories ( blocked, ec );                     // a folder where the file should go
    CHECK ( !RiAtomicWriteText ( blocked, "nope" ) );
    CHECK ( fs::is_directory ( blocked, ec ) && !Exists ( blocked + ".tmp" ) );
    CHECK ( !RiAtomicWriteText ( ( dir / "no-such-folder" / "f.usr" ).string (), "nope" ) );

    // a failed write into the temp (the .tmp path is a folder) never touches the real file
    std::string real2 = ( dir / "agent2.usr" ).string ();
    Put ( real2, "keep me" );
    fs::create_directories ( real2 + ".tmp", ec );
    CHECK ( !RiAtomicWriteText ( real2, "new" ) && Slurp ( real2 ) == "keep me" );
    fs::remove_all ( real2 + ".tmp", ec );

    // lifetime stats: a corrupt .tmp next to the file is ignored on load; flush replaces atomically
    std::string stats = ( dir / "lifetime_stats.txt" ).string ();
    Put ( stats, "a3.saves 7\nc6.agents_elite 2\n" );
    Put ( RiTempPathFor ( stats ), "a3.saves 9999\nbroken" );
    RiStatsSetFile ( stats.c_str () );
    CHECK ( RiStatGet ( "a3.saves" ) == 7 && RiStatGet ( "c6.agents_elite" ) == 2 );
    RiStatAdd ( "a3.saves", 1 );
    RiStatsFlush ();
    CHECK ( Slurp ( stats ) == "a3.saves 8\nc6.agents_elite 2\n" && !Exists ( RiTempPathFor ( stats ) ) );

    fs::remove_all ( dir, ec );
    if ( failures ) { printf ( "ri_atomic_tests: %d failure(s)\n", failures ); return 1; }
    printf ( "ri_atomic_tests: all passed\n" );
    return 0;
}
