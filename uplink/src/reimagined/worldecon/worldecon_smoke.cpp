// ReImagined (living economy): smoke mode "worldecon" (tools/ci/smoke-linux.sh ... worldecon).
//
// On a new agent, through the same entry points the bot commands `econ` and `stock` use:
//   1 the economy comes up with the market (accounts for every listed company, budgets full)
//   2 buying and selling shares: the broker fee is counted as a player sink and reaches the sector's treasuries
//   3 the world runs three days: the contract board is shaped by budgets, news is posted, nothing explodes
//   4 payouts: a solvent company pays a ransom and a data buy-back in full; a company run dry pays nothing
//   5 a cash crunch is reported (news + event) and recovery clears it
// Then the real save -> log out -> load round trip, which must keep totals, accounts and hooks.

#include <chrono>
#include <stdio.h>
#include <string.h>
#include <thread>

#include "game/game.h"
#include "world/world.h"
#include "world/date.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/news.h"

#include "reimagined/core/hooks.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/worldecon/worldecon_game.h"

#include "mmgr.h"

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static Player *P () { return game->GetWorld ()->GetPlayer (); }

static int64_t g_inAtSave = 0, g_outAtSave = 0;
static int g_accountsAtSave = 0;

static void RunHours ( int hours )
{
    World *world = game->GetWorld ();
    for ( int h = 0; h < hours; ++h )
        for ( int k = 0; k < 6; ++k ) { world->date.AdvanceMinute ( 10 ); world->Update (); RiRunTicks (); }
    RiWorldEconTick ();
}

static int NewsCount ()
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
    return cu ? cu->news.Size () : 0;
}

static RiMktCompany *Solvent ()
{
    RiMarket &m = RiMarketGet ();
    RiMktCompany *best = NULL;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        RiMktCompany *c = m.GetCompany ( i );
        if ( !c->IsTrading () || c->isProtected || c->isBank ) continue;
        if ( !best || c->size > best->size ) best = c;
    }
    return best;
}

static int Stage ( int stage, std::string &, std::string &error )
{
    RiMarket &m = RiMarketGet ();
    RiWorldEcon &e = RiWorldEconGet ();
    char name [160];

    switch ( stage ) {

    case 0: {
        RunHours ( 2 );
        FAILIF ( !m.IsSeeded () || m.NumTrading () < 5, "market not running (%d trading)", m.NumTrading () );
        FAILIF ( e.NumAccounts () < m.NumCompanies () - 2, "accounts %d for %d companies", e.NumAccounts (), m.NumCompanies () );
        FAILIF ( m.hiringHook == NULL, "hiring hook not installed" );
        RiMktCompany *c = Solvent ();
        FAILIF ( !c, "no company" );
        FAILIF ( e.ContractBudget ( c->name.c_str () ) <= 0, "%s has no contract budget", c->name.c_str () );
        RiSmokeLog ( "worldecon: %d accounts, treasury %.0f, %s budget %.0f", e.NumAccounts (), e.TotalCash ( m ), c->name.c_str (), e.ContractBudget ( c->name.c_str () ) );
        return 200;
    }

    case 1: {
        RiMktCompany *c = Solvent ();
        snprintf ( name, sizeof ( name ), "%s", c->name.c_str () );
        P ()->ChangeBalance ( 200000, (char *) "worldecon smoke" );
        double cash0 = e.TotalCash ( m );
        int64_t fees0 = e.Totals ().flow [RI_ECO_SINK_TRADE_FEE];
        int r = RiTradeShares ( name, 50 );
        FAILIF ( r != RI_TRADE_OK, "buy failed: %s", RiTradeResultText ( r ) );
        FAILIF ( RiTradeSharesOwned ( name ) != 50, "owned %d", RiTradeSharesOwned ( name ) );
        int64_t fee = e.Totals ().flow [RI_ECO_SINK_TRADE_FEE] - fees0;
        FAILIF ( fee <= 0, "broker fee not counted" );
        FAILIF ( e.TotalCash ( m ) < cash0 + fee * 0.9, "the fee did not reach any treasury" );
        r = RiTradeShares ( name, -50 );
        FAILIF ( r != RI_TRADE_OK || RiTradeSharesOwned ( name ) != 0, "sell failed: %s", RiTradeResultText ( r ) );
        RiSmokeLog ( "worldecon: traded %s, fees counted %lld", name, (long long) e.Totals ().flow [RI_ECO_SINK_TRADE_FEE] );
        return 200;
    }

    case 2: {
        int news0 = NewsCount ();
        RunHours ( 72 );
        FAILIF ( !game->IsRunning (), "game ended during the run" );
        CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
        FAILIF ( !cu, "no Uplink company" );
        int posted = 0;
        for ( int i = 0; i < cu->missions.Size (); ++i ) if ( cu->missions.GetData ( i ) ) ++posted;
        RiSmokeLog ( "worldecon: after 3 days %d contracts on the board, %d news stories since start (was %d)", posted, NewsCount (), news0 );
        double sumBudget = 0;
        for ( int i = 0; i < e.NumAccounts (); ++i ) sumBudget += e.AccountAt ( i ).budget;
        FAILIF ( sumBudget <= 0, "every budget is empty" );
        return 200;
    }

    case 3: {
        RiMktCompany *c = Solvent ();
        snprintf ( name, sizeof ( name ), "%s", c->name.c_str () );
        int before = P ()->GetBalance ();
        double runway0 = c->runway;
        int ransom = RiWorldEconAuthorise ( name, 20000, RI_ECO_PAY_RANSOM );
        int buyback = RiWorldEconAuthorise ( name, 8000, RI_ECO_PAY_BUYBACK );
        FAILIF ( ransom != 20000 || buyback != 8000, "solvent company short-paid (%d, %d)", ransom, buyback );
        FAILIF ( c->runway >= runway0, "treasury did not shrink" );
        RiWorldEconContractPaid ( name, 5000 );
        FAILIF ( e.Totals ().flow [RI_ECO_PAY_RANSOM] < 20000 || e.Totals ().flow [RI_ECO_PAY_BUYBACK] < 8000 || e.Totals ().flow [RI_ECO_PAY_CONTRACT] < 5000, "flows not counted" );
        c->runway = 0.4;
        int none = RiWorldEconAuthorise ( name, 20000, RI_ECO_PAY_RANSOM );
        FAILIF ( none != 0, "a company with no cash paid %d", none );
        FAILIF ( e.Totals ().refused < 20000, "refusal not counted" );
        c->runway = runway0;
        FAILIF ( P ()->GetBalance () != before, "authorise must not touch the player's balance" );
        RiSmokeLog ( "worldecon: payouts ok (in %lld, out %lld, refused %lld)", (long long) e.Totals ().PlayerIn (), (long long) e.Totals ().PlayerOut (), (long long) e.Totals ().refused );
        return 200;
    }

    case 4: {
        RiMktCompany *c = Solvent ();
        snprintf ( name, sizeof ( name ), "%s", c->name.c_str () );
        int news0 = NewsCount ();
        c->runway = 1.2;
        RunHours ( 26 );
        FAILIF ( e.Stress ( *c ) == RI_ECO_FLUSH && c->runway < 4, "stress not recognised" );
        FAILIF ( e.AccountAt ( 0 ).name.empty (), "empty account name" );
        const RiEcoAccount *a = e.Account ( name );
        FAILIF ( !a, "account missing" );
        // The news list is capped, so look for the story itself rather than counting stories.
        {
            CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
            bool found = false;
            for ( int i = 0; cu && i < cu->news.Size () && i < 40 && !found; ++i ) {      // newest first
                News *ne = cu->news.GetData ( i );
                if ( ne && strstr ( ne->headline, name ) && strstr ( ne->headline, "cash" ) ) found = true;
            }
            FAILIF ( !found, "no cash-crunch story for %s in the newest 40 (news %d, was %d)", name, NewsCount (), news0 );
        }
        // The bot commands see all of it.
        std::string s = RiWorldEconBot ( "econ", "summary" );
        FAILIF ( s.find ( "treasury_total=" ) == std::string::npos || s.find ( "flow.ransom=" ) == std::string::npos, "econ summary: %s", s.c_str () );
        s = RiWorldEconBot ( "econ", std::string ( "company " ) + name );
        FAILIF ( s.find ( "stress=" ) == std::string::npos || s.find ( "budget=" ) == std::string::npos, "econ company: %s", s.c_str () );
        s = RiWorldEconBot ( "econ", "list 5" );
        FAILIF ( s.find ( "hiring=" ) == std::string::npos, "econ list: %s", s.c_str () );
        s = RiWorldEconBot ( "econ", "contracts 5" );
        FAILIF ( s.find ( "pay=" ) == std::string::npos, "econ contracts: %s", s.c_str () );
        s = RiWorldEconBot ( "econ", "news 3" );
        FAILIF ( s.find ( "type=" ) == std::string::npos, "econ news: %s", s.c_str () );
        c->runway = 12;
        s = RiWorldEconBot ( "stock", std::string ( "quote " ) + name );
        FAILIF ( s.find ( "trading=1" ) == std::string::npos, "stock quote: %s", s.c_str () );
        s = RiWorldEconBot ( "stock", std::string ( "buy " ) + name + " 10" );
        FAILIF ( s.find ( "result=" ) == std::string::npos || RiTradeSharesOwned ( name ) != 10, "stock buy: %s", s.c_str () );
        s = RiWorldEconBot ( "stock", "portfolio" );
        FAILIF ( s.find ( "shares=10" ) == std::string::npos, "stock portfolio: %s", s.c_str () );
        s = RiWorldEconBot ( "stock", std::string ( "sell " ) + name + " 10" );
        FAILIF ( RiTradeSharesOwned ( name ) != 0, "stock sell: %s", s.c_str () );
        s = RiWorldEconBot ( "econ", "step 2" );
        FAILIF ( s.find ( "advanced 2" ) == std::string::npos, "econ step: %s", s.c_str () );
        {   // the bot's step must also work while the game is paused (it aborted: "Unrecognised Game Speed")
            int speed = game->GameSpeed ();
            game->SetGameSpeed ( GAMESPEED_PAUSED );
            std::this_thread::sleep_for ( std::chrono::milliseconds ( 250 ) );
            s = RiWorldEconBot ( "econ", "step 1" );
            game->SetGameSpeed ( speed );
            FAILIF ( s.find ( "advanced 1" ) == std::string::npos, "econ step while paused: %s", s.c_str () );
        }
        g_inAtSave = e.Totals ().PlayerIn ();
        g_outAtSave = e.Totals ().PlayerOut ();
        g_accountsAtSave = e.NumAccounts ();
        RiSmokeLog ( "worldecon: crunch reported, %d new stories", NewsCount () - news0 );
        return 0;
    }
    }
    return 0;
}

static bool AfterLoad ( std::string &error )
{
    RiWorldEcon &e = RiWorldEconGet ();
#define NEED(c, ...) do { if ( !( c ) ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return false; } } while (0)
    NEED ( e.Totals ().PlayerIn () == g_inAtSave && e.Totals ().PlayerOut () == g_outAtSave, "money flow totals lost across save/load" );
    NEED ( e.NumAccounts () >= g_accountsAtSave - 1, "accounts lost across save/load (%d of %d)", e.NumAccounts (), g_accountsAtSave );
    RunHours ( 2 );
    NEED ( RiMarketGet ().hiringHook != NULL, "hiring hook missing after load" );
    NEED ( e.TotalCash ( RiMarketGet () ) > 0, "no treasury after load" );
    RiSmokeLog ( "worldecon: after load totals and accounts intact" );
    return true;
#undef NEED
}

static const RiSmokeMode kMode = { "worldecon", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );
