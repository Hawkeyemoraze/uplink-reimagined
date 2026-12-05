// ReImagined (Batch 4): the economy part of the pacing smoke (market_pacing.cpp). Runs beside the
// no-player market world without touching the player's money:
//
//   * two virtual mid-game agents with the same contract income and power bill, one without the
//     new sinks and one with a business line and two listed fronts bought in week 0; their credit
//     stockpile (and the fronts' value) is printed weekly from the live market;
//   * the weekly cost of every line plan / uplink combination as a share of mid and late income;
//   * every fixer offer at every tier generated against a real board contract, net pay compared
//     with the board rate.
//
// It fails when the sinks are invisible at mid wealth, punishing (the mid agent stops saving), or
// when a fixer offer pays more than the cap over the board.

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/mission.h"

#include "reimagined/economy/econ_game.h"
#include "reimagined/market/market.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"

#include "mmgr.h"

struct PacingFront { std::string company; int shares; double paidIn; long long income; };

static long long g_off, g_on, g_startCash;
static std::vector<PacingFront> g_pf;
static int g_weeks;
static long long g_lineCost;
static long long g_upkeepWeeks;      // weeks in which a front cost money

static void Line ( std::vector<std::string> &lines, const char *format, ... )
{
    char b [512];
    va_list args;
    va_start ( args, format );
    vsnprintf ( b, sizeof ( b ), format, args );
    va_end ( args );
    lines.push_back ( b );
}

static double Avg30 ( const RiMktCompany &c )
{
    size_t n = c.daily.size ();
    if ( n == 0 ) return c.price;
    size_t from = n > 30 ? n - 30 : 0;
    double s = 0;
    for ( size_t i = from; i < n; ++i ) s += c.daily [i];
    return s / ( n - from );
}

static double FrontsValue ()
{
    double v = 0;
    for ( size_t i = 0; i < g_pf.size (); ++i ) {
        const RiMktCompany *c = RiMarketGet ().Find ( g_pf [i].company.c_str () );
        if ( c && c->IsListed () ) v += g_pf [i].shares * c->price;
    }
    return v;
}

static std::vector<std::string> *g_lines = NULL;

void RiEconPacingBegin ( std::vector<std::string> &lines )
{
    const RiEconTuning &t = RiEconGetTuning ();
    RiMarket &m = RiMarketGet ();
    g_lines = &lines;
    g_startCash = 100000;
    g_off = g_on = g_startCash;
    g_weeks = 0;
    g_upkeepWeeks = 0;
    g_pf.clear ();
    g_lineCost = RiEconWeeklyLineCost ( t, 1, 0, 1.0 );

    // Two fronts: the first trading company and one from the middle of the list (no choice, no hindsight).
    std::vector<const RiMktCompany *> ok;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        const RiMktCompany *c = m.GetCompany ( i );
        if ( c->IsTrading () && !c->isProtected && !c->isBank ) ok.push_back ( c );
    }
    for ( size_t k = 0; k < 2 && !ok.empty (); ++k ) {
        const RiMktCompany *c = ok [k == 0 ? 0 : ok.size () / 2];
        PacingFront f;
        f.company = c->name;
        f.shares = RiFrontStakeShares ( t, c->price );
        f.paidIn = f.shares * c->price + t.fronts.setupFee;
        f.income = 0;
        g_on -= (long long) f.paidIn;
        g_pf.push_back ( f );
    }
    Line ( lines, "economy: mid agent %d a week income, %d a week power; sinks on = business line (%lld a week) + fronts in %s and %s",
           t.pacingMidIncome, t.pacingMidPower, g_lineCost, g_pf.size () > 0 ? g_pf [0].company.c_str () : "-", g_pf.size () > 1 ? g_pf [1].company.c_str () : "-" );
}

void RiEconPacingDay ( int day )
{
    if ( !g_lines || ( day + 1 ) % 7 != 0 ) return;
    const RiEconTuning &t = RiEconGetTuning ();
    ++g_weeks;
    long long base = t.pacingMidIncome - t.pacingMidPower;
    g_off += base;
    long long fronts = 0;
    for ( size_t i = 0; i < g_pf.size (); ++i ) {
        const RiMktCompany *c = RiMarketGet ().Find ( g_pf [i].company.c_str () );
        if ( !c ) continue;
        int w = RiFrontWeekly ( t, c->life, g_pf [i].shares * c->price, RiFrontHealth ( t, c->life, c->price, Avg30 ( *c ) ) );
        if ( w < 0 ) ++g_upkeepWeeks;
        g_pf [i].income += w;
        fronts += w;
    }
    g_on += base - g_lineCost + fronts;
    if ( g_weeks % 2 == 0 )
        Line ( *g_lines, "  week %2d: sinks off %lld, sinks on %lld cash + %.0f in fronts (fronts paid %+lld this week)",
               g_weeks, g_off, g_on, FrontsValue (), fronts );
}

bool RiEconPacingReport ( std::vector<std::string> &lines, std::string &error )
{
    const RiEconTuning &t = RiEconGetTuning ();
    char b [256];
    if ( !g_lines || g_weeks == 0 ) { error = "the economy pacing run never started"; return false; }
    g_lines = NULL;

    long long frontIncome = 0;
    for ( size_t i = 0; i < g_pf.size (); ++i ) frontIncome += g_pf [i].income;
    double worthOn = g_on + FrontsValue ();
    Line ( lines, "economy: after %d weeks sinks off %lld, sinks on %lld cash + %.0f fronts = %.0f; line bills %lld, front income %lld (%lld front-weeks of losses)",
           g_weeks, g_off, g_on, FrontsValue (), worthOn, g_lineCost * g_weeks, frontIncome, g_upkeepWeeks );

    // Weekly cost of each service as a share of mid and late income.
    std::string table = "economy: weekly line cost, % of mid / late income:";
    for ( size_t p = 0; p < t.plans.size (); ++p )
        for ( size_t u = 0; u < t.uplinks.size (); ++u ) {
            int c = RiEconWeeklyLineCost ( t, (int) p, (int) u, 1.0 );
            snprintf ( b, sizeof ( b ), " %s+%d %d (%.0f%%/%.0f%%)", t.plans [p].id.c_str (), (int) u, c,
                       100.0 * c / t.pacingMidIncome, 100.0 * c / t.pacingRichIncome );
            table += b;
        }
    lines.push_back ( table );

    // Visible but not punishing at mid wealth; a rich agent barely notices the best service.
    double drain = (double) g_lineCost / t.pacingMidIncome;
    int top = RiEconWeeklyLineCost ( t, (int) t.plans.size () - 1, (int) t.uplinks.size () - 1, 1.0 );
    if ( drain < 0.02 ) { snprintf ( b, sizeof ( b ), "the mid-game line bill is invisible: %.1f%% of income", drain * 100 ); error = b; return false; }
    if ( drain > 0.15 ) { snprintf ( b, sizeof ( b ), "the mid-game line bill is punishing: %.1f%% of income", drain * 100 ); error = b; return false; }
    if ( top > t.pacingRichIncome * 0.2 ) { snprintf ( b, sizeof ( b ), "the best service costs %d, over 20%% of a late-game income", top ); error = b; return false; }
    if ( g_on <= g_startCash - (long long) ( g_pf.size () ? g_pf [0].paidIn + ( g_pf.size () > 1 ? g_pf [1].paidIn : 0 ) : 0 ) ) {
        error = "with the sinks on, the mid agent stopped saving"; return false;
    }

    // Fixer offers against real board contracts.
    World *world = game->GetWorld ();
    Player *player = world->GetPlayer ();
    int keepRating = player->rating.uplinkrating;
    player->rating.uplinkrating = 10;
    double worst = 0;
    int tested = 0;
    for ( int tier = 1; tier <= (int) t.tiers.size (); ++tier )
        for ( size_t i = 0; i < t.offers.size (); ++i ) {
            const RiFixerOfferDef &o = t.offers [i];
            if ( o.tier > tier ) continue;
            std::vector<std::string> any;
            Mission *mission = NULL;
            for ( int k = 0; k < 10 && !mission; ++k ) {
                Company *emp = RiEconPickCompany ( any, NULL );
                if ( emp ) mission = RiMissionGenerateEntry ( o.entry.c_str (), emp );
            }
            if ( !mission ) continue;
            RiEconRemoveFromBBS ( mission );
            int board = mission->payment;
            RiMissionScalePayment ( mission, RiFixerNetPay ( t, tier, o, 0 ) );
            double ratio = board > 0 ? (double) mission->payment / board : 0;
            if ( ratio > worst ) worst = ratio;
            ++tested;
            delete mission;
        }
    player->rating.uplinkrating = keepRating;
    Line ( lines, "economy: fixer offers tested %d, best net pay %.2fx the board rate (cap %.2fx)", tested, worst, t.payCap );
    if ( tested == 0 ) { error = "no fixer offer could be generated"; return false; }
    if ( worst > t.payCap + 0.05 ) { snprintf ( b, sizeof ( b ), "a fixer offer pays %.2fx the board", worst ); error = b; return false; }
    return true;
}
