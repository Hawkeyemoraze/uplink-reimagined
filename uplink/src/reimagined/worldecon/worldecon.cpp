// ReImagined: the living economy (backbone). See worldecon.h and docs/reimagined/WORLDECON.md.

#include "reimagined/worldecon/worldecon.h"
#include "reimagined/core/saveio.h"

#include <math.h>
#include <string.h>

#define WEEK_HOURS      168
#define MONTH_HOURS     720

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

// How willing a company is to commit money to contracts in each lifestyle (RiLifestyle order).
static const double kLifeBudget [RI_LIFE_COUNT] = { 1.0, 1.4, 0.8, 1.1, 0.4, 0.6, 0.0, 0.0 };

RiWorldEcon::RiWorldEcon () { Reset (); }

void RiWorldEcon::Reset ()
{
    accounts.clear ();
    events.clear ();
    totals.Clear ();
    lastHour = 0;
    for ( int i = 0; i < RI_SECTOR_COUNT; ++i ) sectorMood [i] = 0;
}

RiEcoAccount *RiWorldEcon::Find ( const char *name )
{
    if ( !name ) return NULL;
    for ( size_t i = 0; i < accounts.size (); ++i ) if ( accounts [i].name == name ) return &accounts [i];
    return NULL;
}

const RiEcoAccount *RiWorldEcon::Account ( const char *name ) const
{
    return const_cast<RiWorldEcon *> ( this )->Find ( name );
}

RiEcoAccount &RiWorldEcon::Ensure ( const char *name )
{
    RiEcoAccount *a = Find ( name );
    if ( a ) return *a;
    RiEcoAccount n;
    n.name = name;
    accounts.push_back ( n );
    return accounts.back ();
}

void RiWorldEcon::Emit ( int type, const char *company, int sector, double value, int64_t hour )
{
    if ( events.size () > 200 ) return;
    RiEcoEvent e;
    e.type = type; e.company = company ? company : ""; e.sector = sector; e.value = value; e.hour = hour;
    events.push_back ( e );
}

void RiWorldEcon::PollEvents ( std::vector<RiEcoEvent> &out )
{
    out.insert ( out.end (), events.begin (), events.end () );
    events.clear ();
}

// === Readings ===============================================================

double RiWorldEcon::MonthlyBurn ( const RiMktCompany &c ) const
{
    return tuning.burnPerSize * ( c.size > 1 ? c.size : 1 );
}

double RiWorldEcon::Cash ( const RiMktCompany &c ) const
{
    return c.runway > 0 ? c.runway * MonthlyBurn ( c ) : 0.0;
}

double RiWorldEcon::WeeklyBudgetCap ( const RiMktCompany &c ) const
{
    if ( !c.IsTrading () ) return 0;
    double life = kLifeBudget [c.life >= 0 && c.life < RI_LIFE_COUNT ? c.life : 0];
    return tuning.budgetPerSize * ( c.size > 1 ? c.size : 1 ) * Clamp ( c.runway / 12.0, 0.0, 1.6 ) * life;
}

double RiWorldEcon::ContractBudget ( const char *company ) const
{
    const RiEcoAccount *a = Account ( company );
    return a ? a->budget : 0.0;
}

int RiWorldEcon::Stress ( const RiMktCompany &c ) const
{
    if ( c.runway < tuning.crunchMonths ) return RI_ECO_CRUNCH;
    if ( c.runway < tuning.tightMonths )  return RI_ECO_TIGHT;
    return RI_ECO_FLUSH;
}

// Hiring: a company with no budget left posts almost nothing until the weekly refill.
double RiWorldEcon::HiringFactor ( const RiMktCompany &c ) const
{
    const RiEcoAccount *a = Account ( c.name.c_str () );
    if ( !a ) return 1.0;
    double cap = WeeklyBudgetCap ( c );
    if ( cap <= 0 ) return 1.0;                         // lifestyle already zeroes the weight itself
    return Clamp ( 0.1 + 0.9 * a->budget / ( cap * 0.5 ), 0.1, 1.3 );
}

double RiWorldEcon::PayFactor ( const RiMktCompany &c ) const
{
    switch ( Stress ( c ) ) {
        case RI_ECO_CRUNCH: return 0.8;
        case RI_ECO_TIGHT:  return 0.92;
        default:            return c.runway > 16.0 ? 1.15 : 1.0;
    }
}

double RiWorldEcon::TotalCash ( const RiMarket &market ) const
{
    double sum = 0;
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c && c->IsListed () ) sum += Cash ( *c );
    }
    return sum;
}

void RiWorldEcon::StressCounts ( const RiMarket &market, int counts [3] ) const
{
    counts [0] = counts [1] = counts [2] = 0;
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c && c->IsTrading () ) ++counts [Stress ( *c )];
    }
}

// === Writes =================================================================

void RiWorldEcon::PlayerSpent ( RiMarket &market, int flow, int credits, const char *company, int sector )
{
    if ( credits <= 0 || flow < 0 || flow > RI_ECO_SINK_OTHER ) return;
    totals.flow [flow] += credits;

    std::vector<RiMktCompany *> targets;
    RiMktCompany *named = company ? market.Find ( company ) : NULL;
    if ( named && named->IsTrading () ) targets.push_back ( named );
    else {
        for ( int i = 0; i < market.NumCompanies (); ++i ) {
            RiMktCompany *c = market.GetCompany ( i );
            if ( c && c->IsTrading () && ( sector < 0 || c->sector == sector ) ) targets.push_back ( c );
        }
        if ( targets.empty () && sector >= 0 ) {
            for ( int i = 0; i < market.NumCompanies (); ++i ) {
                RiMktCompany *c = market.GetCompany ( i );
                if ( c && c->IsTrading () ) targets.push_back ( c );
            }
        }
    }
    if ( targets.empty () ) return;

    double weight = 0;
    for ( size_t i = 0; i < targets.size (); ++i ) weight += targets [i]->size > 1 ? targets [i]->size : 1;
    for ( size_t i = 0; i < targets.size (); ++i ) {
        RiMktCompany *c = targets [i];
        double share = credits * ( c->size > 1 ? c->size : 1 ) / weight;
        c->runway = Clamp ( c->runway + share / MonthlyBurn ( *c ), -5.0, 30.0 );
        Ensure ( c->name.c_str () ).receivedIn += (int64_t) share;
    }
}

int RiWorldEcon::CanPay ( const RiMarket &market, const char *company, int wanted ) const
{
    if ( wanted <= 0 ) return 0;
    const RiMktCompany *c = company ? market.Find ( company ) : NULL;
    if ( !c || c->isProtected ) return wanted;
    double spare = ( c->runway - tuning.floorMonths ) * MonthlyBurn ( *c );
    double cap = spare > 0 ? spare * tuning.maxPayShare : 0.0;
    double floorPay = wanted * tuning.minPayShare;
    double pay = wanted < cap ? wanted : cap;
    if ( pay < floorPay ) pay = floorPay;
    return (int) pay;
}

int RiWorldEcon::Authorise ( RiMarket &market, const char *company, int wanted, int flow )
{
    if ( wanted <= 0 || flow < RI_ECO_PAY_CONTRACT || flow >= RI_ECO_FLOW_COUNT ) return 0;
    int pay = CanPay ( market, company, wanted );
    RiMktCompany *c = company ? market.Find ( company ) : NULL;
    if ( pay < wanted ) totals.refused += wanted - pay;
    if ( pay <= 0 ) return 0;
    totals.flow [flow] += pay;
    if ( c && !c->isProtected ) {
        c->runway -= pay / MonthlyBurn ( *c );
        Ensure ( c->name.c_str () ).paidOut += pay;
    }
    return pay;
}

void RiWorldEcon::Record ( RiMarket &market, const char *company, int credits, int flow )
{
    if ( credits <= 0 || flow < RI_ECO_PAY_CONTRACT || flow >= RI_ECO_FLOW_COUNT ) return;
    totals.flow [flow] += credits;
    RiMktCompany *c = company ? market.Find ( company ) : NULL;
    if ( !c || c->isProtected ) return;
    c->runway = Clamp ( c->runway - credits / MonthlyBurn ( *c ), -5.0, 30.0 );
    Ensure ( c->name.c_str () ).paidOut += credits;
}

bool RiWorldEcon::EscrowContract ( const char *company, int credits )
{
    RiEcoAccount *a = Find ( company );
    if ( !a || credits <= 0 ) return true;
    ++a->contracts;
    bool covered = a->budget >= credits;
    a->budget -= credits;
    if ( a->budget < 0 ) a->budget = 0;
    return covered;
}

// === Time ===================================================================

void RiWorldEcon::WeeklyRefill ( RiMarket &market, int64_t hour )
{
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c || !c->IsListed () ) continue;
        RiEcoAccount &a = Ensure ( c->name.c_str () );
        double cap = WeeklyBudgetCap ( *c );
        if ( a.budget <= 0 && a.contracts > 0 && cap > 0 ) Emit ( RI_ECOEV_BUDGET_EXHAUSTED, c->name.c_str (), c->sector, 0, hour );
        a.budget += cap;
        if ( a.budget > cap * 2 ) a.budget = cap * 2;       // unspent budget carries over, once
        a.contracts = 0;
    }
}

void RiWorldEcon::DailyCheck ( RiMarket &market, int64_t hour )
{
    int tot [RI_SECTOR_COUNT], flush [RI_SECTOR_COUNT], crunch [RI_SECTOR_COUNT];
    for ( int s = 0; s < RI_SECTOR_COUNT; ++s ) tot [s] = flush [s] = crunch [s] = 0;

    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c || !c->IsListed () ) continue;
        RiEcoAccount &a = Ensure ( c->name.c_str () );
        int now = c->IsTrading () ? Stress ( *c ) : RI_ECO_CRUNCH;
        if ( now != a.stress ) {
            if ( now == RI_ECO_CRUNCH && c->IsTrading () ) Emit ( RI_ECOEV_CRUNCH, c->name.c_str (), c->sector, c->runway, hour );
            else if ( a.stress == RI_ECO_CRUNCH && now != RI_ECO_CRUNCH ) Emit ( RI_ECOEV_RECOVERED, c->name.c_str (), c->sector, c->runway, hour );
            a.stress = now;
        }
        if ( c->sector >= 0 && c->sector < RI_SECTOR_COUNT && c->IsTrading () ) {
            ++tot [c->sector];
            if ( now == RI_ECO_FLUSH && c->runway > 14.0 ) ++flush [c->sector];
            if ( now == RI_ECO_CRUNCH ) ++crunch [c->sector];
        }
    }
    for ( int s = 0; s < RI_SECTOR_COUNT; ++s ) {
        if ( tot [s] < 3 ) continue;
        int mood = 0;
        if ( flush [s] * 2 > tot [s] ) mood = 1;
        else if ( crunch [s] * 3 > tot [s] ) mood = -1;
        if ( mood != sectorMood [s] ) {
            if ( mood == 1 )  Emit ( RI_ECOEV_SECTOR_BOOM,  NULL, s, (double) flush  [s] / tot [s], hour );
            if ( mood == -1 ) Emit ( RI_ECOEV_SECTOR_SLUMP, NULL, s, (double) crunch [s] / tot [s], hour );
            sectorMood [s] = mood;
        }
    }
}

void RiWorldEcon::Tick ( RiMarket &market, int64_t hour, int maxHours )
{
    if ( lastHour == 0 || hour <= lastHour ) {
        if ( lastHour == 0 ) {
            lastHour = hour;
            WeeklyRefill ( market, hour );          // first run: start every company with a full week
            for ( size_t i = 0; i < accounts.size (); ++i ) accounts [i].budget = Clamp ( accounts [i].budget, 0, 1e12 );
        }
        return;
    }
    int64_t from = lastHour + 1;
    if ( hour - from + 1 > maxHours ) from = hour - maxHours + 1;
    for ( int64_t h = from; h <= hour; ++h ) {
        if ( h % WEEK_HOURS == 0 ) WeeklyRefill ( market, h );
        if ( h % 24 == 0 ) DailyCheck ( market, h );
    }
    lastHour = hour;
}

// === Persistence ============================================================

void RiWorldEcon::Save ( FILE *f ) const
{
    RiWriteI64 ( f, lastHour );
    for ( int i = 0; i < RI_ECO_FLOW_COUNT; ++i ) RiWriteI64 ( f, totals.flow [i] );
    RiWriteI64 ( f, totals.refused );
    for ( int i = 0; i < RI_SECTOR_COUNT; ++i ) RiWriteInt ( f, sectorMood [i] );
    RiWriteInt ( f, (int32_t) accounts.size () );
    for ( size_t i = 0; i < accounts.size (); ++i ) {
        const RiEcoAccount &a = accounts [i];
        RiWriteStr ( f, a.name );
        RiWriteI64 ( f, (int64_t) a.budget );
        RiWriteI64 ( f, a.paidOut );
        RiWriteI64 ( f, a.receivedIn );
        RiWriteInt ( f, a.stress );
        RiWriteInt ( f, a.contracts );
    }
}

bool RiWorldEcon::Load ( FILE *f, int )
{
    RiWorldEcon n;
    n.tuning = tuning;
    if ( !RiReadI64 ( f, n.lastHour ) ) return false;
    for ( int i = 0; i < RI_ECO_FLOW_COUNT; ++i ) if ( !RiReadI64 ( f, n.totals.flow [i] ) ) return false;
    if ( !RiReadI64 ( f, n.totals.refused ) ) return false;
    for ( int i = 0; i < RI_SECTOR_COUNT; ++i ) {
        int32_t m;
        if ( !RiReadInt ( f, m ) || m < -1 || m > 1 ) return false;
        n.sectorMood [i] = m;
    }
    int32_t count;
    if ( !RiReadCount ( f, count, 10000 ) ) return false;
    for ( int i = 0; i < count; ++i ) {
        RiEcoAccount a;
        int64_t budget; int32_t stress, contracts;
        if ( !RiReadStr ( f, a.name, 256 ) || !RiReadI64 ( f, budget ) || !RiReadI64 ( f, a.paidOut ) ||
             !RiReadI64 ( f, a.receivedIn ) || !RiReadInt ( f, stress ) || !RiReadInt ( f, contracts ) ) return false;
        if ( stress < 0 || stress > 2 || budget < 0 ) return false;
        a.budget = (double) budget; a.stress = stress; a.contracts = contracts;
        n.accounts.push_back ( a );
    }
    *this = n;
    return true;
}

// === The game's economy =====================================================

RiWorldEcon &RiWorldEconGet ()
{
    static RiWorldEcon econ;
    return econ;
}

double RiWorldEconHiringHook ( const RiMktCompany &c )
{
    return RiWorldEconGet ().HiringFactor ( c );
}
