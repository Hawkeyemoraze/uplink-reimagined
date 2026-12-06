// ReImagined (C6 opening): shipped backgrounds, mod merging and malformed rows.
#include <stdio.h>
#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/opening/openingrules.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static void Merge ( const char *text, RiOpeningData &d, std::vector<std::string> &w )
{
    RiJson root; std::string error;
    CHECK ( RiJsonParse ( text, root, error ) );
    if ( error.empty () ) RiOpeningMerge ( root, "test", d, w );
}

int main ()
{
    RiOpeningData data;
    std::vector<std::string> warnings;
    std::string text, error;
    RiJson root;
    CHECK ( RiReadWholeFile ( ( std::string ( RI_CONTENT_DIR ) + "/data/opening/base.json" ).c_str (), text ) );
    CHECK ( RiJsonParse ( text, root, error ) );
    RiOpeningMerge ( root, "base.json", data, warnings );
    CHECK ( warnings.empty () && data.backgrounds.size () == 7 );
    CHECK ( data.Find ( "thief" ) && data.Find ( "thief" )->tool.name == "File_Copier" );
    CHECK ( data.Find ( "breaker" ) && data.Find ( "breaker" )->tool.name == "Password_Breaker" );
    CHECK ( data.Find ( "conartist" ) && data.Find ( "conartist" )->tool.name == "Social_Engineer" );

    // ReImagined: every background has two perks and a % bonus, and a matching storyline file.
    for ( size_t i = 0; i < data.backgrounds.size (); ++i ) {
        CHECK ( data.backgrounds [i].perks.size () == 2 && !data.backgrounds [i].stats.empty () );
        std::string story, err;
        RiJson sroot;
        CHECK ( RiReadWholeFile ( ( std::string ( RI_CONTENT_DIR ) + "/data/story/bg_" + data.backgrounds [i].id + ".json" ).c_str (), story ) );
        CHECK ( RiJsonParse ( story, sroot, err ) );
    }

    Merge ( "{ \"backgrounds\": [ { \"id\": \"thief\", \"title\": \"Mod thief\", \"tool\": { \"name\": \"Mod_Tool\" } },"
            " { \"id\": \"bad id\", \"title\": \"bad\", \"tool\": { \"name\": \"x\" } },"
            " { \"id\": \"bad\", \"title\": \"bad\", \"tool\": { \"name\": \"x\", \"size\": 0 } },"
            " { \"id\": \"breaker\", \"remove\": true } ] }", data, warnings );
    CHECK ( data.backgrounds.size () == 6 && data.Find ( "thief" )->title == "Mod thief" && data.Find ( "thief" )->tool.name == "Mod_Tool" );
    CHECK ( !data.Find ( "breaker" ) && data.Find ( "conartist" ) && warnings.size () == 2 );

    if ( failures ) printf ( "%d failure(s)\n", failures );
    else printf ( "ri_opening_tests: all passed\n" );
    return failures ? 1 : 0;
}
