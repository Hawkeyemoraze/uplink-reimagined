// ReImagined (Batch 4): front companies. A controlling stake in a listed company (bought from
// the Stock screen's trade page) or a shell company set up from the Accounts screen. Fronts pay
// a modest weekly income scaled by the company's health on the live market, can be a liability
// when the company is in trouble, and launder dirty money into the C8 ledger's settling batches
// for a fee. Owning a front makes the regulator look harder at your trades in it.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"

#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/saveext.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

#define WEEK_HOURS 168

static_assert ( RI_ECON_LIFE_COUNT == RI_LIFE_COUNT, "RI_ECON_LIFE_COUNT must match RI_LIFE_COUNT" );

static RiFrontsState g_fronts;

RiFrontsState &RiFronts () { return g_fronts; }

bool RiFrontOwned ( const char *company )
{
    return company && g_fronts.Find ( company ) >= 0;
}

static double FrontRisk ( const char *company )
{
    return RiFrontOwned ( company ) ? RiEconGetTuning ().fronts.regulatorRisk : 1.0;
}

static void HookRegulator () { RiTradingGet ().riskFn = FrontRisk; }

static const char *Lawyers () { return "Pell & Mercer, company formation"; }

static double Avg30 ( const RiMktCompany &c )
{
    size_t n = c.daily.size ();
    if ( n == 0 ) return c.price;
    size_t from = n > 30 ? n - 30 : 0;
    double sum = 0;
    for ( size_t i = from; i < n; ++i ) sum += c.daily [i];
    return sum / ( n - from );
}

int RiFrontStakeCost ( const char *company, int *shares )
{
    const RiEconTuning &t = RiEconGetTuning ();
    const RiMktCompany *c = company ? RiMarketGet ().Find ( company ) : NULL;
    if ( !c || !c->IsTrading () ) return -1;
    int price = (int) ( c->price + 0.5 );
    if ( price < 1 ) price = 1;
    int need = RiFrontStakeShares ( t, price );
    int owned = RiTradeSharesOwned ( company );
    int missing = need > owned ? need - owned : 0;
    if ( shares ) *shares = need;
    return missing * price + t.fronts.setupFee;
}

bool RiFrontBuyStake ( const char *company, std::string *message )
{
    const RiEconTuning &t = RiEconGetTuning ();
    std::string dummy;
    std::string &msg = message ? *message : dummy;
    if ( !RiEconGameUp () || !company ) return false;
    if ( RiFrontOwned ( company ) ) { msg = UT ( "reimagined.econ.front_have", "It is already your front." ); return false; }
    if ( (int) g_fronts.fronts.size () >= t.fronts.maxFronts ) { msg = UT ( "reimagined.econ.front_max", "You run as many fronts as you can hide." ); return false; }
    int need = 0;
    int cost = RiFrontStakeCost ( company, &need );
    if ( cost < 0 ) { msg = UT ( "reimagined.econ.front_notrading", "Its shares cannot be traded now." ); return false; }
    if ( RiEconPlayerBalance () < cost ) { msg = UT ( "reimagined.econ.front_nomoney", "You cannot afford the stake and the paperwork." ); return false; }
    int owned = RiTradeSharesOwned ( company );
    if ( need > owned ) {
        int r = RiTradeShares ( company, need - owned );
        if ( r != RI_TRADE_OK ) { msg = RiTradeResultText ( r ); return false; }
    }
    game->GetWorld ()->GetPlayer ()->ChangeBalance ( -t.fronts.setupFee, (char *) UT ( "reimagined.econ.front_fee", "Company formation fees" ) );
    RiFront f;
    f.company = company;
    f.stakeShares = need;
    f.boughtHour = RiEconHourNow ();
    g_fronts.fronts.push_back ( f );
    if ( g_fronts.nextPayHour == 0 ) g_fronts.nextPayHour = RiEconHourNow () + WEEK_HOURS;
    char b [300];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.front_bought", "{1} is now your front ({2} shares). Income arrives weekly." ), company, UtArg ( need ) );
    msg = b;
    RiStatAdd ( "econ.fronts_bought" );
    return true;
}

bool RiFrontCreateShell ( std::string *message )
{
    const RiEconTuning &t = RiEconGetTuning ();
    std::string dummy;
    std::string &msg = message ? *message : dummy;
    if ( !RiEconGameUp () ) return false;
    if ( (int) g_fronts.fronts.size () >= t.fronts.maxFronts ) { msg = UT ( "reimagined.econ.front_max", "You run as many fronts as you can hide." ); return false; }
    if ( RiEconPlayerBalance () < t.fronts.shellCost ) { msg = UT ( "reimagined.econ.shell_nomoney", "You cannot afford to set up a shell company." ); return false; }
    std::string name;
    for ( size_t i = 0; i < t.fronts.shellNames.size () && name.empty (); ++i )
        if ( g_fronts.Find ( t.fronts.shellNames [i] ) < 0 ) name = t.fronts.shellNames [i];
    if ( name.empty () ) { char b [64]; snprintf ( b, sizeof ( b ), "Holding %d Ltd", (int) g_fronts.fronts.size () + 1 ); name = b; }
    game->GetWorld ()->GetPlayer ()->ChangeBalance ( -t.fronts.shellCost, (char *) UT ( "reimagined.econ.shell_fee", "Shell company formation" ) );
    RiFront f;
    f.company = name;
    f.shell = true;
    f.boughtHour = RiEconHourNow ();
    g_fronts.fronts.push_back ( f );
    if ( g_fronts.nextPayHour == 0 ) g_fronts.nextPayHour = RiEconHourNow () + WEEK_HOURS;
    char b [300];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.shell_made", "{1} is registered. It books {2} a week and launders up to {3} a day." ),
               name.c_str (), RiEconMoney ( t.fronts.shellWeekly ).c_str (), RiEconMoney ( t.fronts.shellLaunderDailyCap ).c_str () );
    msg = b;
    RiStatAdd ( "econ.shells_made" );
    return true;
}

bool RiFrontGiveUp ( int index, std::string *message )
{
    if ( index < 0 || index >= (int) g_fronts.fronts.size () ) return false;
    std::string name = g_fronts.fronts [index].company;
    bool shell = g_fronts.fronts [index].shell;
    g_fronts.fronts.erase ( g_fronts.fronts.begin () + index );
    if ( message ) {
        char b [300];
        if ( shell ) UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.shell_closed", "{1} is wound up." ), name.c_str () );
        else         UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.front_dropped", "{1} is no longer your front. You keep the shares." ), name.c_str () );
        *message = b;
    }
    return true;
}

int RiFrontWeeklyNow ( int index, double *health )
{
    const RiEconTuning &t = RiEconGetTuning ();
    if ( health ) *health = 0;
    if ( index < 0 || index >= (int) g_fronts.fronts.size () ) return 0;
    const RiFront &f = g_fronts.fronts [index];
    if ( f.shell ) { if ( health ) *health = 1.0; return t.fronts.shellWeekly; }
    const RiMktCompany *c = RiMarketGet ().Find ( f.company.c_str () );
    if ( !c ) return 0;
    double h = RiFrontHealth ( t, c->life, c->price, Avg30 ( *c ) );
    if ( health ) *health = h;
    int held = RiEconGameUp () ? RiTradeSharesOwned ( f.company.c_str () ) : f.stakeShares;
    int counted = held < f.stakeShares ? held : f.stakeShares;
    return RiFrontWeekly ( t, c->life, (double) counted * c->price, h );
}

long long RiFrontLaunder ( int index, long long want, std::string *message )
{
    const RiEconTuning &t = RiEconGetTuning ();
    std::string dummy;
    std::string &msg = message ? *message : dummy;
    if ( !RiEconGameUp () || index < 0 || index >= (int) g_fronts.fronts.size () ) return 0;
    RiFront &f = g_fronts.fronts [index];
    const RiMktCompany *c = f.shell ? NULL : RiMarketGet ().Find ( f.company.c_str () );
    if ( !f.shell && ( !c || RiFrontLaunderBlocked ( c->life ) ) ) {
        msg = UT ( "reimagined.econ.launder_blocked", "Its books are frozen. Nothing goes through it now." );
        return 0;
    }
    RiDirtyLedger &l = RiDirtyGetLedger ();
    RiDirtyClampToBalance ( l, RiEconPlayerBalance () );
    if ( l.dirty <= 0 ) { msg = UT ( "reimagined.econ.launder_nothing", "You have no dirty money." ); return 0; }
    int64_t hour = RiEconHourNow ();
    if ( f.launderDay != hour / 24 ) { f.launderDay = hour / 24; f.launderedToday = 0; }
    long long amount = RiFrontLaunderAllowance ( t, f.shell, f.launderedToday, want < l.dirty ? want : l.dirty );
    if ( amount <= 0 ) { msg = UT ( "reimagined.econ.launder_cap", "That's all its books can take today." ); return 0; }
    long long fee = RiFrontLaunderFee ( t, f.shell, amount );
    if ( fee > RiEconPlayerBalance () ) { msg = UT ( "reimagined.econ.launder_nofee", "You cannot cover the fee." ); return 0; }

    // Same pipeline as the tumbler: the money leaves the dirty pile and settles later.
    l.dirty -= amount;
    RiDirtyBatch batch;
    batch.amount = amount;
    batch.settleHour = RiC8HourNow () + t.fronts.launderSettleHours;
    l.pending.push_back ( batch );
    f.launderedToday += amount;
    f.launderedTotal += amount;
    game->GetWorld ()->GetPlayer ()->ChangeBalance ( (int) -fee, (char *) UT ( "reimagined.econ.launder_fee", "Front company invoicing" ) );
    RiDirtyClampToBalance ( l, RiEconPlayerBalance () );
    RiStatAdd ( "econ.front_laundered", amount );
    if ( c && c->life == RI_LIFE_INVESTIGATED && t.fronts.investigatedHeat > 0 ) RiHeatAdd ( "feds", t.fronts.investigatedHeat, "front under investigation" );

    char b [300];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.launder_done", "{1} invoiced through {2} (fee {3}); clean in {4} hours." ),
               RiEconMoney ( amount ).c_str (), f.company.c_str (), RiEconMoney ( fee ).c_str (), UtArg ( t.fronts.launderSettleHours ) );
    msg = b;
    return amount;
}

void RiFrontsSettleWeek ()
{
    if ( !RiEconGameUp () || g_fronts.fronts.empty () ) return;
    const RiEconTuning &t = RiEconGetTuning ();
    Player *player = game->GetWorld ()->GetPlayer ();
    std::string statement;
    int total = 0;
    char b [400];

    for ( size_t i = 0; i < g_fronts.fronts.size (); ) {
        RiFront &f = g_fronts.fronts [i];
        if ( !f.shell ) {
            const RiMktCompany *c = RiMarketGet ().Find ( f.company.c_str () );
            int held = RiTradeSharesOwned ( f.company.c_str () );
            bool gone = !c || c->life == RI_LIFE_DEFUNCT;
            bool sold = held < (int) ( f.stakeShares * t.fronts.loseBelow + 0.5 );
            if ( gone || sold ) {
                UtFormat ( b, sizeof ( b ), gone ? UT ( "reimagined.econ.front_lost_defunct", "{1}: liquidated. The front is gone with it.\n" )
                                                 : UT ( "reimagined.econ.front_lost_sold", "{1}: you no longer hold a controlling stake. It is not your front any more.\n" ),
                           f.company.c_str () );
                statement += b;
                g_fronts.fronts.erase ( g_fronts.fronts.begin () + i );
                continue;
            }
        }
        double health = 0;
        int weekly = RiFrontWeeklyNow ( (int) i, &health );
        if ( weekly < 0 ) {
            int have = player->GetBalance ();
            if ( -weekly > have ) weekly = have > 0 ? -have : 0;
        }
        if ( weekly != 0 )
            player->ChangeBalance ( weekly, (char *) ( weekly > 0 ? UT ( "reimagined.econ.front_income", "Consultancy fees" )
                                                                  : UT ( "reimagined.econ.front_upkeep", "Front company losses" ) ) );
        f.lastWeekly = weekly;
        f.incomeTotal += weekly;
        total += weekly;
        UtFormat ( b, sizeof ( b ), weekly >= 0 ? UT ( "reimagined.econ.front_line_in", "{1}: {2}\n" ) : UT ( "reimagined.econ.front_line_out", "{1}: {2} (losses covered by you)\n" ),
                   f.company.c_str (), RiEconMoney ( weekly ).c_str () );
        statement += b;
        ++i;
    }
    RiStatAdd ( "econ.front_income", total > 0 ? total : 0 );
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.front_total", "\nTotal this week: {1}.\n" ), RiEconMoney ( total ).c_str () );
    statement += b;
    RiEconMail ( Lawyers (), UT ( "reimagined.econ.front_statement_subject", "Weekly statement: your companies" ), statement );
}

void RiFrontsStep ( int64_t hour )
{
    HookRegulator ();
    if ( g_fronts.fronts.empty () ) { g_fronts.nextPayHour = 0; return; }
    if ( g_fronts.nextPayHour == 0 ) g_fronts.nextPayHour = hour + WEEK_HOURS;
    if ( hour < g_fronts.nextPayHour ) return;
    g_fronts.nextPayHour += WEEK_HOURS;
    if ( g_fronts.nextPayHour <= hour ) g_fronts.nextPayHour = hour + WEEK_HOURS;
    RiFrontsSettleWeek ();
}

// ---- save block "ECON.fronts" -----------------------------------------------------------------------

static void Fronts_Save ( FILE *f ) { g_fronts.Save ( f ); }
static bool Fronts_Load ( FILE *f, int version ) { return g_fronts.Load ( f, version ); }
static void Fronts_Reset () { g_fronts.Clear (); HookRegulator (); }
static bool Fronts_ShouldSave () { return !g_fronts.fronts.empty (); }
static RiSaveExtRegistrar g_frontsReg ( "ECON.fronts", RI_ECON_STATE_VERSION, Fronts_Save, Fronts_Load, Fronts_Reset, Fronts_ShouldSave );
