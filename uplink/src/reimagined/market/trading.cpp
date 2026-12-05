// ReImagined: player trading rules and the regulator. See trading.h.

#include <math.h>
#include <string.h>

#include <algorithm>

#include "reimagined/market/trading.h"
#include "reimagined/core/saveio.h"

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

RiTradeTuning::RiTradeTuning ()
    : volScale ( 1.75 ), horizonPower ( 0.35 ), volMarkup ( 1.12 ), crashPerDay ( 0.0022 ), crashDrop ( 0.35 ), spread ( 0.06 ), minPremiumPct ( 0.003 ),
      limitBase ( 20000 ), limitPerRating ( 6000 ), maxOptions ( 16 ),
      smallProfit ( 1000 ), baseChance ( 0.35 ), sizeChance ( 0.45 ), sizeFull ( 40000 ), priorChance ( 0.25 ),
      fineShare ( 0.30 ), finePerPrior ( 0.15 ), fineMax ( 0.75 ), banAtPriors ( 3 ), banDays ( 14 ),
      priorDecayDays ( 30 ), gainerWeight ( 0.6 ), afterHours ( 12 ), reviewMinHours ( 24 ), reviewMaxHours ( 72 )
{
    static const int strikes [RI_TRADE_NUM_STRIKES] = { -20, -10, 0, 10, 20 };
    static const int expiries [RI_TRADE_NUM_EXPIRIES] = { 3, 7, 14, 30 };
    for ( int i = 0; i < RI_TRADE_NUM_STRIKES; ++i )  strikePct [i] = strikes [i];
    for ( int i = 0; i < RI_TRADE_NUM_EXPIRIES; ++i ) expiryDays [i] = expiries [i];
}

RiTrading::RiTrading () : riskFn ( NULL )
{
    Reset ();
}

void RiTrading::Reset ()
{
    options.clear ();
    lots.clear ();
    cases.clear ();
    shocks.clear ();
    nextId = 1;
    priors = 0;
    lastFindingHour = 0;
    bannedUntil = 0;
    realised = 0;
    flaggedTotal = 0;
    finesTotal = 0;
}

RiTrading &RiTradingGet ()
{
    static RiTrading trading;
    return trading;
}


// === Pricing ==================================================================

static double NormCdf ( double x )
{
    return 0.5 * erfc ( -x / sqrt ( 2.0 ) );
}

double RiTrading::Intrinsic ( int kind, double spot, double strike )
{
    double v = kind == RI_TRADE_PUT ? strike - spot : spot - strike;
    return v > 0 ? v : 0;
}

double RiTrading::OptionValue ( int kind, double spot, double strike, double sigmaT )
{
    if ( strike <= 0 ) return 0;
    if ( spot <= 0 ) return kind == RI_TRADE_PUT ? strike : 0;
    if ( sigmaT < 1e-9 ) return Intrinsic ( kind, spot, strike );

    double d1 = ( log ( spot / strike ) + 0.5 * sigmaT * sigmaT ) / sigmaT;
    double d2 = d1 - sigmaT;
    double call = spot * NormCdf ( d1 ) - strike * NormCdf ( d2 );
    double v = kind == RI_TRADE_PUT ? call - spot + strike : call;
    double floor = Intrinsic ( kind, spot, strike );
    return v > floor ? v : floor;
}

double RiTrading::SigmaT ( const RiMktCompany &c, double hours ) const
{
    if ( hours <= 0 ) return 0;
    // A shock's extra volatility fades within days; long options see less of it.
    double extra = ( c.volMult > 1.0 ? c.volMult - 1.0 : 0.0 ) * ( hours > 48.0 ? 48.0 / hours : 1.0 );
    double daily = tuning.volScale * c.baseVol * ( 1.0 + extra ) * sqrt ( 24.0 );
    // Prices are pulled back toward fair value, so the spread of outcomes grows
    // more slowly than the square root of time once past a day.
    double days = hours / 24.0;
    double spreadOverTime = days < 1.0 ? sqrt ( days ) : pow ( days, tuning.horizonPower );
    return tuning.volMarkup * daily * spreadOverTime;
}

// Black-Scholes knows nothing about hackers. A put also insures against
// somebody destroying the company's systems before expiry, and the desk
// charges for that: more for a company that is already under attack.
double RiTrading::Model ( const RiMktCompany &c, int kind, double strike, double hours ) const
{
    double v = OptionValue ( kind, c.price, strike, SigmaT ( c, hours ) );
    if ( kind == RI_TRADE_PUT && hours > 0 ) {
        double afterCrash = strike - c.price * ( 1.0 - tuning.crashDrop );
        if ( afterCrash > 0 ) {
            double chance = tuning.crashPerDay * ( hours / 24.0 ) * ( 1.0 + 0.5 * ( c.attacksThisMonth > 4 ? 4 : c.attacksThisMonth ) );
            if ( chance > 0.5 ) chance = 0.5;
            v += chance * afterCrash;
        }
    }
    return v;
}

double RiTrading::Ask ( const RiMktCompany &c, int kind, double strike, double hours ) const
{
    double v = Model ( c, kind, strike, hours );
    double floor = c.price * tuning.minPremiumPct;
    return v > floor ? v : floor;
}

double RiTrading::Bid ( const RiMktCompany &c, int kind, double strike, double hours ) const
{
    return Model ( c, kind, strike, hours ) * ( 1.0 - tuning.spread );
}

double RiTrading::StrikeFor ( const RiMktCompany &c, int slot ) const
{
    if ( slot < 0 ) slot = 0;
    if ( slot >= RI_TRADE_NUM_STRIKES ) slot = RI_TRADE_NUM_STRIKES - 1;
    double strike = floor ( c.price * ( 1.0 + tuning.strikePct [slot] / 100.0 ) + 0.5 );
    return strike < 1 ? 1 : strike;
}


// === Options ==================================================================

double RiTrading::NotionalLimit ( int ratingLevel ) const
{
    if ( ratingLevel < 0 ) ratingLevel = 0;
    return tuning.limitBase + tuning.limitPerRating * ratingLevel;
}

double RiTrading::NotionalUsed ( const char *company ) const
{
    double used = 0;
    for ( size_t i = 0; i < options.size (); ++i )
        if ( options [i].company == company ) used += options [i].notional;
    return used;
}

int RiTrading::PremiumFor ( const RiMktCompany &c, int kind, double strike, int days, int qty ) const
{
    if ( ( kind != RI_TRADE_CALL && kind != RI_TRADE_PUT ) || strike < 1 || days < 1 || days > 365 || qty < 1 ) return 0;
    double total = ceil ( Ask ( c, kind, strike, days * 24.0 ) * qty );
    if ( total < 1 ) total = 1;
    if ( total > 2000000000.0 ) return 0;
    return (int) total;
}

int RiTrading::CheckOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                             int64_t hour, int cash, int ratingLevel, int *cost ) const
{
    if ( cost ) *cost = 0;
    if ( Banned ( hour ) ) return RI_TRADE_BANNED;
    if ( !c.IsTrading () ) return RI_TRADE_NOT_TRADING;
    if ( qty > 1000000 ) return RI_TRADE_BAD_ORDER;
    // Strikes from a quarter to four times the price: anything further is not a market.
    if ( strike < c.price * 0.25 || strike > c.price * 4.0 ) return RI_TRADE_BAD_ORDER;
    int premium = PremiumFor ( c, kind, strike, days, qty );
    if ( premium <= 0 ) return RI_TRADE_BAD_ORDER;
    if ( cost ) *cost = premium;
    if ( (int) options.size () >= tuning.maxOptions ) return RI_TRADE_TOO_MANY;
    if ( NotionalUsed ( c.name.c_str () ) + qty * c.price > NotionalLimit ( ratingLevel ) + 0.5 ) return RI_TRADE_OVER_LIMIT;
    if ( premium > cash ) return RI_TRADE_NO_CASH;
    return RI_TRADE_OK;
}

int RiTrading::BuyOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                           int64_t hour, int cash, int ratingLevel, int *cost, int *id )
{
    int premium = 0;
    int result = CheckOption ( c, kind, strike, days, qty, hour, cash, ratingLevel, &premium );
    if ( cost ) *cost = premium;
    if ( result != RI_TRADE_OK ) return result;

    RiOptionPos pos;
    pos.id = nextId++;
    pos.company = c.name;
    pos.kind = kind;
    pos.strike = strike;
    pos.qty = qty;
    pos.openHour = hour;
    pos.expiryHour = hour + (int64_t) days * 24;
    pos.premium = premium;
    pos.notional = qty * c.price;
    pos.taint = TaintAtOpen ( c.name.c_str (), kind == RI_TRADE_CALL, hour );
    options.push_back ( pos );
    if ( id ) *id = pos.id;
    return RI_TRADE_OK;
}

const RiOptionPos *RiTrading::GetOption ( int index ) const
{
    return ( index >= 0 && index < (int) options.size () ) ? &options [index] : NULL;
}

const RiOptionPos *RiTrading::FindOption ( int id ) const
{
    for ( size_t i = 0; i < options.size (); ++i )
        if ( options [i].id == id ) return &options [i];
    return NULL;
}

int RiTrading::OptionWorth ( const RiOptionPos &pos, const RiMarket &market, int64_t hour ) const
{
    const RiMktCompany *c = market.Find ( pos.company.c_str () );
    if ( !c || !c->IsTrading () ) return 0;
    double hours = (double) ( pos.expiryHour - hour );
    if ( hours < 0 ) hours = 0;
    double worth = floor ( Bid ( *c, pos.kind, pos.strike, hours ) * pos.qty );
    if ( worth > 2000000000.0 ) worth = 2000000000.0;
    return worth > 0 ? (int) worth : 0;
}

int RiTrading::CloseOption ( int id, RiMarket &market, int64_t hour, RiSettlement *out )
{
    for ( size_t i = 0; i < options.size (); ++i ) {
        if ( options [i].id != id ) continue;
        const RiMktCompany *c = market.Find ( options [i].company.c_str () );
        if ( !c || !c->IsTrading () ) return RI_TRADE_NOT_TRADING;

        RiSettlement s;
        s.pos = options [i];
        s.payout = OptionWorth ( options [i], market, hour );
        s.profit = s.payout - s.pos.premium;
        s.expired = false;
        options.erase ( options.begin () + i );
        s.opensCase = Realise ( s.pos.company.c_str (), s.pos.kind, s.profit, s.pos.taint, hour, market );
        if ( out ) *out = s;
        return RI_TRADE_OK;
    }
    return RI_TRADE_NOT_FOUND;
}

void RiTrading::Expire ( RiMarket &market, int64_t hour, std::vector<RiSettlement> &out )
{
    for ( size_t i = 0; i < options.size (); ) {
        if ( hour < options [i].expiryHour ) { ++i; continue; }

        const RiMktCompany *c = market.Find ( options [i].company.c_str () );
        if ( c && c->life == RI_LIFE_ADMINISTRATION ) { ++i; continue; }       // wait for rescue or liquidation

        // A liquidated (or vanished) company's shares are worth nothing.
        double spot = ( c && c->IsListed () ) ? c->price : 0.0;

        RiSettlement s;
        s.pos = options [i];
        double pay = floor ( Intrinsic ( s.pos.kind, spot, s.pos.strike ) * s.pos.qty );
        if ( pay > 2000000000.0 ) pay = 2000000000.0;
        s.payout = (int) pay;
        s.profit = s.payout - s.pos.premium;
        s.expired = true;
        options.erase ( options.begin () + i );
        s.opensCase = Realise ( s.pos.company.c_str (), s.pos.kind, s.profit, s.pos.taint, hour, market );
        out.push_back ( s );
    }
    Forget ( hour );
}


// === Shares ===================================================================

int RiTrading::LotShares ( const char *company ) const
{
    int n = 0;
    for ( size_t i = 0; i < lots.size (); ++i )
        if ( lots [i].company == company ) n += lots [i].qty;
    return n;
}

bool RiTrading::OnShareTrade ( const char *company, int qty, double price, int64_t hour, RiMarket &market )
{
    if ( !company || qty == 0 ) return false;

    if ( qty > 0 ) {
        RiShareLot lot;
        lot.company = company;
        lot.qty = qty;
        lot.price = price;
        lot.openHour = hour;
        lot.taint = TaintAtOpen ( company, true, hour );
        lots.push_back ( lot );
        return false;
    }

    // Sold: oldest lots first. Shares held from before this book existed have
    // no lot and nothing to compare.
    int left = -qty;
    double profit = 0, tainted = 0, taint = 0;
    for ( size_t i = 0; i < lots.size () && left > 0; ) {
        if ( lots [i].company != company ) { ++i; continue; }
        int n = lots [i].qty < left ? lots [i].qty : left;
        double gain = n * ( price - lots [i].price );
        profit += gain;
        if ( lots [i].taint > 0 && gain > 0 ) {
            tainted += gain;
            if ( lots [i].taint > taint ) taint = lots [i].taint;
        }
        lots [i].qty -= n;
        left -= n;
        if ( lots [i].qty <= 0 ) lots.erase ( lots.begin () + i );
        else ++i;
    }

    realised += (int64_t) floor ( profit + 0.5 );
    if ( tainted <= 0 ) return false;
    // Only the tainted part goes on file; the total was counted above.
    int64_t before = realised;
    bool opened = Realise ( company, RI_TRADE_SHARE, (int) Clamp ( tainted, 0, 2000000000.0 ), taint, hour, market );
    realised = before;
    return opened;
}


// === Regulator ================================================================

double RiTrading::TaintForAge ( int64_t age ) const
{
    if ( age < 0 )          return 0;
    if ( age <= 24 )        return 1.0;
    if ( age <= 72 )        return 0.7;
    if ( age <= 7 * 24 )    return 0.4;
    if ( age <= 30 * 24 )   return 0.15;
    return 0.05;
}

// A position opened in the hours after the player's hack, while the price is
// still on its way, is as tainted as one opened just before.
double RiTrading::TaintAtOpen ( const char *company, bool bullish, int64_t hour ) const
{
    double taint = 0;
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        const RiTradeShock &s = shocks [i];
        if ( hour < s.hour || hour - s.hour > tuning.afterHours ) continue;
        if ( !bullish && s.victim == company ) taint = 1.0;
        if ( bullish && std::find ( s.gainers.begin (), s.gainers.end (), company ) != s.gainers.end () )
            taint = std::max ( taint, tuning.gainerWeight );
    }
    return taint;
}

void RiTrading::OnPlayerShock ( const char *victim, const std::vector<std::string> &gainers, int64_t hour )
{
    if ( !victim || !*victim ) return;

    for ( size_t i = 0; i < options.size (); ++i ) {
        RiOptionPos &o = options [i];
        if ( o.openHour > hour ) continue;
        double t = 0;
        if ( o.kind == RI_TRADE_PUT && o.company == victim )
            t = TaintForAge ( hour - o.openHour );
        else if ( o.kind == RI_TRADE_CALL && std::find ( gainers.begin (), gainers.end (), o.company ) != gainers.end () )
            t = TaintForAge ( hour - o.openHour ) * tuning.gainerWeight;
        if ( t > o.taint ) o.taint = t;
    }

    for ( size_t i = 0; i < lots.size (); ++i ) {
        RiShareLot &l = lots [i];
        if ( l.openHour > hour ) continue;
        if ( std::find ( gainers.begin (), gainers.end (), l.company ) == gainers.end () ) continue;
        double t = TaintForAge ( hour - l.openHour ) * tuning.gainerWeight;
        if ( t > l.taint ) l.taint = t;
    }

    RiTradeShock s;
    s.victim = victim;
    s.gainers = gainers;
    s.hour = hour;
    shocks.push_back ( s );
    Forget ( hour );
}

void RiTrading::Forget ( int64_t hour )
{
    for ( size_t i = 0; i < shocks.size (); )
        if ( hour - shocks [i].hour > tuning.afterHours ) shocks.erase ( shocks.begin () + i );
        else ++i;
}

bool RiTrading::Realise ( const char *company, int kind, int profit, double taint, int64_t hour, RiMarket &market )
{
    realised += profit;
    if ( taint <= 0 || profit < tuning.smallProfit ) return false;

    RiRegCase file;
    file.company = company;
    file.kind = kind;
    file.profit = profit;
    file.taint = taint;
    int span = tuning.reviewMaxHours - tuning.reviewMinHours;
    file.reviewHour = hour + tuning.reviewMinHours + ( span > 0 ? (int) market.RandInt ( (uint32_t) span + 1 ) : 0 );
    cases.push_back ( file );
    return true;
}

double RiTrading::FlagChance ( double taint, int profit, double companyHeat, double knob ) const
{
    double size = tuning.sizeFull > 0 ? Clamp ( profit / tuning.sizeFull, 0.0, 1.0 ) : 1.0;
    double chance = taint * ( tuning.baseChance + tuning.sizeChance * size )
                  * ( 1.0 + tuning.priorChance * priors )
                  * ( 1.0 + Clamp ( companyHeat, 0.0, 100.0 ) / 200.0 )
                  * knob;
    return Clamp ( chance, 0.0, 0.95 );
}

const RiRegCase *RiTrading::GetCase ( int index ) const
{
    return ( index >= 0 && index < (int) cases.size () ) ? &cases [index] : NULL;
}

void RiTrading::Review ( RiMarket &market, int64_t hour, double knob, std::vector<RiRegVerdict> &out )
{
    // Old findings are forgotten one at a time.
    if ( priors > 0 && tuning.priorDecayDays > 0 && hour - lastFindingHour >= (int64_t) tuning.priorDecayDays * 24 ) {
        --priors;
        lastFindingHour = hour;
    }

    for ( size_t i = 0; i < cases.size (); ) {
        if ( hour < cases [i].reviewHour ) { ++i; continue; }

        RiRegVerdict v;
        v.file = cases [i];
        cases.erase ( cases.begin () + i );

        const RiMktCompany *c = market.Find ( v.file.company.c_str () );
        double risk = riskFn ? riskFn ( v.file.company.c_str () ) : 1.0;      // ReImagined (Batch 4): front companies
        double chance = FlagChance ( v.file.taint, v.file.profit, c ? c->heat : 0.0, knob * ( risk > 0 ? risk : 1.0 ) );
        v.flagged = market.RandUnit () < chance;

        if ( v.flagged ) {
            double share = Clamp ( tuning.fineShare + tuning.finePerPrior * priors, 0.0, tuning.fineMax );
            v.fine = (int) floor ( v.file.profit * share + 0.5 );
            v.fedHeat = (int) Clamp ( 4.0 + v.file.profit / 5000.0, 4.0, 20.0 );
            ++priors;
            lastFindingHour = hour;
            flaggedTotal += v.file.profit;
            if ( priors >= tuning.banAtPriors && tuning.banDays > 0 ) {
                bannedUntil = hour + (int64_t) tuning.banDays * 24;
                v.banned = true;
            }
        }
        v.priors = priors;
        out.push_back ( v );
    }
}


// === Persistence ================================================================
// Block "B5.trading" v1.

static void WDouble ( FILE *f, double v )   { fwrite ( &v, sizeof ( v ), 1, f ); }
static bool RDouble ( FILE *f, double &v )  { return fread ( &v, sizeof ( v ), 1, f ) == 1 && v == v; }

void RiTrading::Save ( FILE *file ) const
{
    RiWriteInt ( file, nextId );
    RiWriteInt ( file, priors );
    RiWriteI64 ( file, lastFindingHour );
    RiWriteI64 ( file, bannedUntil );
    RiWriteI64 ( file, realised );
    RiWriteI64 ( file, flaggedTotal );
    RiWriteI64 ( file, finesTotal );

    RiWriteInt ( file, (int32_t) options.size () );
    for ( size_t i = 0; i < options.size (); ++i ) {
        const RiOptionPos &o = options [i];
        RiWriteInt ( file, o.id );          RiWriteStr ( file, o.company );     RiWriteInt ( file, o.kind );
        WDouble ( file, o.strike );         RiWriteInt ( file, o.qty );
        RiWriteI64 ( file, o.openHour );    RiWriteI64 ( file, o.expiryHour );
        RiWriteInt ( file, o.premium );     WDouble ( file, o.notional );       WDouble ( file, o.taint );
    }

    RiWriteInt ( file, (int32_t) lots.size () );
    for ( size_t i = 0; i < lots.size (); ++i ) {
        const RiShareLot &l = lots [i];
        RiWriteStr ( file, l.company );     RiWriteInt ( file, l.qty );         WDouble ( file, l.price );
        RiWriteI64 ( file, l.openHour );    WDouble ( file, l.taint );
    }

    RiWriteInt ( file, (int32_t) cases.size () );
    for ( size_t i = 0; i < cases.size (); ++i ) {
        const RiRegCase &c = cases [i];
        RiWriteStr ( file, c.company );     RiWriteInt ( file, c.kind );        RiWriteInt ( file, c.profit );
        WDouble ( file, c.taint );          RiWriteI64 ( file, c.reviewHour );
    }

    RiWriteInt ( file, (int32_t) shocks.size () );
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        const RiTradeShock &s = shocks [i];
        RiWriteStr ( file, s.victim );      RiWriteI64 ( file, s.hour );
        RiWriteInt ( file, (int32_t) s.gainers.size () );
        for ( size_t g = 0; g < s.gainers.size (); ++g ) RiWriteStr ( file, s.gainers [g] );
    }
}

bool RiTrading::Load ( FILE *file, int version )
{
    Reset ();
    if ( version < 1 ) return false;

    int32_t n = 0;
    if ( !RiReadInt ( file, n ) || n < 1 ) return false;
    nextId = n;
    if ( !RiReadInt ( file, n ) || n < 0 || n > 1000 ) return false;
    priors = n;
    if ( !RiReadI64 ( file, lastFindingHour ) || !RiReadI64 ( file, bannedUntil ) ) return false;
    if ( !RiReadI64 ( file, realised ) || !RiReadI64 ( file, flaggedTotal ) || !RiReadI64 ( file, finesTotal ) ) return false;

    if ( !RiReadCount ( file, n, 10000 ) ) return false;
    options.resize ( (size_t) n );
    for ( size_t i = 0; i < options.size (); ++i ) {
        RiOptionPos &o = options [i];
        int32_t id = 0, kind = 0, qty = 0, premium = 0;
        if ( !RiReadInt ( file, id ) || !RiReadStr ( file, o.company, 4096 ) || !RiReadInt ( file, kind ) ) return false;
        if ( !RDouble ( file, o.strike ) || !RiReadInt ( file, qty ) ) return false;
        if ( !RiReadI64 ( file, o.openHour ) || !RiReadI64 ( file, o.expiryHour ) ) return false;
        if ( !RiReadInt ( file, premium ) || !RDouble ( file, o.notional ) || !RDouble ( file, o.taint ) ) return false;
        if ( ( kind != RI_TRADE_CALL && kind != RI_TRADE_PUT ) || qty < 1 || premium < 0 || o.strike <= 0 ) return false;
        o.id = id; o.kind = kind; o.qty = qty; o.premium = premium;
        o.taint = Clamp ( o.taint, 0.0, 1.0 );
        if ( o.id >= nextId ) nextId = o.id + 1;
    }

    if ( !RiReadCount ( file, n, 100000 ) ) return false;
    lots.resize ( (size_t) n );
    for ( size_t i = 0; i < lots.size (); ++i ) {
        RiShareLot &l = lots [i];
        int32_t qty = 0;
        if ( !RiReadStr ( file, l.company, 4096 ) || !RiReadInt ( file, qty ) || !RDouble ( file, l.price ) ) return false;
        if ( !RiReadI64 ( file, l.openHour ) || !RDouble ( file, l.taint ) ) return false;
        if ( qty < 1 ) return false;
        l.qty = qty;
        l.taint = Clamp ( l.taint, 0.0, 1.0 );
    }

    if ( !RiReadCount ( file, n, 10000 ) ) return false;
    cases.resize ( (size_t) n );
    for ( size_t i = 0; i < cases.size (); ++i ) {
        RiRegCase &c = cases [i];
        int32_t kind = 0, profit = 0;
        if ( !RiReadStr ( file, c.company, 4096 ) || !RiReadInt ( file, kind ) || !RiReadInt ( file, profit ) ) return false;
        if ( !RDouble ( file, c.taint ) || !RiReadI64 ( file, c.reviewHour ) ) return false;
        c.kind = kind; c.profit = profit;
        c.taint = Clamp ( c.taint, 0.0, 1.0 );
    }

    if ( !RiReadCount ( file, n, 10000 ) ) return false;
    shocks.resize ( (size_t) n );
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        RiTradeShock &s = shocks [i];
        int32_t g = 0;
        if ( !RiReadStr ( file, s.victim, 4096 ) || !RiReadI64 ( file, s.hour ) || !RiReadCount ( file, g, 64 ) ) return false;
        s.gainers.resize ( (size_t) g );
        for ( size_t k = 0; k < s.gainers.size (); ++k )
            if ( !RiReadStr ( file, s.gainers [k], 4096 ) ) return false;
    }
    return true;
}
