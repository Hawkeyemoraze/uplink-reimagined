// ReImagined: in-game self test of player trading, run inside the living market's
// self test ("features" smoke mode). It puts back everything it touches: the market,
// the clock, the player's balance, fed heat, the dirty-money ledger and the trading book.

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"

#include "reimagined/c8/dirtymoney.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/market/trading_selftest.h"

#define FAIL(...) do { char b [256]; snprintf ( b, sizeof ( b ), __VA_ARGS__ ); report = b; ok = false; } while (0)

static int CountFines ( Player *player )
{
    int n = 0;
    for ( int i = 0; i < player->missions.Size (); ++i )
        if ( player->missions.ValidIndex ( i ) && player->missions.GetData ( i )->TYPE == MISSION_PAYFINE ) ++n;
    return n;
}

bool RiTradingSelfTest ( std::string &report )
{
    bool ok = true;
    RiMarket &market = RiMarketGet ();
    RiTrading &trading = RiTradingGet ();
    World *world = game->GetWorld ();
    Player *player = world->GetPlayer ();
    int finesAtStart = CountFines ( player );

    std::vector<std::string> names;
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c->IsTrading () && !c->isProtected && !c->isBank ) names.push_back ( c->name );
    }
    if ( names.size () < 8 ) { report = "not enough companies to trade"; return false; }

    // The hacks below move prices, notoriety and company heat: keep the market and the clock as they were.
    const char *snapshot = "ri_trading_selftest.tmp";
    FILE *f = fopen ( snapshot, "wb" );
    if ( !f ) { report = "cannot write the snapshot file"; return false; }
    market.Save ( f );
    fclose ( f );
    const char *heatSnapshot = "ri_trading_selftest_heat.tmp";
    f = fopen ( heatSnapshot, "wb" );
    if ( !f ) { report = "cannot write the heat snapshot file"; return false; }
    RiHeatSave ( f );
    fclose ( f );
    Date dateBefore;
    dateBefore.SetDate ( &world->date );

    const RiTradeTuning tuningBefore = trading.tuning;
    int balanceBefore = player->GetBalance ();
    int fedsBefore = RiHeatGet ( "feds" );
    RiDirtyLedger ledgerBefore = RiDirtyGetLedger ();
    trading.Reset ();
    player->ChangeBalance ( 500000, "self test" );

    // Shares: the vanilla holding and the dated lots move together.
    const char *first = names [0].c_str ();
    int cash = player->GetBalance ();
    if ( RiTradeShares ( first, 10 ) != RI_TRADE_OK || RiTradeSharesOwned ( first ) != 10 || trading.LotShares ( first ) != 10 )
        FAIL ( "buying 10 shares of %s failed", first );
    if ( ok && player->GetBalance () >= cash ) FAIL ( "shares were free" );
    if ( ok && ( RiTradeShares ( first, -25 ) != RI_TRADE_OK || RiTradeSharesOwned ( first ) != 0 || trading.LotShares ( first ) != 0 ) )
        FAIL ( "selling the shares of %s failed", first );
    if ( ok && player->GetBalance () != cash ) FAIL ( "buying and selling at one price changed the balance" );
    if ( ok && RiTradeShares ( first, RiTradeMaxSharesAffordable ( first ) + 1 ) != RI_TRADE_NO_CASH ) FAIL ( "bought more shares than the balance allows" );

    // Options: quote, limit, buy.
    int cost = 0;
    double strike = 0;
    int room = RiTradeOptionRoom ( first );
    if ( ok && room < 1 ) FAIL ( "no option room on %s", first );
    if ( ok && RiTradeQuoteOption ( first, RI_TRADE_PUT, 2, 0, room + 1, &cost ) != RI_TRADE_OVER_LIMIT ) FAIL ( "the exposure limit was not applied" );
    if ( ok && ( RiTradeQuoteOption ( first, RI_TRADE_CALL, 2, 1, room, &cost, &strike ) != RI_TRADE_OK || cost < 1 || strike < 1 ) ) FAIL ( "no quote for a call" );
    if ( ok && RiTradeQuoteOption ( first, RI_TRADE_CALL, 9, 1, room, &cost ) != RI_TRADE_BAD_ORDER ) FAIL ( "a strike that is not offered was quoted" );
    if ( ok && trading.NumOptions () != 0 ) FAIL ( "a quote opened a position" );

    // The insider play, until the regulator notices (it nearly always does with these odds).
    trading.tuning.baseChance = 1.0;
    trading.tuning.banAtPriors = 2;
    bool flagged = false;
    int mails = player->messages.Size ();
    for ( size_t n = 1; ok && n < names.size () && n < 8 && !trading.Banned ( RiMarketHourNow () ); ++n ) {
        const char *name = names [n].c_str ();
        cash = player->GetBalance ();
        if ( RiTradeBuyOption ( name, RI_TRADE_PUT, 2, 0, RiTradeOptionRoom ( name ), &cost ) != RI_TRADE_OK || trading.NumOptions () != 1 ) {
            FAIL ( "could not buy a put on %s", name ); break;
        }
        if ( player->GetBalance () != cash - cost ) { FAIL ( "the premium was not charged" ); break; }
        int id = trading.GetOption ( 0 )->id;

        world->date.AdvanceHour ( 2 );
        RiMarketTick ();
        market.ApplyShock ( name, RI_SHOCK_SYSTEM_DESTROYED, 0.6, true, false );
        if ( trading.GetOption ( 0 )->taint != 1.0 ) { FAIL ( "the put was not tainted by the player's hack" ); break; }
        world->date.AdvanceHour ( 6 );
        RiMarketTick ();

        int payout = 0;
        int fedsNow = RiHeatGet ( "feds" );
        long long dirtyNow = RiDirtyGetLedger ().dirty;
        if ( market.Find ( name )->IsTrading () ) {
            if ( RiTradeCloseOption ( id, &payout ) != RI_TRADE_OK || payout <= cost ) { FAIL ( "the put on %s did not pay (%d for %d)", name, payout, cost ); break; }
            if ( trading.NumCases () != 1 ) { FAIL ( "the regulator opened no file" ); break; }
        }
        else {
            // Suspended by the hit: the option waits for the administrators.
            if ( RiTradeCloseOption ( id, &payout ) != RI_TRADE_NOT_TRADING ) { FAIL ( "an option on a suspended company was sold" ); break; }
            trading.Reset ();
            trading.tuning.baseChance = 1.0;
            continue;
        }

        cash = player->GetBalance ();
        int finesBefore = CountFines ( player );
        for ( int h = 0; h < trading.tuning.reviewMaxHours + 1; ++h ) { world->date.AdvanceHour ( 1 ); RiMarketTick (); }
        if ( trading.NumCases () != 0 ) { FAIL ( "the regulator never decided" ); break; }
        if ( trading.Priors () > 0 && !flagged ) {
            flagged = true;
            if ( player->GetBalance () >= cash && CountFines ( player ) <= finesBefore ) { FAIL ( "a finding cost nothing (no payment, no fine to pay)" ); break; }
            if ( trading.FinesPaid () <= 0 )                { FAIL ( "the fine was not recorded" ); break; }
            if ( RiHeatGet ( "feds" ) <= fedsNow && fedsNow < 100 ) { FAIL ( "a finding raised no fed heat" ); break; }
            if ( RiDirtyGetLedger ().dirty <= dirtyNow )    { FAIL ( "flagged profit was not booked as dirty money" ); break; }
            if ( player->messages.Size () <= mails )        { FAIL ( "no letter from the regulator" ); break; }
        }
    }
    if ( ok && !flagged ) FAIL ( "seven blatant insider trades were never flagged" );
    if ( ok && !trading.Banned ( RiMarketHourNow () ) ) FAIL ( "two findings did not suspend the account" );
    if ( ok && RiTradeShares ( first, 1 ) != RI_TRADE_BANNED ) FAIL ( "a suspended account bought shares" );

    // Put everything back (the fines to pay too).
    for ( int i = player->missions.Size () - 1; i >= 0 && CountFines ( player ) > finesAtStart; --i ) {
        Mission *m = player->missions.ValidIndex ( i ) ? player->missions.GetData ( i ) : NULL;
        if ( m && m->TYPE == MISSION_PAYFINE ) { delete m; player->missions.RemoveData ( i ); }
    }
    trading.tuning = tuningBefore;
    trading.Reset ();
    player->ChangeBalance ( balanceBefore - player->GetBalance (), "self test" );
    f = fopen ( heatSnapshot, "rb" );
    bool heatRestored = f && RiHeatLoad ( f );
    if ( f ) fclose ( f );
    remove ( heatSnapshot );
    if ( ok && ( !heatRestored || RiHeatGet ( "feds" ) != fedsBefore ) ) FAIL ( "could not restore the heat table" );
    RiDirtyGetLedger () = ledgerBefore;
    world->date.SetDate ( &dateBefore );
    f = fopen ( snapshot, "rb" );
    bool restored = f && market.Load ( f, 1 );
    if ( f ) fclose ( f );
    remove ( snapshot );
    if ( ok && !restored ) FAIL ( "could not restore the market snapshot" );

    if ( ok ) report = "trading OK";
    return ok;
}
