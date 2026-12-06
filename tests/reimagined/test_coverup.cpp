// ReImagined: cover-ups (case file scrubbing, fall guys): rules, shipped data, heat floor helpers, save round trip.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

#include "reimagined/coverup/coverrules.h"
#include "reimagined/data/rijson.h"
#include "reimagined/heat/heat.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { fprintf ( stderr, "FAIL line %d: %s\n", __LINE__, #x ); ++failures; } } while (0)
static bool Near ( double a, double b ) { return fabs ( a - b ) < 1e-6; }

static bool LoadJson ( const char *path, RiJson &root )
{
    std::string text, error;
    if ( !RiReadWholeFile ( path, text ) ) { fprintf ( stderr, "cannot read %s\n", path ); return false; }
    if ( !RiJsonParse ( text, root, error ) ) { fprintf ( stderr, "%s: %s\n", path, error.c_str () ); return false; }
    return true;
}

int main ()
{
    // ---- the shipped data file says what the code defaults say ----
    RiCoverConfig def, cfg;
    RiJson root;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/coverup/base.json", root ) );
    cfg.holders [2].clear (); cfg.holders [5].clear (); cfg.servers.clear ();
    cfg.scrubFloorFactor = 0; cfg.gcdHeat = 0; cfg.watchDays = 0; cfg.forgeryTier = 0; cfg.cooldownDays = 0;
    cfg.Apply ( root );
    CHECK ( Near ( cfg.scrubFloorFactor, def.scrubFloorFactor ) && cfg.caughtTierJump == def.caughtTierJump );
    for ( int t = 2; t <= RI_HEAT_TIERS; ++t ) {
        CHECK ( cfg.holders [t] == def.holders [t] );
        CHECK ( !cfg.holders [t].empty () );
        for ( size_t i = 0; i < cfg.holders [t].size (); ++i ) CHECK ( cfg.FindServer ( cfg.holders [t][i].c_str () ) != NULL );
    }
    CHECK ( cfg.holders [5].size () >= 3 );                         // "several" at the top tier
    CHECK ( cfg.servers.size () == def.servers.size () );
    for ( size_t i = 0; i < cfg.servers.size () && i < def.servers.size (); ++i ) {
        CHECK ( cfg.servers [i].name == def.servers [i].name && cfg.servers [i].traceSpeed == def.servers [i].traceSpeed );
        CHECK ( cfg.servers [i].hackDifficulty == def.servers [i].hackDifficulty && cfg.servers [i].cypher == def.servers [i].cypher );
        CHECK ( cfg.servers [i].proxy == def.servers [i].proxy && cfg.servers [i].firewall == def.servers [i].firewall && cfg.servers [i].monitor == def.servers [i].monitor );
    }
    CHECK ( cfg.reviewHours == def.reviewHours && Near ( cfg.gcdHeat, def.gcdHeat ) && Near ( cfg.systemHeat, def.systemHeat ) );
    CHECK ( cfg.maxSystems == def.maxSystems && Near ( cfg.maxHeat, def.maxHeat ) && Near ( cfg.corpHeatPerSystem, def.corpHeatPerSystem ) );
    CHECK ( cfg.watchDays == def.watchDays && Near ( cfg.discoveryChance, def.discoveryChance ) && Near ( cfg.returnFraction, def.returnFraction ) );
    CHECK ( Near ( cfg.retaliationHeat, def.retaliationHeat ) && cfg.retaliationGrudge == def.retaliationGrudge );
    CHECK ( cfg.forgeryTier == def.forgeryTier && cfg.cooldownDays == def.cooldownDays );

    // the two difficulty knobs exist, and the Agent preset leaves them alone
    RiJson diff;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/difficulty/base.json", diff ) );
    const RiJson *knobs = diff.Get ( "knobs" );
    CHECK ( knobs && knobs->Has ( "scrub_effect" ) && knobs->Has ( "frame_discovery" ) );

    // ---- rules ----
    CHECK ( Near ( RiCoverScrubFactor ( def, 1.0 ), 0.5 ) );
    CHECK ( Near ( RiCoverScrubFactor ( def, 1.3 ), 0.35 ) );         // Story: a scrub removes more
    CHECK ( Near ( RiCoverScrubFactor ( def, 0.75 ), 0.625 ) );       // Elite: less
    CHECK ( Near ( RiCoverScrubFactor ( def, 2.0 ), 0.1 ) );          // never wiped
    CHECK ( RiCoverCaughtTier ( def, 2 ) == 3 && RiCoverCaughtTier ( def, 5 ) == 5 );
    CHECK ( RiCoverForgeryTier ( def, 1 ) == 4 && RiCoverForgeryTier ( def, 4 ) == 5 && RiCoverForgeryTier ( def, 5 ) == 5 );
    CHECK ( Near ( RiCoverFedsMove ( def, 0, 100 ), 10 ) );
    CHECK ( Near ( RiCoverFedsMove ( def, 3, 100 ), 28 ) );
    CHECK ( RiCoverFedsMove ( def, 3, 100 ) > RiCoverFedsMove ( def, 1, 100 ) );     // more forged systems move more
    CHECK ( Near ( RiCoverFedsMove ( def, 50, 100 ), 40 ) );          // max_systems, then max_heat
    CHECK ( Near ( RiCoverFedsMove ( def, 5, 12 ), 12 ) );            // never more than there is
    CHECK ( Near ( RiCoverDiscoveryChance ( def, 1.0, 50 ), 0.03 ) );
    CHECK ( RiCoverDiscoveryChance ( def, 1.5, 50 ) > RiCoverDiscoveryChance ( def, 1.0, 50 ) );
    CHECK ( RiCoverDiscoveryChance ( def, 1.0, 88 ) > RiCoverDiscoveryChance ( def, 1.0, 20 ) );
    CHECK ( RiCoverDiscoveryChance ( def, 100.0, 100 ) <= 0.5 );

    // ---- case state ----
    RiCoverState st;
    CHECK ( !st.SyncCase ( def, 1 ) && st.caseTier == 0 );            // tier 1: nobody keeps a file
    CHECK ( st.SyncCase ( def, 2 ) && st.caseTier == 2 && st.pending.size () == 1 );
    CHECK ( !st.SyncCase ( def, 2 ) );
    CHECK ( !st.CopyGone ( "Somewhere Else" ) && !st.scrubbed );
    CHECK ( st.CopyGone ( "Metropolitan Police Records" ) && st.scrubbed && st.scrubs == 1 );
    CHECK ( !st.CopyGone ( "Metropolitan Police Records" ) );         // once per tier
    CHECK ( st.SyncCase ( def, 5 ) && !st.scrubbed && st.pending.size () == 3 );
    CHECK ( !st.CopyGone ( "National Crime Directorate" ) );
    CHECK ( !st.CopyGone ( "Metropolitan Police Records" ) && !st.scrubbed );
    CHECK ( st.CopyGone ( "International Warrant Registry" ) && st.scrubbed && st.scrubs == 2 );
    CHECK ( st.SyncCase ( def, 4 ) && !st.scrubbed );                 // stepping down opens a new, scrubbable file
    CHECK ( !st.SyncCase ( def, 0 ) && st.caseTier == 0 && st.pending.empty () );

    // ---- fall guy state ----
    CHECK ( st.MayFrame ( 0 ) );
    st.BeginFallGuy ( def, "Mara Voss", "123.45.67.89", 1000 );
    CHECK ( st.stage == RI_FALLGUY_PLANTED && st.reviewAt == 1000 + 24 * 60 && !st.MayFrame ( 2000 ) );
    st.stage = RI_FALLGUY_STANDING; st.movedFeds = 22; st.systems = 2; st.watchUntil = 99999;
    st.movedCorp.push_back ( std::make_pair ( std::string ( "corp:Acme" ), 12.0 ) );
    st.SyncCase ( def, 3 );

    const char *file = "ri_cover_test.tmp";
    FILE *f = fopen ( file, "wb" );
    CHECK ( f != NULL );
    if ( f ) { st.Save ( f ); fclose ( f ); }
    RiCoverState back;
    f = fopen ( file, "rb" );
    CHECK ( f && back.Load ( f ) );
    if ( f ) { CHECK ( fgetc ( f ) == EOF ); fclose ( f ); }
    remove ( file );
    CHECK ( back.caseTier == 3 && back.pending == st.pending && back.scrubs == 2 && !back.scrubbed );
    CHECK ( back.stage == RI_FALLGUY_STANDING && back.target == "Mara Voss" && back.targetIp == "123.45.67.89" );
    CHECK ( back.reviewAt == st.reviewAt && back.watchUntil == 99999 && Near ( back.movedFeds, 22 ) && back.systems == 2 );
    CHECK ( back.movedCorp.size () == 1 && back.movedCorp [0].first == "corp:Acme" && Near ( back.movedCorp [0].second, 12 ) );

    st.EndFallGuy ( def, 5000 );
    CHECK ( st.stage == RI_FALLGUY_NONE && !st.MayFrame ( 5000 + 29 * 1440 ) && st.MayFrame ( 5000 + 30 * 1440 ) );

    // a truncated block is refused and leaves a clean state
    f = fopen ( file, "wb" );
    if ( f ) { int one = 3; fwrite ( &one, sizeof ( one ), 1, f ); fclose ( f ); }
    f = fopen ( file, "rb" );
    CHECK ( f && !back.Load ( f ) && back.caseTier == 0 && back.stage == RI_FALLGUY_NONE );
    if ( f ) fclose ( f );
    remove ( file );

    // ---- heat helpers: a scrub cuts the clock, a fall guy takes heat through the floor ----
    RiHeatClear ();
    RiHeatTierConfig tiers;
    tiers.enabled = true;
    RiHeatTierConfigSet ( tiers );
    RiHeatRaiseToTier ( "feds", 4 );
    CHECK ( RiHeatTier ( "feds" ) == 4 && Near ( RiHeatFloorDaysLeft ( "feds" ), 40 ) );
    RiHeatFloorScale ( "feds", RiCoverScrubFactor ( def, 1.0 ) );
    CHECK ( Near ( RiHeatFloorDaysLeft ( "feds" ), 20 ) && RiHeatGet ( "feds" ) == 60 );      // time, not heat
    for ( int d = 0; d < 19; ++d ) RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatTier ( "feds" ) == 4 && RiHeatGet ( "feds" ) == 60 );                       // the floor still holds
    RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatTier ( "feds" ) == 3 );                                                     // day 20 instead of day 40

    RiHeatClear ();
    RiHeatRaiseToTier ( "feds", 4 );
    RiHeatSet ( "feds", 30 );
    CHECK ( RiHeatGet ( "feds" ) == 60 );                                                     // ordinary lowering stops at the floor
    CHECK ( Near ( RiHeatMoveOff ( "feds", 22 ), 22 ) );
    CHECK ( RiHeatGet ( "feds" ) == 38 && RiHeatTier ( "feds" ) == 2 );                       // the blame moved: tier follows the heat
    CHECK ( Near ( RiHeatFloorDaysLeft ( "feds" ), 10 ) );                                    // the shorter clock
    RiHeatSet ( "feds", 5 );
    CHECK ( RiHeatGet ( "feds" ) == 20 );                                                     // tier 2's floor now holds
    CHECK ( Near ( RiHeatMoveOff ( "feds", 500 ), 20 ) && RiHeatGet ( "feds" ) == 0 && RiHeatTier ( "feds" ) == 0 );
    CHECK ( Near ( RiHeatMoveOff ( "feds", 5 ), 0 ) );
    RiHeatClear ();

    if ( failures ) { fprintf ( stderr, "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_coverup_tests: all passed\n" );
    return 0;
}
