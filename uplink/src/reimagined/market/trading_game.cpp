// ReImagined: player trading inside the game. See trading_game.h.

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/company.h"
#include "world/generator/missiongenerator.h"
#include "world/company/mission.h"

#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/saveext.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/missions/missionhooks.h"
#include "reimagined/world/worldstate.h"

#define RI_TRADE_DESK           "International Stock Market"
#define RI_TRADE_REGULATOR      "Financial Conduct Commission"
#define RI_TRADE_FINE_MINUTES   ( 5 * 24 * 60 )     // time to pay a fine


// === Small helpers ==============================================================

static Player *ThePlayer ()
{
    if ( !game || !game->GetWorld () || !game->GetWorld ()->GetPerson ( "PLAYER" ) ) return NULL;
    return game->GetWorld ()->GetPlayer ();
}

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL,
                       const char *a4 = NULL, const char *a5 = NULL, const char *a6 = NULL )
{
    char buffer [1536];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3, a4, a5, a6 );
    return buffer;
}

static void SendMail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( !ThePlayer () ) return;
    Message *msg = new Message ();
    msg->SetTo ( "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

static const char *KindWord ( int kind )
{
    if ( kind == RI_TRADE_CALL ) return UT ( "trade.kind.call", "call" );
    if ( kind == RI_TRADE_PUT )  return UT ( "trade.kind.put", "put" );
    return UT ( "trade.kind.shares", "shares" );
}

int RiTradeRatingLevel ()
{
    Player *player = ThePlayer ();
    return player ? player->rating.uplinkrating : 0;
}

const char *RiTradeResultText ( int result )
{
    switch ( result ) {
        case RI_TRADE_OK:           return UT ( "trade.result.ok", "Done." );
        case RI_TRADE_NOT_TRADING:  return UT ( "trade.result.not_trading", "This company is not trading." );
        case RI_TRADE_BAD_ORDER:    return UT ( "trade.result.bad_order", "The desk does not offer that." );
        case RI_TRADE_NO_CASH:      return UT ( "trade.result.no_cash", "You cannot afford that." );
        case RI_TRADE_OVER_LIMIT:   return UT ( "trade.result.over_limit", "Over your exposure limit for this company. A higher Uplink rating raises it." );
        case RI_TRADE_TOO_MANY:     return UT ( "trade.result.too_many", "You hold too many open options. Close one first." );
        case RI_TRADE_BANNED:       return UT ( "trade.result.banned", "Your trading account is suspended by the regulator." );
        case RI_TRADE_NOT_FOUND:    return UT ( "trade.result.not_found", "That position is no longer open." );
        case RI_TRADE_NO_MARGIN:    return UT ( "trade.result.no_margin", "Your short margin is exhausted." );
    }
    return "";
}


// === Tuning: data/market/*.json, object "trading" ===================================

static void ReadNumber ( const RiJson &o, const char *key, double &value, double lo, double hi, const std::string &source )
{
    const RiJson *n = o.Get ( key );
    if ( !n ) return;
    if ( !n->IsNumber () || n->number < lo || n->number > hi )
        printf ( "trading tuning: %s: %s must be %g to %g, ignored\n", source.c_str (), key, lo, hi );
    else
        value = n->number;
}

static void ReadInt ( const RiJson &o, const char *key, int &value, int lo, int hi, const std::string &source )
{
    double v = value;
    ReadNumber ( o, key, v, lo, hi, source );
    value = (int) floor ( v + 0.5 );
}

static void TuningFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    const RiJson *o = root.IsObject () ? root.Get ( "trading" ) : NULL;
    if ( !o ) return;
    if ( !o->IsObject () ) { printf ( "trading tuning: %s: \"trading\" is not an object, ignored\n", source.c_str () ); return; }

    RiTradeTuning &t = RiTradingGet ().tuning;
    ReadNumber ( *o, "vol_scale",           t.volScale,         0.1, 10.0, source );
    ReadNumber ( *o, "horizon_power",       t.horizonPower,     0.1, 0.5, source );
    ReadNumber ( *o, "vol_markup",          t.volMarkup,        0.5, 5.0, source );
    ReadNumber ( *o, "crash_per_day",       t.crashPerDay,      0.0, 0.1, source );
    ReadNumber ( *o, "crash_drop",          t.crashDrop,        0.0, 0.9, source );
    ReadNumber ( *o, "spread",              t.spread,           0.0, 0.5, source );
    ReadNumber ( *o, "limit_base",          t.limitBase,        0.0, 1e9, source );
    ReadNumber ( *o, "limit_per_rating",    t.limitPerRating,   0.0, 1e9, source );
    ReadInt    ( *o, "max_options",         t.maxOptions,       1, 200, source );
    ReadInt    ( *o, "small_profit",        t.smallProfit,      0, 1000000, source );
    ReadNumber ( *o, "base_chance",         t.baseChance,       0.0, 1.0, source );
    ReadNumber ( *o, "size_chance",         t.sizeChance,       0.0, 1.0, source );
    ReadNumber ( *o, "size_full",           t.sizeFull,         1.0, 1e9, source );
    ReadNumber ( *o, "prior_chance",        t.priorChance,      0.0, 5.0, source );
    ReadNumber ( *o, "fine_share",          t.fineShare,        0.0, 2.0, source );
    ReadNumber ( *o, "fine_per_prior",      t.finePerPrior,     0.0, 2.0, source );
    ReadNumber ( *o, "fine_max",            t.fineMax,          0.0, 2.0, source );
    ReadInt    ( *o, "ban_at_priors",       t.banAtPriors,      1, 1000, source );
    ReadInt    ( *o, "ban_days",            t.banDays,          0, 365, source );
    ReadInt    ( *o, "prior_decay_days",    t.priorDecayDays,   1, 3650, source );
    ReadNumber ( *o, "gainer_weight",       t.gainerWeight,     0.0, 1.0, source );
    ReadInt    ( *o, "after_hours",         t.afterHours,       0, 240, source );
    ReadInt    ( *o, "review_min_hours",    t.reviewMinHours,   1, 720, source );
    ReadInt    ( *o, "review_max_hours",    t.reviewMaxHours,   1, 720, source );
    ReadNumber ( *o, "broker_fee",          t.brokerFee,        0.0, 0.1, source );
    ReadNumber ( *o, "impact_threshold",    t.impactThreshold,  0.0, 1.0, source );
    ReadNumber ( *o, "impact_coefficient",  t.impactCoefficient,0.0, 1.0, source );
    ReadNumber ( *o, "impact_max",          t.impactMax,        0.0, 0.5, source );
    ReadNumber ( *o, "impact_suspicion",    t.impactSuspicion,  0.0, 100.0, source );
    ReadInt    ( *o, "short_fee_per_day",   t.shortFeePerDay,   0, 100000, source );
    ReadNumber ( *o, "short_margin",        t.shortMargin,      0.05, 2.0, source );
    ReadNumber ( *o, "audit_base",          t.auditBase,        0.0, 1.0, source );
    ReadNumber ( *o, "audit_per_tamper",    t.auditPerTamper,   0.0, 1.0, source );
    ReadNumber ( *o, "audit_evasion",       t.auditEvasion,     0.0, 0.1, source );
    ReadNumber ( *o, "delete_audit_chance", t.deleteAuditChance,0.0, 1.0, source );
    ReadInt    ( *o, "delay_hours",         t.delayHours,       1, 720, source );
    ReadNumber ( *o, "fabricated_chance",   t.fabricatedChance, 0.0, 1.0, source );
    ReadNumber ( *o, "alert_move_pct",      t.alertMovePct,     0.1, 100.0, source );
    ReadInt    ( *o, "npc_case_chance",     t.npcCaseChance,    0, 100, source );
    ReadInt    ( *o, "preview_accuracy",    t.previewAccuracy,  0, 100, source );
    ReadInt    ( *o, "preview_rarity",      t.previewRarity,    0, 100, source );
    ReadInt    ( *o, "tamper_edit_cost",    t.tamperEditCost,   0, 1000000, source );
    ReadInt    ( *o, "tamper_delete_cost",  t.tamperDeleteCost, 0, 1000000, source );
    ReadInt    ( *o, "fabrication_cost",    t.fabricationCost,  0, 1000000, source );
    if ( t.reviewMaxHours < t.reviewMinHours ) t.reviewMaxHours = t.reviewMinHours;
}

static void OnShock ( const RiMktCompany &company, int kind, bool negative, bool byPlayer, const char *beneficiary );

// The market reports every outside event here, from the first moment of the program.
static struct ShockHook { ShockHook () { RiMarketGet ().shockObserver = OnShock; } } s_shockHook;

// Tuning is read the first time anything trades or ticks.
static void Setup ()
{
    static bool done = false;
    if ( done ) return;
    done = true;
    RiForEachDataFile ( "data/market/", TuningFileFn, NULL );
}


// === The player's own hacks =========================================================

static void OnShock ( const RiMktCompany &company, int, bool negative, bool byPlayer, const char *beneficiary )
{
    if ( !ThePlayer () ) return;
    RiTrading &trading = RiTradingGet ();
    long long now = RiMarketHourNow ();

    if ( !byPlayer ) {
        if ( negative ) trading.OnNpcShock ( company.name.c_str (), "Unknown rival", 3000 + (int) ( company.price * 20 ), now, RiMarketGet () );
        return;
    }
    if ( !negative ) {
        trading.OnPlayerPump ( company.name.c_str (), now );
        RiDaemonSay ( "b5.trade_pump", F ( UT ( "trade.daemon.pump",
                      "your position in {1} just got help from your own story. bullish insider trades leave footprints too." ),
                      company.name.c_str () ).c_str () );
        return;
    }

    std::vector<std::string> gainers;
    if ( beneficiary && *beneficiary && company.name != beneficiary ) gainers.push_back ( beneficiary );
    for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r )
        if ( !company.rivals [r].empty () ) gainers.push_back ( company.rivals [r] );

    double before = 0, after = 0;
    for ( int i = 0; i < trading.NumOptions (); ++i ) before += trading.GetOption ( i )->taint;
    trading.OnPlayerShock ( company.name.c_str (), gainers, now );
    for ( int i = 0; i < trading.NumOptions (); ++i ) after += trading.GetOption ( i )->taint;

    if ( after > before )
        RiDaemonSay ( "b5.trade_taint", F ( UT ( "trade.daemon.taint",
                      "you hold options that pay when {1} moves, and you just moved it. the regulator can read a calendar." ),
                      company.name.c_str () ).c_str () );
}

// Registry rows reuse proven mission mechanics; these hooks give them their
// market meaning without modifying the mission generator.
static void TradingMission ( const RiMissionEventInfo &e, void * )
{
    if ( e.event == RI_MISSION_POSTED && e.mission ) {
        if ( e.id && strcmp ( e.id, "pump_stock" ) == 0 )
            e.mission->SetDescription ( (char *) UT ( "trade.mission.pump", "Acquire confidential research and leak a breakthrough story. Pump our share price." ) );
        else if ( e.id && strcmp ( e.id, "crash_stock" ) == 0 )
            e.mission->SetDescription ( (char *) UT ( "trade.mission.crash", "Disable the target system and crash its owner's share price." ) );
    }
    if ( e.event != RI_MISSION_COMPLETED ) return;
    Setup ();
    if ( e.id && strcmp ( e.id, "pump_stock" ) == 0 && e.employer )
        RiMarketGet ().ApplyShock ( e.employer, RI_SHOCK_GOOD_NEWS, 0.7, true, false );
    if ( (int) RiMarketGet ().RandInt ( 100 ) < RiTradingGet ().tuning.previewRarity )
        RiTradeGrantEarningsPreview ();
}
static RiMissionObserverRegistrar s_tradingMissions ( "B5.trading", TradingMission, NULL );


// === Shares ===========================================================================

int RiTradeSharesOwned ( const char *company )
{
    Player *player = ThePlayer ();
    return player && company ? player->NumSharesOwned ( (char *) company ) : 0;
}

double RiTradeShareFill ( const char *company, int qty )
{
    RiMktCompany *c = RiMarketGet ().Find ( company );
    return c ? RiTradingGet ().ImpactPrice ( *c, qty < 0 ? -qty : qty, qty > 0 ) : 0;
}

int RiTradeShareFee ( const char *company, int qty )
{
    double fill = RiTradeShareFill ( company, qty );
    return (int) ceil ( fabs ( qty ) * fill * RiTradingGet ().tuning.brokerFee );
}

int RiTradeMaxSharesAffordable ( const char *company )
{
    Player *player = ThePlayer ();
    RiMktCompany *c = player ? RiMarketGet ().Find ( company ) : NULL;
    if ( !c || c->price <= 0 ) return 0;
    int qty = (int) ( player->GetBalance () / ( c->price * ( 1.0 + RiTradingGet ().tuning.brokerFee ) ) );
    while ( qty > 0 ) {
        int price = (int) floor ( RiTradeShareFill ( company, qty ) + 0.5 );
        if ( price < 1 ) return 0;
        int fee = RiTradeShareFee ( company, qty );
        if ( qty <= 2000000000 / price && qty * price + fee <= player->GetBalance () ) break;
        --qty;
    }
    return qty;
}

int RiTradeShares ( const char *company, int qty )
{
    Player *player = ThePlayer ();
    Company *c = player && company ? game->GetWorld ()->GetCompany ( (char *) company ) : NULL;
    RiMktCompany *mc = company ? RiMarketGet ().Find ( company ) : NULL;
    if ( !c || !mc || qty == 0 ) return RI_TRADE_BAD_ORDER;
    if ( !RiMarketCanTrade ( company ) ) return RI_TRADE_NOT_TRADING;
    Setup ();

    if ( qty < 0 && -qty > player->NumSharesOwned ( (char *) company ) ) qty = -player->NumSharesOwned ( (char *) company );
    if ( qty == 0 ) return RI_TRADE_BAD_ORDER;
    if ( qty > 0 && RiTradingGet ().Banned ( RiMarketHourNow () ) ) return RI_TRADE_BANNED;
    double spot = mc->price;
    double fill = RiTradeShareFill ( company, qty );
    int price = (int) floor ( fill + 0.5 );
    int fee = RiTradeShareFee ( company, qty );
    if ( price < 1 ) return RI_TRADE_NOT_TRADING;
    if ( qty > 0 && ( qty > 2000000000 / price || qty * price + fee > player->GetBalance () ) ) return RI_TRADE_NO_CASH;

    // The executed price becomes the new market price: this is both the fill
    // and the persistent price pressure of the order.
    mc->price = fill;
    player->TradeShares ( (char *) company, qty );
    if ( fee > 0 ) { player->ChangeBalance ( -fee, RI_TRADE_DESK ); RiWorldEconPlayerSpent ( RI_ECO_SINK_TRADE_FEE, fee, NULL, RI_SECTOR_FINANCE ); }     // ReImagined: living economy
    double impact = spot > 0 ? fabs ( fill / spot - 1.0 ) : 0.0;
    if ( qty < 0 && impact >= RiTradingGet ().tuning.impactMax * 0.5 )
        RiWorldAdjustHeat ( company, (int) ceil ( RiTradingGet ().tuning.impactSuspicion ) );
    return RI_TRADE_OK;
}

void RiTradingOnShareTrade ( const char *company, int qty, int price )
{
    if ( !company || qty == 0 || !ThePlayer () ) return;
    Setup ();
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () || !market.Find ( company ) ) return;     // before the first tick: the re-denomination sale
    bool opened = RiTradingGet ().OnShareTrade ( company, qty, (double) price, RiMarketHourNow (), market );
    if ( opened )
        RiDaemonSay ( "b5.trade_case", F ( UT ( "trade.daemon.case",
                      "the regulator has pulled your {1} trades. it takes them a few days." ), company ).c_str () );
}


// === Options ============================================================================

static const RiMktCompany *Listed ( const char *company )
{
    Setup ();
    RiMarket &market = RiMarketGet ();
    static RiMktCompany synthetic;
    if ( !company || !market.IsSeeded () ) return NULL;
    if ( strcmp ( company, RI_TRADE_INDEX ) != 0 ) return market.Find ( company );
    return RiTradingGet ().Underlying ( market, company, synthetic ) ? &synthetic : NULL;
}

int RiTradeQuoteOption ( const char *company, int kind, int strikeSlot, int expirySlot, int qty, int *cost, double *strike )
{
    if ( cost ) *cost = 0;
    Player *player = ThePlayer ();
    const RiMktCompany *c = Listed ( company );
    if ( !player || !c ) return RI_TRADE_NOT_TRADING;
    if ( strikeSlot < 0 || strikeSlot >= RI_TRADE_NUM_STRIKES || expirySlot < 0 || expirySlot >= RI_TRADE_NUM_EXPIRIES ) return RI_TRADE_BAD_ORDER;

    RiTrading &trading = RiTradingGet ();
    double k = trading.StrikeFor ( *c, strikeSlot );
    if ( strike ) *strike = k;
    return trading.CheckOption ( *c, kind, k, trading.tuning.expiryDays [expirySlot], qty,
                                 RiMarketHourNow (), player->GetBalance (), RiTradeRatingLevel (), cost );
}

int RiTradeBuyOption ( const char *company, int kind, int strikeSlot, int expirySlot, int qty, int *cost )
{
    int premium = 0;
    int result = RiTradeQuoteOption ( company, kind, strikeSlot, expirySlot, qty, &premium );
    if ( cost ) *cost = premium;
    if ( result != RI_TRADE_OK ) return result;

    Player *player = ThePlayer ();
    const RiMktCompany *c = Listed ( company );
    RiTrading &trading = RiTradingGet ();
    result = trading.BuyOption ( *c, kind, trading.StrikeFor ( *c, strikeSlot ), trading.tuning.expiryDays [expirySlot], qty,
                                 RiMarketHourNow (), player->GetBalance (), RiTradeRatingLevel (), &premium );
    if ( cost ) *cost = premium;
    if ( result == RI_TRADE_OK ) player->ChangeBalance ( -premium, RI_TRADE_DESK );
    return result;
}

int RiTradeOptionRoom ( const char *company )
{
    const RiMktCompany *c = Listed ( company );
    if ( !c || !c->IsTrading () || c->price <= 0 ) return 0;
    RiTrading &trading = RiTradingGet ();
    double room = trading.NotionalLimit ( RiTradeRatingLevel () ) - trading.NotionalUsed ( company );
    return room > 0 ? (int) ( room / c->price ) : 0;
}

static void CaseOpened ( const RiSettlement &s )
{
    if ( !s.opensCase ) return;
    RiDaemonSay ( "b5.trade_case", F ( UT ( "trade.daemon.case",
                  "the regulator has pulled your {1} trades. it takes them a few days." ), s.pos.company.c_str () ).c_str () );
}

int RiTradeCloseOption ( int id, int *payout )
{
    if ( payout ) *payout = 0;
    Player *player = ThePlayer ();
    if ( !player ) return RI_TRADE_NOT_FOUND;
    Setup ();

    RiSettlement s;
    int result = RiTradingGet ().CloseOption ( id, RiMarketGet (), RiMarketHourNow (), &s );
    if ( result != RI_TRADE_OK ) return result;
    if ( s.payout > 0 ) player->ChangeBalance ( s.payout, RI_TRADE_DESK );
    if ( payout ) *payout = s.payout;
    CaseOpened ( s );
    return RI_TRADE_OK;
}

// === Shorts, alerts, orders and previews ====================================

int RiTradeOpenShort ( const char *company, int qty, int *margin )
{
    Player *player = ThePlayer ();
    const RiMktCompany *c = Listed ( company );
    if ( !player || !c || strcmp ( company, RI_TRADE_INDEX ) == 0 ) return RI_TRADE_NOT_TRADING;
    int held = 0, id = 0;
    int result = RiTradingGet ().OpenShort ( *c, qty, RiMarketHourNow (), player->GetBalance (), &held, &id );
    if ( margin ) *margin = held;
    if ( result == RI_TRADE_OK ) player->ChangeBalance ( -held, "Short margin" );
    return result;
}

static void ShortSettled ( const RiShortSettlement &s )
{
    Player *player = ThePlayer ();
    if ( !player ) return;
    if ( s.payout > 0 ) player->ChangeBalance ( s.payout, "Short covered" );
    if ( !s.forced && s.profit < -s.pos.margin ) player->ChangeBalance ( s.profit + s.pos.margin, "Short loss" );
    SendMail ( RI_TRADE_DESK, F ( UT ( "trade.short.mail.subject", "Short position closed: {1}" ), s.pos.company.c_str () ),
               F ( UT ( "trade.short.mail.body", "{1} shares were bought back. Trading profit or loss: {2}c. Borrow fees: {3}c. Margin and proceeds returned: {4}c.{5}" ),
                   UtArg ( s.pos.qty ), UtArg ( s.profit ), UtArg ( s.pos.fees ), UtArg ( s.payout ),
                   s.forced ? UT ( "trade.short.forced", " The broker forced this cover because margin was exhausted or the company was liquidated." ) : "" ) );
    if ( s.opensCase ) RiDaemonSay ( "b5.trade_case", UT ( "trade.daemon.short_case", "the short was profitable. the FCC has matched the dates." ) );
}

int RiTradeCoverShort ( int id, int *payout )
{
    RiShortSettlement s;
    int result = RiTradingGet ().CoverShort ( id, RiMarketGet (), RiMarketHourNow (), false, &s );
    if ( result == RI_TRADE_OK ) { ShortSettled ( s ); if ( payout ) *payout = s.payout; }
    return result;
}

int RiTradeToggleWatch ( const char *company )
{
    RiTrading &t = RiTradingGet ();
    bool watched = !t.IsWatched ( company );
    return t.SetWatched ( company, watched ) ? RI_TRADE_OK : RI_TRADE_BAD_ORDER;
}

int RiTradeAddShareOrder ( const char *company, int kind, int qty, double target )
{
    return RiTradingGet ().AddOrder ( kind, company, qty, target ) ? RI_TRADE_OK : RI_TRADE_BAD_ORDER;
}
int RiTradeAddOptionTarget ( int optionId, double target )
{
    return RiTradingGet ().AddOrder ( RI_ORDER_OPTION_TARGET, "", 0, target, optionId ) ? RI_TRADE_OK : RI_TRADE_BAD_ORDER;
}

void RiTradeGrantEarningsPreview ( const char *company )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = company ? market.Find ( company ) : NULL;
    if ( !c && market.NumCompanies () ) c = market.GetCompany ( (int) market.RandInt ( (uint32_t) market.NumCompanies () ) );
    if ( !c ) return;
    int direction = c->perf >= 0 ? 1 : -1;
    bool truthful = (int) market.RandInt ( 100 ) < RiTradingGet ().tuning.previewAccuracy;
    if ( !truthful ) direction = -direction;
    RiTradingGet ().AddPreview ( c->name.c_str (), direction, c->nextEarningsDay, truthful );
    const char *outcome = direction > 0 ? UT ( "trade.preview.beat", "beat expectations" ) : UT ( "trade.preview.miss", "miss badly" );
    SendMail ( "earnings.desk@relay.net", F ( UT ( "trade.preview.subject", "Earnings preview: {1}" ), c->name.c_str () ),
               F ( UT ( "trade.preview.body", "A source on the earnings desk expects {1} to {2} when it reports on day {3}. This is a legal analyst preview, not hacked information. It may be wrong." ),
                   c->name.c_str (), outcome, UtArg ( (int) c->nextEarningsDay ) ) );
}

void RiTradeGrantBurnerEdit ()
{
    RiTradingGet ().GrantBurnerEdit ();
    SendMail ( "compliance.night.desk@relay.net", UT ( "trade.burner.subject", "A burner compliance account" ),
               UT ( "trade.burner.body", "One set of credentials, one use. Edit your own FCC file without an audit roll. It will not delete a file and it will not work on anybody else's." ) );
}

void RiTradeGrantHauntedPortfolio ( const char *company )
{
    Player *player = ThePlayer ();
    if ( !player || !company || !RiMarketCanTrade ( company ) ) return;
    player->TradeShares ( (char *) company, 10 );
    SendMail ( "h.marlowe@marlowe-and-finch.net", UT ( "trade.haunted.subject", "A residual portfolio" ),
               F ( UT ( "trade.haunted.body", "The estate has transferred ten residual shares of {1} to your account. The old account is finally quiet. Mostly." ), company ) );
}

// === FCC tampering ==========================================================

static double Evasion ()
{
    Player *p = ThePlayer ();
    return p ? p->rating.neuromancerrating : 0; // existing trace/evasion progression; no new stealth stat
}

bool RiTradeFccAccessible () { return ThePlayer () != NULL; }

static void AuditConsequences ( const RiTamperResult &r, const char *company )
{
    if ( !r.detected && !r.noticedMissing ) {
        RiDaemonSay ( "b5.fcc_close", UT ( "trade.daemon.fcc_close", "the FCC audit light blinked. nothing followed. this time." ) );
        return;
    }
    RiHeatAdd ( "feds", r.noticedMissing ? 18 : 12, "FCC database tampering" );
    RiWorldAddNotoriety ( r.noticedMissing ? 10 : 6, "FCC database tampering" );
    RiWorldAdjustHeat ( company, 10 );
    SendMail ( RI_TRADE_REGULATOR, UT ( "trade.audit.subject", "Security audit: investigation database" ),
               UT ( "trade.audit.body", "An unauthorised change to an investigation file has been attributed to your gateway. A new maximum-evidence case has been opened and federal investigators have been notified." ) );
    RiDaemonSay ( "b5.fcc_detected", UT ( "trade.daemon.fcc_detected", "that was not a close call. the FCC has a new file, maximum taint, and the feds have your trail." ), true );
}

int RiTradeTamper ( int caseId, int action, int amount )
{
    Player *player = ThePlayer ();
    const RiRegCase *file = RiTradingGet ().FindDatabaseCase ( caseId );
    if ( !player || !file ) return RI_TRADE_NOT_FOUND;
    int price = action == RI_TAMPER_DELETE ? RiTradingGet ().tuning.tamperDeleteCost : RiTradingGet ().tuning.tamperEditCost;
    if ( player->GetBalance () < price ) return RI_TRADE_NO_CASH;
    std::string company = file->company;
    RiTamperResult r;
    int result = RiTradingGet ().TamperCase ( caseId, action, amount, RiMarketHourNow (), Evasion (), RiMarketGet (), RiDiff ( "b5_fcc_audit" ), r );
    if ( result != RI_TRADE_OK ) return result;
    player->ChangeBalance ( -price, "FCC intrusion expenses" );
    AuditConsequences ( r, company.c_str () );
    return RI_TRADE_OK;
}

int RiTradeFabricate ( const char *subject, const char *company, int profit )
{
    Player *player = ThePlayer ();
    if ( !player || !subject || !company ) return RI_TRADE_BAD_ORDER;
    int price = RiTradingGet ().tuning.fabricationCost;
    if ( player->GetBalance () < price ) return RI_TRADE_NO_CASH;
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    bool plausible = c && ( c->breachTimer > 0 || c->scandalTimer > 0 || c->attacksThisMonth > 0 || c->takeoverTimer > 0 );
    RiTamperResult r;
    int result = RiTradingGet ().FabricateCase ( subject, company, profit, plausible, RiMarketHourNow (), Evasion (), RiMarketGet (), RiDiff ( "b5_fcc_audit" ), r );
    if ( result == RI_TRADE_OK ) { player->ChangeBalance ( -price, "Fabricated evidence" ); AuditConsequences ( r, company ); }
    return result;
}


// === Once a game hour ===================================================================

static void Settle ( const RiSettlement &s )
{
    Player *player = ThePlayer ();
    if ( s.payout > 0 ) player->ChangeBalance ( s.payout, RI_TRADE_DESK );

    const char *kind = KindWord ( s.pos.kind );
    std::string subject = F ( UT ( "trade.mail.expired.subject", "Option expired: {1} {2}" ), s.pos.company.c_str (), kind );
    std::string body;
    if ( s.payout > 0 )
        body = F ( UT ( "trade.mail.expired.paid",
                        "Your {2} option on {3} shares of {1} at a strike of {4}c has expired in the money.\n\n"
                        "{5} credits have been paid into your account. You paid {6} credits for the option." ),
                   s.pos.company.c_str (), kind, UtArg ( s.pos.qty ), UtArg ( (int) s.pos.strike ), UtArg ( s.payout ), UtArg ( s.pos.premium ) );
    else
        body = F ( UT ( "trade.mail.expired.worthless",
                        "Your {2} option on {3} shares of {1} at a strike of {4}c has expired worthless.\n\n"
                        "You paid {5} credits for the option." ),
                   s.pos.company.c_str (), kind, UtArg ( s.pos.qty ), UtArg ( (int) s.pos.strike ), UtArg ( s.pos.premium ) );
    SendMail ( RI_TRADE_DESK, subject, body );
    CaseOpened ( s );
}

static void Punish ( const RiRegVerdict &v )
{
    Player *player = ThePlayer ();
    RiTrading &trading = RiTradingGet ();
    const char *company = v.file.company.c_str ();

    if ( v.file.npc ) {
        if ( v.flagged ) {
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company,
                F ( UT ( "trade.news.npc.h", "FCC finding against {1}" ), v.file.subject.c_str () ),
                F ( UT ( "trade.news.npc.b", "The Financial Conduct Commission has fined {1} {2}c for suspicious trading in {3}. The subject has also been suspended from trading." ),
                    v.file.subject.c_str (), UtArg ( v.fine ), company ) );
            RiMktCompany *victim = RiMarketGet ().Find ( company );
            if ( victim ) { victim->image -= 4; victim->heat = (std::min) ( 100.0, victim->heat + 3.0 ); }
        }
        return;
    }
    if ( !v.flagged ) {
        RiDaemonSay ( "b5.trade_cleared", F ( UT ( "trade.daemon.cleared",
                      "the regulator closed its file on your {1} trades. nothing they could prove." ), company ).c_str () );
        return;
    }

    // The fine follows the difficulty. It is a pay-a-fine mission with a deadline (the Threat Radar
    // lists it); unpaid, it ends in the same legal action as any other fine. If the world has no
    // Government company to issue it, it is taken at once, as before.
    int fine = v.fine > 0 ? RiDiffI ( "fine", v.fine ) : 0;
    bool deadline = false;
    if ( fine > 0 ) {
        Company *issuer = game->GetWorld ()->GetCompany ( "Government" );
        if ( issuer ) {
            char reason [256];
            UplinkSnprintf ( reason, sizeof ( reason ), "%s", F ( UT ( "trade.fine.reason",
                             "The Financial Conduct Commission found that you traded in the shares of {1} on inside knowledge." ), company ).c_str () );
            Date due;
            due.SetDate ( &( game->GetWorld ()->date ) );
            due.AdvanceMinute ( RI_TRADE_FINE_MINUTES );
            player->GiveMission ( MissionGenerator::Generate_PayFine ( player, issuer, fine, &due, reason ) );
            deadline = true;
        }
        else {
            int balance = player->GetBalance ();
            if ( fine > balance ) fine = balance > 0 ? balance : 0;
            if ( fine > 0 ) player->ChangeBalance ( -fine, RI_TRADE_REGULATOR );
        }
        if ( fine > 0 ) trading.AddFinePaid ( fine );       // counted as levied
    }

    // What is left of the gain is now money the feds can follow (C8).
    int dirty = v.file.profit - fine;
    if ( dirty > 0 ) RiDirtyIncome ( dirty, "insider trading" );
    RiHeatAdd ( "feds", v.fedHeat, "insider trading" );
    RiWorldAddNotoriety ( 3, "insider trading" );
    RiWorldAdjustHeat ( company, 10 );

    std::string body = F ( UT ( "trade.mail.flagged.body2",
                    "The Commission has reviewed your recent trading in {1}.\n\n"
                    "Your position was opened shortly before an attack on the company's computer systems and closed at a "
                    "profit of {2} credits. The Commission is satisfied that this was not a coincidence.\n\n" ),
                    company, UtArg ( v.file.profit ) );
    if ( deadline )
        body += F ( UT ( "trade.mail.flagged.fine_due",
                    "A penalty of {1} credits is due. The payment details are in your missions list; pay it within five days, "
                    "or legal action will begin against you. " ), UtArg ( fine ) );
    else
        body += F ( UT ( "trade.mail.flagged.fine_taken", "A penalty of {1} credits has been taken from your account. " ), UtArg ( fine ) );
    body += UT ( "trade.mail.flagged.dirty", "The remaining proceeds have been reported to federal investigators as the suspected proceeds of crime." );
    if ( v.banned )
        body += F ( UT ( "trade.mail.flagged.banned",
                    "\n\nThis is finding number {1} against you. Your trading account is suspended for {2} days. "
                    "You may close positions but not open new ones." ),
                    UtArg ( v.priors ), UtArg ( (int) ( ( trading.BannedUntil () - RiMarketHourNow () + 23 ) / 24 ) ) );
    else if ( v.priors > 1 )
        body += F ( UT ( "trade.mail.flagged.repeat",
                    "\n\nThis is finding number {1} against you. Further findings mean larger penalties and the "
                    "suspension of your account." ), UtArg ( v.priors ) );
    SendMail ( RI_TRADE_REGULATOR, F ( UT ( "trade.mail.flagged.subject", "Insider trading finding: {1}" ), company ), body );

    if ( v.file.profit >= 5000 )
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company,
            F ( UT ( "trade.news.flagged.h", "Regulator finds insider trading in {1}" ), company ),
            F ( UT ( "trade.news.flagged.b",
                     "The Financial Conduct Commission says an unnamed trader bet against {1} hours before the company's "
                     "systems were attacked, and made {2} credits when the shares fell.\n\nThe trader has been fined and "
                     "the case passed to federal investigators. The Commission would not say whether the trader and the "
                     "attacker are the same person." ),
                company, UtArg ( v.file.profit ) ) );

    RiDaemonSay ( "b5.trade_flagged", F ( UT ( "trade.daemon.flagged2",
                  "the regulator matched your {1} trades to the hack. fined {2}c, due in five days. the rest of that profit is dirty now." ),
                  company, UtArg ( fine ) ).c_str (), true );
}

void RiTradingTick ()
{
    if ( !ThePlayer () ) return;
    Setup ();
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;
    RiTrading &trading = RiTradingGet ();
    long long now = RiMarketHourNow ();
    RiTradeEnsureFccServer ();
    trading.EnsureNpcCaseload ( market, now );

    std::vector<RiSettlement> settled;
    trading.Expire ( market, now, settled );
    for ( size_t i = 0; i < settled.size (); ++i ) Settle ( settled [i] );

    std::vector<RiShortSettlement> covers;
    trading.UpdateShorts ( market, now, covers );
    for ( size_t i = 0; i < covers.size (); ++i ) ShortSettled ( covers [i] );

    std::vector<int> triggered;
    trading.TriggeredOrders ( market, now, triggered );
    for ( size_t i = 0; i < triggered.size (); ++i ) {
        RiStandingOrder order;
        bool found = false;
        for ( int k = 0; k < trading.NumOrders (); ++k ) if ( trading.GetOrder ( k )->id == triggered [i] ) { order = *trading.GetOrder ( k ); found = true; break; }
        if ( !found ) continue;
        int result = RI_TRADE_OK, payout = 0;
        if ( order.kind == RI_ORDER_OPTION_TARGET ) result = RiTradeCloseOption ( order.optionId, &payout );
        else result = RiTradeShares ( order.company.c_str (), order.kind == RI_ORDER_BUY ? order.qty : -order.qty );
        if ( result == RI_TRADE_OK ) {
            trading.RemoveOrder ( order.id );
            SendMail ( RI_TRADE_DESK, UT ( "trade.order.subject", "Standing order executed" ),
                       F ( UT ( "trade.order.body", "Your standing order for {1} executed at a target of {2}." ), order.company.c_str (), UtArg ( (int) order.target ) ) );
        }
    }

    std::vector<std::string> alerts;
    trading.CheckAlerts ( market, now, alerts );
    for ( size_t i = 0; i < alerts.size (); ++i ) {
        char company [128]; int id = 0; double move = 0;
        if ( sscanf ( alerts [i].c_str (), "MOVE|%127[^|]|%lf", company, &move ) == 2 )
            SendMail ( RI_TRADE_DESK, F ( UT ( "trade.alert.move.subject", "Watchlist move: {1}" ), company ),
                       F ( UT ( "trade.alert.move.body", "{1} has moved {2}% today, crossing your watchlist threshold." ), company, UtArg ( move, 1 ) ) );
        else if ( sscanf ( alerts [i].c_str (), "ITM|%d|%127s", &id, company ) == 2 )
            SendMail ( RI_TRADE_DESK, F ( UT ( "trade.alert.itm.subject", "Option in the money: {1}" ), company ), UT ( "trade.alert.itm.body", "An option on your watchlist is now in the money." ) );
        else if ( sscanf ( alerts [i].c_str (), "EXPIRY|%d|%127s", &id, company ) == 2 )
            SendMail ( RI_TRADE_DESK, F ( UT ( "trade.alert.expiry.subject", "Option expires soon: {1}" ), company ), UT ( "trade.alert.expiry.body", "An option on your watchlist has 24 hours or less remaining." ) );
    }

    std::vector<RiRegVerdict> verdicts;
    trading.Review ( market, now, RiDiff ( "b5_regulator" ), verdicts );
    for ( size_t i = 0; i < verdicts.size (); ++i ) Punish ( verdicts [i] );
    if ( now % 24 == 0 ) trading.SnapshotPnl ( now );
}


// === Save block ===========================================================================

static void Trading_Save ( FILE *file )                 { RiTradingGet ().Save ( file ); }
static bool Trading_Load ( FILE *file, int version )    { return RiTradingGet ().Load ( file, version ); }
static void Trading_Reset ()                            { RiTradingGet ().Reset (); }

RI_REGISTER_SAVE_EXTENSION ( "B5.trading", 2, Trading_Save, Trading_Load, Trading_Reset );
