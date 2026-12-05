// ReImagined: unit tests for the C7 extortion rules (five-stage ransom case): tuning data,
// leverage, reserve price, negotiation moves, company responses, leaks, credibility, saves,
// and a pacing simulation that holds the balance targets from design/C7_EXTORTION.md.

#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "reimagined/data/rijson.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/extortion.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static int Roll ( int n ) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return (int) ( g_rng % (uint64_t) n ); }

static bool LoadData ()
{
    std::vector<std::string> warnings;
    RiC7TuneReset ();
    RiExtTuneReset ();
    const char *files [2] = { RI_CONTENT_DIR "/data/c7/base.json", RI_CONTENT_DIR "/data/c7/extortion.json" };
    for ( int i = 0; i < 2; ++i ) {
        std::string text, error;
        RiJson root;
        if ( !RiReadWholeFile ( files [i], text ) ) { printf ( "cannot read %s\n", files [i] ); return false; }
        if ( !RiJsonParse ( text, root, error ) ) { printf ( "%s: %s\n", files [i], error.c_str () ); return false; }
        RiC7TuneMerge ( root, files [i], warnings );
        RiExtTuneMerge ( root, files [i], warnings );
    }
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "warning: %s\n", warnings [i].c_str () );
    return warnings.empty ();
}

static RiExtFile File ( const char *name, int kind, int value, int gq )
{
    RiExtFile f; f.name = name; f.kind = kind; f.value = value; f.sizeGq = gq;
    return f;
}

static RiExtCaseSetup Setup ( int tier, uint32_t seed )
{
    RiExtCaseSetup s;
    s.ip = "1.2.3.4"; s.company = "Acme"; s.machine = "Acme File Server";
    s.tier = tier; s.companySize = 20; s.security = 3; s.valuation = 1.0f; s.payMod = 100;
    s.lockType = RI_LOCK_FILESERVER; s.backups = RI_BACKUP_NIGHTLY; s.insurance = RI_INSURE_NONE;
    s.partialLock = false; s.wipedBackups = false; s.expanding = false;
    s.valueTotal = 100; s.deadlineHours = 48; s.payKnob = 1.0f; s.credibility = 50; s.seed = seed; s.retainer = -1;
    return s;
}

// A case with the company's dice taken out: it talks, no feds, no IR team.
static RiExtCase Plain ( const RiExtCaseSetup &s )
{
    RiExtCase c = RiExtOpen ( s );
    c.refuseAtOpen = false; c.feds = false; c.irHour = -1;
    return c;
}

static bool Near ( double a, double b ) { return fabs ( a - b ) < 1e-5; }

// Every tunable, so the shipped file and the built-in defaults cannot drift apart.
static std::vector<double> Flatten ( const RiExtTuning &t )
{
    std::vector<double> v;
    v.push_back ( t.reserveBase );
    for ( int i = 0; i < 3; ++i ) { v.push_back ( t.tierMult [i] ); v.push_back ( t.insuranceMult [i] ); v.push_back ( t.machineMult [i] ); v.push_back ( t.machineHeat [i] );
                                    v.push_back ( t.demandCapHigh [i] ); v.push_back ( t.refuseBase [i] ); v.push_back ( t.deadlineChoices [i] ); v.push_back ( t.encryptTierSpeed [i] ); v.push_back ( t.tierResist [i] ); v.push_back ( t.wipedBackups [i] ); }
    for ( int i = 0; i < RI_DATA_KINDS; ++i ) v.push_back ( t.sensitivity [i] );
    for ( int i = 0; i < 4; ++i ) { v.push_back ( t.backupRestore [i] ); v.push_back ( t.backupOdds [i] ); }
    for ( int i = 0; i < 3; ++i ) v.push_back ( t.insuranceOdds [i] );
    const double rest [] = { (double) t.fileCountMin, (double) t.fileCountMax, (double) t.fileSizeMin, (double) t.fileSizeMax, (double) t.fileValueMin, (double) t.fileValueMax, t.alarmTraceSpeed, (double) t.npcDailyChance, (double) t.npcMinDays, (double) t.npcMax, (double) t.npcHoursMin, (double) t.npcHoursMax, t.npcPaidChance, t.irOwnChance, (double) t.irFeeBase, (double) t.irFeePerSize, (double) t.bountyHeat, (double) t.markedDailyHeat, t.markedLeadMult, t.restoreRate, t.lockWeight, t.leakWeight, (double) t.demandMin, (double) t.demandCap, t.highLeverage, t.partialLock, t.irRestore,
        t.irChanceSmall, t.irChanceLarge, (double) t.irHoursMin, (double) t.irHoursMax, t.fedsChance, t.fedsChanceLeaked, t.fedsReserve, t.markedChance,
        t.refuseLeverageCut, t.refuseExpandingAdd, t.threatReengage, t.refuseAtProgress, t.refuseLeverage, (double) t.roundHours, t.openMin, t.openMax,
        t.concede, t.meetAt, t.concedeDeadline, t.concedeAfterLower, t.lowerStep, t.raiseStep, t.raiseMinLeverage, t.raiseWalkBonus, t.walkOverReserve, t.walkChance,
        t.proofReserve, t.threatReserve, (double) t.threatHours, (double) t.payDelayMin, (double) t.payDelayMax, (double) t.payDelayInsurer, t.suggestOver,
        t.saleExchange, t.saleRival, t.leakShockMin, t.leakShockMax, (double) t.credStart, (double) t.credPaid, (double) t.credBetray, t.credPer10,
        t.transferAlarmPerGq, t.encryptSecondsMin, t.encryptSecondsMax, t.encryptMinSeconds, t.wipeSeconds, (double) t.heatLock, (double) t.heatExfil,
        (double) t.heatLeakCorp, (double) t.heatLeakFeds, (double) t.heatWipe, (double) t.heatFeds, (double) t.heatSaleExchange, (double) t.heatSaleRival };
    for ( size_t i = 0; i < sizeof ( rest ) / sizeof ( rest [0] ); ++i ) v.push_back ( rest [i] );
    return v;
}

static void TestDataMatchesDefaults ()
{
    RiExtTuneReset ();
    std::vector<double> def = Flatten ( RiExtTune () );
    CHECK ( LoadData () );
    std::vector<double> file = Flatten ( RiExtTune () );
    CHECK ( def.size () == file.size () );
    for ( size_t i = 0; i < def.size () && i < file.size (); ++i )
        if ( !Near ( def [i], file [i] ) ) { ++g_failures; printf ( "FAIL: tunable #%d differs between extortion.json (%g) and the defaults (%g)\n", (int) i, file [i], def [i] ); }
}

static void TestTuningMerge ()
{
    RiExtTuneReset ();
    RiExtTuning def = RiExtTune ();
    RiJson root; std::string err;
    CHECK ( RiJsonParse ( "{ \"extortion\": { \"reserve_base\": 5000, \"tier_mult\": [1, 2], \"round_hours\": 0,"
                          " \"demand_min\": 90000, \"concede\": 0.5 } }", root, err ) );
    std::vector<std::string> w;
    RiExtTuneMerge ( root, "mod.json", w );
    CHECK ( RiExtTune ().reserveBase == 5000 );
    CHECK ( Near ( RiExtTune ().tierMult [1], def.tierMult [1] ) );     // wrong length: kept
    CHECK ( RiExtTune ().roundHours == def.roundHours );                // out of range: kept
    CHECK ( RiExtTune ().demandCap == 90000 && RiExtTune ().demandCapHigh [0] == 90000 && RiExtTune ().demandCapHigh [2] == 90000 );
    CHECK ( Near ( RiExtTune ().concede, 0.5 ) );
    CHECK ( w.size () == 3 );
    RiExtTuneReset ();
}

static void TestExfilAndEncrypt ()
{
    RiExtTuneReset ();
    const RiExtTuning &t = RiExtTune ();
    CHECK ( RiExtLeverage ( 0, 100 ) == 0.0f && RiExtLeverage ( 50, 100 ) == 0.5f && RiExtLeverage ( 500, 100 ) == 1.0f );
    CHECK ( RiExtLeverage ( 10, 0 ) == 0.0f );

    std::vector<RiExtFile> none, taken;
    CHECK ( RiExtSensitivity ( none ) == 1.0f );
    taken.push_back ( File ( "Customer_DB", RI_DATA_CUSTOMERS, 30, 4 ) );
    CHECK ( Near ( RiExtSensitivity ( taken ), t.sensitivity [RI_DATA_CUSTOMERS] ) );
    taken.push_back ( File ( "Ledger", RI_DATA_FINANCIALS, 30, 2 ) );
    CHECK ( Near ( RiExtSensitivity ( taken ), ( t.sensitivity [RI_DATA_CUSTOMERS] + t.sensitivity [RI_DATA_FINANCIALS] ) / 2.0 ) );

    CHECK ( RiExtTransferAlarm ( 3, false, false ) == 0 );
    CHECK ( RiExtTransferAlarm ( 3, true, false ) == 20 );              // 2% per Gq at security 3
    CHECK ( RiExtTransferAlarm ( 3, true, true ) == 10 );               // botnet flood halves it
    CHECK ( RiExtTransferAlarm ( 5, true, false ) > RiExtTransferAlarm ( 1, true, false ) );

    CHECK ( Near ( RiExtEncryptSeconds ( 0, 1 ), 30.0 ) && Near ( RiExtEncryptSeconds ( 2, 1 ), 90.0 ) );
    CHECK ( RiExtEncryptSeconds ( 2, 3 ) < RiExtEncryptSeconds ( 2, 1 ) );
    CHECK ( RiExtEncryptSeconds ( 0, 3 ) >= 15.0f );
}

static int Hundreds ( double x ) { return (int) floor ( x + 0.5 ); }

static void TestReserve ()
{
    RiExtTuneReset (); RiC7TuneReset ();
    const RiExtTuning &t = RiExtTune ();
    const double base = t.reserveBase;
    RiExtCaseSetup s = Setup ( 1, 7 );
    RiExtCase lockOnly = Plain ( s );
    CHECK ( RiExtReserve ( lockOnly ) == Hundreds ( base * t.lockWeight ) );

    s.taken.push_back ( File ( "Designs", RI_DATA_SECRETS, 100, 8 ) );
    RiExtCase full = Plain ( s );
    CHECK ( full.leverage == 1.0f && full.valueTaken == 100 && full.takenFiles.size () == 1 );
    const double fullR = base * ( t.lockWeight + t.leakWeight );
    CHECK ( RiExtReserve ( full ) == Hundreds ( fullR ) );
    CHECK ( RiExtReserve ( full ) > RiExtReserve ( lockOnly ) );

    // restore progress removes the lock pressure but not the leak pressure
    full.progress = 100.0f; lockOnly.progress = 100.0f;
    CHECK ( RiExtReserve ( full ) == Hundreds ( base * t.leakWeight ) && RiExtReserve ( lockOnly ) == 0 );
    full.progress = 50.0f;
    CHECK ( RiExtReserve ( full ) == Hundreds ( base * ( t.lockWeight * 0.5 + t.leakWeight ) ) );
    full.progress = 0.0f;

    // feds lower it, proof and a public threat raise it, insurance, valuation and the machine scale it
    full.feds = true;       CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * t.fedsReserve ) );    full.feds = false;
    full.proofSent = true;  CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * t.proofReserve ) );   full.proofSent = false;
    full.threatened = true; CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * t.threatReserve ) );  full.threatened = false;
    full.insurance = RI_INSURE_GENEROUS; CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * t.insuranceMult [2] ) ); full.insurance = RI_INSURE_NONE;
    full.valuation = 2.0f;  CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * 2.0 ) );              full.valuation = 1.0f;
    full.lockType = RI_LOCK_MAINFRAME;
    CHECK ( RiExtReserve ( full ) == Hundreds ( base * ( t.lockWeight * t.machineMult [RI_LOCK_MAINFRAME] + t.leakWeight ) ) );
    full.lockType = RI_LOCK_FILESERVER;
    full.payMod = 0;        CHECK ( RiExtReserve ( full ) == 0 );       full.payMod = 100;
    full.tier = 3;          CHECK ( RiExtReserve ( full ) == Hundreds ( fullR * t.tierMult [2] ) );   full.tier = 1;

    // the cap: 45,000 normally; with high leverage 45,000 / 60,000 / 80,000 by tool version
    full.valuation = 2.0f; full.companySize = 40; full.insurance = RI_INSURE_GENEROUS; full.proofSent = true; full.threatened = true;
    CHECK ( RiExtDemandCap ( full ) == 45000 && RiExtReserve ( full ) <= 45000 );
    full.tier = 2; CHECK ( RiExtDemandCap ( full ) == 60000 );
    full.tier = 3; CHECK ( RiExtDemandCap ( full ) == 80000 && RiExtReserve ( full ) == 80000 );
    full.leverage = 0.7f;
    CHECK ( RiExtDemandCap ( full ) == 45000 && RiExtReserve ( full ) == 45000 );

    // credibility moves the reserve 5% per 10 points
    CHECK ( Near ( RiExtCredMult ( 50 ), 1.0 ) && Near ( RiExtCredMult ( 100 ), 1.25 ) && Near ( RiExtCredMult ( 0 ), 0.75 ) );
    RiExtCaseSetup liar = Setup ( 1, 7 ); liar.credibility = 10;
    CHECK ( RiExtReserve ( Plain ( liar ) ) == Hundreds ( base * t.lockWeight * 0.8 ) );
}

static void TestNegotiation ()
{
    RiExtTuneReset (); RiC7TuneReset ();
    RiExtCaseSetup s = Setup ( 2, 11 );
    s.taken.push_back ( File ( "Designs", RI_DATA_SECRETS, 60, 8 ) );
    RiExtCase c = Plain ( s );
    int reserve = RiExtReserve ( c );
    CHECK ( c.state == RI_EXT_OPEN && c.demand > reserve && c.offer >= reserve * 0.29 && c.offer <= reserve * 0.51 );
    CHECK ( c.demand % 100 == 0 && c.offer % 100 == 0 );

    // moves
    int d0 = c.demand;
    CHECK ( RiExtMove ( c, RI_MOVE_LOWER ) == RI_MOVE_OK && c.demand == ( (int) floor ( d0 * 0.8 / 100.0 + 0.5 ) ) * 100 && c.lowered );
    int d1 = c.demand;
    CHECK ( RiExtMove ( c, RI_MOVE_RAISE ) == RI_MOVE_OK && c.demand > d1 && c.walkBonus == 100 );
    CHECK ( RiExtMove ( c, RI_MOVE_PROOF ) == RI_MOVE_OK && RiExtMove ( c, RI_MOVE_PROOF ) == RI_MOVE_NOT_ALLOWED );
    CHECK ( RiExtReserve ( c ) > reserve );
    CHECK ( RiExtMove ( c, RI_MOVE_EXTEND ) == RI_MOVE_OK && c.deadline == 72 && RiExtMove ( c, RI_MOVE_EXTEND ) == RI_MOVE_NOT_ALLOWED );
    CHECK ( RiExtMove ( c, 99 ) == RI_MOVE_NOT_ALLOWED );

    // no raise without leverage, no proof without data, nothing to leak
    RiExtCase weak = Plain ( Setup ( 1, 3 ) );
    CHECK ( RiExtMove ( weak, RI_MOVE_RAISE ) == RI_MOVE_NOT_ALLOWED && RiExtMove ( weak, RI_MOVE_PROOF ) == RI_MOVE_NOT_ALLOWED );
    CHECK ( !RiExtCanLeak ( weak ) && RiExtSalePrice ( weak, true ) == 0 );

    // offers rise round by round and never pass the reserve
    RiExtCaseSetup s2 = Setup ( 2, 5 ); s2.backups = RI_BACKUP_NONE;
    s2.taken.push_back ( File ( "Designs", RI_DATA_SECRETS, 90, 8 ) );
    RiExtCase h = Plain ( s2 );
    h.demand = RiExtReserve ( h ) * 3 / 2 / 100 * 100;
    int last = h.offer, rounds = 0;
    for ( int hour = 0; hour < 20 && h.state == RI_EXT_OPEN; ++hour ) {
        RiExtHour ( h );
        if ( h.rounds > rounds ) { CHECK ( h.offer >= last && h.offer <= RiExtReserve ( h ) ); last = h.offer; rounds = h.rounds; }
    }
    CHECK ( rounds == 5 && h.state == RI_EXT_OPEN && h.progress == 0.0f );

    // accept: deal at the offer, money lands after the delay, the case stays active until then
    CHECK ( RiExtMove ( h, RI_MOVE_ACCEPT ) == RI_MOVE_OK && h.state == RI_EXT_PAID && h.paid == h.offer && !h.payLanded );
    CHECK ( RiExtActive ( h ) && h.payHour >= h.hours + 2 && h.payHour <= h.hours + 6 );
    for ( int i = 0; i < 6; ++i ) RiExtHour ( h );
    CHECK ( h.payLanded && !RiExtActive ( h ) && !h.marked );
    CHECK ( RiExtMove ( h, RI_MOVE_HOLD ) == RI_MOVE_NOT_ALLOWED );

    // a demand at or below the offer settles at the demand
    RiExtCase q = Plain ( s2 );
    q.demand = q.offer + 100;
    CHECK ( RiExtMove ( q, RI_MOVE_LOWER ) == RI_MOVE_OK && q.state == RI_EXT_PAID && q.paid == q.demand );

    // the company meets a reasonable demand by itself within the deadline
    RiExtCase fair = Plain ( s2 );
    fair.demand = RiExtReserve ( fair ) * 8 / 10 / 100 * 100;
    while ( fair.state == RI_EXT_OPEN ) RiExtHour ( fair );
    CHECK ( fair.state == RI_EXT_PAID && fair.paid == fair.demand );

    // lowering makes the company concede less in the next round
    RiExtCase a = Plain ( s2 ), b = Plain ( s2 );
    a.demand = b.demand = RiExtReserve ( a ) * 2 / 100 * 100; a.rng = b.rng = 4242;      // identical dice
    b.lowered = true;
    for ( int i = 0; i < 4; ++i ) { RiExtHour ( a ); RiExtHour ( b ); }
    if ( a.state == RI_EXT_OPEN && b.state == RI_EXT_OPEN ) CHECK ( b.offer < a.offer && !b.lowered );

    // insurer pays later; feds-arranged payments can be marked
    RiExtCaseSetup s3 = Setup ( 3, 9 ); s3.insurance = RI_INSURE_CAPPED; s3.backups = RI_BACKUP_NONE;
    int marked = 0, fedCases = 0, deals = 0;
    for ( uint32_t seed = 1; seed <= 4000; ++seed ) {
        s3.seed = seed;
        RiExtCase m = RiExtOpen ( s3 );
        for ( int i = 0; i < 4; ++i ) RiExtHour ( m );
        if ( m.state != RI_EXT_OPEN ) continue;
        ++deals;
        CHECK ( RiExtMove ( m, RI_MOVE_ACCEPT ) == RI_MOVE_OK && m.payHour == m.hours + 8 );
        if ( m.feds ) { ++fedCases; if ( m.marked ) ++marked; } else CHECK ( !m.marked );
    }
    CHECK ( fedCases > deals * 0.15 && fedCases < deals * 0.25 );      // 20% of cases
    CHECK ( marked > fedCases * 0.2 && marked < fedCases * 0.4 );       // 30% of those
}

static void TestResponses ()
{
    RiExtTuneReset (); RiC7TuneReset ();
    const RiExtTuning &t = RiExtTune ();

    // backups decide the restore race
    RiExtCaseSetup s = Setup ( 1, 21 );
    float step [4];
    for ( int b = 0; b < 4; ++b ) { s.backups = b; step [b] = RiExtOpen ( s ).restoreStep; }
    CHECK ( step [0] == 0.0f && step [1] < step [2] && step [2] < step [3] );
    s.backups = RI_BACKUP_NIGHTLY;
    // same race as the old tool, apart from V3's automatic backup lock (now the player's wipe step)
    CHECK ( Near ( step [2], RiRansomRestoreStep ( 3, 1.0f, 1 ) ) );
    s.wipedBackups = true;  CHECK ( Near ( RiExtOpen ( s ).restoreStep, step [2] * t.wipedBackups [0] ) ); s.wipedBackups = false;
    s.partialLock = true;   CHECK ( Near ( RiExtOpen ( s ).restoreStep, step [2] * t.partialLock ) );  s.partialLock = false;
    s.companySize = 35;     CHECK ( Near ( RiExtOpen ( s ).restoreStep, step [2] * 1.25 ) );           s.companySize = 20;

    // the wipe after the lock: V2 and V3 only, once, and not without backups
    s.tier = 1; { RiExtCase w = Plain ( s ); CHECK ( !RiExtCanWipe ( w ) && !RiExtApplyWipe ( w ) ); }
    s.tier = 3; { RiExtCase w = Plain ( s ); float before = w.restoreStep;
                  CHECK ( RiExtCanWipe ( w ) && RiExtApplyWipe ( w ) && w.wipedBackups && Near ( w.restoreStep, before * t.wipedBackups [2] ) );
                  CHECK ( !RiExtCanWipe ( w ) && !RiExtApplyWipe ( w ) ); }
    s.backups = RI_BACKUP_NONE; { RiExtCase w = Plain ( s ); CHECK ( !RiExtCanWipe ( w ) ); }
    s.backups = RI_BACKUP_NIGHTLY; s.tier = 1;

    // a known retainer decides the IR team; unknown rolls by size
    s.retainer = 1; CHECK ( RiExtOpen ( s ).irHour >= t.irHoursMin );
    s.retainer = 0; CHECK ( RiExtOpen ( s ).irHour == -1 );
    s.retainer = -1;

    // a greedy lock-only case ends when the backups are back
    RiExtCase c = Plain ( s );
    c.demand = 45000;
    int guard = 0;
    while ( c.state == RI_EXT_OPEN && ++guard < 200 ) RiExtHour ( c );
    CHECK ( c.state == RI_EXT_RESTORED || c.state == RI_EXT_REFUSED );
    CHECK ( c.hours <= 48 && c.paid == 0 );

    // an IR team speeds the restore up from the hour it arrives
    RiExtCase a = Plain ( s ), b = Plain ( s );
    b.irHour = 2; a.demand = b.demand = 45000; a.rng = b.rng = 77;
    for ( int i = 0; i < 3; ++i ) { RiExtHour ( a ); RiExtHour ( b ); }
    CHECK ( b.irArrived && !a.irArrived && Near ( b.progress, a.progress + a.restoreStep * 2 * ( t.irRestore - 1.0f ) ) );

    // stolen data keeps the company at the table after the restore finishes
    RiExtCaseSetup d = Setup ( 1, 21 );
    d.taken.push_back ( File ( "Customer_DB", RI_DATA_CUSTOMERS, 80, 6 ) );
    RiExtCase k = Plain ( d );
    k.demand = 45000;
    guard = 0;
    while ( k.state == RI_EXT_OPEN && k.progress < 100.0f && ++guard < 200 ) { RiExtHour ( k ); k.walkBonus = 0; if ( k.state == RI_EXT_REFUSED ) k.state = RI_EXT_OPEN; }
    CHECK ( k.progress >= 100.0f && k.state == RI_EXT_OPEN && RiExtReserve ( k ) > 0 );

    // no deal by the deadline: the case expires
    RiExtCaseSetup e = Setup ( 1, 21 ); e.backups = RI_BACKUP_NONE; e.deadlineHours = 24;
    RiExtCase x = Plain ( e );
    x.demand = RiExtReserve ( x ) * 19 / 10 / 100 * 100;                 // high, but not enough to make them walk
    while ( x.state == RI_EXT_OPEN ) RiExtHour ( x );
    CHECK ( x.state == RI_EXT_EXPIRED && x.hours == 24 && x.rounds == 6 );

    // rates at open: refusing to talk by tool version, IR teams by size, Expanding companies
    int irSmall = 0, irLarge = 0, refused [3] = { 0, 0, 0 }, refusedData = 0, refusedExpanding = 0;
    const int N = 4000;
    for ( uint32_t seed = 1; seed <= (uint32_t) N; ++seed ) {
        RiExtCaseSetup r = Setup ( 1, seed );
        if ( RiExtOpen ( r ).irHour >= 0 ) ++irSmall;
        for ( int tier = 1; tier <= 3; ++tier ) { r.tier = tier; if ( RiExtOpen ( r ).refuseAtOpen ) ++refused [tier - 1]; }
        r.tier = 1; r.companySize = 35;
        RiExtCase big = RiExtOpen ( r );
        if ( big.irHour >= 0 ) { ++irLarge; CHECK ( big.irHour >= t.irHoursMin && big.irHour <= t.irHoursMax ); }
        r.expanding = true;
        RiExtCase ex = RiExtOpen ( r );
        for ( int i = 0; i < 4; ++i ) RiExtHour ( ex );
        if ( ex.refuseAtOpen ) { ++refusedExpanding; CHECK ( ex.state == RI_EXT_REFUSED ); }
        r.expanding = false;
        r.taken.push_back ( File ( "Designs", RI_DATA_SECRETS, 100, 8 ) );
        if ( RiExtOpen ( r ).refuseAtOpen ) ++refusedData;
    }
    CHECK ( fabs ( (double) irSmall / N - t.irChanceSmall ) < 0.04 && fabs ( (double) irLarge / N - t.irChanceLarge ) < 0.04 );
    for ( int i = 0; i < 3; ++i ) CHECK ( fabs ( (double) refused [i] / N - t.refuseBase [i] ) < 0.04 );
    CHECK ( refused [0] > refused [1] && refused [1] > refused [2] );
    CHECK ( fabs ( (double) refusedExpanding / N - ( t.refuseBase [0] + t.refuseExpandingAdd ) ) < 0.04 );
    CHECK ( fabs ( (double) refusedData / N - t.refuseBase [0] * ( 1.0 - t.refuseLeverageCut ) ) < 0.04 );

    // banks and Government never pay and go straight to the feds
    RiExtCaseSetup bank = Setup ( 3, 5 ); bank.payMod = 0;
    bank.taken.push_back ( File ( "Customer_DB", RI_DATA_CUSTOMERS, 80, 6 ) );
    RiExtCase bk = RiExtOpen ( bank );
    CHECK ( bk.feds && RiExtReserve ( bk ) == 0 );
    for ( int i = 0; i < 4; ++i ) RiExtHour ( bk );
    CHECK ( bk.state == RI_EXT_REFUSED );
    CHECK ( RiExtMove ( bk, RI_MOVE_THREATEN ) == RI_MOVE_NOT_ALLOWED );
    CHECK ( RiExtCanLeak ( bk ) && RiExtSalePrice ( bk, true ) > 0 );    // the data still sells

    // a demand far above the reserve risks the company walking away
    int walked = 0;
    for ( uint32_t seed = 1; seed <= 2000; ++seed ) {
        RiExtCaseSetup r = Setup ( 1, seed ); r.backups = RI_BACKUP_NONE;
        RiExtCase g = Plain ( r );
        g.demand = 45000;
        for ( int i = 0; i < 4; ++i ) RiExtHour ( g );
        if ( g.state == RI_EXT_REFUSED ) ++walked;
    }
    CHECK ( fabs ( walked / 2000.0 - t.walkChance ) < 0.04 );
}

static void TestLeaksAndCredibility ()
{
    RiExtTuneReset (); RiC7TuneReset ();
    const RiExtTuning &t = RiExtTune ();
    RiExtGet ().Clear ();
    CHECK ( RiExtCredibility () == 50 );
    RiExtCredOnPaid ();   CHECK ( RiExtCredibility () == 55 );
    RiExtCredOnBetray (); CHECK ( RiExtCredibility () == 35 );
    for ( int i = 0; i < 10; ++i ) RiExtCredOnBetray ();
    CHECK ( RiExtCredibility () == 0 );
    for ( int i = 0; i < 40; ++i ) RiExtCredOnPaid ();
    CHECK ( RiExtCredibility () == 100 );
    RiExtGet ().Clear ();

    RiExtCaseSetup s = Setup ( 2, 31 );
    s.taken.push_back ( File ( "Customer_DB", RI_DATA_CUSTOMERS, 100, 6 ) );
    RiExtCase c = Plain ( s );
    CHECK ( RiExtCanLeak ( c ) );
    double unit = t.reserveBase * t.tierMult [1] * t.sensitivity [RI_DATA_CUSTOMERS];
    CHECK ( RiExtSalePrice ( c, false ) == ( (int) floor ( t.saleExchange * unit / 100.0 + 0.5 ) ) * 100 );
    CHECK ( RiExtSalePrice ( c, true )  == ( (int) floor ( t.saleRival * unit / 100.0 + 0.5 ) ) * 100 );
    CHECK ( RiExtSalePrice ( c, true ) > RiExtSalePrice ( c, false ) );
    CHECK ( Near ( RiExtLeakShock ( c ), t.leakShockMax ) );
    RiExtCaseSetup half = Setup ( 2, 31 );
    half.taken.push_back ( File ( "Ledger", RI_DATA_FINANCIALS, 30, 2 ) );
    RiExtCase hc = Plain ( half );
    CHECK ( RiExtLeakShock ( hc ) > t.leakShockMin && RiExtLeakShock ( hc ) < RiExtLeakShock ( c ) );
    CHECK ( RiExtSalePrice ( hc, true ) < RiExtSalePrice ( c, true ) );

    // public threat after walking away: one last window with a higher reserve, once
    CHECK ( RiExtMove ( c, RI_MOVE_THREATEN ) == RI_MOVE_NOT_ALLOWED );     // still open
    int before = RiExtReserve ( c );
    CHECK ( RiExtMove ( c, RI_MOVE_WALK ) == RI_MOVE_OK && c.state == RI_EXT_WALKED && !RiExtActive ( c ) );
    CHECK ( RiExtMove ( c, RI_MOVE_THREATEN ) == RI_MOVE_OK && c.state == RI_EXT_OPEN && c.threatened && c.deadline == c.hours + t.threatHours );
    c.feds = false;
    CHECK ( RiExtReserve ( c ) == Hundreds ( before * (double) t.threatReserve ) );
    CHECK ( RiExtMove ( c, RI_MOVE_WALK ) == RI_MOVE_OK && RiExtMove ( c, RI_MOVE_THREATEN ) == RI_MOVE_NOT_ALLOWED );

    // a company that refused to talk answers the threat only sometimes; the threat can bring the feds in
    int answered = 0, feds = 0;
    for ( uint32_t seed = 1; seed <= 2000; ++seed ) {
        s.seed = seed;
        RiExtCase r = RiExtOpen ( s );
        r.refuseAtOpen = true; r.feds = false; r.state = RI_EXT_REFUSED;
        CHECK ( RiExtMove ( r, RI_MOVE_THREATEN ) == RI_MOVE_OK );
        if ( !r.refuseAtOpen ) ++answered;
        if ( r.feds ) ++feds;
    }
    CHECK ( fabs ( answered / 2000.0 - t.threatReengage ) < 0.04 );
    CHECK ( fabs ( feds / 2000.0 - t.fedsChanceLeaked ) < 0.04 );

    c.leaked = true;
    CHECK ( !RiExtCanLeak ( c ) && RiExtSalePrice ( c, false ) == 0 );
}

static void TestSave ()
{
    RiExtTuneReset (); RiC7TuneReset ();
    RiExtState &st = RiExtGet ();
    st.Clear ();
    RiExtCredSet ( 65 );
    RiExtCaseSetup s = Setup ( 3, 99 );
    s.lockType = RI_LOCK_MAINFRAME; s.insurance = RI_INSURE_GENEROUS; s.wipedBackups = true; s.credibility = 65;
    s.taken.push_back ( File ( "Trial_Phase3_Data", RI_DATA_RESEARCH, 40, 3 ) );
    s.taken.push_back ( File ( "Customer_DB", RI_DATA_CUSTOMERS, 25, 5 ) );
    RiExtCase c = Plain ( s );
    c.demand = 80000;
    for ( int i = 0; i < 9; ++i ) { RiExtHour ( c ); c.walkBonus = 0; if ( c.state == RI_EXT_REFUSED ) c.state = RI_EXT_OPEN; }
    CHECK ( c.state == RI_EXT_OPEN && RiExtMove ( c, RI_MOVE_PROOF ) == RI_MOVE_OK );
    st.cases.push_back ( c );
    st.cases.push_back ( RiExtOpen ( Setup ( 1, 5 ) ) );

    FILE *f = tmpfile ();
    CHECK ( f != NULL );
    if ( !f ) return;
    RiExtSave ( f );
    long size = ftell ( f );
    st.Clear ();
    CHECK ( st.cases.empty () && RiExtCredibility () == 50 );
    rewind ( f );
    CHECK ( RiExtLoad ( f, 1 ) );
    CHECK ( ftell ( f ) == size );
    CHECK ( RiExtCredibility () == 65 && st.cases.size () == 2 );
    const RiExtCase &l = st.cases [0];
    CHECK ( l.ip == c.ip && l.company == c.company && l.machine == c.machine && l.tier == 3 );
    CHECK ( l.lockType == RI_LOCK_MAINFRAME && l.insurance == RI_INSURE_GENEROUS && l.wipedBackups && !l.partialLock );
    CHECK ( l.valueTaken == 65 && l.takenFiles.size () == 2 && l.takenFiles [1] == "Customer_DB" );
    CHECK ( fabs ( l.leverage - c.leverage ) < 1e-3 && fabs ( l.sensitivity - c.sensitivity ) < 1e-3 );
    CHECK ( l.state == c.state && l.hours == c.hours && l.demand == c.demand && l.offer == c.offer && l.rounds == c.rounds );
    CHECK ( l.proofSent && l.feds == c.feds && l.irHour == c.irHour && l.rng == c.rng && l.credAtOpen == 65 );
    CHECK ( fabs ( l.progress - c.progress ) < 1e-2 && l.deadline == c.deadline && l.payHour == c.payHour );

    // the loaded case plays on like the original
    RiExtCase x = c, y = l;
    y.progress = x.progress; y.restoreStep = x.restoreStep; y.leverage = x.leverage; y.sensitivity = x.sensitivity;
    for ( int i = 0; i < 30; ++i ) { RiExtHour ( x ); RiExtHour ( y ); }
    CHECK ( x.state == y.state && x.offer == y.offer && x.paid == y.paid && x.hours == y.hours );

    // a truncated block fails cleanly
    rewind ( f );
    FILE *g = tmpfile ();
    if ( g ) {
        char buf [64];
        size_t n = fread ( buf, 1, sizeof ( buf ), f );
        fwrite ( buf, 1, n, g );
        rewind ( g );
        CHECK ( !RiExtLoad ( g, 1 ) );
        fclose ( g );
    }
    fclose ( f );
    st.Clear ();
}

// ---- pacing -----------------------------------------------------------------------------
//
// Credits per break-in against a contract's mid pay at the stage the tool is bought
// (3,000 early, 7,000 mid, 14,000 late), as in test_c7.cpp. Two simulated players:
//   lock only   no recon, no data: locks, opens with the suggested demand, haggles sensibly
//   full heist  reads the recon files, takes most of the valuable data, wipes the backups it
//               found, sends proof, threatens when refused and sells the data to a rival when
//               the company still will not pay
// Companies are drawn the way the generator will place them (design doc, section 8).

struct Result { double ev, payRate, hours, rounds, sale, saleEach, top; };

static void Haggle ( RiExtCase &c, bool full )
{
    int seen = c.rounds;
    while ( c.state == RI_EXT_OPEN ) {
        RiExtHour ( c );
        if ( c.state != RI_EXT_OPEN || c.rounds == seen ) continue;
        seen = c.rounds;
        bool lastRound = c.hours + RiExtTune ().roundHours > c.deadline;
        if ( full && !c.proofSent && c.rounds == 1 ) RiExtMove ( c, RI_MOVE_PROOF );
        if ( c.offer > 0 && ( c.offer >= c.demand * 0.75 || lastRound ) ) RiExtMove ( c, RI_MOVE_ACCEPT );
        else if ( c.progress > 60.0f && c.leverage < 0.3f && c.offer > 0 ) RiExtMove ( c, RI_MOVE_ACCEPT );   // backups nearly back
        else if ( c.rounds >= 2 ) RiExtMove ( c, RI_MOVE_LOWER );
    }
}

static Result Simulate ( int tier, bool full, int cases )
{
    Result r; memset ( &r, 0, sizeof ( r ) );
    int paid = 0, sold = 0;
    for ( int i = 0; i < cases; ++i ) {
        RiExtCaseSetup s = Setup ( tier, (uint32_t) ( 1 + Roll ( 0x7FFFFFFF ) ) );
        s.security = 1 + Roll ( 5 );
        s.companySize = 5 + Roll ( 36 );
        s.valuation = Roll ( 2 ) ? 1.0f : 0.6f + Roll ( 141 ) / 100.0f;      // half sit at the median
        int b = Roll ( 100 ); s.backups = b < 15 ? RI_BACKUP_NONE : b < 40 ? RI_BACKUP_STALE : b < 80 ? RI_BACKUP_NIGHTLY : RI_BACKUP_OFFSITE;
        int n = Roll ( 100 ); s.insurance = n < 50 ? RI_INSURE_NONE : n < 80 ? RI_INSURE_CAPPED : RI_INSURE_GENEROUS;
        s.expanding = Roll ( 100 ) < 15;
        s.lockType = Roll ( 3 );
        if ( full ) {
            s.taken.push_back ( File ( "data", Roll ( RI_DATA_KINDS ), 60 + Roll ( 41 ), 8 ) );     // 60% to 100% of the data, by rig
            s.wipedBackups = s.backups != RI_BACKUP_NONE;
        }
        RiExtCase c = RiExtOpen ( s );
        Haggle ( c, full );
        if ( full && c.state != RI_EXT_PAID && RiExtMove ( c, RI_MOVE_THREATEN ) == RI_MOVE_OK ) Haggle ( c, full );
        r.hours += c.hours; r.rounds += c.rounds;
        if ( c.state == RI_EXT_PAID ) { ++paid; r.ev += c.paid; if ( c.paid > r.top ) r.top = c.paid; }
        else if ( full ) { int sale = RiExtSalePrice ( c, true ); r.ev += sale; r.sale += sale; ++sold; }
    }
    r.saleEach = sold ? r.sale / sold : 0;
    r.ev /= cases; r.payRate = (double) paid / cases; r.hours /= cases; r.rounds /= cases; r.sale /= cases;
    return r;
}

static void TestPacing ()
{
    CHECK ( LoadData () );
    const double contract [3] = { 3000.0, 7000.0, 14000.0 };
    const double payTarget [3] = { 0.45, 0.60, 0.80 };
    const int CASES = 20000;
    printf ( "c7 extortion pacing (Agent difficulty), credits per break-in:\n" );
    double lastFull = 0;
    for ( int tier = 1; tier <= 3; ++tier ) {
        int t = tier - 1;
        Result lock = Simulate ( tier, false, CASES ), full = Simulate ( tier, true, CASES );
        printf ( "  V%d lock only : paid %2.0f%%, expected %6.0f (%.2fx), %4.1f h, %.1f rounds\n",
                 tier, lock.payRate * 100.0, lock.ev, lock.ev / contract [t], lock.hours, lock.rounds );
        printf ( "  V%d full heist: paid %2.0f%%, expected %6.0f (%.2fx), %4.1f h, %.1f rounds, refused data sells for %5.0f (%.2fx), best %6.0f | contract %5.0f\n",
                 tier, full.payRate * 100.0, full.ev, full.ev / contract [t], full.hours, full.rounds, full.saleEach, full.saleEach / contract [t], full.top, contract [t] );

        CHECK ( lock.ev > 0.9 * contract [t] && lock.ev < 1.3 * contract [t] );     // today's play, unchanged
        CHECK ( full.ev > 1.8 * contract [t] && full.ev < 2.5 * contract [t] );     // the full heist
        CHECK ( fabs ( full.payRate - payTarget [t] ) < 0.07 );
        CHECK ( full.payRate > lock.payRate );
        CHECK ( full.saleEach > 0.4 * contract [t] && full.saleEach < 1.0 * contract [t] );
        CHECK ( full.hours > 8.0 && full.hours < 30.0 && lock.hours > 4.0 && lock.hours < 30.0 );
        CHECK ( full.rounds >= 3.0 && full.rounds <= 6.0 );
        CHECK ( full.top <= RiExtTune ().demandCapHigh [t] );
        CHECK ( full.ev > lastFull );
        lastFull = full.ev;
    }
}

int main ()
{
    TestDataMatchesDefaults ();
    TestTuningMerge ();
    TestExfilAndEncrypt ();
    TestReserve ();
    TestNegotiation ();
    TestResponses ();
    TestLeaksAndCredibility ();
    TestSave ();
    TestPacing ();
    if ( g_failures ) { printf ( "ri_c7x_tests: %d failure(s)\n", g_failures ); return 1; }
    printf ( "ri_c7x_tests: all passed\n" );
    return 0;
}
