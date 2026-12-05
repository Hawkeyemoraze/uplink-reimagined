// ReImagined (E5): endgame rules: shipped data, leaderboard pacing, titles, raise, variants over the
// difficulty table (the Agent preset stays vanilla), legacy limits and the Hall of Agents profile.
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficultyrules.h"
#include "reimagined/endgame/endgamerules.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static bool LoadJson ( const std::string &path, RiJson &root )
{
    std::string text, error;
    if ( !RiReadWholeFile ( path.c_str (), text ) ) { printf ( "cannot read %s\n", path.c_str () ); return false; }
    if ( !RiJsonParse ( text, root, error ) ) { printf ( "%s: %s\n", path.c_str (), error.c_str () ); return false; }
    return true;
}

static void Merge ( const char *text, RiEgData &d, std::vector<std::string> &w )
{
    RiJson root; std::string error;
    CHECK ( RiJsonParse ( text, root, error ) );
    if ( error.empty () ) RiEgMerge ( root, "test", d, w );
}

int main ()
{
    const std::string content = RI_CONTENT_DIR;

    // ---- shipped data --------------------------------------------------------------------------
    RiEgData data;
    std::vector<std::string> warnings;
    RiJson root;
    CHECK ( LoadJson ( content + "/data/endgame/base.json", root ) );
    RiEgMerge ( root, "base.json", data, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "warning: %s\n", warnings [i].c_str () );
    CHECK ( warnings.empty () );
    CHECK ( data.personas.size () >= 10 && data.titles.size () >= 3 && data.legacy.size () == 3 && data.variants.size () == 2 );
    CHECK ( data.FindVariant ( "burned" ) && data.FindVariant ( "nameless" ) );
    CHECK ( data.FindLegacy ( "credits" ) && data.FindLegacy ( "tool" ) && data.FindLegacy ( "contact" ) );
    for ( size_t i = 1; i < data.titles.size (); ++i ) CHECK ( data.titles [i - 1].score < data.titles [i].score );
    int notable = 0;
    for ( size_t i = 0; i < data.personas.size (); ++i ) if ( data.personas [i].notable ) ++notable;
    CHECK ( notable >= 3 );

    // ---- leaderboard ----------------------------------------------------------------------------
    // Personas keep rising: every persona is higher on day 365 than on day 0, and the curve is concave (exponent < 1).
    for ( size_t i = 0; i < data.personas.size (); ++i ) {
        double d0 = RiEgPersonaScore ( data, data.personas [i], 0 ), d180 = RiEgPersonaScore ( data, data.personas [i], 180 ), d365 = RiEgPersonaScore ( data, data.personas [i], 365 );
        CHECK ( d365 > d180 && d180 > d0 );
        CHECK ( d365 - d180 <= d180 - d0 + 1e-9 );
    }
    std::vector<RiEgRow> rows = RiEgStandings ( data, 0, 1, "me" );
    CHECK ( rows.size () == data.personas.size () + 1 && RiEgPlayerRank ( rows ) == (int) rows.size () );
    for ( size_t i = 1; i < rows.size (); ++i ) CHECK ( rows [i - 1].score >= rows [i].score );
    int leader = rows [0].score;
    rows = RiEgStandings ( data, 0, leader, "me" );
    CHECK ( RiEgPlayerRank ( rows ) == 1 );                       // a tie counts as an overtake
    rows = RiEgStandings ( data, 0, leader - 1, "me" );
    CHECK ( RiEgPlayerRank ( rows ) == 2 );

    // Balance: #1 is reachable for a competent player in a long profile, but not a quick win, at every
    // shipped Rating gains value (Story 1.0 ... the knob's floor). And the leader rises slower than the model
    // player's gain once the player is past the early grades: the gap closes instead of a treadmill.
    int dayAgent = RiEgOvertakeDay ( data, 1.0, 1500 );
    printf ( "competent player reaches #1 on day %d (rating gain 1.0)\n", dayAgent );
    CHECK ( dayAgent > 90 && dayAgent < 400 );
    int daySlow = RiEgOvertakeDay ( data, 0.75, 1500 );
    printf ( "competent player reaches #1 on day %d (rating gain 0.75)\n", daySlow );
    CHECK ( daySlow > dayAgent && daySlow < 730 );
    const RiEgPersona *top = &data.personas [0];
    for ( size_t i = 0; i < data.personas.size (); ++i )
        if ( RiEgPersonaScore ( data, data.personas [i], 365 ) > RiEgPersonaScore ( data, *top, 365 ) ) top = &data.personas [i];
    for ( int day = 30; day <= 730; day += 30 ) {
        double leaderGain = RiEgPersonaScore ( data, *top, day + 1 ) - RiEgPersonaScore ( data, *top, day );
        CHECK ( leaderGain < RiEgCompetentGain ( data, 300 ) );      // an Elite-grade player outpaces the leader every day
    }

    // ---- grades and titles --------------------------------------------------------------------------
    CHECK ( RiEgGradeForScore ( 0 ) == 0 && RiEgGradeForScore ( 1 ) == 1 && RiEgGradeForScore ( 299 ) == 10 && RiEgGradeForScore ( 300 ) == 11 && RiEgGradeForScore ( 99999 ) == 16 );
    CHECK ( RiEgTitleIndex ( data, 0 ) == -1 );
    CHECK ( RiEgTitleIndex ( data, data.titles [0].score - 1 ) == -1 && RiEgTitleIndex ( data, data.titles [0].score ) == 0 );
    CHECK ( RiEgTitleIndex ( data, 1000000 ) == (int) data.titles.size () - 1 );

    // ---- difficulty: raise and variants -------------------------------------------------------------
    RiDiffData diff;
    std::vector<std::string> dw;
    RiJson droot;
    CHECK ( LoadJson ( content + "/data/difficulty/base.json", droot ) );
    RiDiffDataMerge ( droot, "base.json", diff, dw );
    CHECK ( LoadJson ( content + "/data/difficulty/trading.json", droot ) );
    RiDiffDataMerge ( droot, "trading.json", diff, dw );
    CHECK ( dw.empty () );

    RiDiffTable agent = RiDiffResolve ( diff, "agent" );
    RiDiffTable vet = RiDiffResolve ( diff, "veteran" );
    RiDiffTable elite = RiDiffResolve ( diff, "elite" );
    CHECK ( RiEgRaiseTarget ( diff, "story", RiDiffResolve ( diff, "story" ) ) == "agent" );
    CHECK ( RiEgRaiseTarget ( diff, "agent", agent ) == "veteran" );
    CHECK ( RiEgRaiseTarget ( diff, "veteran", vet ) == "elite" );
    CHECK ( RiEgRaiseTarget ( diff, "elite", elite ).empty () );
    CHECK ( RiEgRaiseTarget ( diff, "custom", agent ) == "veteran" );           // Agent table as Custom: not "agent" itself
    RiDiffTable mixed = agent;
    mixed ["trace_speed"] = 1.9f;                                                // harder than Elite in one knob only
    CHECK ( RiEgRaiseTarget ( diff, "custom", mixed ).empty () );
    RiDiffTable soft = agent;
    soft ["payment"] = 1.1f;                                                     // easier than Agent in one knob
    CHECK ( RiEgRaiseTarget ( diff, "custom", soft ) == "agent" );

    CHECK ( !RiEgRaiseAllowed ( data, 0, 50, false, true ) );
    CHECK ( !RiEgRaiseAllowed ( data, 0, 1, false, true ) );   // pick 4C: only the score opens a raise
    CHECK ( RiEgRaiseAllowed ( data, data.raiseMinScore, 50, false, true ) );
    CHECK ( !RiEgRaiseAllowed ( data, data.raiseMinScore, 1, true, true ) );     // once per agent
    CHECK ( !RiEgRaiseAllowed ( data, data.raiseMinScore, 1, false, false ) );   // nothing harder

    // Variants layer over a table, stay inside every knob's limits, and never touch the Agent preset itself.
    for ( size_t i = 0; i < data.variants.size (); ++i ) {
        const RiEgVariant &v = data.variants [i];
        for ( std::map<std::string, float>::const_iterator it = v.knobs.begin (); it != v.knobs.end (); ++it )
            CHECK ( diff.FindKnob ( it->first ) != NULL );
        const char *presets [] = { "story", "agent", "veteran", "elite" };
        for ( int p = 0; p < 4; ++p ) {
            RiDiffTable t = RiDiffResolve ( diff, presets [p] );
            RiEgApplyVariant ( diff, t, v );
            CHECK ( t.size () == diff.knobs.size () );
            for ( RiDiffTable::const_iterator it = t.begin (); it != t.end (); ++it ) {
                const RiDiffKnobDef *k = diff.FindKnob ( it->first );
                CHECK ( k && it->second >= k->minValue && it->second <= k->maxValue );
            }
        }
    }
    CHECK ( RiDiffResolve ( diff, "agent" ) == agent );
    for ( size_t i = 0; i < diff.knobs.size (); ++i ) CHECK ( agent [diff.knobs [i].id] == ( diff.knobs [i].id == "security_level" ? 0.0f : 1.0f ) );
    RiDiffTable burned = agent;
    RiEgApplyVariant ( diff, burned, *data.FindVariant ( "burned" ) );
    CHECK ( fabsf ( burned ["fine"] - 1.25f ) < 1e-6f && fabsf ( burned ["b5_regulator"] - 1.3f ) < 1e-6f && burned ["payment"] == 1.0f );
    CHECK ( RiDiffNoHarder ( diff, agent, burned ) && !RiDiffNoHarder ( diff, burned, agent ) );
    RiDiffTable eliteBurned = elite;
    RiEgApplyVariant ( diff, eliteBurned, *data.FindVariant ( "burned" ) );
    CHECK ( eliteBurned ["fine"] <= 2.0f && eliteBurned ["fine"] == 2.0f );
    RiDiffTable nameless = vet;
    RiEgApplyVariant ( diff, nameless, *data.FindVariant ( "nameless" ) );
    CHECK ( nameless == vet );
    CHECK ( data.FindVariant ( "burned" )->heatFeds > 0 && !data.FindVariant ( "burned" )->keepRating );
    CHECK ( data.FindVariant ( "nameless" )->zeroMoney && data.FindVariant ( "nameless" )->noPerks && data.FindVariant ( "nameless" )->keepRating );
    {   // an addend knob is added, then clamped
        RiEgVariant v; v.knobs ["security_level"] = 5.0f; v.knobs ["not_a_knob"] = 3.0f;
        RiDiffTable t = agent;
        RiEgApplyVariant ( diff, t, v );
        CHECK ( t ["security_level"] == 2.0f && !t.count ( "not_a_knob" ) );
    }

    // ---- legacy: flavour, not power ----------------------------------------------------------------
    CHECK ( data.legacyMaxMoney <= 3000 );
    for ( size_t i = 0; i < data.legacy.size (); ++i ) {
        const RiEgLegacyOption &o = data.legacy [i];
        CHECK ( o.money >= 0 && o.money <= data.legacyMaxMoney );
        CHECK ( o.software.size () <= 1 && o.links.size () <= 1 );
        for ( size_t k = 0; k < o.software.size (); ++k ) CHECK ( o.software [k].version <= 1.0 );
        CHECK ( ( o.money > 0 ) + !o.software.empty () + !o.links.empty () == 1 );   // exactly one kind of bonus
    }
    CHECK ( !RiEgLegacyEarned ( data, data.legacyMinScore - 1 ) && RiEgLegacyEarned ( data, data.legacyMinScore ) );

    // ---- mod merging and bad rows -------------------------------------------------------------------
    {
        RiEgData m = data;
        std::vector<std::string> w;
        Merge ( "{ \"leaderboard\": { \"personas\": [ { \"id\": \"nyx\", \"start\": 5 }, { \"id\": \"modder\", \"handle\": \"Modder\", \"start\": 1 },"
                "  { \"id\": \"Bad Id\", \"handle\": \"x\" }, { \"id\": \"neg\", \"handle\": \"n\", \"start\": -1 }, { \"id\": \"halcyon\", \"remove\": true } ] },"
                "  \"titles\": [ { \"id\": \"zero\", \"title\": \"Zero\", \"score\": 0 }, { \"id\": \"first\", \"title\": \"First\", \"score\": 10 } ],"
                "  \"legacy\": { \"options\": [ { \"id\": \"rich\", \"money\": 999999 }, { \"id\": \"tool\", \"remove\": true } ] },"
                "  \"variants\": [ { \"id\": \"standard\" }, { \"id\": \"burned\", \"remove\": true }, { \"id\": \"modvar\", \"title\": \"Mod\", \"start\": { \"heat_feds\": 900 } } ] }", m, w );
        CHECK ( m.FindPersona ( "nyx" ) && m.FindPersona ( "nyx" )->start == 5.0 && m.FindPersona ( "nyx" )->handle == "Nyx" );
        CHECK ( m.FindPersona ( "modder" ) && !m.FindPersona ( "halcyon" ) && !m.FindPersona ( "neg" ) );
        CHECK ( m.titles [0].id == "first" );
        CHECK ( !m.FindLegacy ( "rich" ) && !m.FindLegacy ( "tool" ) );
        CHECK ( !m.FindVariant ( "standard" ) && !m.FindVariant ( "burned" ) && m.FindVariant ( "modvar" ) && m.FindVariant ( "modvar" )->heatFeds == 100 );
        CHECK ( w.size () == 5 );
    }

    // ---- Hall of Agents profile -----------------------------------------------------------------------
    {
        RiEgProfile p;
        CHECK ( !p.legacyAvailable && p.lastScore == -1 );
        RiEgHallEntry e;
        e.handle = "Alice"; e.cause = "retired"; e.score = 640; e.balance = 123456; e.systems = 12; e.people = 3; e.highsec = 4;
        e.days = 211; e.ngLevel = 1; e.difficulty = "veteran"; e.variant = "burned"; e.date = "12:00.00, 1 June\t2011";
        p.hall.push_back ( e );
        e.handle = "Bob"; e.cause = "died"; e.variant = ""; e.date = "";
        p.hall.push_back ( e );
        p.legacyAvailable = true; p.legacyFrom = "Alice"; p.lastScore = 640; p.lastHandle = "Bob";
        RiEgProfile q;
        RiEgProfileFromText ( RiEgProfileToText ( p ), q );
        CHECK ( q.hall.size () == 2 && q.hall [0].handle == "Alice" && q.hall [0].balance == 123456 && q.hall [0].variant == "burned" );
        CHECK ( q.hall [0].date == "12:00.00, 1 June 2011" );                    // tabs are cleaned
        CHECK ( q.hall [1].cause == "died" && q.hall [1].variant.empty () && q.hall [1].date.empty () );
        CHECK ( q.legacyAvailable && q.legacyFrom == "Alice" && q.lastScore == 640 && q.lastHandle == "Bob" );
        RiEgProfileFromText ( "format 1\r\nhall\tshort\trow\r\nnonsense\r\nlast_score 7\r\n", q );
        CHECK ( q.hall.empty () && !q.legacyAvailable && q.lastScore == 7 );
    }

    if ( failures ) printf ( "%d failure(s)\n", failures );
    else printf ( "ri_endgame_tests: all passed\n" );
    return failures ? 1 : 0;
}
