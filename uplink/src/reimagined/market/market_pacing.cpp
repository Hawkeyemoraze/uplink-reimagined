// ReImagined (B4/B5): market pacing simulation. See market_pacing.h.

#include "stdafx.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/company/companyuplink.h"
#include "world/company/news.h"

#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/market_pacing.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/heat/heat.h"
#include "reimagined/events/worldevents.h"
#include "reimagined/economy/econ_game.h"       // ReImagined (Batch 4): economy pacing
#include "reimagined/rivals/rivals_game.h"       // ReImagined: persistent rivals in the no-player pacing world

static int g_events [RI_MEV_COUNT];

static void CountEvent ( const RiMarketEvent &e )
{
    if ( e.type > 0 && e.type < RI_MEV_COUNT ) ++g_events [e.type];
}

static const char *EventName ( int type )
{
    switch ( type ) {
        case RI_MEV_HACK_FOLLOWUP:      return "hack follow-up";
        case RI_MEV_BIG_MOVE:           return "big move";
        case RI_MEV_EARNINGS:           return "earnings";
        case RI_MEV_RATING_CHANGE:      return "rating change";
        case RI_MEV_LIFESTYLE_CHANGE:   return "lifestyle change";
        case RI_MEV_PROFIT_WARNING:     return "profit warning";
        case RI_MEV_PRODUCT_LAUNCH:     return "product launch";
        case RI_MEV_EXEC_DEPARTURE:     return "exec departure";
        case RI_MEV_TAKEOVER_APPROACH:  return "takeover approach";
        case RI_MEV_TAKEOVER_COMPLETED: return "takeover completed";
        case RI_MEV_TAKEOVER_FAILED:    return "takeover failed";
        case RI_MEV_ADMINISTRATION:     return "administration";
        case RI_MEV_RESCUED:            return "rescued";
        case RI_MEV_LIQUIDATED:         return "liquidated";
        case RI_MEV_DIVIDEND:           return "dividend";
        case RI_MEV_SECTOR_NEWS:        return "sector news";
        case RI_MEV_REGIME_CHANGE:      return "regime change";
        case RI_MEV_MARKET_WRAP:        return "market wrap";
        case RI_MEV_PANIC:              return "panic";
        case RI_MEV_REGULATOR_PROBE:    return "regulator probe";
    }
    return "other";
}

static void Line ( std::vector<std::string> &lines, const char *format, ... )
{
    char b [512];
    va_list args;
    va_start ( args, format );
    vsnprintf ( b, sizeof ( b ), format, args );
    va_end ( args );
    lines.push_back ( b );
}

static int EnvInt ( const char *name, int fallback, int lo, int hi )
{
    const char *v = getenv ( name );
    int n = v && *v ? atoi ( v ) : fallback;
    return n < lo ? lo : ( n > hi ? hi : n );
}

bool RiMarketPacingRun ( std::vector<std::string> &lines, std::string &error )
{
    RiMarket &market = RiMarketGet ();
    World *world = game->GetWorld ();
    CompanyUplink *cu = (CompanyUplink *) world->GetCompany ( "Uplink" );
    Player *player = world->GetPlayer ();

    int months = EnvInt ( "RI_PACING_MONTHS", 3, 1, 24 );
    int hacks  = EnvInt ( "RI_PACING_HACKS", 0, 0, 200 );
    int insider = EnvInt ( "RI_PACING_INSIDER", 0, 0, 30 );     // puts bought before the player's own hack, a month
    int insiderRating = EnvInt ( "RI_PACING_RATING", 0, 0, 16 );    // the player's Uplink rating for those trades
    const char *tamperMode = getenv ( "RI_PACING_TAMPER" ); // "all", "profit" or "fabricate"
    if ( !tamperMode ) tamperMode = "";
    int tampers = 0, auditMails = 0, fabricated = 0;

    RiMarketTick ();
    if ( !market.IsSeeded () || market.NumCompanies () < 10 ) { error = "the market did not list the world's companies"; return false; }

    static bool subscribed = false;
    if ( !subscribed ) { subscribed = true; RiMarketSubscribe ( CountEvent ); }

    // Machines the unseen hacker can destroy: one per listed, unprotected company.
    std::vector<Computer *> targets;
    if ( hacks > 0 ) {
        DArray <Computer *> *all = world->computers.ConvertToDArray ();
        std::map<std::string, bool> seen;
        for ( int i = 0; i < all->Size (); ++i ) {
            if ( !all->ValidIndex ( i ) ) continue;
            Computer *comp = all->GetData ( i );
            const RiMktCompany *c = market.Find ( comp->companyname );
            if ( !c || c->isProtected || seen [c->name] ) continue;
            seen [c->name] = true;
            targets.push_back ( comp );
        }
        delete all;
    }

    // The insider trader (RI_PACING_INSIDER): buys the largest 3-day put the desk allows, destroys a
    // system of that company six hours later and sells the put twelve hours after that.
    RiTrading &trading = RiTradingGet ();
    std::vector<std::string> victims;
    std::vector<std::string> openPlays;
    int plays = 0, playsPaid = 0;
    long long premiums = 0, payouts = 0;
    int balanceStart = 0, mailsFromRegulator = 0;
    if ( insider > 0 ) {
        for ( int i = 0; i < market.NumCompanies (); ++i ) {
            const RiMktCompany *c = market.GetCompany ( i );
            if ( !c->isProtected && !c->isBank ) victims.push_back ( c->name );
        }
        player->rating.uplinkrating = insiderRating;
        player->ChangeBalance ( 1000000 - player->GetBalance (), "pacing" );
        balanceStart = player->GetBalance ();
    }

    Line ( lines, "market pacing: %d month(s), %d listed companies, %d destroyed system(s) a month, start %s",
           months, market.NumCompanies (), hacks, world->date.GetLongString () );

    RiEconPacingBegin ( lines );        // ReImagined (Batch 4): sinks, fronts and the fixer
    int totalNews = 0, totalMails = 0, totalAdmin = 0, totalLiquidated = 0, worstDay = 0;
    double indexStart = market.Index ();
    unsigned int pick = 12345;

    for ( int month = 1; month <= months; ++month ) {

        memset ( g_events, 0, sizeof ( g_events ) );
        int newsBefore = cu->news.Size ();
        int mailsBefore = player->messages.Size ();
        double indexBefore = market.Index ();
        int busiest = 0;

        for ( int day = 0; day < 30; ++day ) {
            int dayNews = cu->news.Size ();
            if ( insider > 0 && !victims.empty () ) {
                int due = ( insider * ( day + 1 ) ) / 30 - ( insider * day ) / 30;
                for ( int k = 0; k < due; ++k ) {
                    pick = pick * 1103515245u + 12345u;
                    const std::string &name = victims [( pick >> 8 ) % victims.size ()];
                    int cost = 0;
                    if ( RiTradeBuyOption ( name.c_str (), RI_TRADE_PUT, 2, 0, RiTradeOptionRoom ( name.c_str () ), &cost ) == RI_TRADE_OK ) {
                        openPlays.push_back ( name );
                        premiums += cost;
                        ++plays;
                    }
                }
            }
            for ( int hour = 0; hour < 24; ++hour ) {
                world->date.AdvanceHour ( 1 );
                RiMarketTick ();
                if ( hour == 5 )
                    for ( size_t k = 0; k < openPlays.size (); ++k )
                        market.ApplyShock ( openPlays [k].c_str (), RI_SHOCK_SYSTEM_DESTROYED, 0.2 + 0.6 * market.RandUnit (), true, false );
                if ( hour == 17 ) {
                    for ( int k = trading.NumOptions () - 1; k >= 0; --k ) {
                        int payout = 0;
                        if ( RiTradeCloseOption ( trading.GetOption ( k )->id, &payout ) == RI_TRADE_OK ) {
                            payouts += payout;
                            if ( payout > 0 ) ++playsPaid;
                        }
                    }
                    openPlays.clear ();
                }
            }
            RiWorldEventsDaily ();
            RiEconPacingDay ( ( month - 1 ) * 30 + day );      // ReImagined (Batch 4)
            RiRivalsPacingDay ();       // ReImagined: world progresses with named rivals and no player
            if ( tamperMode [0] ) {
                for ( int i = 0; i < trading.NumDatabaseCases (); ++i ) {
                    const RiRegCase *file = trading.GetDatabaseCase ( i );
                    if ( file->npc || file->stage != RI_REG_REVIEW ) continue;
                    int action = strcmp ( tamperMode, "profit" ) == 0 ? RI_TAMPER_PROFIT : RI_TAMPER_DELETE;
                    if ( RiTradeTamper ( file->id, action, 0 ) == RI_TRADE_OK ) ++tampers;
                }
                if ( strcmp ( tamperMode, "fabricate" ) == 0 && !victims.empty () ) {
                    const std::string &name = victims [( day * 7 + month ) % victims.size ()];
                    if ( RiTradeFabricate ( "Pacing rival", name.c_str (), 12000 ) == RI_TRADE_OK ) ++fabricated;
                }
            }
            if ( hacks > 0 && !targets.empty () ) {
                // spread the month's attacks over its days
                int due = ( hacks * ( day + 1 ) ) / 30 - ( hacks * day ) / 30;
                for ( int k = 0; k < due; ++k ) {
                    pick = pick * 1103515245u + 12345u;
                    RiMarketOnComputerDestroyed ( targets [( pick >> 8 ) % targets.size ()], true );
                }
            }
            dayNews = cu->news.Size () - dayNews;
            if ( dayNews > busiest ) busiest = dayNews;
        }

        // News stories by kind (newest first in the list).
        int added = cu->news.Size () - newsBefore;
        int nMarket = 0, nCompany = 0, nFailure = 0, nWorld = 0, nOther = 0;
        for ( int i = 0; i < added && i < cu->news.Size (); ++i ) {
            News *n = cu->news.GetData ( i );
            if ( !n ) continue;
            switch ( n->NEWSTYPE ) {
                case RI_NEWS_MARKET:            ++nMarket;  break;
                case RI_NEWS_MARKET_COMPANY:    ++nCompany; break;
                case RI_NEWS_MARKET_FAILURE:    ++nFailure; break;
                case RI_NEWS_WORLD_EVENT:       ++nWorld;   break;
                default:                        ++nOther;   break;
            }
        }
        int mails = player->messages.Size () - mailsBefore;

        int life [RI_LIFE_COUNT];
        memset ( life, 0, sizeof ( life ) );
        for ( int i = 0; i < market.NumCompanies (); ++i ) {
            int l = market.GetCompany ( i )->life;
            if ( l >= 0 && l < RI_LIFE_COUNT ) ++life [l];
        }

        Line ( lines, "month %d (to %s): index %.0f (%+.1f%%), mood %d", month, world->date.GetShortString (),
               market.Index (), indexBefore > 0 ? ( market.Index () / indexBefore - 1.0 ) * 100.0 : 0.0, market.Mood () );
        Line ( lines, "  news %d (%.1f a day, busiest day %d): market %d, company %d, failures %d, world events %d, other %d",
               added, added / 30.0, busiest, nMarket, nCompany, nFailure, nWorld, nOther );
        Line ( lines, "  mails to the player %d; suspended %d, rescued %d, liquidated %d",
               mails, g_events [RI_MEV_ADMINISTRATION], g_events [RI_MEV_RESCUED], g_events [RI_MEV_LIQUIDATED] );

        std::string ev = "  market events:";
        for ( int t = 1; t < RI_MEV_COUNT; ++t ) {
            if ( !g_events [t] || t == RI_MEV_ADMINISTRATION || t == RI_MEV_RESCUED || t == RI_MEV_LIQUIDATED ) continue;
            char b [64];
            snprintf ( b, sizeof ( b ), " %s %d,", EventName ( t ), g_events [t] );
            ev += b;
        }
        if ( ev [ev.size () - 1] == ',' ) ev.erase ( ev.size () - 1 );
        lines.push_back ( ev );

        std::string mix = "  companies:";
        for ( int l = 0; l < RI_LIFE_COUNT; ++l ) {
            char b [64];
            snprintf ( b, sizeof ( b ), " %s %d%s", RiMarket::LifestyleName ( l ), life [l], l + 1 < RI_LIFE_COUNT ? "," : "" );
            mix += b;
        }
        lines.push_back ( mix );

        totalNews += added;
        totalMails += mails;
        totalAdmin += g_events [RI_MEV_ADMINISTRATION];
        totalLiquidated += g_events [RI_MEV_LIQUIDATED];
        if ( busiest > worstDay ) worstDay = busiest;
    }

    int listed = market.NumCompanies ();
    double newsPerDay = totalNews / ( months * 30.0 );
    Line ( lines, "total: %.1f news a day (busiest day %d), %.1f mails a month, %d suspended and %d liquidated of %d in %d month(s), index %+.1f%%",
           newsPerDay, worstDay, totalMails / (double) months, totalAdmin, totalLiquidated, listed, months,
           ( market.Index () / indexStart - 1.0 ) * 100.0 );
    std::string rivalReport;
    RiRivalsPacingReport ( rivalReport );
    Line ( lines, "%s", rivalReport.c_str () );

    if ( insider > 0 ) {
        for ( int i = 0; i < player->messages.Size (); ++i )
            if ( player->messages.GetData ( i ) && strcmp ( player->messages.GetData ( i )->from, "Financial Conduct Commission" ) == 0 ) ++mailsFromRegulator;
        if ( tamperMode [0] ) {
            for ( int i = 0; i < player->messages.Size (); ++i ) {
                Message *msg = player->messages.GetData ( i );
                if ( msg && msg->GetSubject () && strcmp ( msg->GetSubject (), "Security audit: investigation database" ) == 0 ) ++auditMails;
            }
        }
        long long gross = payouts - premiums;
        long long net = (long long) player->GetBalance () - balanceStart;
        Line ( lines, "insider trading: %d put(s) before the player's own hack in %d month(s), Uplink rating %d (limit %.0fc a company)",
               plays, months, insiderRating, trading.NotionalLimit ( insiderRating ) );
        Line ( lines, "  premiums %lld, payouts %lld: %lld profit before the regulator (%lld a play)",
               premiums, payouts, gross, plays ? gross / plays : 0 );
        Line ( lines, "  findings %d (%d%% of plays), fines %lld, profit ruled dirty %lld, still unlaundered %lld, fed heat now %d, account suspended: %s",
               mailsFromRegulator, plays ? mailsFromRegulator * 100 / plays : 0, (long long) trading.FinesPaid (), (long long) trading.FlaggedProfit (),
               (long long) RiDirtyBalance (), RiHeatGet ( "feds" ), trading.Banned ( RiMarketHourNow () ) ? "yes" : "no" );
        Line ( lines, "  balance change %lld (%lld a month), of which clean %lld", net, net / months,
               net - ( (long long) trading.FlaggedProfit () - (long long) trading.FinesPaid () ) );
        if ( tamperMode [0] )
            Line ( lines, "  tamper scenario %s: %d file edit(s), %d fabrication(s), audit detection %d/%d (%d%%), net profit %lld, fed heat %d",
                   tamperMode, tampers, fabricated, auditMails, tampers + fabricated,
                   tampers + fabricated ? auditMails * 100 / ( tampers + fabricated ) : 0, net, RiHeatGet ( "feds" ) );
        if ( plays >= 6 && mailsFromRegulator == 0 ) { error = "the regulator never noticed blatant insider trading"; return false; }
        if ( plays >= 6 && gross <= 0 )              { error = "betting on your own hack lost money"; return false; }
    }

    if ( !RiEconPacingReport ( lines, error ) ) return false;      // ReImagined (Batch 4)

    // Sanity limits. Deliberately wide: they catch a dead or a runaway world, not taste.
    char b [200];
    if ( market.Index () == indexStart )        { error = "the index never moved"; return false; }
    if ( newsPerDay < 0.2 )                     { snprintf ( b, sizeof ( b ), "the world is too quiet: %.2f news stories a day", newsPerDay ); error = b; return false; }
    if ( newsPerDay > 12.0 )                    { snprintf ( b, sizeof ( b ), "the news is flooding: %.1f stories a day", newsPerDay ); error = b; return false; }
    if ( hacks == 0 && totalLiquidated * 100 > listed * 5 * months ) {
        snprintf ( b, sizeof ( b ), "%d of %d companies were liquidated in %d quiet month(s)", totalLiquidated, listed, months ); error = b; return false;
    }
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c->IsListed () && !( c->price >= 1.0 && c->price < 1e7 ) ) { error = c->name + " has a broken price"; return false; }
    }
    return true;
}
