// ReImagined (C8): tests for dirty money, the tumbler, credential stuffing and exchange prices.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/c8/c8rules.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

static bool LoadJson ( const char *path, RiJson &root )
{
    std::string text, error;
    if ( !RiReadWholeFile ( path, text ) ) { printf ( "cannot read %s\n", path ); return false; }
    if ( !RiJsonParse ( text, root, error ) ) { printf ( "%s: %s\n", path, error.c_str () ); return false; }
    return true;
}

static void TestShippedData ()
{
    RiC8Tuning defaults, t;
    RiJson root;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/c8/base.json", root ) );
    std::vector<std::string> w;
    RiC8TuningMerge ( root, "base.json", t, w );
    CHECK ( w.empty () );
    for ( size_t i = 0; i < w.size (); ++i ) printf ( "  %s\n", w [i].c_str () );

    // The shipped file says what the code defaults say (so a missing data folder plays the same).
    CHECK ( t.receiptPer == defaults.receiptPer && t.receiptMax == defaults.receiptMax );
    CHECK ( t.dailyPer == defaults.dailyPer && t.dailyMax == defaults.dailyMax );
    CHECK ( t.dirtyMissions == defaults.dirtyMissions );
    for ( int i = 0; i < RI_TUMBLER_VERSIONS; ++i ) {
        CHECK ( t.tumbler [i].fee == defaults.tumbler [i].fee );
        CHECK ( t.tumbler [i].dailyCap == defaults.tumbler [i].dailyCap );
        CHECK ( t.tumbler [i].settleHours == defaults.tumbler [i].settleHours );
        CHECK ( t.tumbler [i].leadChance == defaults.tumbler [i].leadChance );
        CHECK ( t.tumbler [i].autoMode == defaults.tumbler [i].autoMode );
    }

    for ( int i = 0; i < RI_TUMBLER_VERSIONS; ++i ) CHECK ( t.stuffSameDb [i] == defaults.stuffSameDb [i] );
    CHECK ( t.stuffPerCode == defaults.stuffPerCode && t.stuffCodesMax == defaults.stuffCodesMax );
    CHECK ( t.stuffPerOtherDb == defaults.stuffPerOtherDb && t.stuffOtherMax == defaults.stuffOtherMax );
    CHECK ( t.stuffCap == defaults.stuffCap && t.stuffPolicyBase == defaults.stuffPolicyBase && t.stuffPolicyPerLevel == defaults.stuffPolicyPerLevel );
    CHECK ( t.stuffTicksPerDifficulty == defaults.stuffTicksPerDifficulty && t.stuffLockoutHours == defaults.stuffLockoutHours );
    CHECK ( t.dbChanceInternal == defaults.dbChanceInternal && t.dbChanceMainframe == defaults.dbChanceMainframe );
    CHECK ( t.dbEncryptChance == defaults.dbEncryptChance && t.dbSizeMin == defaults.dbSizeMin && t.dbSizeMax == defaults.dbSizeMax );

    // Difficulty knobs exist and patch the presets.
    RiJson diff;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/difficulty/c8.json", diff ) );
    const RiJson *knobs = diff.Get ( "knobs" );
    CHECK ( knobs && knobs->Get ( "c8_dirty_heat" ) && knobs->Get ( "c8_market_price" ) && knobs->Get ( "c8_stuff_chance" ) );
}

static void TestMerge ()
{
    RiC8Tuning t;
    RiJson root;
    std::string error;
    CHECK ( RiJsonParse ( "{ \"dirty\": { \"receipt_per\": 1000, \"daily_max\": -3, \"missions\": { \"stealfile\": 0.25, \"frameuser\": 7 } },"
                          "  \"tumbler\": { \"versions\": [ { \"fee\": 0.2 }, 5 ] } }", root, error ) );
    std::vector<std::string> w;
    RiC8TuningMerge ( root, "mod", t, w );
    CHECK ( t.receiptPer == 1000 );
    CHECK ( t.dailyMax == 6 );                          // bad value kept
    CHECK ( RiDirtyMissionShare ( t, "stealfile" ) == 0.25 );
    CHECK ( RiDirtyMissionShare ( t, "frameuser" ) == 0.5 );
    CHECK ( t.tumbler [0].fee == 0.2 && t.tumbler [0].dailyCap == 25000 );
    CHECK ( w.size () == 3 );
}

static void TestHeat ()
{
    RiC8Tuning t;
    CHECK ( RiDirtyReceiptHeat ( t, 0, 1.0 ) == 0.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 1, 1.0 ) == 1.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 4000, 1.0 ) == 1.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 4001, 1.0 ) == 2.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 20000, 1.0 ) == 5.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 1000000, 1.0 ) == 8.0 );
    CHECK ( RiDirtyReceiptHeat ( t, 20000, 0.5 ) == 2.5 );
    CHECK ( RiDirtyReceiptHeat ( t, 20000, 0.0 ) == 0.0 );

    CHECK ( RiDirtyDailyHeat ( t, 24999, 1.0 ) == 0.0 );
    CHECK ( RiDirtyDailyHeat ( t, 50000, 1.0 ) == 2.0 );        // cancels the normal 2/day decay
    CHECK ( RiDirtyDailyHeat ( t, 10000000, 1.0 ) == 6.0 );
    CHECK ( RiDirtyDailyHeat ( t, 150000, 1.5 ) == 9.0 );

    CHECK ( RiDirtyMissionShare ( t, RiMissionTypeName ( 7 ) ) == 1.0 );     // change account
    CHECK ( RiDirtyMissionShare ( t, RiMissionTypeName ( 5 ) ) == 0.5 );     // frame user
    CHECK ( RiDirtyMissionShare ( t, RiMissionTypeName ( 1 ) ) == 0.0 );     // steal file stays clean
    CHECK ( RiDirtyMissionShare ( t, RiMissionTypeName ( 999 ) ) == 0.0 );
}

static void TestLedger ()
{
    RiC8Tuning t;
    RiDirtyLedger l;
    l.dirty = 100000;

    // Daily cap per version, per day
    CHECK ( RiTumblerAllowance ( t, l, 1, 100000, 10 ) == 25000 );
    CHECK ( RiTumblerAllowance ( t, l, 2, 100000, 10 ) == 80000 );
    CHECK ( RiTumblerAllowance ( t, l, 3, 100000, 10 ) == 100000 );
    CHECK ( RiTumblerAllowance ( t, l, 0, 100000, 10 ) == 0 );

    CHECK ( RiTumblerFee ( t, 1, 10000 ) == 1200 );
    CHECK ( RiTumblerFee ( t, 2, 10000 ) == 800 );
    CHECK ( RiTumblerFee ( t, 3, 10001 ) == 501 );               // rounded up, never free
    CHECK ( RiTumblerFee ( t, 3, 1 ) == 1 );

    CHECK ( RiTumblerLaunder ( t, l, 1, 20000, 240, 10 ) == 20000 );
    CHECK ( l.dirty == 80000 && l.PendingTotal () == 20000 && l.Exposure () == 100000 );
    CHECK ( RiTumblerAllowance ( t, l, 1, 100000, 10 ) == 5000 );
    CHECK ( RiTumblerAllowance ( t, l, 1, 100000, 11 ) == 25000 );     // new day

    long long settled = -1;
    CHECK ( RiTumblerSettle ( l, 251, &settled ) == 0 && settled == 0 );
    CHECK ( RiTumblerSettle ( l, 252, &settled ) == 1 && settled == 20000 );
    CHECK ( l.PendingTotal () == 0 && l.launderedTotal == 20000 );

    // Spent money is gone: dirty first, then the newest batch
    RiTumblerLaunder ( t, l, 3, 30000, 300, 12 );
    CHECK ( l.dirty == 50000 && l.PendingTotal () == 30000 );
    RiDirtyClampToBalance ( l, 60000 );
    CHECK ( l.dirty == 30000 && l.PendingTotal () == 30000 );
    RiDirtyClampToBalance ( l, 10000 );
    CHECK ( l.dirty == 0 && l.PendingTotal () == 10000 );
    RiDirtyClampToBalance ( l, -500 );
    CHECK ( l.Exposure () == 0 );
}

static void TestBalanceRules ()
{
    // Spec rule 4: laundering is cheaper than 10% and never free.
    RiC8Tuning t;
    for ( int v = 1; v <= RI_TUMBLER_VERSIONS; ++v ) {
        CHECK ( t.tumbler [v - 1].fee > 0.0 );
        CHECK ( t.tumbler [v - 1].fee <= 0.12 );
        if ( v > 1 ) {
            CHECK ( t.tumbler [v - 1].fee < t.tumbler [v - 2].fee );
            CHECK ( t.tumbler [v - 1].dailyCap > t.tumbler [v - 2].dailyCap );
            CHECK ( t.tumbler [v - 1].leadChance < t.tumbler [v - 2].leadChance );
        }
    }
    // A typical 20,000 ransom: laundering on V2 costs 1,600 and avoids +5 receipt heat.
    CHECK ( RiTumblerFee ( t, 2, 20000 ) == 1600 );
    CHECK ( RiDirtyReceiptHeat ( t, 20000, 1.0 ) == 5.0 );
}

static void TestStuffing ()
{
    RiC8Tuning t;
    RiStuffPool none = { false, 0, 0 };
    CHECK ( RiStuffChance ( t, none, 3, 0, 1.0 ) == 0.0 );

    // A DB of the same company, no security: 45% * 1.1
    RiStuffPool same = { true, 0, 0 };
    CHECK ( fabs ( RiStuffChance ( t, same, 1, 0, 1.0 ) - 0.495 ) < 1e-9 );
    CHECK ( fabs ( RiStuffChance ( t, same, 3, 5, 1.0 ) - 0.45 ) < 1e-9 );      // 75% * 0.6
    CHECK ( RiStuffChance ( t, same, 3, 0, 2.0 ) == 0.9 );                      // capped

    // Known logins and password reuse are capped
    RiStuffPool codes = { false, 9, 0 };
    CHECK ( fabs ( RiStuffChance ( t, codes, 1, 1, 1.0 ) - 0.30 ) < 1e-9 );
    RiStuffPool reuse = { false, 0, 50 };
    CHECK ( fabs ( RiStuffChance ( t, reuse, 1, 1, 1.0 ) - 0.15 ) < 1e-9 );
    RiStuffPool all = { true, 3, 5 };
    double p = RiStuffChance ( t, all, 2, 2, 1.0 );
    CHECK ( fabs ( p - ( 1.0 - 0.4 * 0.7 * 0.85 ) * 0.9 ) < 1e-9 );
    CHECK ( RiStuffChance ( t, all, 2, 2, 0.8 ) < p );

    // The roll is stable and depends on the pool and the day
    CHECK ( RiStuffRoll ( 7, "1.2.3.4", 100, all ) == RiStuffRoll ( 7, "1.2.3.4", 100, all ) );
    int differ = 0;
    for ( int d = 0; d < 50; ++d ) if ( RiStuffRoll ( 7, "1.2.3.4", d, all ) != RiStuffRoll ( 7, "1.2.3.4", d + 1, all ) ) ++differ;
    CHECK ( differ > 40 );
    int under = 0;
    for ( int i = 0; i < 2000; ++i ) { char ip [32]; snprintf ( ip, sizeof ( ip ), "%d.%d.1.1", i / 200, i % 200 ); if ( RiStuffRoll ( 99, ip, 5, same ) < 0.5 ) ++under; }
    CHECK ( under > 850 && under < 1150 );

    CHECK ( RiStuffTicks ( t, 10, 1 ) == 400 && RiStuffTicks ( t, 10, 2 ) == 200 && RiStuffTicks ( t, 0, 9 ) == 4 );

    // Titles
    CHECK ( RiUserDbTitle ( "Acme Systems", 64 ) == "Acme Systems user DB" );
    std::string c;
    CHECK ( RiUserDbCompany ( "Acme Systems user DB", c ) && c == "Acme Systems" );
    CHECK ( !RiUserDbCompany ( "Acme Systems customer records", c ) );
    CHECK ( !RiUserDbCompany ( " user DB", c ) );
    CHECK ( RiUserDbMatches ( "Acme Systems user DB", "Acme Systems" ) );
    CHECK ( !RiUserDbMatches ( "Acme Systems user DB", "Acme Systems Ltd" ) );
    CHECK ( !RiUserDbMatches ( "Acme user DB", "Acme Systems" ) );
    std::string longname ( 70, 'X' );
    std::string title = RiUserDbTitle ( longname.c_str (), 64 );
    CHECK ( title.size () == 63 );
    CHECK ( RiUserDbMatches ( title.c_str (), longname.c_str () ) );
}

// Balance simulation: a player taking a 20,000 ransom every 3 days for 90 days.
// mode 0: never launders; 1: V1 tumbler, launders everything it may each day; 2: V2 auto mode.
struct SimResult { double peak; int dayOver60; long long fees; };

static SimResult Simulate ( const RiC8Tuning &t, int mode, int amount, int every, int days )
{
    SimResult r = { 0.0, -1, 0 };
    RiDirtyLedger l;
    double heat = 0.0;
    for ( int day = 0; day < days; ++day ) {
        long long hour = day * 24LL;
        if ( day % every == 0 ) {
            long long rest = amount;
            if ( mode == 2 ) {
                long long a = RiTumblerAllowance ( t, l, 2, amount, day );
                l.dirty += a;
                RiTumblerLaunder ( t, l, 2, a, hour, day );
                r.fees += RiTumblerFee ( t, 2, a );
                rest -= a;
            }
            l.dirty += rest;
            heat += RiDirtyReceiptHeat ( t, rest, 1.0 );
        }
        if ( mode == 1 ) {
            long long a = RiTumblerAllowance ( t, l, 1, l.dirty, day );
            r.fees += RiTumblerFee ( t, 1, a );
            RiTumblerLaunder ( t, l, 1, a, hour + 1, day );
        }
        RiTumblerSettle ( l, hour + 23, NULL );
        heat += RiDirtyDailyHeat ( t, l.Exposure (), 1.0 );
        heat -= 2.0;                        // F-HEAT decay per day
        if ( heat < 0 ) heat = 0;
        if ( heat > 100 ) heat = 100;
        if ( heat > r.peak ) r.peak = heat;
        if ( heat >= 60 && r.dayOver60 < 0 ) r.dayOver60 = day;
    }
    return r;
}

static void TestBalanceSim ()
{
    RiC8Tuning t;
    SimResult none = Simulate ( t, 0, 20000, 3, 90 );
    SimResult v1   = Simulate ( t, 1, 20000, 3, 90 );
    SimResult v2   = Simulate ( t, 2, 20000, 3, 90 );
    printf ( "  balance sim, 20,000 every 3 days for 90 days (fed heat; backtraces from 20, raid at 80):\n" );
    printf ( "    never launder : peak %5.1f, over 60 on day %d\n", none.peak, none.dayOver60 );
    printf ( "    V1 by hand    : peak %5.1f, over 60 on day %d, fees %lld\n", v1.peak, v1.dayOver60, v1.fees );
    printf ( "    V2 auto       : peak %5.1f, over 60 on day %d, fees %lld\n", v2.peak, v2.dayOver60, v2.fees );
    // Hoarding dirty money must get the feds interested within about a month, but not in the first week.
    CHECK ( none.dayOver60 >= 10 && none.dayOver60 <= 40 );
    // Laundering by hand keeps you out of backtrace range; auto mode keeps you cold.
    CHECK ( v1.peak < 30 );
    CHECK ( v2.peak < 5 );
    // and costs about the advertised share of the income
    CHECK ( v1.fees <= 600000 * 0.12 + 1 && v1.fees >= 600000 * 0.10 );
    CHECK ( v2.fees <= 600000 * 0.08 + 1 );
}

// Highest cost of a software row in the shipped shop data (all files), 0 if absent.
static double ShopCost ( const char *name, int version )
{
    const char *files [] = { "base.json", "securityv2.json", "c8.json", "weaksoftware.json" };
    double cost = 0;
    for ( size_t f = 0; f < sizeof ( files ) / sizeof ( files [0] ); ++f ) {
        std::string path = std::string ( RI_CONTENT_DIR "/data/software/" ) + files [f];
        RiJson root;
        if ( !LoadJson ( path.c_str (), root ) ) continue;
        const RiJson *sw = root.Get ( "software" );
        for ( size_t i = 0; sw && i < sw->items.size (); ++i ) {
            if ( sw->items [i].GetString ( "name", "" ) != name ) continue;
            const RiJson *vs = sw->items [i].Get ( "versions" );
            for ( size_t v = 0; vs && v < vs->items.size (); ++v )
                if ( vs->items [v].GetInt ( "version", 0 ) == version && vs->items [v].Get ( "cost" ) ) cost = vs->items [v].Get ( "cost" )->number;
        }
    }
    return cost;
}

static void TestExchange ()
{
    RiC8Tuning t;
    RiJson root;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/c8/base.json", root ) );
    std::vector<std::string> w;
    RiC8TuningMerge ( root, "base.json", t, w );
    CHECK ( w.empty () );

    CHECK ( RiExploitKindOf ( "0day_Monitor" ) == RI_EXPLOIT_MONITOR && RiExploitKindOf ( "Monitor_Bypass" ) == -1 );
    for ( int k = 0; k < RI_EXPLOIT_KINDS; ++k ) CHECK ( RiExploitKindOf ( RiExploitProgram ( k ) ) == k );
    CHECK ( RiExploitListPrice ( t, RI_EXPLOIT_FIREWALL, 3 ) == 1050 );
    CHECK ( RiExploitListPrice ( t, RI_EXPLOIT_LOCK, 5 ) == 2400 );

    // Rule 1: a zero-day lists at most 20% of the permanent tool for the same job and level
    // (lock: 35% of the top VDPIN breaker, since it opens every v2 lock kind).
    struct { int kind; const char *tool; } pairs [] = {
        { RI_EXPLOIT_PROXY, "Proxy_Bypass" }, { RI_EXPLOIT_FIREWALL, "Firewall_Bypass" }, { RI_EXPLOIT_MONITOR, "Monitor_Bypass" } };
    for ( size_t i = 0; i < 3; ++i )
        for ( int level = 1; level <= 5; ++level ) {
            double tool = ShopCost ( pairs [i].tool, level );
            CHECK ( tool > 0 );
            CHECK ( RiExploitListPrice ( t, pairs [i].kind, level ) <= 0.2 * tool );
        }
    CHECK ( RiExploitListPrice ( t, RI_EXPLOIT_LOCK, 5 ) <= 0.35 * ShopCost ( "VDPIN_Breaker", 3 ) );

    // Rule 2: the exchange never pays more than it asks
    for ( int ask = 20; ask < 50000; ask += 37 ) {
        CHECK ( RiExchangeBid ( ask, t.sellExploit ) < ask );
        CHECK ( RiExchangeBid ( ask, t.sellDb ) < ask );
        CHECK ( RiExchangeBid ( ask, t.sellDb ) >= 10 );
    }
    CHECK ( RiExchangeAsk ( 1000, 1.0, 0, 1.0, 0 ) == 1000 );
    CHECK ( RiExchangeAsk ( 1000, 1.0, -100, 1.0, 0 ) == 1250 );       // panic pays more
    CHECK ( RiExchangeAsk ( 1000, 1.0, 100, 1.0, 0 ) == 1000 );        // euphoria does not discount
    CHECK ( RiExchangeAsk ( 1000, 1.0, 0, 1.25, 2 ) == 1500 );         // Elite knob, NG+ 2

    // Valuation and user DB prices
    CHECK ( RiValuationFactor ( 100, 100 ) == 1.0 );
    CHECK ( RiValuationFactor ( 400, 100 ) == 2.0 );
    CHECK ( RiValuationFactor ( 1, 100 ) == 0.6 );
    CHECK ( RiValuationFactor ( 0, 100 ) == 1.0 );
    CHECK ( RiUserDbListPrice ( t, 2, 1.0 ) == 1200 );
    CHECK ( RiUserDbListPrice ( t, 6, 2.0 ) == 4800 );
    CHECK ( fabs ( RiUserDbListPrice ( t, 2, 0.6 ) - 720 ) < 1e-9 );

    // Stock: deterministic, sized as configured, levels follow the rating
    std::vector<RiStockItem> a, b;
    RiExchangeStock ( t, 42, 1000, 0, a );
    RiExchangeStock ( t, 42, 1000, 0, b );
    CHECK ( a.size () == b.size () );
    for ( size_t i = 0; i < a.size () && i < b.size (); ++i ) CHECK ( a [i].kind == b [i].kind && a [i].level == b [i].level && a [i].noise == b [i].noise );
    int kinds [RI_EXPLOIT_KINDS] = { 0 };
    for ( long long day = 0; day < 200; ++day ) {
        RiExchangeStock ( t, 42, day, 15, a );
        int ex = 0, dbs = 0;
        for ( size_t i = 0; i < a.size (); ++i ) {
            if ( a [i].kind >= 0 ) { ++ex; ++kinds [a [i].kind]; CHECK ( a [i].level >= 3 && a [i].level <= 5 ); }
            else { ++dbs; CHECK ( a [i].level >= t.dbSizeMin && a [i].level <= t.dbSizeMax ); }
            CHECK ( a [i].noise >= 1.0 - t.noise - 1e-9 && a [i].noise <= 1.0 + t.noise + 1e-9 );
        }
        CHECK ( ex >= t.stockExploitsMin && ex <= t.stockExploitsMax );
        CHECK ( dbs >= t.stockDbsMin && dbs <= t.stockDbsMax );
    }
    for ( int k = 0; k < RI_EXPLOIT_KINDS; ++k ) CHECK ( kinds [k] > 150 );        // every kind shows up (about 220 each)
    RiExchangeStock ( t, 42, 7, 0, a );
    for ( size_t i = 0; i < a.size (); ++i ) if ( a [i].kind >= 0 ) CHECK ( a [i].level == 1 );
}

static void TestShopRows ()
{
    // The tool prices the spec promises are the ones in the shop.
    CHECK ( ShopCost ( "Crypto_Tumbler", 1 ) == 3000 && ShopCost ( "Crypto_Tumbler", 2 ) == 10000 && ShopCost ( "Crypto_Tumbler", 3 ) == 24000 );
    CHECK ( ShopCost ( "Cred_Stuffer", 1 ) == 4000 && ShopCost ( "Cred_Stuffer", 2 ) == 9000 && ShopCost ( "Cred_Stuffer", 3 ) == 18000 );
}

int main ()
{
    TestShippedData ();
    TestMerge ();
    TestHeat ();
    TestLedger ();
    TestBalanceRules ();
    TestStuffing ();
    TestExchange ();
    TestShopRows ();
    TestBalanceSim ();
    if ( failures ) { printf ( "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_c8_tests: all passed\n" );
    return 0;
}
