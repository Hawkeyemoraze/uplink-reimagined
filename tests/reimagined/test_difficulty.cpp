// ReImagined (C6): tests for difficulty presets, knob limits, latched tables and lowering.

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/difficulty/difficultyrules.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static bool LoadShipped ( RiDiffData &data, std::vector<std::string> &warnings )
{
    std::string text, error;
    if ( !RiReadWholeFile ( RI_CONTENT_DIR "/data/difficulty/base.json", text ) ) return false;
    RiJson root;
    if ( !RiJsonParse ( text, root, error ) ) { printf ( "base.json: %s\n", error.c_str () ); return false; }
    RiDiffDataMerge ( root, "base.json", data, warnings );
    return true;
}

static bool Parse ( const char *json, RiDiffData &data, std::vector<std::string> &warnings )
{
    RiJson root;
    std::string error;
    if ( !RiJsonParse ( json, root, error ) ) return false;
    RiDiffDataMerge ( root, "test", data, warnings );
    return true;
}

int main ()
{
    RiDiffData d;
    std::vector<std::string> warnings;
    CHECK ( LoadShipped ( d, warnings ) );
    CHECK ( warnings.empty () );
    CHECK ( d.presets.size () == 4 && d.knobs.size () >= 16 );

    // Agent is vanilla: every multiplier exactly 1.0, every addend 0
    RiDiffTable agent = RiDiffResolve ( d, "agent" );
    CHECK ( agent.size () == d.knobs.size () );
    for ( size_t i = 0; i < d.knobs.size (); ++i ) {
        float want = d.knobs [i].id == "security_level" ? 0.0f : 1.0f;
        CHECK ( agent [d.knobs [i].id] == want );
        CHECK ( d.knobs [i].defaultValue == want );
    }
    CHECK ( d.FindPreset ( "agent" )->values.empty () );

    // every preset value names a real knob and is inside its limits
    for ( size_t p = 0; p < d.presets.size (); ++p )
        for ( std::map<std::string, float>::const_iterator it = d.presets [p].values.begin (); it != d.presets [p].values.end (); ++it ) {
            const RiDiffKnobDef *k = d.FindKnob ( it->first );
            CHECK ( k != NULL );
            if ( k ) CHECK ( it->second >= k->minValue && it->second <= k->maxValue );
        }

    // spec table spot checks
    RiDiffTable story = RiDiffResolve ( d, "story" ), elite = RiDiffResolve ( d, "elite" ), vet = RiDiffResolve ( d, "veteran" );
    CHECK ( story ["trace_speed"] == 0.6f && story ["payment"] == 1.25f && story ["security_level"] == -1.0f );
    CHECK ( elite ["trace_speed"] == 1.75f && elite ["c1_aggression"] == 1.6f && elite ["trace_min_seconds"] == 0.5f );
    CHECK ( vet ["crack_time"] == 1.15f && vet ["c1_damage"] == 1.0f );          // unlisted knob keeps its default
    CHECK ( RiDiffResolve ( d, "nonsense" ) == agent );

    // clamps
    CHECK ( RiDiffClampKnob ( d, "payment", 50.0f ) == 2.0f && RiDiffClampKnob ( d, "payment", 0.0f ) == 0.25f );
    CHECK ( RiDiffClampKnob ( d, "security_level", 9.0f ) == 2.0f && RiDiffClampKnob ( d, "nothing", 9.0f ) == 9.0f );
    std::map<std::string, float> custom;
    custom ["trace_speed"] = 99.0f; custom ["nothing"] = 3.0f; custom ["payment"] = 0.5f;
    RiDiffTable c = agent;
    RiDiffApplyCustom ( d, c, custom );
    CHECK ( c ["trace_speed"] == 2.0f && c ["payment"] == 0.5f && c.find ( "nothing" ) == c.end () );

    // a latched table survives a data change (the table is a copy)
    RiDiffTable latched = RiDiffResolve ( d, "veteran" );
    RiDiffData changed = d;
    changed.presets [2].values ["trace_speed"] = 2.0f;
    CHECK ( latched ["trace_speed"] == 1.25f && RiDiffResolve ( changed, "veteran" ) ["trace_speed"] == 2.0f );

    // ranks and lowering
    CHECK ( RiDiffRank ( d, "story", story ) == 0 && RiDiffRank ( d, "agent", agent ) == 1 && RiDiffRank ( d, "elite", elite ) == 3 );
    CHECK ( RiDiffLowerTarget ( d, "elite", elite ) == "veteran" );
    CHECK ( RiDiffLowerTarget ( d, "veteran", vet ) == "agent" );
    CHECK ( RiDiffLowerTarget ( d, "agent", agent ) == "" );
    CHECK ( RiDiffLowerTarget ( d, "story", story ) == "" );
    CHECK ( RiDiffNoHarder ( d, story, agent ) && RiDiffNoHarder ( d, agent, vet ) && RiDiffNoHarder ( d, vet, elite ) );
    CHECK ( !RiDiffNoHarder ( d, elite, vet ) && !RiDiffNoHarder ( d, agent, story ) );

    // custom: lowering lands on the hardest preset that is no harder; ranks follow the same rule
    RiDiffTable mixed = vet;
    mixed ["payment"] = 0.5f;                                     // harder than veteran in one knob only
    CHECK ( RiDiffRank ( d, "custom", mixed ) == 2 );             // at least as hard as Veteran everywhere
    CHECK ( RiDiffLowerTarget ( d, "custom", mixed ) == "veteran" );
    CHECK ( RiDiffRank ( d, "custom", agent ) == 1 && RiDiffLowerTarget ( d, "custom", agent ) == "" );
    CHECK ( RiDiffRank ( d, "custom", story ) == 0 && RiDiffLowerTarget ( d, "custom", story ) == "" );
    RiDiffTable easier = agent;
    easier ["trace_speed"] = 0.9f;                                // a little easier than Agent, harder than Story
    CHECK ( RiDiffRank ( d, "custom", easier ) == 0 && RiDiffLowerTarget ( d, "custom", easier ) == "" );

    // security levels stay between 1 and 5
    CHECK ( RiDiffSecurityLevel ( 3, 0 ) == 3 && RiDiffSecurityLevel ( 3, 1 ) == 4 && RiDiffSecurityLevel ( 5, 1 ) == 5 );
    CHECK ( RiDiffSecurityLevel ( 1, -1 ) == 1 && RiDiffSecurityLevel ( 0, 1 ) == 0 );

    // custom table text round trip
    std::map<std::string, float> back;
    RiDiffTableFromText ( RiDiffTableToText ( elite ), back );
    CHECK ( back.size () == elite.size () && back ["trace_speed"] == 1.75f && back ["security_level"] == 1.0f );

    // mods: add a knob and a preset, replace a value, remove a preset, bad input is reported
    RiDiffData m = d;
    std::vector<std::string> w;
    CHECK ( Parse ( "{ \"knobs\": { \"mod_speed\": { \"min\": 0.5, \"max\": 3, \"default\": 1 } },"
                    "  \"presets\": [ { \"id\": \"nightmare\", \"rank\": 4, \"values\": { \"mod_speed\": 3, \"trace_speed\": 9 } },"
                    "                 { \"id\": \"story\", \"remove\": true }, { \"id\": \"custom\" }, { \"id\": \"agent\", \"remove\": true } ] }", m, w ) );
    CHECK ( m.FindKnob ( "mod_speed" ) && m.FindPreset ( "nightmare" ) && !m.FindPreset ( "story" ) && m.FindPreset ( "agent" ) );
    CHECK ( w.size () == 1 );                                      // "custom" is reserved
    RiDiffTable n = RiDiffResolve ( m, "nightmare" );
    CHECK ( n ["mod_speed"] == 3.0f && n ["trace_speed"] == 2.0f );
    CHECK ( RiDiffLowerTarget ( m, "nightmare", n ) == "elite" );

    // F-DIFF reads: unset knobs are 1.0 / 0, tables replace them, Reset goes back to Agent
    RiDiffReset ();
    CHECK ( RiDiff ( "trace_speed" ) == 1.0f && RiDiffAdd ( "security_level" ) == 0 && strcmp ( RiDiffPreset (), "agent" ) == 0 && RiDiffRankNow () == 1 );
    RiDiffSetTable ( elite, "elite", 3 );
    CHECK ( RiDiff ( "trace_speed" ) == 1.75f && RiDiffAdd ( "security_level" ) == 1 && strcmp ( RiDiffPreset (), "elite" ) == 0 && RiDiffRankNow () == 3 );
    CHECK ( RiDiffI ( "trace_min_seconds", 2 ) == 1 && RiDiffI ( "crack_time", 100 ) == 130 );
    RiDiffSetTable ( story, "story", 0 );
    CHECK ( RiDiffI ( "trace_min_seconds", 2 ) == 4 );
    RiDiffReset ();
    // the Agent table changes no integer the hooks compute
    RiDiffSetTable ( agent, "agent", 1 );
    for ( int v = 1; v < 100000; v += 7 ) { if ( RiDiffI ( "crack_time", v ) != v || RiDiffI ( "fine", v * 10 ) != v * 10 ) { CHECK ( false ); break; } }
    CHECK ( RiDiffI ( "trace_min_seconds", 2 ) == 2 );

    if ( failures ) { printf ( "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_c6_tests: all passed\n" );
    return 0;
}
