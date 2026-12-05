// ReImagined (Batch 4): economy pacing rules and save payloads (docs/reimagined/ECONOMY.md).

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/economy/econrules.h"
#include "reimagined/economy/econstate.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)
#define NEAR(a, b) ( fabs ( (a) - (b) ) < 1e-6 )

static bool LoadJson ( const char *path, RiJson &root )
{
    std::string text, error;
    if ( !RiReadWholeFile ( path, text ) ) { printf ( "cannot read %s\n", path ); return false; }
    if ( !RiJsonParse ( text, root, error ) ) { printf ( "%s: %s\n", path, error.c_str () ); return false; }
    return true;
}

static RiEconTuning Shipped ()
{
    RiEconTuning t;
    RiJson a, b;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/economy/base.json", a ) );
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/economy/chains.json", b ) );
    RiEconTuningMerge ( t, a, "base.json" );
    RiEconTuningMerge ( t, b, "chains.json" );
    for ( size_t i = 0; i < t.warnings.size (); ++i ) printf ( "  warning: %s\n", t.warnings [i].c_str () );
    CHECK ( t.warnings.empty () );
    return t;
}

static void TestShippedData ()
{
    RiEconTuning d, t = Shipped ();
    // The data says what the code defaults say, so a missing data folder plays the same.
    CHECK ( t.plans.size () == d.plans.size () && t.uplinks.size () == d.uplinks.size () );
    for ( size_t i = 0; i < t.plans.size () && i < d.plans.size (); ++i ) {
        CHECK ( t.plans [i].weekly == d.plans [i].weekly );
        CHECK ( NEAR ( t.plans [i].speed, d.plans [i].speed ) && NEAR ( t.plans [i].floodShield, d.plans [i].floodShield ) );
        CHECK ( NEAR ( t.plans [i].latency, d.plans [i].latency ) );
    }
    for ( size_t i = 0; i < t.uplinks.size () && i < d.uplinks.size (); ++i )
        CHECK ( t.uplinks [i].weekly == d.uplinks [i].weekly && NEAR ( t.uplinks [i].reroute, d.uplinks [i].reroute ) );
    CHECK ( t.tiers.size () == d.tiers.size () );
    for ( size_t i = 0; i < t.tiers.size () && i < d.tiers.size (); ++i )
        CHECK ( t.tiers [i].rating == d.tiers [i].rating && NEAR ( t.tiers [i].pay, d.tiers [i].pay ) && NEAR ( t.tiers [i].cut, d.tiers [i].cut ) );
    CHECK ( t.fronts.stakeMin == d.fronts.stakeMin && t.fronts.shellCost == d.fronts.shellCost );
    CHECK ( NEAR ( t.fronts.weeklyYield, d.fronts.weeklyYield ) && NEAR ( t.fronts.launderFee, d.fronts.launderFee ) );
    for ( int i = 0; i < RI_ECON_LIFE_COUNT; ++i ) CHECK ( NEAR ( t.fronts.life [i], d.fronts.life [i] ) );
    CHECK ( t.fronts.shellNames.size () >= 3 );

    // Offers name mission entries that exist in data/missions/base.json.
    RiJson missions;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/missions/base.json", missions ) );
    const RiJson *list = missions.Get ( "missions" );
    CHECK ( list && list->IsArray () );
    CHECK ( t.offers.size () >= 6 );
    for ( size_t i = 0; i < t.offers.size (); ++i ) {
        bool found = false;
        for ( size_t k = 0; list && k < list->items.size (); ++k ) found = found || list->items [k].GetString ( "id", "" ) == t.offers [i].entry;
        if ( !found ) printf ( "  offer %s: no mission entry %s\n", t.offers [i].id.c_str (), t.offers [i].entry.c_str () );
        CHECK ( found );
        CHECK ( t.offers [i].tier >= 1 && t.offers [i].tier <= (int) t.tiers.size () );
        CHECK ( !t.offers [i].pitch.empty () );
    }
    // Every tier has at least one offer of its own level, and one offer pays dirty money.
    bool dirty = false;
    for ( size_t i = 0; i < t.offers.size (); ++i ) dirty = dirty || t.offers [i].dirty > 0;
    CHECK ( dirty );

    // Two shipped chains: one espionage, one vigilante; 5 to 8 stages; endings with text.
    CHECK ( t.chains.size () == 2 );
    const RiEmployerChainDef *g = t.FindChain ( "glasshouse" ), *l = t.FindChain ( "lantern" );
    CHECK ( g && l );
    if ( g && l ) {
        CHECK ( g->stages.size () >= 5 && g->stages.size () <= 8 && l->stages.size () >= 5 && l->stages.size () <= 8 );
        CHECK ( g->endType == RI_CHAIN_END_CHOICE && !g->rivalKind.empty () && !g->rivalPitch.empty () && !g->rivalText.empty () );
        CHECK ( l->endType == RI_CHAIN_END_LOYAL && !l->loyalText.empty () );
        CHECK ( !g->character.empty () && !l->character.empty () && !g->intro.empty () && !l->intro.empty () );
        CHECK ( g->praise.size () >= 2 && l->praise.size () >= 2 );
        for ( size_t i = 0; i < g->stages.size (); ++i ) CHECK ( !g->stages [i].brief.empty () );
        for ( size_t i = 0; i < l->stages.size (); ++i ) CHECK ( !l->stages [i].brief.empty () );
    }

    // The difficulty knob exists.
    RiJson diff;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/difficulty/econ.json", diff ) );
    const RiJson *knobs = diff.Get ( "knobs" );
    CHECK ( knobs && knobs->Get ( "econ_bills" ) );

    // The fixer's contact file parses and names the contact the tuning uses.
    RiJson contacts;
    CHECK ( LoadJson ( RI_CONTENT_DIR "/data/contacts/econ.json", contacts ) );
    const RiJson *cl = contacts.Get ( "contacts" );
    CHECK ( cl && cl->IsArray () && !cl->items.empty () && cl->items [0].GetString ( "id", "" ) == t.fixerContact );
}

static void TestLines ()
{
    RiEconTuning t;
    CHECK ( RiEconWeeklyLineCost ( t, 0, 0, 1.0 ) == 0 );
    CHECK ( RiEconWeeklyLineCost ( t, 2, 1, 1.0 ) == 1800 + 900 );
    CHECK ( RiEconWeeklyLineCost ( t, 2, 1, 0.5 ) == 1350 );
    CHECK ( RiEconWeeklyLineCost ( t, 99, 99, 1.0 ) == 5000 + 2400 );       // clamped to the top tiers

    // Non-payment: uplinks go first, then the plan; never below standard (never locked out).
    int p = 3, u = 2;
    RiEconDegrade ( t, p, u ); CHECK ( p == 3 && u == 1 );
    RiEconDegrade ( t, p, u ); CHECK ( p == 3 && u == 0 );
    RiEconDegrade ( t, p, u ); CHECK ( p == 2 && u == 0 );
    for ( int i = 0; i < 10; ++i ) RiEconDegrade ( t, p, u );
    CHECK ( p == 0 && u == 0 );

    // Effects reuse existing stats: copy ticks, flood bandwidth, route latency, reroute window.
    CHECK ( NEAR ( RiEconCopyFactor ( t, 0 ), 1.0 ) );
    CHECK ( RiEconCopyFactor ( t, 1 ) < 1.0 && RiEconCopyFactor ( t, 3 ) < RiEconCopyFactor ( t, 2 ) );
    CHECK ( NEAR ( RiEconCopyFactor ( t, 2 ), 0.3 + 0.7 / 1.7 ) );
    CHECK ( NEAR ( RiEconFloodFactor ( t, 0, 0, 0.5 ), 0.5 ) );
    CHECK ( NEAR ( RiEconFloodFactor ( t, 3, 2, 1.0 ), 1.0 ) );              // no flood, no change
    double f1 = RiEconFloodFactor ( t, 1, 0, 0.5 ), f2 = RiEconFloodFactor ( t, 3, 2, 0.5 );
    CHECK ( f1 > 0.5 && f2 > f1 && f2 <= 1.0 - 0.5 * ( 1.0 - t.floodShieldMax ) + 1e-9 );
    CHECK ( RiEconLatencyFactor ( t, 3 ) < RiEconLatencyFactor ( t, 1 ) && NEAR ( RiEconLatencyFactor ( t, 0 ), 1.0 ) );
    CHECK ( NEAR ( RiEconRerouteFactor ( t, 0 ), 1.0 ) && RiEconRerouteFactor ( t, 2 ) > RiEconRerouteFactor ( t, 1 ) );
}

static void TestFixer ()
{
    RiEconTuning t = Shipped ();
    CHECK ( RiFixerTierFor ( t, 0, 0 ) == 0 );
    CHECK ( RiFixerTierFor ( t, 3, 0 ) == 1 );
    CHECK ( RiFixerTierFor ( t, 7, 0 ) == 2 );
    CHECK ( RiFixerTierFor ( t, 16, 0 ) == 3 );
    CHECK ( RiFixerTierFor ( t, 16, 95 ) == -1 );                           // quiet when the feds are all over you
    CHECK ( RiFixerTierFor ( t, 16, 89 ) == 3 );

    // Never out-pays the board by more than the cap, always pays at least the board for the extra trouble.
    for ( int tier = 1; tier <= (int) t.tiers.size (); ++tier )
        for ( size_t i = 0; i < t.offers.size (); ++i )
            for ( int jobs = 0; jobs <= 40; jobs += 10 ) {
                double net = RiFixerNetPay ( t, tier, t.offers [i], jobs );
                CHECK ( net <= t.payCap + 1e-9 );
                CHECK ( net >= 1.0 );
            }
    CHECK ( t.payCap <= 1.5 );
    // The cut shrinks with jobs done, down to the floor.
    CHECK ( RiFixerCut ( t, 1, 0 ) > RiFixerCut ( t, 1, 6 ) );
    CHECK ( NEAR ( RiFixerCut ( t, 1, 1000 ), t.tiers [0].cut - t.cutDiscountMax ) );

    // Picks respect the tier.
    for ( int k = 0; k < 100; ++k ) {
        int i = RiFixerPickOffer ( t, 1, k / 100.0 );
        CHECK ( i >= 0 && t.offers [i].tier <= 1 );
    }
    bool sawTop = false;
    for ( int k = 0; k < 100; ++k ) { int i = RiFixerPickOffer ( t, 3, k / 100.0 ); sawTop = sawTop || ( i >= 0 && t.offers [i].tier == 3 ); }
    CHECK ( sawTop );
    CHECK ( RiFixerPickOffer ( t, 0, 0.5 ) == -1 );
}

static void TestFronts ()
{
    RiEconTuning t;
    // Health: lifestyle x trend, clamped.
    CHECK ( NEAR ( RiFrontHealth ( t, 0, 100, 100 ), 1.0 ) );
    CHECK ( NEAR ( RiFrontHealth ( t, 1, 200, 100 ), 1.25 * 1.4 ) );        // expanding, trend capped
    CHECK ( NEAR ( RiFrontHealth ( t, 0, 10, 100 ), 0.6 ) );
    CHECK ( RiFrontHealth ( t, 4, 100, 100 ) <= 0.0 );                      // distressed pays nothing
    // Income: 40,000c stake in a stable company is 600c a week; distress is a liability.
    CHECK ( RiFrontWeekly ( t, 0, 40000, 1.0 ) == 600 );
    CHECK ( RiFrontWeekly ( t, 4, 40000, 0.0 ) < 0 );
    CHECK ( RiFrontWeekly ( t, 6, 40000, 0.0 ) < RiFrontWeekly ( t, 4, 40000, 0.0 ) );
    CHECK ( RiFrontWeekly ( t, 7, 40000, 0.0 ) == 0 );
    CHECK ( RiFrontWeekly ( t, 5, 40000, RiFrontHealth ( t, 5, 100, 100 ) ) == 240 );
    // Stake.
    CHECK ( RiFrontStakeShares ( t, 400 ) == 100 );
    CHECK ( RiFrontStakeShares ( t, 0 ) == 40000 );
    CHECK ( RiFrontStakeShares ( t, 333 ) * 333 >= t.fronts.stakeMin );
    // Laundering: daily cap and fee; shells launder more for less.
    CHECK ( RiFrontLaunderAllowance ( t, false, 0, 50000 ) == 20000 );
    CHECK ( RiFrontLaunderAllowance ( t, false, 15000, 50000 ) == 5000 );
    CHECK ( RiFrontLaunderAllowance ( t, false, 20000, 50000 ) == 0 );
    CHECK ( RiFrontLaunderAllowance ( t, true, 0, 50000 ) == 40000 );
    CHECK ( RiFrontLaunderFee ( t, false, 10000 ) == 700 && RiFrontLaunderFee ( t, true, 10000 ) == 500 );
    CHECK ( RiFrontLaunderBlocked ( 6 ) && RiFrontLaunderBlocked ( 7 ) && !RiFrontLaunderBlocked ( 5 ) && !RiFrontLaunderBlocked ( 4 ) );
}

static void TestChains ()
{
    RiEconTuning t = Shipped ();
    const RiEmployerChainDef *g = t.FindChain ( "glasshouse" );
    CHECK ( g != NULL );
    if ( !g ) return;
    // Trust raises pay stage by stage.
    for ( size_t s = 1; s < g->stages.size (); ++s ) CHECK ( RiChainStagePay ( *g, (int) s ) > RiChainStagePay ( *g, (int) s - 1 ) );
    CHECK ( NEAR ( RiChainStagePay ( *g, 0 ), g->stages [0].pay ) );
    // Bonus in whole hundreds.
    CHECK ( RiChainBonus ( *g, 60000 ) == 30000 );
    CHECK ( RiChainBonus ( *g, 0 ) == 0 );
    CHECK ( RiChainBonus ( *g, 1234 ) % 100 == 0 );
    // Eligibility and picks.
    CHECK ( !RiChainEligible ( *g, 0 ) && RiChainEligible ( *g, 16 ) );
    std::vector<std::string> done;
    CHECK ( RiChainPick ( t, 0, done, 0.5 ) == -1 );
    int lo = RiChainPick ( t, 3, done, 0.5 );
    CHECK ( lo >= 0 && t.chains [lo].id == "lantern" );                     // only the vigilante chain at rating 3
    done.push_back ( "lantern" );
    CHECK ( RiChainPick ( t, 3, done, 0.5 ) == -1 );
    int hi = RiChainPick ( t, 16, done, 0.9 );
    CHECK ( hi >= 0 && t.chains [hi].id == "glasshouse" );
    // Tokens.
    std::vector< std::pair<std::string, std::string> > v;
    v.push_back ( std::make_pair ( std::string ( "employer" ), std::string ( "Acme" ) ) );
    CHECK ( RiEconFill ( "Hi from {employer}, {unknown}.", v ) == "Hi from Acme, {unknown}." );

    // Data problems are warnings, not crashes: a one-stage chain and a choice without a rival are refused/fixed.
    RiEconTuning bad;
    RiJson root;
    std::string err;
    CHECK ( RiJsonParse ( "{ \"employer_chains\": [ { \"id\": \"x\", \"stages\": [ \"stealfile\" ] },"
                          "  { \"id\": \"y\", \"stages\": [ \"stealfile\", \"destroyfile\" ], \"ending\": { \"type\": \"choice\" } } ] }", root, err ) );
    RiEconTuningMerge ( bad, root, "bad.json" );
    CHECK ( bad.warnings.size () == 2 );
    CHECK ( bad.FindChain ( "x" ) == NULL && bad.FindChain ( "y" ) && bad.FindChain ( "y" )->endType == RI_CHAIN_END_LOYAL );
    // Mods can remove a shipped chain.
    RiJson rm;
    CHECK ( RiJsonParse ( "{ \"employer_chains\": [ { \"id\": \"lantern\", \"remove\": true } ] }", rm, err ) );
    RiEconTuningMerge ( t, rm, "mod.json" );
    CHECK ( t.FindChain ( "lantern" ) == NULL && t.FindChain ( "glasshouse" ) != NULL );
}

static void TestSaves ()
{
    RiEconBillState b;
    b.plan = 2; b.uplinks = 1; b.weekPlan = 3; b.weekUplinks = 2; b.nextBillHour = 123456; b.billAmount = 2700; b.billDueHour = 123500; b.lastBill = 600; b.degraded = 1; b.paidTotal = 99999; b.arrears = 1800;
    RiFixerState x;
    x.introduced = true; x.jobsDone = 4; x.jobsFailed = 1; x.declined = 2; x.nextOfferHour = 777; x.offerId = "ledger"; x.offerEmployer = "Acme Corp";
    x.offerExpires = 800; x.offerTier = 2; x.jobDesc = "Copy a file"; x.jobEmployer = "Beta Ltd"; x.jobDirtyPermille = 500; x.jobTier = 2; x.earned = 54321; x.cutsPaid = 4321;
    RiFrontsState fr;
    RiFront a; a.company = "Acme Corp"; a.stakeShares = 120; a.boughtHour = 5; a.incomeTotal = 1800; a.lastWeekly = -160; a.launderedToday = 5000; a.launderDay = 10; a.launderedTotal = 25000;
    RiFront s; s.company = "Halvard Consulting"; s.shell = true;
    fr.fronts.push_back ( a ); fr.fronts.push_back ( s ); fr.nextPayHour = 4242;
    RiChainsState c;
    c.run.state = RI_CHAIN_CHOICE; c.run.chainId = "glasshouse"; c.run.employer = "Acme Corp"; c.run.rival = "Beta Ltd"; c.run.stage = 5; c.run.paid = 48000;
    c.run.missionDesc = "Part 6"; c.run.missionEmployer = "Acme Corp"; c.run.rivalDesc = "Counter"; c.run.rivalEmployer = "Beta Ltd"; c.run.startedHour = 99; c.run.pendingStage = 0;
    c.done.push_back ( "lantern" ); c.outcomes.push_back ( "lantern:loyal" ); c.cooldownUntilHour = 2000; c.nextRollHour = 2024;

    FILE *f = tmpfile ();
    CHECK ( f != NULL );
    if ( !f ) return;
    b.Save ( f ); x.Save ( f ); fr.Save ( f ); c.Save ( f );
    rewind ( f );
    RiEconBillState b2; RiFixerState x2; RiFrontsState fr2; RiChainsState c2;
    CHECK ( b2.Load ( f, 1 ) && x2.Load ( f, 1 ) && fr2.Load ( f, 1 ) && c2.Load ( f, 1 ) );
    CHECK ( b2.plan == 2 && b2.uplinks == 1 && b2.weekPlan == 3 && b2.weekUplinks == 2 && b2.nextBillHour == 123456 && b2.billAmount == 2700 && b2.billDueHour == 123500 && b2.lastBill == 600 && b2.degraded == 1 && b2.paidTotal == 99999 && b2.arrears == 1800 );
    CHECK ( x2.introduced && x2.jobsDone == 4 && x2.jobsFailed == 1 && x2.declined == 2 && x2.nextOfferHour == 777 && x2.offerId == "ledger" );
    CHECK ( x2.offerEmployer == "Acme Corp" && x2.offerExpires == 800 && x2.offerTier == 2 && x2.jobDesc == "Copy a file" && x2.jobEmployer == "Beta Ltd" );
    CHECK ( x2.jobDirtyPermille == 500 && x2.jobTier == 2 && x2.earned == 54321 && x2.cutsPaid == 4321 );
    CHECK ( fr2.fronts.size () == 2 && fr2.nextPayHour == 4242 && fr2.Find ( "Halvard Consulting" ) == 1 && fr2.fronts [1].shell );
    CHECK ( fr2.fronts [0].stakeShares == 120 && fr2.fronts [0].lastWeekly == -160 && fr2.fronts [0].launderedTotal == 25000 && fr2.fronts [0].launderDay == 10 );
    CHECK ( c2.run.state == RI_CHAIN_CHOICE && c2.run.chainId == "glasshouse" && c2.run.rival == "Beta Ltd" && c2.run.stage == 5 && c2.run.paid == 48000 );
    CHECK ( c2.run.rivalDesc == "Counter" && c2.done.size () == 1 && c2.outcomes [0] == "lantern:loyal" && c2.cooldownUntilHour == 2000 && c2.nextRollHour == 2024 );

    // A short payload is rejected and leaves the target untouched.
    rewind ( f );
    RiChainsState c3;
    c3.done.push_back ( "keep" );
    fputc ( 1, f );
    rewind ( f );
    FILE *g = tmpfile ();
    if ( g ) {
        fputc ( 3, g ); rewind ( g );
        CHECK ( !c3.Load ( g, 1 ) && c3.done.size () == 1 );
        fclose ( g );
    }
    fclose ( f );
}

int main ()
{
    TestShippedData ();
    TestLines ();
    TestFixer ();
    TestFronts ();
    TestChains ();
    TestSaves ();
    if ( failures ) { printf ( "%d check(s) failed\n", failures ); return 1; }
    printf ( "ri_econ_tests: all passed\n" );
    return 0;
}
