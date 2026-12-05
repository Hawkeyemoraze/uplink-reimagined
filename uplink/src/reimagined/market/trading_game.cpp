// ReImagined: player trading inside the game. See trading_game.h.

#include <stdio.h>
#include <string.h>
#include <math.h>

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
    if ( !byPlayer || !negative || !ThePlayer () ) return;

    RiTrading &trading = RiTradingGet ();

    // Who gains: whoever ordered it, and the victim's rivals.
    std::vector<std::string> gainers;
    if ( beneficiary && *beneficiary && company.name != beneficiary ) gainers.push_back ( beneficiary );
    for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r )
        if ( !company.rivals [r].empty () ) gainers.push_back ( company.rivals [r] );

    double before = 0, after = 0;
    for ( int i = 0; i < trading.NumOptions (); ++i ) before += trading.GetOption ( i )->taint;
    trading.OnPlayerShock ( company.name.c_str (), gainers, RiMarketHourNow () );
    for ( int i = 0; i < trading.NumOptions (); ++i ) after += trading.GetOption ( i )->taint;

    if ( after > before )
        RiDaemonSay ( "b5.trade_taint", F ( UT ( "trade.daemon.taint",
                      "you hold options that pay when {1} moves, and you just moved it. the regulator can read a calendar." ),
                      company.name.c_str () ).c_str () );
}


// === Shares ===========================================================================

int RiTradeSharesOwned ( const char *company )
{
    Player *player = ThePlayer ();
    return player && company ? player->NumSharesOwned ( (char *) company ) : 0;
}

int RiTradeMaxSharesAffordable ( const char *company )
{
    Player *player = ThePlayer ();
    Company *c = player && company ? game->GetWorld ()->GetCompany ( (char *) company ) : NULL;
    if ( !c ) return 0;
    int price = c->GetSharePrice ();
    return price > 0 ? player->GetBalance () / price : 0;
}

int RiTradeShares ( const char *company, int qty )
{
    Player *player = ThePlayer ();
    Company *c = player && company ? game->GetWorld ()->GetCompany ( (char *) company ) : NULL;
    if ( !c || qty == 0 ) return RI_TRADE_BAD_ORDER;
    if ( !RiMarketCanTrade ( company ) ) return RI_TRADE_NOT_TRADING;
    Setup ();

    int price = c->GetSharePrice ();
    if ( price < 1 ) return RI_TRADE_NOT_TRADING;

    if ( qty > 0 ) {
        if ( RiTradingGet ().Banned ( RiMarketHourNow () ) ) return RI_TRADE_BANNED;
        if ( qty > 2000000000 / price ) return RI_TRADE_BAD_ORDER;
        if ( qty * price > player->GetBalance () ) return RI_TRADE_NO_CASH;
    }
    else if ( -qty > player->NumSharesOwned ( (char *) company ) ) {
        qty = -player->NumSharesOwned ( (char *) company );
        if ( qty == 0 ) return RI_TRADE_BAD_ORDER;
    }

    player->TradeShares ( (char *) company, qty );       // reports back through RiTradingOnShareTrade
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
    return ( company && market.IsSeeded () ) ? market.Find ( company ) : NULL;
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
                    UtArg ( v.priors ), UtArg ( trading.tuning.banDays ) );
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

    std::vector<RiSettlement> settled;
    trading.Expire ( market, now, settled );
    for ( size_t i = 0; i < settled.size (); ++i ) Settle ( settled [i] );

    std::vector<RiRegVerdict> verdicts;
    trading.Review ( market, now, RiDiff ( "b5_regulator" ), verdicts );
    for ( size_t i = 0; i < verdicts.size (); ++i ) Punish ( verdicts [i] );
}


// === Save block ===========================================================================

static void Trading_Save ( FILE *file )                 { RiTradingGet ().Save ( file ); }
static bool Trading_Load ( FILE *file, int version )    { return RiTradingGet ().Load ( file, version ); }
static void Trading_Reset ()                            { RiTradingGet ().Reset (); }

RI_REGISTER_SAVE_EXTENSION ( "B5.trading", 1, Trading_Save, Trading_Load, Trading_Reset );
