// ReImagined: player trading rules and the FCC. See trading.h.

#include <math.h>
#include <string.h>
#include <algorithm>
#include "reimagined/market/trading.h"
#include "reimagined/core/saveio.h"

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
static int ClampInt ( int v, int lo, int hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

RiTradeTuning::RiTradeTuning ()
    : volScale ( 1.75 ), horizonPower ( 0.35 ), volMarkup ( 1.12 ), crashPerDay ( 0.0022 ), crashDrop ( 0.35 ), spread ( 0.06 ), minPremiumPct ( 0.003 ),
      limitBase ( 20000 ), limitPerRating ( 6000 ), maxOptions ( 16 ),
      smallProfit ( 1000 ), baseChance ( 0.35 ), sizeChance ( 0.45 ), sizeFull ( 40000 ), priorChance ( 0.25 ),
      fineShare ( 0.30 ), finePerPrior ( 0.15 ), fineMax ( 0.75 ), banAtPriors ( 3 ), banDays ( 14 ),
      priorDecayDays ( 30 ), gainerWeight ( 0.6 ), afterHours ( 12 ), reviewMinHours ( 24 ), reviewMaxHours ( 72 ),
      brokerFee ( 0.005 ), impactThreshold ( 0.05 ), impactCoefficient ( 0.08 ), impactMax ( 0.12 ), impactSuspicion ( 3.0 ),
      shortFeePerDay ( 2 ), shortMargin ( 0.5 ), auditBase ( 0.08 ), auditPerTamper ( 0.06 ), auditEvasion ( 0.002 ),
      deleteAuditChance ( 0.18 ), delayHours ( 48 ), fabricatedChance ( 0.22 ), alertMovePct ( 5.0 ),
      npcCaseChance ( 20 ), previewAccuracy ( 70 ), previewRarity ( 4 ),
      tamperEditCost ( 100 ), tamperDeleteCost ( 500 ), fabricationCost ( 3000 )
{
    static const int strikes [RI_TRADE_NUM_STRIKES] = { -20, -10, 0, 10, 20 };
    static const int expiries [RI_TRADE_NUM_EXPIRIES] = { 3, 7, 14, 30 };
    for ( int i = 0; i < RI_TRADE_NUM_STRIKES; ++i ) strikePct [i] = strikes [i];
    for ( int i = 0; i < RI_TRADE_NUM_EXPIRIES; ++i ) expiryDays [i] = expiries [i];
}

RiTrading::RiTrading () : riskFn ( NULL )
{
    Reset ();
}

void RiTrading::Reset ()
{
    options.clear (); lots.clear (); shorts.clear (); cases.clear (); shocks.clear ();
    watch.clear (); orders.clear (); previews.clear (); pnl.clear ();
    nextId = 1; nextCaseId = 1; nextOrderId = 1;
    priors = 0; burnerEdits = 0;
    lastFindingHour = 0; bannedUntil = 0;
    realised = 0; flaggedTotal = 0; finesTotal = 0;
    closedTrades = 0; winningTrades = 0; reviewedCases = 0;
}

RiTrading &RiTradingGet () { static RiTrading trading; return trading; }

// === Pricing and market impact ==============================================

static double NormCdf ( double x ) { return 0.5 * erfc ( -x / sqrt ( 2.0 ) ); }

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

double RiTrading::ImpactPrice ( double spot, int qty, double dailyVolume, bool buy,
                                double threshold, double coefficient, double maximum )
{
    if ( spot <= 0 || qty <= 0 || dailyVolume <= 0 ) return spot;
    double excess = qty / dailyVolume - threshold;
    if ( excess <= 0 ) return spot;
    double move = Clamp ( coefficient * sqrt ( excess ), 0.0, maximum );
    return spot * ( 1.0 + ( buy ? move : -move ) );
}

double RiTrading::ImpactPrice ( const RiMktCompany &c, int qty, bool buy ) const
{
    // Company::size is the existing shares-outstanding proxy. Two percent of it
    // changing hands in a day is deliberately a deep, liquid baseline.
    double volume = ( c.size > 0 ? c.size : 100 ) * 0.02;
    return ImpactPrice ( c.price, qty, volume, buy, tuning.impactThreshold, tuning.impactCoefficient, tuning.impactMax );
}

double RiTrading::SigmaT ( const RiMktCompany &c, double hours ) const
{
    if ( hours <= 0 ) return 0;
    double extra = ( c.volMult > 1.0 ? c.volMult - 1.0 : 0.0 ) * ( hours > 48.0 ? 48.0 / hours : 1.0 );
    double daily = tuning.volScale * c.baseVol * ( 1.0 + extra ) * sqrt ( 24.0 );
    double days = hours / 24.0;
    double spreadOverTime = days < 1.0 ? sqrt ( days ) : pow ( days, tuning.horizonPower );
    return tuning.volMarkup * daily * spreadOverTime;
}

double RiTrading::Model ( const RiMktCompany &c, int kind, double strike, double hours ) const
{
    double v = OptionValue ( kind, c.price, strike, SigmaT ( c, hours ) );
    if ( kind == RI_TRADE_PUT && hours > 0 && c.name != RI_TRADE_INDEX ) {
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
double RiTrading::Bid ( const RiMktCompany &c, int kind, double strike, double hours ) const { return Model ( c, kind, strike, hours ) * ( 1.0 - tuning.spread ); }

double RiTrading::StrikeFor ( const RiMktCompany &c, int slot ) const
{
    slot = ClampInt ( slot, 0, RI_TRADE_NUM_STRIKES - 1 );
    double strike = floor ( c.price * ( 1.0 + tuning.strikePct [slot] / 100.0 ) + 0.5 );
    return strike < 1 ? 1 : strike;
}

bool RiTrading::Underlying ( const RiMarket &market, const char *name, RiMktCompany &synthetic ) const
{
    if ( !name ) return false;
    if ( strcmp ( name, RI_TRADE_INDEX ) != 0 ) {
        const RiMktCompany *c = market.Find ( name );
        if ( !c ) return false;
        synthetic = *c;
        return true;
    }
    synthetic = RiMktCompany ();
    synthetic.name = RI_TRADE_INDEX;
    synthetic.price = market.Index ();
    synthetic.fair = synthetic.price;
    synthetic.dayOpen = synthetic.price;
    synthetic.prevClose = synthetic.price;
    synthetic.baseVol = 0.006;
    synthetic.beta = 1.0;
    synthetic.size = 100000;
    synthetic.life = RI_LIFE_STABLE;
    synthetic.nextEarningsDay = 0;
    return synthetic.price > 0;
}

// === Options =================================================================

double RiTrading::NotionalLimit ( int ratingLevel ) const { return tuning.limitBase + tuning.limitPerRating * ( ratingLevel < 0 ? 0 : ratingLevel ); }
double RiTrading::NotionalUsed ( const char *company ) const
{
    double used = 0;
    for ( size_t i = 0; i < options.size (); ++i ) if ( options [i].company == company ) used += options [i].notional;
    return used;
}

int RiTrading::PremiumFor ( const RiMktCompany &c, int kind, double strike, int days, int qty ) const
{
    if ( ( kind != RI_TRADE_CALL && kind != RI_TRADE_PUT ) || strike < 1 || days < 1 || days > 365 || qty < 1 ) return 0;
    double impact = c.price > 0 ? ImpactPrice ( c, qty, true ) / c.price : 1.0;
    double total = ceil ( Ask ( c, kind, strike, days * 24.0 ) * qty * impact );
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
    pos.id = nextId++; pos.company = c.name; pos.kind = kind; pos.strike = strike; pos.qty = qty;
    pos.openHour = hour; pos.expiryHour = hour + (int64_t) days * 24;
    pos.premium = premium; pos.notional = qty * c.price;
    pos.taint = c.name == RI_TRADE_INDEX ? 0 : TaintAtOpen ( c.name.c_str (), kind == RI_TRADE_CALL, hour );
    options.push_back ( pos );
    if ( id ) *id = pos.id;
    return RI_TRADE_OK;
}

const RiOptionPos *RiTrading::GetOption ( int index ) const { return index >= 0 && index < (int) options.size () ? &options [index] : NULL; }
RiOptionPos *RiTrading::FindOption ( int id )
{
    for ( size_t i = 0; i < options.size (); ++i ) if ( options [i].id == id ) return &options [i];
    return NULL;
}
const RiOptionPos *RiTrading::FindOption ( int id ) const
{
    for ( size_t i = 0; i < options.size (); ++i ) if ( options [i].id == id ) return &options [i];
    return NULL;
}

int RiTrading::OptionWorth ( const RiOptionPos &pos, const RiMarket &market, int64_t hour ) const
{
    RiMktCompany temp;
    if ( !Underlying ( market, pos.company.c_str (), temp ) || !temp.IsTrading () ) return 0;
    double hours = (double) ( pos.expiryHour - hour );
    if ( hours < 0 ) hours = 0;
    double worth = floor ( Bid ( temp, pos.kind, pos.strike, hours ) * pos.qty );
    if ( worth > 2000000000.0 ) worth = 2000000000.0;
    return worth > 0 ? (int) worth : 0;
}

void RiTrading::RecordClose ( int profit, int64_t hour )
{
    ++closedTrades;
    if ( profit > 0 ) ++winningTrades;
    if ( pnl.empty () || pnl.back ().hour != hour ) {
        RiPnlPoint p; p.hour = hour; p.realised = realised; pnl.push_back ( p );
        if ( pnl.size () > 512 ) pnl.erase ( pnl.begin () );
    }
    else pnl.back ().realised = realised;
}

int RiTrading::CloseOption ( int id, RiMarket &market, int64_t hour, RiSettlement *out )
{
    for ( size_t i = 0; i < options.size (); ++i ) {
        if ( options [i].id != id ) continue;
        RiMktCompany temp;
        if ( !Underlying ( market, options [i].company.c_str (), temp ) || !temp.IsTrading () ) return RI_TRADE_NOT_TRADING;
        RiSettlement s;
        s.pos = options [i]; s.payout = OptionWorth ( options [i], market, hour ); s.profit = s.payout - s.pos.premium;
        options.erase ( options.begin () + i );
        s.opensCase = Realise ( s.pos.company.c_str (), s.pos.kind, s.profit, s.pos.taint, hour, market );
        RecordClose ( s.profit, hour );
        if ( out ) *out = s;
        return RI_TRADE_OK;
    }
    return RI_TRADE_NOT_FOUND;
}

void RiTrading::Expire ( RiMarket &market, int64_t hour, std::vector<RiSettlement> &out )
{
    for ( size_t i = 0; i < options.size (); ) {
        if ( hour < options [i].expiryHour ) { ++i; continue; }
        RiMktCompany temp;
        bool found = Underlying ( market, options [i].company.c_str (), temp );
        if ( found && temp.life == RI_LIFE_ADMINISTRATION ) { ++i; continue; }
        double spot = found && temp.IsListed () ? temp.price : 0.0;
        RiSettlement s;
        s.pos = options [i];
        double pay = floor ( Intrinsic ( s.pos.kind, spot, s.pos.strike ) * s.pos.qty );
        if ( pay > 2000000000.0 ) pay = 2000000000.0;
        s.payout = (int) pay; s.profit = s.payout - s.pos.premium; s.expired = true;
        options.erase ( options.begin () + i );
        s.opensCase = Realise ( s.pos.company.c_str (), s.pos.kind, s.profit, s.pos.taint, hour, market );
        RecordClose ( s.profit, hour );
        out.push_back ( s );
    }
    Forget ( hour );
}

// === Shares and shorts =======================================================

int RiTrading::LotShares ( const char *company ) const
{
    int n = 0;
    for ( size_t i = 0; i < lots.size (); ++i ) if ( lots [i].company == company ) n += lots [i].qty;
    return n;
}

bool RiTrading::OnShareTrade ( const char *company, int qty, double price, int64_t hour, RiMarket &market )
{
    if ( !company || qty == 0 ) return false;
    if ( qty > 0 ) {
        RiShareLot lot;
        lot.company = company; lot.qty = qty; lot.price = price; lot.openHour = hour; lot.taint = TaintAtOpen ( company, true, hour );
        lots.push_back ( lot );
        return false;
    }
    int left = -qty;
    double profit = 0, tainted = 0, taint = 0;
    for ( size_t i = 0; i < lots.size () && left > 0; ) {
        if ( lots [i].company != company ) { ++i; continue; }
        int n = lots [i].qty < left ? lots [i].qty : left;
        double gain = n * ( price - lots [i].price );
        profit += gain;
        if ( lots [i].taint > 0 && gain > 0 ) { tainted += gain; if ( lots [i].taint > taint ) taint = lots [i].taint; }
        lots [i].qty -= n; left -= n;
        if ( lots [i].qty <= 0 ) lots.erase ( lots.begin () + i ); else ++i;
    }
    int p = (int) floor ( profit + 0.5 );
    realised += p; RecordClose ( p, hour );
    if ( tainted <= 0 ) return false;
    int64_t before = realised;
    bool opened = Realise ( company, RI_TRADE_SHARE, (int) Clamp ( tainted, 0, 2000000000.0 ), taint, hour, market );
    realised = before;
    return opened;
}

int RiTrading::OpenShort ( const RiMktCompany &c, int qty, int64_t hour, int cash, int *margin, int *id )
{
    if ( margin ) *margin = 0;
    if ( Banned ( hour ) ) return RI_TRADE_BANNED;
    if ( !c.IsTrading () || qty < 1 || qty > 1000000 || c.price <= 0 ) return RI_TRADE_BAD_ORDER;
    int need = (int) ceil ( qty * c.price * tuning.shortMargin );
    if ( need < 1 ) need = 1;
    if ( margin ) *margin = need;
    if ( need > cash ) return RI_TRADE_NO_CASH;
    RiShortPos s;
    s.id = nextId++; s.company = c.name; s.qty = qty; s.entry = c.price; s.openHour = hour;
    s.margin = need; s.lastFeeDay = (int) ( hour / 24 ); s.taint = TaintAtOpen ( c.name.c_str (), false, hour );
    shorts.push_back ( s );
    if ( id ) *id = s.id;
    return RI_TRADE_OK;
}

int RiTrading::CoverShort ( int id, RiMarket &market, int64_t hour, bool forced, RiShortSettlement *out )
{
    for ( size_t i = 0; i < shorts.size (); ++i ) {
        if ( shorts [i].id != id ) continue;
        const RiMktCompany *c = market.Find ( shorts [i].company.c_str () );
        if ( !forced && ( !c || !c->IsTrading () ) ) return RI_TRADE_NOT_TRADING;
        RiShortSettlement s;
        s.pos = shorts [i]; s.forced = forced;
        double spot = c && c->IsListed () ? c->price : 0.0;
        int days = (int) ( hour / 24 ) - s.pos.lastFeeDay;
        if ( days < 0 ) days = 0;
        s.pos.fees += ( days * tuning.shortFeePerDay * s.pos.qty + 99 ) / 100;
        s.profit = (int) floor ( s.pos.qty * ( s.pos.entry - spot ) ) - s.pos.fees;
        s.payout = s.pos.margin + s.profit;
        if ( s.payout < 0 ) s.payout = 0;
        shorts.erase ( shorts.begin () + i );
        s.opensCase = Realise ( s.pos.company.c_str (), RI_TRADE_SHORT, s.profit, s.pos.taint, hour, market );
        RecordClose ( s.profit, hour );
        if ( out ) *out = s;
        return RI_TRADE_OK;
    }
    return RI_TRADE_NOT_FOUND;
}

void RiTrading::UpdateShorts ( RiMarket &market, int64_t hour, std::vector<RiShortSettlement> &out )
{
    for ( size_t i = 0; i < shorts.size (); ) {
        RiShortPos &p = shorts [i];
        const RiMktCompany *c = market.Find ( p.company.c_str () );
        if ( c && c->life == RI_LIFE_ADMINISTRATION ) { ++i; continue; }
        double spot = c && c->IsListed () ? c->price : 0.0;
        int days = (int) ( hour / 24 ) - p.lastFeeDay;
        int fees = p.fees + ( days > 0 ? ( days * tuning.shortFeePerDay * p.qty + 99 ) / 100 : 0 );
        int available = p.margin + (int) floor ( p.qty * ( p.entry - spot ) ) - fees;
        if ( ( c && !c->IsListed () ) || available <= 0 ) {
            RiShortSettlement s;
            if ( CoverShort ( p.id, market, hour, true, &s ) == RI_TRADE_OK ) out.push_back ( s );
            i = 0; // ids need not be ordered after erase; bounded by the small book
        }
        else ++i;
    }
}

const RiShortPos *RiTrading::GetShort ( int index ) const { return index >= 0 && index < (int) shorts.size () ? &shorts [index] : NULL; }

// === Taint ==================================================================

double RiTrading::TaintForAge ( int64_t age ) const
{
    if ( age < 0 ) return 0;
    if ( age <= 24 ) return 1.0;
    if ( age <= 72 ) return 0.7;
    if ( age <= 7 * 24 ) return 0.4;
    if ( age <= 30 * 24 ) return 0.15;
    return 0.05;
}

double RiTrading::TaintAtOpen ( const char *company, bool bullish, int64_t hour ) const
{
    double taint = 0;
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        const RiTradeShock &s = shocks [i];
        if ( hour < s.hour || hour - s.hour > tuning.afterHours ) continue;
        if ( !bullish && s.victim == company ) taint = 1.0;
        if ( bullish && std::find ( s.gainers.begin (), s.gainers.end (), company ) != s.gainers.end () ) taint = std::max ( taint, tuning.gainerWeight );
    }
    return taint;
}

void RiTrading::OnPlayerShock ( const char *victim, const std::vector<std::string> &gainers, int64_t hour )
{
    if ( !victim || !*victim ) return;
    for ( size_t i = 0; i < options.size (); ++i ) {
        RiOptionPos &o = options [i];
        if ( o.openHour > hour || o.company == RI_TRADE_INDEX ) continue;
        double t = 0;
        if ( o.kind == RI_TRADE_PUT && o.company == victim ) t = TaintForAge ( hour - o.openHour );
        else if ( o.kind == RI_TRADE_CALL && std::find ( gainers.begin (), gainers.end (), o.company ) != gainers.end () ) t = TaintForAge ( hour - o.openHour ) * tuning.gainerWeight;
        if ( t > o.taint ) o.taint = t;
    }
    for ( size_t i = 0; i < lots.size (); ++i ) {
        RiShareLot &l = lots [i];
        if ( l.openHour > hour || std::find ( gainers.begin (), gainers.end (), l.company ) == gainers.end () ) continue;
        double t = TaintForAge ( hour - l.openHour ) * tuning.gainerWeight;
        if ( t > l.taint ) l.taint = t;
    }
    for ( size_t i = 0; i < shorts.size (); ++i ) {
        RiShortPos &s = shorts [i];
        if ( s.openHour <= hour && s.company == victim ) s.taint = std::max ( s.taint, TaintForAge ( hour - s.openHour ) );
    }
    RiTradeShock s; s.victim = victim; s.gainers = gainers; s.hour = hour; shocks.push_back ( s );
    Forget ( hour );
}

void RiTrading::OnPlayerPump ( const char *company, int64_t hour )
{
    if ( !company || !*company ) return;
    for ( size_t i = 0; i < options.size (); ++i )
        if ( options [i].openHour <= hour && options [i].kind == RI_TRADE_CALL && options [i].company == company )
            options [i].taint = std::max ( options [i].taint, TaintForAge ( hour - options [i].openHour ) );
    for ( size_t i = 0; i < lots.size (); ++i )
        if ( lots [i].openHour <= hour && lots [i].company == company )
            lots [i].taint = std::max ( lots [i].taint, TaintForAge ( hour - lots [i].openHour ) );
    RiTradeShock s; s.victim = ""; s.gainers.push_back ( company ); s.hour = hour; shocks.push_back ( s );
}

void RiTrading::Forget ( int64_t hour )
{
    for ( size_t i = 0; i < shocks.size (); )
        if ( hour - shocks [i].hour > tuning.afterHours ) shocks.erase ( shocks.begin () + i ); else ++i;
}

// === FCC caseload, review and tampering =====================================

int RiTrading::OpenCase ( const char *subject, const char *company, int kind, int profit, double taint,
                          bool npc, bool fabricated, int64_t hour, RiMarket &market )
{
    RiRegCase file;
    file.id = nextCaseId++; file.subject = subject ? subject : ""; file.company = company ? company : "";
    file.kind = kind; file.profit = profit; file.taint = Clamp ( taint, 0, 1 ); file.npc = npc; file.fabricated = fabricated;
    int span = tuning.reviewMaxHours - tuning.reviewMinHours;
    file.reviewHour = hour + tuning.reviewMinHours + ( span > 0 ? (int) market.RandInt ( (uint32_t) span + 1 ) : 0 );
    cases.push_back ( file );
    return file.id;
}

bool RiTrading::Realise ( const char *company, int kind, int profit, double taint, int64_t hour, RiMarket &market )
{
    realised += profit;
    if ( taint <= 0 || profit < tuning.smallProfit ) return false;
    OpenCase ( "PLAYER", company, kind, profit, taint, false, false, hour, market );
    return true;
}

void RiTrading::EnsureNpcCaseload ( RiMarket &market, int64_t hour )
{
    if ( !cases.empty () || market.NumCompanies () == 0 ) return;
    static const char *subjects [] = { "Nightshade", "Mole-7", "A. Broker", "Executive Chen", "Vega", "Director Shaw", "Cipher", "M. Futures" };
    for ( int i = 0; i < 8; ++i ) {
        const RiMktCompany *c = market.GetCompany ( (int) market.RandInt ( (uint32_t) market.NumCompanies () ) );
        int id = OpenCase ( subjects [i], c->name.c_str (), i % 3 == 0 ? RI_TRADE_PUT : RI_TRADE_SHARE,
                            1500 + (int) market.RandInt ( 35000 ), 0.25 + 0.08 * ( i % 7 ), true, false, hour, market );
        RiRegCase *file = FindDatabaseCase ( id );
        if ( file ) file->reviewHour = hour + 12 + i * 9;
    }
}

void RiTrading::OnNpcShock ( const char *company, const char *subject, int profit, int64_t hour, RiMarket &market )
{
    if ( !company || market.RandInt ( 100 ) >= (uint32_t) ClampInt ( tuning.npcCaseChance, 0, 100 ) ) return;
    OpenCase ( subject && *subject ? subject : "Unknown trader", company, RI_TRADE_PUT,
               profit < tuning.smallProfit ? tuning.smallProfit : profit, 0.35 + market.RandUnit () * 0.55, true, false, hour, market );
}

double RiTrading::FlagChance ( double taint, int profit, double companyHeat, double knob ) const
{
    double size = tuning.sizeFull > 0 ? Clamp ( profit / tuning.sizeFull, 0.0, 1.0 ) : 1.0;
    double chance = taint * ( tuning.baseChance + tuning.sizeChance * size ) * ( 1.0 + tuning.priorChance * priors )
                  * ( 1.0 + Clamp ( companyHeat, 0.0, 100.0 ) / 200.0 ) * knob;
    return Clamp ( chance, 0.0, 0.95 );
}

int RiTrading::NumCases () const
{
    int n = 0;
    for ( size_t i = 0; i < cases.size (); ++i ) if ( !cases [i].npc && cases [i].stage == RI_REG_REVIEW ) ++n;
    return n;
}

const RiRegCase *RiTrading::GetCase ( int index ) const
{
    for ( size_t i = 0; i < cases.size (); ++i ) {
        if ( cases [i].npc || cases [i].stage != RI_REG_REVIEW ) continue;
        if ( index-- == 0 ) return &cases [i];
    }
    return NULL;
}

const RiRegCase *RiTrading::GetDatabaseCase ( int index ) const { return index >= 0 && index < (int) cases.size () ? &cases [index] : NULL; }
RiRegCase *RiTrading::FindDatabaseCase ( int id )
{
    for ( size_t i = 0; i < cases.size (); ++i ) if ( cases [i].id == id ) return &cases [i];
    return NULL;
}
const RiRegCase *RiTrading::FindDatabaseCase ( int id ) const
{
    for ( size_t i = 0; i < cases.size (); ++i ) if ( cases [i].id == id ) return &cases [i];
    return NULL;
}

void RiTrading::Review ( RiMarket &market, int64_t hour, double knob, std::vector<RiRegVerdict> &out )
{
    if ( priors > 0 && tuning.priorDecayDays > 0 && hour - lastFindingHour >= (int64_t) tuning.priorDecayDays * 24 ) {
        --priors; lastFindingHour = hour;
    }
    for ( size_t i = 0; i < cases.size (); ++i ) {
        RiRegCase &file = cases [i];
        if ( file.stage != RI_REG_REVIEW || hour < file.reviewHour ) continue;
        RiRegVerdict v; v.file = file;
        const RiMktCompany *c = market.Find ( file.company.c_str () );
        double risk = riskFn ? riskFn ( file.company.c_str () ) : 1.0;      // ReImagined (Batch 4): front companies
        double chance = FlagChance ( file.taint, file.profit, c ? c->heat : 0.0, knob * ( risk > 0 ? risk : 1.0 ) );
        v.flagged = market.RandUnit () < chance;
        file.stage = v.flagged ? RI_REG_FINDING : RI_REG_NO_FINDING;
        ++reviewedCases;
        if ( v.flagged ) {
            v.fine = (int) floor ( file.profit * Clamp ( tuning.fineShare + tuning.finePerPrior * priors, 0.0, tuning.fineMax ) + 0.5 );
            v.fedHeat = (int) Clamp ( 4.0 + file.profit / 5000.0, 4.0, 20.0 );
            if ( !file.npc ) {
                ++priors; lastFindingHour = hour; flaggedTotal += file.profit;
                if ( priors >= tuning.banAtPriors && tuning.banDays > 0 ) {
                    int repeat = priors - tuning.banAtPriors + 1;
                    bannedUntil = hour + (int64_t) tuning.banDays * repeat * 24;
                    v.banned = true;
                }
            }
        }
        v.priors = priors; v.file.stage = file.stage; out.push_back ( v );
    }
}

int RiTrading::TamperCase ( int id, int action, int amount, int64_t hour, double evasion,
                            RiMarket &market, double knob, RiTamperResult &result )
{
    RiRegCase *file = FindDatabaseCase ( id );
    if ( !file || file->stage != RI_REG_REVIEW ) return RI_TRADE_NOT_FOUND;
    if ( action < RI_TAMPER_DELAY || action > RI_TAMPER_INFLATE ) return RI_TRADE_BAD_ORDER;
    if ( action == RI_TAMPER_INFLATE && !file->npc ) return RI_TRADE_BAD_ORDER;

    bool freeEdit = burnerEdits > 0 && !file->npc && action != RI_TAMPER_DELETE;
    if ( freeEdit ) --burnerEdits;
    ++file->tampers;
    if ( action == RI_TAMPER_DELAY ) file->reviewHour += tuning.delayHours / file->tampers;
    else if ( action == RI_TAMPER_PROFIT ) file->profit = ClampInt ( file->profit - ( amount > 0 ? amount : file->profit / 2 ), 0, 2000000000 );
    else if ( action == RI_TAMPER_TAINT ) file->taint = Clamp ( file->taint - ( amount > 0 ? amount / 100.0 : 0.5 ), 0, 1 );
    else if ( action == RI_TAMPER_INFLATE ) {
        if ( !file->npc ) return RI_TRADE_BAD_ORDER;
        file->profit = ClampInt ( file->profit + ( amount > 0 ? amount : 10000 ), 0, 2000000000 );
        file->taint = Clamp ( file->taint + 0.25, 0, 1 );
    }
    else { file->stage = RI_REG_DELETED; file->deletedHour = hour; }

    double chance = Clamp ( ( tuning.auditBase + tuning.auditPerTamper * ( file->tampers - 1 ) - tuning.auditEvasion * evasion ) * knob, 0, 0.95 );
    result.detected = !freeEdit && market.RandUnit () < chance;
    if ( action == RI_TAMPER_DELETE && !result.detected ) result.noticedMissing = market.RandUnit () < tuning.deleteAuditChance * knob;
    if ( result.detected || result.noticedMissing )
        result.caseId = OpenCase ( "PLAYER", file->company.c_str (), RI_TRADE_SHARE,
                                   file->profit > tuning.smallProfit ? file->profit : tuning.smallProfit * 2,
                                   1.0, false, false, hour, market );
    return RI_TRADE_OK;
}

int RiTrading::FabricateCase ( const char *subject, const char *company, int profit, bool plausible,
                               int64_t hour, double evasion, RiMarket &market, double knob, RiTamperResult &result )
{
    if ( !subject || !*subject || !company || !market.Find ( company ) ) return RI_TRADE_NOT_TRADING;
    int id = OpenCase ( subject, company, RI_TRADE_PUT, ClampInt ( profit, tuning.smallProfit, 2000000000 ),
                        plausible ? 0.55 : tuning.fabricatedChance, true, true, hour, market );
    RiRegCase *file = FindDatabaseCase ( id );
    file->tampers = 1;
    double chance = Clamp ( ( tuning.auditBase - tuning.auditEvasion * evasion ) * knob, 0, 0.95 );
    result.detected = market.RandUnit () < chance;
    if ( result.detected ) result.caseId = OpenCase ( "PLAYER", company, RI_TRADE_SHARE, profit, 1.0, false, false, hour, market );
    (void) id;
    return RI_TRADE_OK;
}

// === Watchlist, standing orders, previews and analytics =====================

bool RiTrading::SetWatched ( const char *company, bool watched )
{
    if ( !company || !*company ) return false;
    for ( size_t i = 0; i < watch.size (); ++i ) {
        if ( watch [i].company != company ) continue;
        if ( !watched ) watch.erase ( watch.begin () + i );
        return true;
    }
    if ( watched ) { RiWatchItem w; w.company = company; watch.push_back ( w ); }
    return true;
}

bool RiTrading::IsWatched ( const char *company ) const
{
    for ( size_t i = 0; i < watch.size (); ++i ) if ( watch [i].company == company ) return true;
    return false;
}
const RiWatchItem *RiTrading::GetWatched ( int index ) const { return index >= 0 && index < (int) watch.size () ? &watch [index] : NULL; }

void RiTrading::CheckAlerts ( RiMarket &market, int64_t hour, std::vector<std::string> &alerts )
{
    int day = (int) ( hour / 24 );
    for ( size_t i = 0; i < watch.size (); ++i ) {
        const RiMktCompany *c = market.Find ( watch [i].company.c_str () );
        if ( c && watch [i].lastMoveDay != day && fabs ( c->DayChangePct () ) >= tuning.alertMovePct ) {
            watch [i].lastMoveDay = day;
            char b [256]; snprintf ( b, sizeof ( b ), "MOVE|%s|%+.1f", c->name.c_str (), c->DayChangePct () ); alerts.push_back ( b );
        }
    }
    for ( size_t i = 0; i < options.size (); ++i ) {
        RiOptionPos &o = options [i];
        if ( !IsWatched ( o.company.c_str () ) ) continue;
        RiMktCompany c;
        if ( !Underlying ( market, o.company.c_str (), c ) ) continue;
        if ( !o.itmAlert && Intrinsic ( o.kind, c.price, o.strike ) > 0 ) {
            o.itmAlert = true; char b [256]; snprintf ( b, sizeof ( b ), "ITM|%d|%s", o.id, o.company.c_str () ); alerts.push_back ( b );
        }
        if ( !o.expiryAlert && o.expiryHour - hour <= 24 && o.expiryHour >= hour ) {
            o.expiryAlert = true; char b [256]; snprintf ( b, sizeof ( b ), "EXPIRY|%d|%s", o.id, o.company.c_str () ); alerts.push_back ( b );
        }
    }
}

int RiTrading::AddOrder ( int kind, const char *company, int qty, double target, int optionId )
{
    if ( kind < RI_ORDER_BUY || kind > RI_ORDER_OPTION_TARGET || !company || target <= 0 ) return 0;
    if ( kind == RI_ORDER_OPTION_TARGET ) {
        if ( !FindOption ( optionId ) ) return 0;
        company = FindOption ( optionId )->company.c_str ();
    }
    else if ( !*company ) return 0;
    if ( kind != RI_ORDER_OPTION_TARGET && qty < 1 ) return 0;
    RiStandingOrder o; o.id = nextOrderId++; o.kind = kind; o.company = company; o.qty = qty; o.target = target; o.optionId = optionId;
    orders.push_back ( o ); return o.id;
}

bool RiTrading::RemoveOrder ( int id )
{
    for ( size_t i = 0; i < orders.size (); ++i ) if ( orders [i].id == id ) { orders.erase ( orders.begin () + i ); return true; }
    return false;
}
const RiStandingOrder *RiTrading::GetOrder ( int index ) const { return index >= 0 && index < (int) orders.size () ? &orders [index] : NULL; }

void RiTrading::TriggeredOrders ( const RiMarket &market, int64_t hour, std::vector<int> &out ) const
{
    (void) hour;
    for ( size_t i = 0; i < orders.size (); ++i ) {
        const RiStandingOrder &o = orders [i];
        if ( o.kind == RI_ORDER_OPTION_TARGET ) {
            const RiOptionPos *p = FindOption ( o.optionId );
            if ( p && OptionWorth ( *p, market, hour ) >= o.target ) out.push_back ( o.id );
            continue;
        }
        const RiMktCompany *c = market.Find ( o.company.c_str () );
        if ( !c || !c->IsTrading () ) continue;
        if ( ( o.kind == RI_ORDER_BUY && c->price <= o.target ) ||
             ( o.kind == RI_ORDER_SELL && c->price >= o.target ) ||
             ( o.kind == RI_ORDER_STOP && c->price <= o.target ) ) out.push_back ( o.id );
    }
}

int RiTrading::AddPreview ( const char *company, int direction, int64_t earningsDay, bool truthful )
{
    if ( !company || !*company || earningsDay <= 0 ) return 0;
    RiEarningsPreview p; p.company = company; p.direction = direction < 0 ? -1 : 1; p.earningsDay = earningsDay; p.truthful = truthful;
    previews.push_back ( p ); return (int) previews.size ();
}
const RiEarningsPreview *RiTrading::GetPreview ( int index ) const { return index >= 0 && index < (int) previews.size () ? &previews [index] : NULL; }
const RiPnlPoint *RiTrading::GetPnlPoint ( int index ) const { return index >= 0 && index < (int) pnl.size () ? &pnl [index] : NULL; }
void RiTrading::SnapshotPnl ( int64_t hour )
{
    if ( !pnl.empty () && pnl.back ().hour == hour ) { pnl.back ().realised = realised; return; }
    RiPnlPoint p; p.hour = hour; p.realised = realised; pnl.push_back ( p );
    if ( pnl.size () > 512 ) pnl.erase ( pnl.begin () );
}

// === Persistence: B5.trading v2; v1 remains readable =========================

static void WDouble ( FILE *f, double v ) { fwrite ( &v, sizeof ( v ), 1, f ); }
static bool RDouble ( FILE *f, double &v ) { return fread ( &v, sizeof ( v ), 1, f ) == 1 && v == v; }
static void WBool ( FILE *f, bool v ) { RiWriteInt ( f, v ? 1 : 0 ); }
static bool RBool ( FILE *f, bool &v ) { int32_t n; if ( !RiReadInt ( f, n ) || n < 0 || n > 1 ) return false; v = n != 0; return true; }

static void WriteCase ( FILE *f, const RiRegCase &c )
{
    RiWriteInt ( f, c.id ); RiWriteStr ( f, c.subject ); RiWriteStr ( f, c.company ); RiWriteInt ( f, c.kind ); RiWriteInt ( f, c.profit );
    WDouble ( f, c.taint ); RiWriteI64 ( f, c.reviewHour ); WBool ( f, c.npc ); WBool ( f, c.fabricated );
    RiWriteInt ( f, c.stage ); RiWriteInt ( f, c.tampers ); RiWriteI64 ( f, c.deletedHour );
}
static bool ReadCase ( FILE *f, RiRegCase &c )
{
    int32_t n;
    if ( !RiReadInt ( f, c.id ) || !RiReadStr ( f, c.subject, 256 ) || !RiReadStr ( f, c.company, 4096 ) || !RiReadInt ( f, n ) ) return false;
    c.kind = n;
    if ( !RiReadInt ( f, c.profit ) || !RDouble ( f, c.taint ) || !RiReadI64 ( f, c.reviewHour ) || !RBool ( f, c.npc ) || !RBool ( f, c.fabricated ) ) return false;
    if ( !RiReadInt ( f, c.stage ) || !RiReadInt ( f, c.tampers ) || !RiReadI64 ( f, c.deletedHour ) ) return false;
    if ( c.id < 1 || c.profit < 0 || c.stage < 0 || c.stage > RI_REG_DELETED || c.tampers < 0 ) return false;
    c.taint = Clamp ( c.taint, 0, 1 ); return true;
}

void RiTrading::Save ( FILE *file ) const
{
    RiWriteInt ( file, nextId ); RiWriteInt ( file, priors ); RiWriteI64 ( file, lastFindingHour ); RiWriteI64 ( file, bannedUntil );
    RiWriteI64 ( file, realised ); RiWriteI64 ( file, flaggedTotal ); RiWriteI64 ( file, finesTotal );
    RiWriteInt ( file, (int32_t) options.size () );
    for ( size_t i = 0; i < options.size (); ++i ) {
        const RiOptionPos &o = options [i];
        RiWriteInt ( file, o.id ); RiWriteStr ( file, o.company ); RiWriteInt ( file, o.kind ); WDouble ( file, o.strike ); RiWriteInt ( file, o.qty );
        RiWriteI64 ( file, o.openHour ); RiWriteI64 ( file, o.expiryHour ); RiWriteInt ( file, o.premium ); WDouble ( file, o.notional ); WDouble ( file, o.taint );
        WBool ( file, o.itmAlert ); WBool ( file, o.expiryAlert );
    }
    RiWriteInt ( file, (int32_t) lots.size () );
    for ( size_t i = 0; i < lots.size (); ++i ) {
        const RiShareLot &l = lots [i]; RiWriteStr ( file, l.company ); RiWriteInt ( file, l.qty ); WDouble ( file, l.price ); RiWriteI64 ( file, l.openHour ); WDouble ( file, l.taint );
    }
    RiWriteInt ( file, (int32_t) cases.size () );
    for ( size_t i = 0; i < cases.size (); ++i ) WriteCase ( file, cases [i] );
    RiWriteInt ( file, (int32_t) shocks.size () );
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        const RiTradeShock &s = shocks [i]; RiWriteStr ( file, s.victim ); RiWriteI64 ( file, s.hour ); RiWriteInt ( file, (int32_t) s.gainers.size () );
        for ( size_t g = 0; g < s.gainers.size (); ++g ) RiWriteStr ( file, s.gainers [g] );
    }
    RiWriteInt ( file, nextCaseId ); RiWriteInt ( file, nextOrderId ); RiWriteInt ( file, burnerEdits );
    RiWriteInt ( file, closedTrades ); RiWriteInt ( file, winningTrades ); RiWriteInt ( file, reviewedCases );
    RiWriteInt ( file, (int32_t) shorts.size () );
    for ( size_t i = 0; i < shorts.size (); ++i ) {
        const RiShortPos &s = shorts [i]; RiWriteInt ( file, s.id ); RiWriteStr ( file, s.company ); RiWriteInt ( file, s.qty ); WDouble ( file, s.entry );
        RiWriteI64 ( file, s.openHour ); RiWriteInt ( file, s.margin ); RiWriteInt ( file, s.fees ); RiWriteInt ( file, s.lastFeeDay ); WDouble ( file, s.taint );
    }
    RiWriteInt ( file, (int32_t) watch.size () );
    for ( size_t i = 0; i < watch.size (); ++i ) { RiWriteStr ( file, watch [i].company ); RiWriteInt ( file, watch [i].lastMoveDay ); }
    RiWriteInt ( file, (int32_t) orders.size () );
    for ( size_t i = 0; i < orders.size (); ++i ) {
        const RiStandingOrder &o = orders [i]; RiWriteInt ( file, o.id ); RiWriteInt ( file, o.kind ); RiWriteInt ( file, o.qty ); RiWriteInt ( file, o.optionId );
        RiWriteStr ( file, o.company ); WDouble ( file, o.target );
    }
    RiWriteInt ( file, (int32_t) previews.size () );
    for ( size_t i = 0; i < previews.size (); ++i ) {
        const RiEarningsPreview &p = previews [i]; RiWriteStr ( file, p.company ); RiWriteInt ( file, p.direction ); RiWriteI64 ( file, p.earningsDay ); WBool ( file, p.truthful );
    }
    RiWriteInt ( file, (int32_t) pnl.size () );
    for ( size_t i = 0; i < pnl.size (); ++i ) { RiWriteI64 ( file, pnl [i].hour ); RiWriteI64 ( file, pnl [i].realised ); }
}

bool RiTrading::Load ( FILE *file, int version )
{
    Reset ();
    if ( version < 1 || version > 2 ) return false;
    int32_t n = 0;
    if ( !RiReadInt ( file, n ) || n < 1 ) return false; nextId = n;
    if ( !RiReadInt ( file, n ) || n < 0 || n > 1000 ) return false; priors = n;
    if ( !RiReadI64 ( file, lastFindingHour ) || !RiReadI64 ( file, bannedUntil ) || !RiReadI64 ( file, realised ) || !RiReadI64 ( file, flaggedTotal ) || !RiReadI64 ( file, finesTotal ) ) return false;
    if ( !RiReadCount ( file, n, 10000 ) ) return false; options.resize ( (size_t) n );
    for ( size_t i = 0; i < options.size (); ++i ) {
        RiOptionPos &o = options [i]; int32_t id, kind, qty, premium;
        if ( !RiReadInt ( file, id ) || !RiReadStr ( file, o.company, 4096 ) || !RiReadInt ( file, kind ) || !RDouble ( file, o.strike ) || !RiReadInt ( file, qty ) ) return false;
        if ( !RiReadI64 ( file, o.openHour ) || !RiReadI64 ( file, o.expiryHour ) || !RiReadInt ( file, premium ) || !RDouble ( file, o.notional ) || !RDouble ( file, o.taint ) ) return false;
        if ( ( kind != RI_TRADE_CALL && kind != RI_TRADE_PUT ) || qty < 1 || premium < 0 || o.strike <= 0 ) return false;
        o.id = id; o.kind = kind; o.qty = qty; o.premium = premium; o.taint = Clamp ( o.taint, 0, 1 ); if ( o.id >= nextId ) nextId = o.id + 1;
        if ( version >= 2 && ( !RBool ( file, o.itmAlert ) || !RBool ( file, o.expiryAlert ) ) ) return false;
    }
    if ( !RiReadCount ( file, n, 100000 ) ) return false; lots.resize ( (size_t) n );
    for ( size_t i = 0; i < lots.size (); ++i ) {
        RiShareLot &l = lots [i];
        if ( !RiReadStr ( file, l.company, 4096 ) || !RiReadInt ( file, l.qty ) || !RDouble ( file, l.price ) || !RiReadI64 ( file, l.openHour ) || !RDouble ( file, l.taint ) || l.qty < 1 ) return false;
        l.taint = Clamp ( l.taint, 0, 1 );
    }
    if ( !RiReadCount ( file, n, 10000 ) ) return false; cases.resize ( (size_t) n );
    if ( version == 1 ) {
        for ( size_t i = 0; i < cases.size (); ++i ) {
            RiRegCase &c = cases [i];
            if ( !RiReadStr ( file, c.company, 4096 ) || !RiReadInt ( file, c.kind ) || !RiReadInt ( file, c.profit ) || !RDouble ( file, c.taint ) || !RiReadI64 ( file, c.reviewHour ) ) return false;
            c.id = i + 1; c.subject = "PLAYER"; c.taint = Clamp ( c.taint, 0, 1 );
        }
        nextCaseId = (int) cases.size () + 1;
    }
    else {
        for ( size_t i = 0; i < cases.size (); ++i ) if ( !ReadCase ( file, cases [i] ) ) return false;
    }
    if ( !RiReadCount ( file, n, 10000 ) ) return false; shocks.resize ( (size_t) n );
    for ( size_t i = 0; i < shocks.size (); ++i ) {
        RiTradeShock &s = shocks [i]; int32_t g;
        if ( !RiReadStr ( file, s.victim, 4096 ) || !RiReadI64 ( file, s.hour ) || !RiReadCount ( file, g, 64 ) ) return false;
        s.gainers.resize ( (size_t) g );
        for ( size_t k = 0; k < s.gainers.size (); ++k ) if ( !RiReadStr ( file, s.gainers [k], 4096 ) ) return false;
    }
    if ( version == 1 ) return true;
    if ( !RiReadInt ( file, nextCaseId ) || !RiReadInt ( file, nextOrderId ) || !RiReadInt ( file, burnerEdits ) ||
         !RiReadInt ( file, closedTrades ) || !RiReadInt ( file, winningTrades ) || !RiReadInt ( file, reviewedCases ) ) return false;
    if ( nextCaseId < 1 || nextOrderId < 1 || burnerEdits < 0 || closedTrades < 0 || winningTrades < 0 || reviewedCases < 0 ) return false;
    for ( size_t i = 0; i < cases.size (); ++i ) if ( cases [i].id >= nextCaseId ) nextCaseId = cases [i].id + 1;
    if ( !RiReadCount ( file, n, 10000 ) ) return false; shorts.resize ( (size_t) n );
    for ( size_t i = 0; i < shorts.size (); ++i ) {
        RiShortPos &s = shorts [i];
        if ( !RiReadInt ( file, s.id ) || !RiReadStr ( file, s.company, 4096 ) || !RiReadInt ( file, s.qty ) || !RDouble ( file, s.entry ) || !RiReadI64 ( file, s.openHour ) ||
             !RiReadInt ( file, s.margin ) || !RiReadInt ( file, s.fees ) || !RiReadInt ( file, s.lastFeeDay ) || !RDouble ( file, s.taint ) ) return false;
        if ( s.qty < 1 || s.margin < 0 || s.fees < 0 ) return false; s.taint = Clamp ( s.taint, 0, 1 ); if ( s.id >= nextId ) nextId = s.id + 1;
    }
    if ( !RiReadCount ( file, n, 1000 ) ) return false; watch.resize ( (size_t) n );
    for ( size_t i = 0; i < watch.size (); ++i ) if ( !RiReadStr ( file, watch [i].company, 4096 ) || !RiReadInt ( file, watch [i].lastMoveDay ) ) return false;
    if ( !RiReadCount ( file, n, 10000 ) ) return false; orders.resize ( (size_t) n );
    for ( size_t i = 0; i < orders.size (); ++i ) {
        RiStandingOrder &o = orders [i];
        if ( !RiReadInt ( file, o.id ) || !RiReadInt ( file, o.kind ) || !RiReadInt ( file, o.qty ) || !RiReadInt ( file, o.optionId ) || !RiReadStr ( file, o.company, 4096 ) || !RDouble ( file, o.target ) ) return false;
        if ( o.id < 1 || o.kind < 0 || o.kind > RI_ORDER_OPTION_TARGET || o.qty < 0 || o.target <= 0 ) return false; if ( o.id >= nextOrderId ) nextOrderId = o.id + 1;
    }
    if ( !RiReadCount ( file, n, 10000 ) ) return false; previews.resize ( (size_t) n );
    for ( size_t i = 0; i < previews.size (); ++i ) {
        RiEarningsPreview &p = previews [i];
        if ( !RiReadStr ( file, p.company, 4096 ) || !RiReadInt ( file, p.direction ) || !RiReadI64 ( file, p.earningsDay ) || !RBool ( file, p.truthful ) ) return false;
    }
    if ( !RiReadCount ( file, n, 512 ) ) return false; pnl.resize ( (size_t) n );
    for ( size_t i = 0; i < pnl.size (); ++i ) if ( !RiReadI64 ( file, pnl [i].hour ) || !RiReadI64 ( file, pnl [i].realised ) ) return false;
    return true;
}
