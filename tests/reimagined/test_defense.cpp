// ReImagined: unit tests for C1 defensive gameplay rules, its saved state, the
// heat table (F-HEAT) and the difficulty knobs (F-DIFF).

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "reimagined/data/rijson.h"
#include "reimagined/defense/defenserules.h"
#include "reimagined/defense/threats.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static bool Near ( double a, double b ) { return fabs ( a - b ) < 1e-6; }

static void TestHeat ()
{
    RiHeatClear ();
    CHECK ( RiHeatGet ( "corp:Acme" ) == 0 && RiHeatTotal () == 0 && RiHeatCount () == 0 );
    RiHeatAdd ( "corp:Acme", 40 );
    RiHeatAdd ( "agent:Rook", 20 );
    RiHeatAdd ( "feds", 10 );
    RiHeatAdd ( "faction:arc", 4 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 40 );
    CHECK ( RiHeatTotal () == 53 );                     // 40 + 20/2 + 10/4 = 52.5, rounded
    RiHeatAdd ( "corp:Acme", 500 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 100 && RiHeatTotal () == 100 );
    RiHeatAdd ( "corp:Acme", -60 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 40 );
    RiHeatRaiseTo ( "corp:Acme", 30 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 40 );
    RiHeatRaiseTo ( "corp:Acme", 55 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 55 );

    std::vector<RiHeatEntry> top;
    CHECK ( RiHeatTop ( 2, top ) == 2 && top [0].key == "corp:Acme" && top [1].key == "agent:Rook" );

    CHECK ( RiHeatKind ( "feds" ) == RI_HEAT_KIND_FEDS && RiHeatKind ( "corp:Acme" ) == RI_HEAT_KIND_CORP );
    CHECK ( RiHeatKind ( "agent:Rook" ) == RI_HEAT_KIND_AGENT && RiHeatKind ( "faction:arc" ) == RI_HEAT_KIND_FACTION );
    CHECK ( RiHeatName ( "corp:Acme Systems" ) == "Acme Systems" && RiHeatName ( "feds" ) == "feds" );
    CHECK ( RiHeatKey ( RI_HEAT_KIND_AGENT, "Rook" ) == "agent:Rook" );

    // save / load
    const char *file = "ri_heat_test.tmp";
    FILE *f = fopen ( file, "wb" );
    CHECK ( f != NULL );
    RiHeatSave ( f );
    fclose ( f );
    RiHeatClear ();
    f = fopen ( file, "rb" );
    CHECK ( f && RiHeatLoad ( f ) );
    fclose ( f );
    remove ( file );
    CHECK ( RiHeatCount () == 4 && RiHeatGet ( "corp:Acme" ) == 55 && RiHeatGet ( "faction:arc" ) == 4 );

    // decay drops cold entries
    RiHeatDecay ( 5 );
    CHECK ( RiHeatGet ( "faction:arc" ) == 0 && RiHeatCount () == 3 && RiHeatGet ( "feds" ) == 5 );
    RiHeatSet ( "feds", 0 );
    CHECK ( RiHeatCount () == 2 );
    RiHeatAdd ( NULL, 5 );
    RiHeatAdd ( "", 5 );
    CHECK ( RiHeatCount () == 2 );
    RiHeatClear ();
}

static int g_tierUps = 0, g_lastTier = 0;
static void TierHook ( const char *, int, int to ) { ++g_tierUps; g_lastTier = to; }

static void TestHeatTiers ()
{
    RiHeatClear ();
    RiHeatTierConfig cfg;
    cfg.enabled = true;
    RiHeatTierConfigSet ( cfg );
    RiHeatTierSetHook ( TierHook );

    // petty crime: tier 1, cools 9 a day, no floor
    RiHeatAdd ( "feds", 15 );
    CHECK ( RiHeatTier ( "feds" ) == 1 && g_tierUps == 1 );
    RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatGet ( "feds" ) == 6 );
    RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatGet ( "feds" ) == 0 && RiHeatTier ( "feds" ) == 0 );

    // a bank job jumps to tier 2 and cannot cool below 20 for 10 days
    g_tierUps = 0;
    RiHeatRaiseToTier ( "feds", 3 );
    CHECK ( RiHeatGet ( "feds" ) == 40 && RiHeatTier ( "feds" ) == 3 && g_lastTier == 3 );
    for ( int d = 0; d < 19; ++d ) RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatGet ( "feds" ) == 40 && RiHeatTier ( "feds" ) == 3 );
    RiHeatSet ( "feds", 10 );                                       // an effect that halves heat cannot break the floor
    CHECK ( RiHeatGet ( "feds" ) == 40 );
    RiHeatTierDaily ( 1.0, 1.0 );                                   // day 20: the floor lapses, tier 2
    CHECK ( RiHeatTier ( "feds" ) == 2 );
    for ( int d = 0; d < 3; ++d ) RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatGet ( "feds" ) < 40 && RiHeatGet ( "feds" ) >= 20 );
    for ( int d = 0; d < 400; ++d ) RiHeatTierDaily ( 1.0, 1.0 );
    CHECK ( RiHeatGet ( "feds" ) == 0 && RiHeatTier ( "feds" ) == 0 );

    // tier 5 takes months, and the cooling knob scales it
    RiHeatRaiseToTier ( "feds", 5 );
    int days = 0;
    while ( RiHeatGet ( "feds" ) > 0 && days < 2000 ) { RiHeatTierDaily ( 1.0, 1.0 ); ++days; }
    CHECK ( days > 150 && days < 400 );
    RiHeatRaiseToTier ( "feds", 5 );
    int fast = 0;
    while ( RiHeatGet ( "feds" ) > 0 && fast < 2000 ) { RiHeatTierDaily ( 1.5, 1.5 ); ++fast; }
    CHECK ( fast < days );

    // corp heat is tiered too; agents are not
    RiHeatAdd ( "corp:Acme", 45 );
    RiHeatAdd ( "agent:Rook", 45 );
    CHECK ( RiHeatTier ( "corp:Acme" ) == 3 && RiHeatTier ( "agent:Rook" ) == 0 );
    RiHeatDecay ( 2 );
    CHECK ( RiHeatGet ( "corp:Acme" ) == 45 && RiHeatGet ( "agent:Rook" ) == 43 );

    // save / load keeps floors
    const char *file = "ri_heat_tier_test.tmp";
    FILE *f = fopen ( file, "wb" );
    CHECK ( f != NULL );
    RiHeatTierSave ( f );
    fclose ( f );
    RiHeatTierClear ();
    CHECK ( RiHeatTier ( "corp:Acme" ) == 0 );
    f = fopen ( file, "rb" );
    CHECK ( f && RiHeatTierLoad ( f ) );
    fclose ( f );
    remove ( file );
    CHECK ( RiHeatTier ( "corp:Acme" ) == 3 && RiHeatFloorDaysLeft ( "corp:Acme" ) > 0 );

    RiHeatForget ( "corp:Acme" );
    CHECK ( RiHeatTier ( "corp:Acme" ) == 0 && RiHeatGet ( "corp:Acme" ) == 0 );

    RiHeatTierSetHook ( NULL );
    RiHeatTierConfigSet ( RiHeatTierConfig () );
    RiHeatClear ();
}

static void TestDifficulty ()
{
    RiDiffReset ();
    CHECK ( RiDiff ( "c1_aggression" ) == 1.0f && RiDiffI ( "anything", 40 ) == 40 );
    CHECK ( strcmp ( RiDiffPreset (), "agent" ) == 0 );
    RiDiffSet ( "c1_warning", 2.0f );
    CHECK ( RiDiff ( "c1_warning" ) == 2.0f && RiDiffI ( "c1_warning", 15 ) == 30 && RiDiff ( "c1_cooldown" ) == 1.0f );
    RiDiffSet ( "tiny", 0.01f );
    CHECK ( RiDiffI ( "tiny", 5 ) == 1 );
    RiDiffReset ();
    CHECK ( RiDiff ( "c1_warning" ) == 1.0f );
}

static void TestPacing ()
{
    RiDefConfig cfg;

    // heat curve: 0 below 15, linear to 1.0 at 60, 1.5 at 100
    CHECK ( Near ( RiDefHeatCurve ( cfg, 0 ), 0.0 ) && Near ( RiDefHeatCurve ( cfg, 14 ), 0.0 ) && Near ( RiDefHeatCurve ( cfg, 15 ), 0.0 ) );
    CHECK ( Near ( RiDefHeatCurve ( cfg, 37.5 ), 0.5 ) && Near ( RiDefHeatCurve ( cfg, 60 ), 1.0 ) );
    CHECK ( Near ( RiDefHeatCurve ( cfg, 80 ), 1.25 ) && Near ( RiDefHeatCurve ( cfg, 100 ), 1.5 ) && Near ( RiDefHeatCurve ( cfg, 400 ), 1.5 ) );
    CHECK ( Near ( RiDefThreatChance ( cfg, 60, 1.0 ), 0.15 ) && Near ( RiDefThreatChance ( cfg, 10, 1.0 ), 0.0 ) );
    CHECK ( Near ( RiDefThreatChance ( cfg, 60, 2.0 ), 0.30 ) && Near ( RiDefThreatChance ( cfg, 100, 100.0 ), 1.0 ) );

    RiDefPacing p;
    p.nowMinute = 100LL * 24 * 60;
    p.agentStartMinute = 0;
    p.lastThreatEndMinute = -1;
    p.threatActive = false;
    p.tutorialRunning = false;
    p.revelationActive = false;
    p.cooldownKnob = 1.0;
    CHECK ( RiDefMayStartThreat ( cfg, p ) );

    RiDefPacing q = p;  q.agentStartMinute = p.nowMinute - 6LL * 24 * 60;       // grace period
    CHECK ( !RiDefMayStartThreat ( cfg, q ) );
    q.agentStartMinute = p.nowMinute - 7LL * 24 * 60;
    CHECK ( RiDefMayStartThreat ( cfg, q ) );
    q = p;  q.tutorialRunning = true;       CHECK ( !RiDefMayStartThreat ( cfg, q ) );
    q = p;  q.revelationActive = true;      CHECK ( !RiDefMayStartThreat ( cfg, q ) );      // Act 5
    q = p;  q.threatActive = true;          CHECK ( !RiDefMayStartThreat ( cfg, q ) );      // one active threat
    q = p;  q.lastThreatEndMinute = p.nowMinute - 24 * 60;                      // cooldown: 2 days
    CHECK ( !RiDefMayStartThreat ( cfg, q ) );
    q.lastThreatEndMinute = p.nowMinute - 2 * 24 * 60;
    CHECK ( RiDefMayStartThreat ( cfg, q ) );
    q.cooldownKnob = 2.0;
    CHECK ( !RiDefMayStartThreat ( cfg, q ) );

    CHECK ( RiDefThreatLevel ( 0 ) == RI_THREATLEVEL_QUIET && RiDefThreatLevel ( 20 ) == RI_THREATLEVEL_RUMOURS );
    CHECK ( RiDefThreatLevel ( 40 ) == RI_THREATLEVEL_INTEREST && RiDefThreatLevel ( 75 ) == RI_THREATLEVEL_HOSTILE );
}

static void TestAttackers ()
{
    RiDefConfig cfg;
    CHECK ( RiDefAttackerClass ( "agent:Rook" ) == RI_ATTACKER_AGENT && RiDefAttackerClass ( "corp:Acme" ) == RI_ATTACKER_CORP );
    CHECK ( RiDefAttackerClass ( "feds" ) == RI_ATTACKER_FEDS && RiDefAttackerClass ( "faction:arc" ) == -1 && RiDefAttackerClass ( NULL ) == -1 );

    // attacker choice from the heat table: weighted, never a cold entry
    std::vector<double> heats;
    CHECK ( RiDefPickAttacker ( heats, 5 ) == -1 );
    heats.push_back ( 60 ); heats.push_back ( 0 ); heats.push_back ( 20 );
    int counts [3] = { 0, 0, 0 };
    for ( int roll = 0; roll < 10000; ++roll ) counts [ RiDefPickAttacker ( heats, roll ) ]++;
    CHECK ( counts [0] == 7500 && counts [1] == 0 && counts [2] == 2500 );

    // strike choice respects the gateway
    RiDefGatewayFacts g;
    g.modemSlowest = false; g.hasLoot = true; g.hasRoute = true; g.attackerHeat = 50;
    int seen [RI_STRIKE_COUNT] = { 0 };
    for ( int roll = 0; roll < 100; ++roll ) seen [ RiDefPickStrike ( cfg, RI_ATTACKER_AGENT, g, roll ) ]++;
    CHECK ( seen [RI_STRIKE_INTRUSION] == 40 && seen [RI_STRIKE_BACKTRACE] == 30 && seen [RI_STRIKE_FLOOD] == 20 && seen [RI_STRIKE_FRAME] == 10 && seen [RI_STRIKE_BOUNTY] == 0 );

    g.modemSlowest = true; g.hasLoot = false;
    for ( int roll = 0; roll < 50; ++roll ) {
        int s = RiDefPickStrike ( cfg, RI_ATTACKER_AGENT, g, roll );
        CHECK ( s == RI_STRIKE_BACKTRACE || s == RI_STRIKE_FRAME );
    }
    g.hasRoute = false;
    for ( int roll = 0; roll < 50; ++roll ) CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_CORP, g, roll ) == RI_STRIKE_BOUNTY );

    g.hasRoute = true;
    g.attackerHeat = cfg.fedsMinHeat - 1;
    CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_FEDS, g, 0 ) == RI_STRIKE_NONE );
    g.attackerHeat = cfg.fedsMinHeat;
    CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_FEDS, g, 0 ) == RI_STRIKE_BACKTRACE );
    CHECK ( RiDefPickStrike ( cfg, 7, g, 0 ) == RI_STRIKE_NONE );

    // raids: feds only, and only from raid_min_heat
    g.attackerHeat = cfg.raidMinHeat - 1;
    for ( int roll = 0; roll < 20; ++roll ) CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_FEDS, g, roll ) == RI_STRIKE_BACKTRACE );
    g.attackerHeat = cfg.raidMinHeat;
    int raids = 0;
    for ( int roll = 0; roll < 20; ++roll ) if ( RiDefPickStrike ( cfg, RI_ATTACKER_FEDS, g, roll ) == RI_STRIKE_RAID ) ++raids;
    CHECK ( raids == 10 );
    g.attackerHeat = 100;
    for ( int roll = 0; roll < 50; ++roll ) {
        CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_AGENT, g, roll ) != RI_STRIKE_RAID );
        CHECK ( RiDefPickStrike ( cfg, RI_ATTACKER_CORP, g, roll ) != RI_STRIKE_RAID );
    }
    CHECK ( RiDefRaidGoesAhead ( cfg, 80 ) && !RiDefRaidGoesAhead ( cfg, 79 ) );
    CHECK ( RiDefRaidWarningMinutes ( cfg, 40, 1.0 ) == 180 && RiDefRaidWarningMinutes ( cfg, 400, 1.0 ) == 400 && RiDefRaidWarningMinutes ( cfg, 40, 2.0 ) == 360 );
    CHECK ( RiDefNextSign ( RI_STRIKE_RAID, 0 ) == RI_SIGN_MAIL && RiDefNextSign ( RI_STRIKE_RAID, RI_SIGN_MAIL ) == RI_SIGN_PROXIMITY );
    CHECK ( RiDefSignCount ( RI_SIGN_MAIL | RI_SIGN_PROXIMITY ) == 2 );
}

static void TestWarning ()
{
    RiDefConfig cfg;
    CHECK ( RiDefWarningMinutes ( cfg, 0.0, 1.0, false ) == 15 && RiDefWarningMinutes ( cfg, 0.999, 1.0, false ) == 60 );
    CHECK ( RiDefWarningMinutes ( cfg, 0.0, 2.0, false ) == 30 );       // Story preset: longer minimum
    CHECK ( RiDefWarningMinutes ( cfg, 1.0, 2.0, false ) == 60 );
    CHECK ( RiDefWarningMinutes ( cfg, 0.0, 1.0, true ) == 23 );        // Intrusion Monitor: +50%
    for ( int i = 0; i <= 10; ++i ) CHECK ( RiDefWarningMinutes ( cfg, i / 10.0, 1.0, false ) >= cfg.warnMin );

    CHECK ( RiDefSignCount ( 0 ) == 0 && RiDefSignCount ( RI_SIGN_PROBE ) == 1 && RiDefSignCount ( RI_SIGN_PROBE | RI_SIGN_MAIL | RI_SIGN_NOTICE ) == 3 );

    // every strike kind has at least three distinct signs to show
    for ( int strike = 0; strike < RI_STRIKE_COUNT; ++strike ) {
        int mask = 0;
        for ( int i = 0; i < 3; ++i ) {
            int sign = RiDefNextSign ( strike, mask );
            CHECK ( sign != 0 && !( mask & sign ) );
            mask |= sign;
        }
        CHECK ( RiDefSignCount ( mask ) == 3 && RiDefNextSign ( strike, mask ) == 0 );
    }
    CHECK ( RiDefNextSign ( RI_STRIKE_FRAME, 0 ) == RI_SIGN_MAIL && RiDefNextSign ( RI_STRIKE_BOUNTY, 0 ) == RI_SIGN_NOTICE );
    CHECK ( RiDefSignDueMinute ( 60, 0 ) == 6 && RiDefSignDueMinute ( 60, 1 ) == 27 && RiDefSignDueMinute ( 60, 2 ) == 48 );
    CHECK ( RiDefSignDueMinute ( 15, 1 ) < 15 );                        // two signs always fall inside the warning

    // the fairness gate: strike refused until two signs and the full warning time
    CHECK ( !RiDefStrikeAllowed ( 0, 1000, 0, 30 ) );
    CHECK ( !RiDefStrikeAllowed ( RI_SIGN_PROBE, 1000, 0, 30 ) );
    CHECK ( !RiDefStrikeAllowed ( RI_SIGN_PROBE | RI_SIGN_MAIL, 29, 0, 30 ) );
    CHECK (  RiDefStrikeAllowed ( RI_SIGN_PROBE | RI_SIGN_MAIL, 30, 0, 30 ) );
    CHECK (  RiDefStrikeAllowed ( RI_SIGN_INBOUND | RI_SIGN_NOTICE, 500, 100, 30 ) );

    // time skips never jump past a recon window
    CHECK ( RiDefStrikeTimeAfterJump ( 500, 400, 410 ) == 500 );        // normal tick, strike still ahead
    CHECK ( RiDefStrikeTimeAfterJump ( 500, 400, 900 ) == 902 );        // slept through it
    CHECK ( RiDefStrikeTimeAfterJump ( 500, 400, 499 ) == 501 );        // jump ended a minute short: still two minutes' notice
    CHECK ( RiDefStrikeTimeAfterJump ( 2000, 400, 900 ) == 2000 );      // jump did not reach it
    CHECK ( RiDefStrikeTimeAfterJump ( 500, 495, 500 ) == 500 );        // no jump
}

static void TestDamage ()
{
    RiDefConfig cfg;
    CHECK ( Near ( RiDefIntrusionSpeed ( 0 ), 1.0 ) && Near ( RiDefIntrusionSpeed ( 1 ), 0.75 ) );
    CHECK ( Near ( RiDefIntrusionSpeed ( 2 ), 0.5 ) && Near ( RiDefIntrusionSpeed ( 3 ), 0.25 ) && Near ( RiDefIntrusionSpeed ( 9 ), 0.25 ) );
    CHECK ( RiDefIntrusionLosses ( 0.0 ) == 0 && RiDefIntrusionLosses ( 0.24 ) == 0 && RiDefIntrusionLosses ( 0.25 ) == 1 );
    CHECK ( RiDefIntrusionLosses ( 0.6 ) == 2 && RiDefIntrusionLosses ( 1.0 ) == 4 && RiDefIntrusionLosses ( 7.0 ) == 4 );
    CHECK ( !RiDefCanDisconnect ( 0 ) && RiDefCanDisconnect ( 1 ) && RiDefCanDisconnect ( 3 ) );

    CHECK ( Near ( RiDefFloodFactor ( 0, 0 ), 0.5 ) );                  // modem speed halved
    CHECK ( Near ( RiDefFloodFactor ( 0, 1 ), 0.75 ) );                 // Traffic_Filter halves the effect
    CHECK ( Near ( RiDefFloodFactor ( 0, 2 ), 0.875 ) );
    CHECK ( Near ( RiDefFloodFactor ( 2, 0 ), 0.625 ) );                // firewall 2: effect -25%
    CHECK ( Near ( RiDefFloodFactor ( 3, 0 ), 1.0 ) && Near ( RiDefFloodFactor ( 1, 0 ), 0.5 ) );

    // backtrace stops at the first node with no log
    std::vector<bool> logs;
    CHECK ( RiDefBacktraceWalk ( logs ) == -1 );
    logs.push_back ( true ); logs.push_back ( true ); logs.push_back ( true );
    CHECK ( RiDefBacktraceWalk ( logs ) == -1 );                        // reached the gateway
    logs [1] = false; logs [2] = false;
    CHECK ( RiDefBacktraceWalk ( logs ) == 1 );
    logs [0] = false;
    CHECK ( RiDefBacktraceWalk ( logs ) == 0 );

    CHECK ( RiDefRepairCost ( cfg, 4000, false ) == 1000 && RiDefRepairCost ( cfg, 4000, true ) == 0 );
    CHECK ( RiDefRepairCost ( cfg, 2, false ) == 1 && RiDefRepairCost ( cfg, 0, false ) == 0 );
    CHECK ( RiDefCounterTraceLevel ( 1.0f ) == 1 && RiDefCounterTraceLevel ( 2.0f ) == 2 && RiDefCounterTraceLevel ( 3.0f ) == 3 );
}

static void TestConfig ()
{
    RiJson root;
    std::string error;
    CHECK ( RiJsonParse ( "{ \"pacing\": { \"grace_days\": 3, \"base_rate\": 0.2, \"warning_minutes\": [40, 20], \"heat_curve\": [[0,0],[50,2]] },"
                          "  \"attackers\": { \"corp\": { \"strikes\": { \"flood\": 1 } }, \"feds\": { \"min_heat\": 80 } },"
                          "  \"repair\": { \"price_fraction\": 0.5 }, \"strikes\": { \"intrusion_minutes\": 0, \"flood_hours\": [3, 4] },"
                          "  \"heat\": { \"decay_per_day\": 4 }, \"unknown\": 1 }", root, error ) );
    RiDefConfig cfg;
    cfg.Apply ( root );
    CHECK ( cfg.graceDays == 3 && Near ( cfg.baseRate, 0.2 ) && Near ( cfg.cooldownDays, 2.0 ) );
    CHECK ( cfg.warnMin == 40 && cfg.warnMax == 40 );                   // a reversed range is repaired
    CHECK ( Near ( RiDefHeatCurve ( cfg, 25 ), 1.0 ) );
    CHECK ( cfg.weights [RI_ATTACKER_CORP][RI_STRIKE_FLOOD] == 1 && cfg.weights [RI_ATTACKER_CORP][RI_STRIKE_BOUNTY] == 0 );
    CHECK ( cfg.weights [RI_ATTACKER_AGENT][RI_STRIKE_INTRUSION] == 4 );        // untouched
    CHECK ( cfg.fedsMinHeat == 80 && Near ( cfg.repairFraction, 0.5 ) && cfg.repairMinutes == 10 );
    CHECK ( cfg.intrusionMinutes == 1 && cfg.floodHoursMin == 3 && cfg.floodHoursMax == 4 && Near ( cfg.heatDecayPerDay, 4.0 ) );

#ifdef RI_CONTENT_DIR
    // the shipped file parses and matches the built-in defaults
    std::string text;
    CHECK ( RiReadWholeFile ( RI_CONTENT_DIR "/data/defense/base.json", text ) );
    RiJson shipped;
    CHECK ( RiJsonParse ( text, shipped, error ) );
    RiDefConfig a, b;
    b.Apply ( shipped );
    CHECK ( a.graceDays == b.graceDays && Near ( a.baseRate, b.baseRate ) && a.warnMin == b.warnMin && a.warnMax == b.warnMax );
    CHECK ( memcmp ( a.weights, b.weights, sizeof ( a.weights ) ) == 0 && a.fedsMinHeat == b.fedsMinHeat );
    CHECK ( a.heatCurve == b.heatCurve && a.intrusionMinutes == b.intrusionMinutes && a.bountyDays == b.bountyDays );
#endif
}

static void TestState ()
{
    RiDefState st;
    CHECK ( !st.threat.active && st.threat.stage == RI_STAGE_NONE && st.lastThreatEnd < 0 && st.floodUntil < 0 );

    st.threat.active = true;
    st.threat.attacker = "agent:Rook";
    st.threat.alias = "r00k";
    st.threat.strike = RI_STRIKE_INTRUSION;
    st.threat.stage = RI_STAGE_STRIKE;
    st.threat.signs = RI_SIGN_PROBE | RI_SIGN_MAIL;
    st.threat.reconStart = 123456;
    st.threat.warningMinutes = 33;
    st.threat.strikeAt = 123489;
    st.threat.strikeStart = 123490;
    st.threat.progress = 0.375;
    st.threat.lossesApplied = 1;
    st.threat.traceLevel = 2;
    st.threat.traceProgress = 0.5;
    st.threat.probeAddress = "312.44.81.9";
    RiRival *r = st.TouchRival ( "agent:Rook", "r00k" );
    r->ip = "1.2.3.4";
    r->encounters = 2;
    CHECK ( st.TouchRival ( "agent:Rook", "other" ) == st.FindRival ( "agent:Rook" ) && st.rivals.size () == 1 );
    CHECK ( st.FindRivalByIp ( "1.2.3.4" ) != NULL && st.FindRivalByIp ( "" ) == NULL && st.FindRival ( "agent:Nobody" ) == NULL );
    for ( int i = 0; i < RI_DEFLOG_MAX + 10; ++i ) st.AddLog ( 1000 + i, RI_DEFLOG_PROBE, "9.9.9.9" );
    CHECK ( (int) st.log.size () == RI_DEFLOG_MAX && st.log [0].minute == 1010 );
    RiDefDamage d;
    d.type = RI_DAMAGE_CORRUPTED;
    d.file.title = "Password_Breaker";
    d.file.version = 2.0f;
    d.repairDoneAt = 777;
    st.damage.push_back ( d );
    d.type = RI_DAMAGE_LOST;
    d.file.title = "secret_plans";
    d.file.size = 6;
    d.file.encrypted = 3;
    d.repairDoneAt = -1;
    st.damage.push_back ( d );
    st.backup.push_back ( d.file );
    CHECK ( st.FindDamage ( RI_DAMAGE_CORRUPTED, "Password_Breaker", 2.0f ) == 0 && st.FindDamage ( RI_DAMAGE_CORRUPTED, "Password_Breaker", 1.0f ) == -1 );
    CHECK ( st.FindDamage ( RI_DAMAGE_LOST, "secret_plans" ) == 1 && st.FindDamage ( RI_DAMAGE_LOST, "Password_Breaker" ) == -1 );
    st.backupMinute = 5; st.agentStart = 6; st.lastThreatEnd = 7; st.lastNow = 8; st.floodUntil = 9; st.inboundUntil = 10;
    st.gatewayKnown = true; st.framePlantedAt = 11; st.frameBy = "agent:Rook"; st.bountyUntil = 12; st.bountyBy = "corp:Acme";
    st.plantedFile = true; st.threatsSeen = 4; st.bountyHunted = true;

    // mid-strike save / load round trip
    const char *file = "ri_defense_test.tmp";
    FILE *f = fopen ( file, "wb" );
    CHECK ( f != NULL );
    st.Save ( f );
    fclose ( f );
    RiDefState in;
    f = fopen ( file, "rb" );
    CHECK ( f && in.Load ( f, RI_DEFSTATE_VERSION ) );
    CHECK ( fgetc ( f ) == EOF );                                       // read exactly what was written
    fclose ( f );
    CHECK ( in.threat.active && in.threat.attacker == "agent:Rook" && in.threat.alias == "r00k" );
    CHECK ( in.threat.strike == RI_STRIKE_INTRUSION && in.threat.stage == RI_STAGE_STRIKE && in.threat.signs == st.threat.signs );
    CHECK ( in.threat.reconStart == 123456 && in.threat.warningMinutes == 33 && in.threat.strikeAt == 123489 && in.threat.strikeStart == 123490 );
    CHECK ( in.threat.progress == 0.375 && in.threat.lossesApplied == 1 && in.threat.traceLevel == 2 && in.threat.traceProgress == 0.5 );
    CHECK ( in.threat.probeAddress == "312.44.81.9" );
    CHECK ( in.rivals.size () == 1 && in.rivals [0].ip == "1.2.3.4" && in.rivals [0].encounters == 2 && !in.rivals [0].jailed );
    CHECK ( in.log.size () == st.log.size () && in.log.back ().minute == st.log.back ().minute && in.log.back ().arg == "9.9.9.9" );
    CHECK ( in.damage.size () == 2 && in.damage [0].repairDoneAt == 777 && in.damage [0].file.version == 2.0f );
    CHECK ( in.damage [1].file.title == "secret_plans" && in.damage [1].file.size == 6 && in.damage [1].file.encrypted == 3 );
    CHECK ( in.backup.size () == 1 && in.backup [0].title == "secret_plans" );
    CHECK ( in.backupMinute == 5 && in.agentStart == 6 && in.lastThreatEnd == 7 && in.lastNow == 8 && in.floodUntil == 9 && in.inboundUntil == 10 );
    CHECK ( in.gatewayKnown && in.framePlantedAt == 11 && in.frameBy == "agent:Rook" && in.bountyUntil == 12 && in.bountyBy == "corp:Acme" );
    CHECK ( in.plantedFile && in.threatsSeen == 4 && in.bountyHunted );

    // a version 1 block (PR 52) is the same bytes without the last field
    {
        std::string v2;
        CHECK ( RiReadWholeFile ( file, v2 ) && v2.size () > 4 );
        const char *old = "ri_defense_test_v1.tmp";
        FILE *o = fopen ( old, "wb" );
        fwrite ( v2.data (), 1, v2.size () - 4, o );
        fclose ( o );
        RiDefState v1;
        o = fopen ( old, "rb" );
        CHECK ( o && v1.Load ( o, 1 ) && fgetc ( o ) == EOF );
        fclose ( o );
        remove ( old );
        CHECK ( v1.threat.active && v1.threatsSeen == 4 && !v1.bountyHunted );
    }

    // a truncated block fails cleanly and leaves defaults behind
    f = fopen ( file, "rb" );
    fseek ( f, 0, SEEK_END );
    long size = ftell ( f );
    fclose ( f );
    std::string bytes;
    CHECK ( RiReadWholeFile ( file, bytes ) && (long) bytes.size () == size );
    f = fopen ( file, "wb" );
    fwrite ( bytes.data (), 1, bytes.size () / 2, f );
    fclose ( f );
    f = fopen ( file, "rb" );
    RiDefState half;
    CHECK ( f && !half.Load ( f, RI_DEFSTATE_VERSION ) );
    fclose ( f );
    remove ( file );

    // a save without the block: quiet, no threat
    st.Reset ();
    CHECK ( !st.threat.active && st.rivals.empty () && st.log.empty () && st.damage.empty () && st.threatsSeen == 0 && !st.gatewayKnown );
}

int main ()
{
    TestHeat ();
    TestHeatTiers ();
    TestDifficulty ();
    TestPacing ();
    TestAttackers ();
    TestWarning ();
    TestDamage ();
    TestConfig ();
    TestState ();
    printf ( g_failures ? "%d FAILED\n" : "all C1 tests passed\n", g_failures );
    return g_failures ? 1 : 0;
}
