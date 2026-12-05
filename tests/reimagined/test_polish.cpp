// ReImagined (P7): tests for the polish bundle's engine-free parts: changelog data and text search.

#include <stdio.h>
#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/polish/polish.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static bool Merge ( const std::string &text, RiChangelog &log, std::vector<std::string> &w )
{
    RiJson root; std::string error;
    if ( !RiJsonParse ( text, root, error ) ) { printf ( "%s\n", error.c_str () ); return false; }
    RiChangelogMergeFile ( root, "test", log, w );
    return true;
}

int main ()
{
    // text search
    CHECK ( RiTextMatches ( "Password Breaker", "" ) );
    CHECK ( RiTextMatches ( "Password Breaker", "breaker" ) );
    CHECK ( RiTextMatches ( "Password Breaker", "  BREAK pass " ) );
    CHECK ( !RiTextMatches ( "Password Breaker", "password cracker" ) );
    CHECK ( !RiTextMatches ( "", "x" ) );

    // changelog merge, order, since
    RiChangelog log; std::vector<std::string> w;
    CHECK ( Merge ( "{ \"entries\": [ { \"id\": 1, \"version\": \"a\", \"lines\": [\"one\"] }, { \"id\": 3, \"version\": \"c\", \"lines\": [\"three\", \"3b\"] }, { \"id\": 2, \"version\": \"b\" } ] }", log, w ) );
    CHECK ( w.empty () && log.entries.size () == 3 && log.entries [0].id == 3 && log.entries [2].id == 1 && log.NewestId () == 3 );
    CHECK ( log.entries [0].lines.size () == 2 );
    CHECK ( RiChangelogSince ( log, 0, 0 ).size () == 3 );
    CHECK ( RiChangelogSince ( log, 1, 0 ).size () == 2 );
    CHECK ( RiChangelogSince ( log, 3, 0 ).empty () );
    CHECK ( RiChangelogSince ( log, 0, 2 ).size () == 2 && RiChangelogSince ( log, 0, 2 ) [0]->id == 3 );
    CHECK ( Merge ( "{ \"entries\": [ { \"id\": 2, \"version\": \"B2\", \"lines\": [\"new\"] }, { \"version\": \"no id\" } ] }", log, w ) );
    CHECK ( log.entries.size () == 3 && log.entries [1].version == "B2" && w.size () == 1 );
    CHECK ( Merge ( "{ \"format\": 1 }", log, w ) && w.size () == 1 );            // not a changelog file: ignored silently

    // the shipped file parses clean and is newest first
    std::string text;
    RiChangelog real; std::vector<std::string> rw;
    CHECK ( RiReadWholeFile ( RI_CONTENT_DIR "/data/changelog/changelog.json", text ) );
    CHECK ( Merge ( text, real, rw ) );
    CHECK ( rw.empty () && !real.entries.empty () && real.NewestId () == real.entries [0].id );
    for ( size_t i = 0; i < real.entries.size (); ++i ) CHECK ( !real.entries [i].lines.empty () );

    // manual search
    RiManualData md;
    const char *titles [] = { "Zeta", "alpha cracker", "Beta" };
    for ( int i = 0; i < 3; ++i ) { RiManualTopic t; t.id = titles [i]; t.title = titles [i]; t.lines.push_back ( i == 0 ? "also a cracker" : "x" ); md.topics.push_back ( t ); }
    std::vector<int> r = RiManualSearch ( md, "cracker" );
    CHECK ( r.size () == 2 && r [0] == 1 && r [1] == 0 );                         // sorted by title, case-insensitive
    CHECK ( RiManualSearch ( md, "" ).size () == 3 && RiManualSearch ( md, "nothing" ).empty () );

    // notes search
    std::vector<RiNotePage> book ( 1 );
    book [0].title = "Bank job";
    RiNoteItem a = { "get the code", false }, b = { "dial in", true };
    book [0].items.push_back ( a ); book [0].items.push_back ( b );
    CHECK ( RiNotesSearch ( book, "bank" ).size () == 2 );                        // the page title counts
    CHECK ( RiNotesSearch ( book, "code" ).size () == 1 && RiNotesSearch ( book, "code" ) [0].item == 0 );
    CHECK ( RiNotesSearch ( book, "bank dial" ).size () == 1 );

    if ( failures ) { printf ( "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_p7_tests OK\n" );
    return 0;
}
