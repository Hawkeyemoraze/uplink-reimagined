// ReImagined (Batch 4): smoke mode "economy" (tools/ci/smoke-linux.sh ... economy).
//
// On a new agent: line plans (cost, effects on copy ticks, floods and reroute, a bill posted,
// an unpaid bill cutting the service, a paid bill), the fixer (introduction, an offer, the phone
// action taking it, net pay against the board rate and the cap, completing it, a second job left
// open), fronts (a stake bought through the real trade path, regulator risk, a shell, a weekly
// statement, laundering dirty money through the shell), an employer chain (stage 1 from the board,
// stage 2 handed over with the employer's mail), the Accounts screen (screenshots). Then the real
// save -> log out -> load round trip, which must keep all four blocks; after the load the chain is
// played to its end and the rival's counter-offer is taken.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"

#include "reimagined/c8/dirtymoney.h"
#include "reimagined/corresp/corresp.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/economy/econ_ids.h"
#include "reimagined/hardware/hwgame.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/story/actions.h"

#include "mmgr.h"

bool RiEconScreenSelfTest ( std::string &report );      // econ_screen.cpp
void RiEconScreenShowFront ( int index );

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static Player *P () { return game->GetWorld ()->GetPlayer (); }

static void SetBalance ( int credits ) { P ()->ChangeBalance ( credits - P ()->GetBalance (), (char *) "smoke" ); }

static bool OnBBS ( Mission *m )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    for ( int i = 0; i < cu->missions.Size (); ++i ) if ( cu->missions.GetData ( i ) == m ) return true;
    return false;
}

static Mission *FindBBS ( const std::string &desc )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    for ( int i = 0; i < cu->missions.Size (); ++i ) if ( desc == cu->missions.GetData ( i )->description ) return cu->missions.GetData ( i );
    return NULL;
}

static void TakeFromBBS ( Mission *m )
{
    RiEconRemoveFromBBS ( m );
    P ()->GiveMission ( m );
}

// Completes a player mission the way the game does after the completion mail, then drops it.
static int CompleteMission ( Mission *m )
{
    int before = P ()->GetBalance ();
    Message done;
    done.SetTo ( m->contact );
    done.SetFrom ( (char *) "PLAYER" );
    done.SetSubject ( (char *) "done" );
    done.SetBody ( m->description );
    MissionGenerator::MissionCompleted ( m, P (), &done );
    LList <Mission *> &l = P ()->missions;
    for ( int i = 0; i < l.Size (); ++i ) if ( l.GetData ( i ) == m ) { l.RemoveData ( i ); break; }
    delete m;
    return P ()->GetBalance () - before;
}

static int Stage0 ( std::string &shot, std::string &error )
{
    const RiEconTuning &t = RiEconGetTuning ();
    P ()->rating.SetUplinkRating ( 9 );     // sets the score too, so a completed mission does not recalculate it down
    RiHeatSet ( "feds", 0 );
    SetBalance ( 600000 );
    int64_t hour = RiEconHourNow ();

    // ---- 4.1 line plans ------------------------------------------------------------------------
    int copyBefore = RiHwCopyTicks ( 1000, true );
    FAILIF ( RiEconWeeklyCostNow () != 0, "the standard line is not free" );
    std::string msg;
    RiEconSetService ( 2, 1, &msg );
    FAILIF ( RiEconPlan () != 2 || RiEconUplinks () != 1, "service did not change" );
    int weekly = RiEconWeeklyCostNow ();
    FAILIF ( weekly != (int) ( ( t.plans [2].weekly + t.uplinks [1].weekly ) * RiDiff ( "econ_bills" ) * std::min ( 3.0, 1.0 + 0.15 * game->GetWorld ()->GetPlayer ()->rating.uplinkrating ) + 0.5 ), "weekly cost %d is wrong", weekly );   // ReImagined: bills grow with rating (owner pick 6B)
    int copyAfter = RiHwCopyTicks ( 1000, true );
    FAILIF ( copyAfter >= copyBefore, "fibre did not speed up a remote copy (%d -> %d ticks)", copyBefore, copyAfter );
    FAILIF ( RiEconFloodFactorNow ( 0.5 ) <= 0.5, "the line plan did not soften a flood" );
    FAILIF ( RiEconRerouteFactorNow () <= 1.0 || RiEconLatencyFactorNow () >= 1.0, "uplinks or latency have no effect" );
    RiSmokeLog ( "economy: fibre + 1 uplink = %d a week; remote copy %d -> %d ticks; flood 50%% -> %.0f%%", weekly, copyBefore, copyAfter, RiEconFloodFactorNow ( 0.5 ) * 100 );

    int mails = P ()->messages.Size ();
    RiEconBillsStep ( RiEconBills ().nextBillHour );
    FAILIF ( RiEconBills ().billAmount != weekly || P ()->messages.Size () != mails + 1, "no weekly bill was posted" );
    SetBalance ( 0 );
    RiEconBillsStep ( RiEconBills ().billDueHour );
    FAILIF ( RiEconUplinks () != 0 || RiEconPlan () != 2 || RiEconBills ().degraded != 1, "an unpaid bill did not drop the uplink first" );
    FAILIF ( RiEconBills ().arrears != weekly, "the unpaid bill was not kept as arrears (%d)", RiEconBills ().arrears );
    FAILIF ( RiEconSetService ( 2, 1, NULL ) || RiEconUplinks () != 0, "a broke player re-upgraded without settling the unpaid bill" );
    SetBalance ( 600000 );
    FAILIF ( !RiEconSetService ( 2, 1, NULL ) || RiEconBills ().arrears != 0 || P ()->GetBalance () != 600000 - weekly, "upgrading did not settle the unpaid bill" );
    SetBalance ( 600000 );
    RiEconBillsStep ( RiEconBills ().nextBillHour );
    int due = RiEconBills ().billAmount;
    RiEconBillsStep ( RiEconBills ().billDueHour );
    FAILIF ( due <= 0 || RiEconBills ().lastBill != due || P ()->GetBalance () != 600000 - due, "a bill was not paid" );
    RiEconSetService ( 2, 1, NULL );

    // ---- 4.2 the fixer ---------------------------------------------------------------------------
    FAILIF ( RiFixerTierNow () != 3, "rating 9 should reach the fixer's third tier (got %d)", RiFixerTierNow () );
    RiFixerStep ( hour );
    FAILIF ( !RiFixer ().introduced || !RiCorrespKnown ( t.fixerContact ), "the fixer did not introduce himself" );
    Mission *job = NULL;
    for ( int tries = 0; tries < 30 && !job; ++tries ) {
        std::string why;
        if ( !RiFixerMakeOffer ( &why ) ) { error = "fixer offer: " + why; return -1; }
        const RiFixerOfferDef *o = t.FindOffer ( RiFixer ().offerId );
        if ( !o ) { error = "offer id unknown"; return -1; }
        if ( !RiEconPlayerHasProgram ( o->tool ) ) { RiFixerDecline (); continue; }
        // The phone's action, through the action registry the dialogue uses.
        RiJson acts; std::string err;
        RiJsonParse ( "[ { \"econ_fixer_accept\": true } ]", acts, err );
        RiActionContext ctx;
        RiActionsRun ( acts, ctx );
        if ( !RiFixer ().HasJob () ) { RiFixerDecline (); continue; }
        job = RiEconFindPlayerMission ( RiFixer ().jobDesc, RiFixer ().jobEmployer );
    }
    FAILIF ( !job, "never got a fixer job into the mission list" );
    FAILIF ( OnBBS ( job ), "the fixer's job is also on the BBS" );
    FAILIF ( RiFixer ().declined < 0 || RiCorrespValidate () != 0, "contact data problems" );
    int paid = CompleteMission ( job );
    FAILIF ( RiFixer ().jobsDone != 1 || RiFixer ().HasJob () || paid <= 0, "completing the fixer's job was not recorded (paid %d)", paid );
    RiSmokeLog ( "economy: fixer job paid %d (declined %d offers)", paid, RiFixer ().declined );
    // A second job stays open for the save.
    std::string fixWhy;
    for ( int tries = 0; tries < 30 && !RiFixer ().HasJob (); ++tries ) {
        if ( !RiFixerMakeOffer ( &fixWhy ) ) continue;
        if ( !RiFixerAccept ( &fixWhy ) ) RiFixerDecline ();
    }
    FAILIF ( !RiFixer ().HasJob (), "no second fixer job (last reason: %s)", fixWhy.c_str () );

    // ---- 4.3 fronts ---------------------------------------------------------------------------------
    RiMarket &m = RiMarketGet ();
    std::string front;
    for ( int i = 0; i < m.NumCompanies () && front.empty (); ++i ) {
        const RiMktCompany *c = m.GetCompany ( i );
        int cost = c->isProtected || c->isBank ? -1 : RiFrontStakeCost ( c->name.c_str (), NULL );
        if ( cost > 0 && cost < 200000 ) front = c->name;
    }
    FAILIF ( front.empty (), "no company to make a front" );
    std::string fmsg;
    FAILIF ( !RiFrontBuyStake ( front.c_str (), &fmsg ), "buying a stake failed: %s", fmsg.c_str () );
    FAILIF ( !RiFrontOwned ( front.c_str () ) || RiTradeSharesOwned ( front.c_str () ) < RiFronts ().fronts [0].stakeShares, "the stake was not bought" );
    FAILIF ( !RiTradingGet ().riskFn || RiTradingGet ().riskFn ( front.c_str () ) <= 1.0, "owning a front does not raise regulator risk" );
    FAILIF ( !RiFrontCreateShell ( &fmsg ), "shell company failed: %s", fmsg.c_str () );
    int before = P ()->GetBalance ();
    RiFrontsSettleWeek ();
    FAILIF ( RiFronts ().fronts.size () != 2 || RiFronts ().fronts [1].lastWeekly != t.fronts.shellWeekly, "weekly settlement wrong" );
    RiSmokeLog ( "economy: fronts %s (%+d a week) and %s (%+d); week paid %d", front.c_str (), RiFronts ().fronts [0].lastWeekly,
                 RiFronts ().fronts [1].company.c_str (), RiFronts ().fronts [1].lastWeekly, P ()->GetBalance () - before );
    RiDirtyIncome ( 30000, "smoke" );
    long long dirty = RiDirtyBalance ();
    long long moved = RiFrontLaunder ( 1, 30000, &fmsg );
    FAILIF ( moved != 30000 || RiDirtyBalance () != dirty - 30000, "laundering through the shell failed: %s", fmsg.c_str () );

    // ---- 4.4 employer chain -----------------------------------------------------------------------
    std::string why;
    FAILIF ( !RiChainStart ( "glasshouse", &why ), "chain start: %s", why.c_str () );
    FAILIF ( RiChains ().run.state != RI_CHAIN_POSTED, "stage 1 not posted" );
    Mission *s1 = FindBBS ( RiChains ().run.missionDesc );
    FAILIF ( !s1, "stage 1 is not on the BBS" );
    TakeFromBBS ( s1 );
    RiChainsUpdate ();
    FAILIF ( RiChains ().run.state != RI_CHAIN_RUNNING, "taking stage 1 did not start the chain" );
    CompleteMission ( s1 );
    for ( int i = 0; i < 25 && RiChains ().run.missionDesc.empty (); ++i ) RiChainsUpdate ();
    FAILIF ( RiChains ().run.stage != 1 || !RiEconFindPlayerMission ( RiChains ().run.missionDesc, RiChains ().run.missionEmployer ),
             "stage 2 was not handed over (stage %d)", RiChains ().run.stage );
    FAILIF ( RiChains ().run.paid <= 0, "stage 1 payment not counted" );
    RiSmokeLog ( "economy: chain %s for %s (rival %s), stage 2 open", RiChains ().run.chainId.c_str (), RiChains ().run.employer.c_str (), RiChains ().run.rival.c_str () );

    game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_RI_ECON );
    shot = "accounts.bmp";
    return 500;
}

static int Stage1 ( std::string &shot, std::string &error )
{
    std::string report;
    FAILIF ( !RiEconScreenSelfTest ( report ), "accounts screen: %s", report.c_str () );
    RiEconScreenShowFront ( 0 );
    shot = "accounts-front.bmp";
    return 500;
}

static int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) return Stage0 ( shot, error );
    if ( stage == 1 ) return Stage1 ( shot, error );
    RiEconScreenShowFront ( -1 );
    game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
    return 0;
}

static bool AfterLoad ( std::string &error )
{
#define NEED(c, ...) do { if ( !( c ) ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return false; } } while (0)
    NEED ( RiEconPlan () == 2 && RiEconUplinks () == 1 && RiEconBills ().degraded == 1, "line plan lost across save/load" );
    NEED ( RiFixer ().introduced && RiFixer ().jobsDone == 1 && RiFixer ().HasJob (), "fixer relationship lost across save/load" );
    NEED ( RiEconFindPlayerMission ( RiFixer ().jobDesc, RiFixer ().jobEmployer ), "the fixer's open job is not in the list after load" );
    NEED ( RiFronts ().fronts.size () == 2 && RiFronts ().fronts [1].shell && RiFronts ().fronts [1].launderedTotal == 30000, "fronts lost across save/load" );
    NEED ( RiTradingGet ().riskFn && RiTradingGet ().riskFn ( RiFronts ().fronts [0].company.c_str () ) > 1.0, "regulator hook lost after load" );
    NEED ( RiChains ().run.state == RI_CHAIN_RUNNING && RiChains ().run.stage == 1, "chain progress lost across save/load" );

    // Play the chain to its end and take the rival's counter-offer.
    const RiEmployerChainDef *d = RiEconGetTuning ().FindChain ( "glasshouse" );
    NEED ( d != NULL, "glasshouse missing" );
    for ( int guard = 0; guard < 400 && RiChains ().run.state != RI_CHAIN_IDLE; ++guard ) {
        RiChainRun &r = RiChains ().run;
        if ( r.state == RI_CHAIN_CHOICE ) {
            Mission *x = RiEconFindPlayerMission ( r.rivalDesc, r.rivalEmployer );
            NEED ( x, "counter-offer not in the list" );
            CompleteMission ( x );
        }
        else if ( !r.missionDesc.empty () && r.pendingStage == 0 ) {
            Mission *s = RiEconFindPlayerMission ( r.missionDesc, r.missionEmployer );
            NEED ( s, "stage %d not in the list", r.stage + 1 );
            if ( r.stage + 1 == (int) d->stages.size () ) { NEED ( r.state == RI_CHAIN_CHOICE, "no counter-offer with the last stage" ); continue; }
            CompleteMission ( s );
        }
        RiChainsUpdate ();
    }
    const std::vector<std::string> &out = RiChains ().outcomes;
    NEED ( !out.empty () && out.back () == "glasshouse:rival", "the chain did not end with the rival (%s)", out.empty () ? "nothing" : out.back ().c_str () );
    NEED ( RiChains ().run.state == RI_CHAIN_IDLE && RiChains ().done.size () == 1, "chain not finished cleanly" );
    RiSmokeLog ( "economy: after load all four blocks intact; glasshouse played to the end: %s", out.back ().c_str () );
    return true;
#undef NEED
}

static const RiSmokeMode kMode = { "economy", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );
