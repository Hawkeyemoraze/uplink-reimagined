// ReImagined (Batch 4): economy in the game: tuning, the hourly step, line plans and their
// bills, and the effect getters other features call. See econ_game.h.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "world/world.h"
#include "world/date.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/market/market.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy

#include "reimagined/core/hooks.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/notifyschedule.h"
#include "reimagined/core/saveext.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/economy/econ_ids.h"
#include "reimagined/localization/localization.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

#define WEEK_HOURS 168

// ---- tuning -------------------------------------------------------------------------------------

static RiEconTuning g_tuning;
static bool         g_loaded = false;

static void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    size_t before = g_tuning.warnings.size ();
    RiEconTuningMerge ( g_tuning, root, source );
    for ( size_t i = before; i < g_tuning.warnings.size (); ++i ) printf ( "DATA : %s\n", g_tuning.warnings [i].c_str () );
}

void RiEconReloadTuning ()
{
    RiEconTuningDefaults ( g_tuning );
    RiForEachDataFile ( "data/economy/", DataFileFn, NULL );
    g_loaded = true;
}

std::string RiEconTr ( const std::string &key, const std::string &english )
{
    return UT ( ( "reimagined.econ." + key ).c_str (), english.c_str () );
}

std::string RiEconPlanName ( const RiLinePlan &lp ) { return RiEconTr ( "plan." + lp.id, lp.name ); }

const RiEconTuning &RiEconGetTuning ()
{
    if ( !g_loaded ) RiEconReloadTuning ();
    return g_tuning;
}

// ---- helpers ------------------------------------------------------------------------------------

bool RiEconGameUp ()
{
    return game && game->IsRunning () && game->GetWorld () && game->GetWorld ()->GetPlayer ();
}

int64_t RiEconHourNow ()
{
    if ( !game || !game->GetWorld () ) return 0;
    Date &d = game->GetWorld ()->date;
    int64_t days = ( (int64_t) d.GetYear () * 12 + ( d.GetMonth () - 1 ) ) * 30 + ( d.GetDay () - 1 );
    return days * 24 + d.GetHour ();
}

int RiEconPlayerRating ()
{
    if ( !RiEconGameUp () ) return 0;
    int r = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    return r < 0 ? 0 : r;
}

int RiEconPlayerBalance ()
{
    return RiEconGameUp () ? game->GetWorld ()->GetPlayer ()->GetBalance () : 0;
}

void RiEconMail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( !RiEconGameUp () ) return;
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

std::string RiEconMoney ( long long c )
{
    char raw [32], out [48];
    snprintf ( raw, sizeof ( raw ), "%lld", c < 0 ? -c : c );
    int len = (int) strlen ( raw ), o = 0;
    if ( c < 0 ) out [o++] = '-';
    for ( int i = 0; i < len; ++i ) {
        if ( i > 0 && ( len - i ) % 3 == 0 ) out [o++] = ',';
        out [o++] = raw [i];
    }
    out [o++] = 'c';
    out [o] = '\0';
    return out;
}

std::string RiEconDateIn ( int64_t hours )
{
    if ( !game || !game->GetWorld () ) return "";
    Date d;
    d.SetDate ( &game->GetWorld ()->date );
    if ( hours > 0 ) d.AdvanceHour ( (int) hours );
    return d.GetShortString ();
}

Company *RiEconPickCompany ( const std::vector<std::string> &sectors, const char *exclude, bool shady )
{
    if ( !RiEconGameUp () ) return NULL;
    RiMarket &m = RiMarketGet ();
    std::vector<std::string> best, ok;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        const RiMktCompany *c = m.GetCompany ( i );
        if ( !c->IsTrading () || c->isProtected || ( exclude && c->name == exclude ) ) continue;
        if ( !game->GetWorld ()->GetCompany ( (char *) c->name.c_str () ) ) continue;
        ok.push_back ( c->name );
        bool sectorOk = sectors.empty ();
        for ( size_t k = 0; k < sectors.size () && !sectorOk; ++k ) sectorOk = sectors [k] == RiMarket::SectorName ( c->sector );
        bool shadyOk = !shady || c->life == RI_LIFE_RUTHLESS || c->life == RI_LIFE_INVESTIGATED || c->life == RI_LIFE_DISTRESSED;
        if ( sectorOk && shadyOk ) best.push_back ( c->name );
    }
    if ( best.empty () && shady ) {         // nobody shady right now: any company of the sector will do
        for ( size_t i = 0; i < ok.size (); ++i ) {
            const RiMktCompany *c = m.Find ( ok [i].c_str () );
            for ( size_t k = 0; c && k < sectors.size (); ++k ) if ( sectors [k] == RiMarket::SectorName ( c->sector ) ) { best.push_back ( ok [i] ); break; }
        }
    }
    const std::vector<std::string> &from = best.empty () ? ok : best;
    if ( from.empty () ) return NULL;
    return game->GetWorld ()->GetCompany ( (char *) from [NumberGenerator::RandomNumber ( (int) from.size () )].c_str () );
}

Computer *RiEconCompanyComputer ( const char *company, int mask )
{
    if ( !RiEconGameUp () || !company || !mask ) return NULL;
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    std::vector<Computer *> hits;
    for ( int i = 0; i < all->Size (); ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Computer *c = all->GetData ( i );
        if ( c && c->isrunning && ( c->TYPE & mask ) && strcmp ( c->companyname, company ) == 0 ) hits.push_back ( c );
    }
    delete all;
    return hits.empty () ? NULL : hits [NumberGenerator::RandomNumber ( (int) hits.size () )];
}

Mission *RiEconFindPlayerMission ( const std::string &desc, const std::string &employer )
{
    if ( !RiEconGameUp () || desc.empty () ) return NULL;
    LList <Mission *> &l = game->GetWorld ()->GetPlayer ()->missions;
    for ( int i = 0; i < l.Size (); ++i ) {
        Mission *m = l.GetData ( i );
        if ( m && desc == m->description && employer == m->employer ) return m;
    }
    return NULL;
}

bool RiEconPlayerHasProgram ( const std::string &name )
{
    if ( !RiEconGameUp () || name.empty () ) return true;
    DataBank &db = game->GetWorld ()->GetPlayer ()->gateway.databank;
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && strncmp ( d->title, name.c_str (), name.size () ) == 0 ) return true;
    }
    return false;
}

void RiEconRemoveFromBBS ( Mission *m )
{
    CompanyUplink *cu = game && game->GetWorld () ? (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" ) : NULL;
    if ( !cu || !m ) return;
    for ( int i = 0; i < cu->missions.Size (); ++i ) if ( cu->missions.GetData ( i ) == m ) { cu->missions.RemoveData ( i ); return; }
}

// ---- 4.1 line plans -----------------------------------------------------------------------------

static RiEconBillState g_bills;

RiEconBillState &RiEconBills () { return g_bills; }
int RiEconPlan ()    { return RiEconClampPlan ( RiEconGetTuning (), g_bills.plan ); }
int RiEconUplinks () { return RiEconClampUplinks ( RiEconGetTuning (), g_bills.uplinks ); }

// ReImagined: owner pick 6B, line bills grow with the agent's Uplink rating (+15% a grade, at most x3).
double RiEconBillGrowth ()
{
    double grow = 1.0;
    Player *p = game && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL;
    if ( p ) { grow = 1.0 + 0.15 * p->rating.uplinkrating; if ( grow > 3.0 ) grow = 3.0; }
    return grow;
}

static double BillKnob () { return RiDiff ( "econ_bills" ) * RiEconBillGrowth (); }

int RiEconWeeklyCostNow ()
{
    return RiEconWeeklyLineCost ( RiEconGetTuning (), g_bills.plan, g_bills.uplinks, BillKnob () );
}

static const char *BillFrom () { return "internal@Uplink.net"; }

bool RiEconSetService ( int plan, int uplinks, std::string *message )
{
    const RiEconTuning &t = RiEconGetTuning ();
    plan = RiEconClampPlan ( t, plan );
    uplinks = RiEconClampUplinks ( t, uplinks );
    if ( plan == g_bills.plan && uplinks == g_bills.uplinks ) return true;
    // An upgrade first settles unpaid bills, so letting a bill bounce is never a free upgrade.
    bool upgrade = RiEconWeeklyLineCost ( t, plan, uplinks, 1.0 ) > RiEconWeeklyLineCost ( t, g_bills.plan, g_bills.uplinks, 1.0 );
    if ( upgrade && g_bills.arrears > 0 ) {
        Player *player = RiEconGameUp () ? game->GetWorld ()->GetPlayer () : NULL;
        if ( !player || player->GetBalance () < g_bills.arrears ) {
            if ( message ) {
                char b [256];
                UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.service_arrears", "Pay your unpaid line bills of {1} before upgrading." ),
                           RiEconMoney ( g_bills.arrears ).c_str () );
                *message = b;
            }
            return false;
        }
        player->ChangeBalance ( -g_bills.arrears, (char *) UT ( "reimagined.econ.arrears_paid", "Unpaid Uplink line bills" ) );
        g_bills.paidTotal += g_bills.arrears;
        RiStatAdd ( "econ.bills_paid", g_bills.arrears );
        g_bills.arrears = 0;
    }
    g_bills.plan = plan;
    g_bills.uplinks = uplinks;
    if ( plan > g_bills.weekPlan ) g_bills.weekPlan = plan;
    if ( uplinks > g_bills.weekUplinks ) g_bills.weekUplinks = uplinks;
    if ( RiEconGameUp () && g_bills.nextBillHour == 0 ) g_bills.nextBillHour = RiEconHourNow () + WEEK_HOURS;
    if ( message ) {
        char b [256];
        UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.service_set", "{1} with {2} redundant uplink(s): {3} a week from the next bill." ),
                   t.plans.empty () ? "" : RiEconPlanName ( t.plans [plan] ).c_str (), UtArg ( uplinks ), RiEconMoney ( RiEconWeeklyCostNow () ).c_str () );
        *message = b;
    }
    RiStatAdd ( "econ.service_changes" );
    return true;
}

void RiEconBillsStep ( int64_t hour )
{
    if ( !RiEconGameUp () ) return;
    const RiEconTuning &t = RiEconGetTuning ();
    Player *player = game->GetWorld ()->GetPlayer ();

    // A bill in the post is collected on its due date. If the account cannot cover it, the
    // service drops a step instead (never below the standard line: the gateway keeps working).
    if ( g_bills.billAmount > 0 && hour >= g_bills.billDueHour ) {
        int amount = g_bills.billAmount;
        g_bills.billAmount = 0;
        if ( player->GetBalance () >= amount ) {
            player->ChangeBalance ( -amount, (char *) UT ( "reimagined.econ.bill_paid", "Uplink line and uplink rental" ) );
            RiWorldEconPlayerSpent ( RI_ECO_SINK_BILL, amount, NULL, RI_SECTOR_TECH );     // ReImagined: living economy
            g_bills.lastBill = amount;
            g_bills.paidTotal += amount;
            RiStatAdd ( "econ.bills_paid", amount );
        }
        else {
            int oldPlan = g_bills.plan, oldUp = g_bills.uplinks;
            RiEconDegrade ( t, g_bills.plan, g_bills.uplinks );
            g_bills.weekPlan = g_bills.plan;
            g_bills.weekUplinks = g_bills.uplinks;
            ++g_bills.degraded;
            g_bills.arrears += amount;
            RiStatAdd ( "econ.bills_unpaid" );
            char b [600];
            UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.mail_cut_body",
                "Your account could not cover the line bill of {1}, so your service has been reduced.\n\n"
                "Before: {2}, {3} redundant uplink(s).\nNow: {4}, {5} redundant uplink(s).\n\n"
                "Your gateway keeps its standard line in any case. The unpaid amount is settled when you next raise the service on the Accounts screen." ),
                RiEconMoney ( amount ).c_str (), RiEconPlanName ( t.plans [oldPlan] ).c_str (), UtArg ( oldUp ),
                RiEconPlanName ( t.plans [g_bills.plan] ).c_str (), UtArg ( g_bills.uplinks ) );
            RiEconMail ( BillFrom (), UT ( "reimagined.econ.mail_cut_subject", "Line bill unpaid: service reduced" ), b );
        }
    }

    if ( g_bills.nextBillHour == 0 ) { g_bills.nextBillHour = hour + WEEK_HOURS; return; }
    if ( hour < g_bills.nextBillHour ) return;
    g_bills.nextBillHour += WEEK_HOURS;
    if ( g_bills.nextBillHour <= hour ) g_bills.nextBillHour = hour + WEEK_HOURS;      // a long jump: no back bills

    int billedPlan = g_bills.weekPlan > g_bills.plan ? g_bills.weekPlan : g_bills.plan;
    int billedUp = g_bills.weekUplinks > g_bills.uplinks ? g_bills.weekUplinks : g_bills.uplinks;
    int cost = RiEconWeeklyLineCost ( t, billedPlan, billedUp, BillKnob () );
    g_bills.weekPlan = g_bills.plan;
    g_bills.weekUplinks = g_bills.uplinks;
    if ( cost <= 0 || g_bills.billAmount > 0 ) return;
    g_bills.billAmount = cost;
    g_bills.billDueHour = hour + t.dueDays * 24;
    char b [600];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.mail_bill_body",
        "Line rental for the past week: {1}.\n\n"
        "Service: {2}, {3} redundant uplink(s).\n"
        "It will be taken from your account on {4}. If the account cannot cover it then, your service is reduced by one step.\n\n"
        "Change your service on the Accounts screen." ),
        RiEconMoney ( cost ).c_str (), RiEconPlanName ( t.plans [RiEconClampPlan ( t, billedPlan )] ).c_str (), UtArg ( RiEconClampUplinks ( t, billedUp ) ),
        RiEconDateIn ( t.dueDays * 24 ).c_str () );
    RiEconMail ( BillFrom (), UT ( "reimagined.econ.mail_bill_subject", "Your weekly line bill" ), b );
}

double RiEconCopyFactorNow ()
{
    if ( !RiEconGameUp () ) return 1.0;
    return RiEconCopyFactor ( RiEconGetTuning (), g_bills.plan );
}

double RiEconFloodFactorNow ( double floodFactor )
{
    if ( !RiEconGameUp () ) return floodFactor;
    return RiEconFloodFactor ( RiEconGetTuning (), g_bills.plan, g_bills.uplinks, floodFactor );
}

double RiEconLatencyFactorNow ()
{
    if ( !RiEconGameUp () ) return 1.0;
    return RiEconLatencyFactor ( RiEconGetTuning (), g_bills.plan );
}

double RiEconRerouteFactorNow ()
{
    if ( !RiEconGameUp () ) return 1.0;
    return RiEconRerouteFactor ( RiEconGetTuning (), g_bills.uplinks );
}

// ---- the hourly step ----------------------------------------------------------------------------

void RiEconHourly ()
{
    if ( !RiEconGameUp () ) return;
    int64_t hour = RiEconHourNow ();
    RiEconBillsStep ( hour );
    RiFrontsStep ( hour );
    RiFixerStep ( hour );
    RiChainsStep ( hour );
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_ECON_HOURLY, "Economy (bills, fronts, fixer, chains)", RiEconHourly, 60 );

// Chain stages are issued outside the mail loop, as B6 does: a light tick, a few times a second.
static void EconTick ()
{
    static int frames = 0;
    if ( ++frames < 15 ) return;
    frames = 0;
    if ( RiEconGameUp () ) RiChainsUpdate ();
}
RI_REGISTER_TICK ( EconTick );

// ---- save block "ECON.bills" ----------------------------------------------------------------------

static void Bills_Save ( FILE *f ) { g_bills.Save ( f ); }
static bool Bills_Load ( FILE *f, int version ) { return g_bills.Load ( f, version ); }
static void Bills_Reset () { g_bills.Clear (); RiNotifyRequestEnsure (); }
static bool Bills_ShouldSave () { return g_bills.plan || g_bills.uplinks || g_bills.nextBillHour || g_bills.billAmount || g_bills.paidTotal || g_bills.degraded; }
static RiSaveExtRegistrar g_billsReg ( "ECON.bills", RI_ECON_STATE_VERSION, Bills_Save, Bills_Load, Bills_Reset, Bills_ShouldSave );
