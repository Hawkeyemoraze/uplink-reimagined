// ReImagined: the living stock market simulation (tasks B5 + B4). See market.h and
// docs/reimagined/MARKET.md. No game dependencies in this file.

#include "reimagined/market/market.h"

#include <math.h>
#include <string.h>
#include <ctype.h>
#include <algorithm>


// === Tunables ===============================================================

static const double kReversionPerHour   = 0.004;        // pull toward fair value (half-life about a week)
static const double kMarketSigma        = 0.0016;       // hourly sd of the whole market
static const double kSectorSigma        = 0.0010;
static const double kRegimeDrift        = 0.00012;      // per hour, times regime
static const double kPanicDrift         = 0.0025;
static const double kMaxHourlyMove      = 0.25;         // log return clamp
static const double kImmediateShare     = 0.6;          // part of a jump that lands at once
static const double kBigMovePct         = 8.0;

struct ShockSpec
{
    double pctMin, pctMax;          // price move in percent (sign applied by 'sign')
    int    sign;
    double fairShare;               // part of the move that is permanent
    double runwayMin, runwayMax;    // months of cash lost
    double security, image, research;
    double sectorSentiment;
    double rivalShare;              // part of the loss rivals pick up
    double heat;
    double notorietyUnknown, notorietyKnown;
    double standingHit;
    bool   isAttack;
};

static const ShockSpec kShock [RI_SHOCK_COUNT] = {
    //  pct        sign fair  runway      sec  img  res  sector  rival heat  notoriety  standing attack
    {  2,  6,  -1, 0.3,  0.0, 0.3,   -8,  -3,   0, -0.03,  0.10,  8,   1,  4,   25,  true  },   // BREACH
    {  5, 12,  -1, 0.6,  0.3, 1.0,  -10,  -4, -25, -0.03,  0.25, 14,   2,  6,   35,  true  },   // DATA_STOLEN
    {  8, 15,  -1, 0.6,  1.0, 2.0,  -12,  -5, -20, -0.05,  0.30, 18,   2,  7,   40,  true  },   // DATA_DELETED
    { 12, 20,  -1, 0.5,  2.0, 4.0,  -15,  -8,   0, -0.08,  0.35, 25,   3,  9,   50,  true  },   // SYSTEM_SHUTDOWN
    { 25, 45,  -1, 0.8,  5.0, 9.0,  -25, -12, -30, -0.15,  0.40, 40,   5, 14,   70,  true  },   // SYSTEM_DESTROYED
    {  6, 15,  -1, 0.4,  0.0, 1.0,    0, -35,   0, -0.02,  0.20,  5,   1,  3,   20,  false },   // EXEC_ARRESTED
    {  3,  8,  -1, 0.4,  0.2, 0.8,  -12,  -6,   0, -0.03,  0.15, 12,   2,  6,   35,  true  },   // BANK_FRAUD
    {  2,  5,  -1, 0.3,  0.0, 0.2,   -4, -10,   0,  0.00,  0.10,  6,   1,  3,   20,  false },   // RECORDS_FORGED
    {  2, 10,   1, 0.5,  0.0, 0.0,    0,   4,   0,  0.00,  0.00,  0,   0,  0,    0,  false },   // GOOD_NEWS
    {  2, 10,  -1, 0.5,  0.0, 0.5,    0,  -4,   0,  0.00,  0.10,  0,   0,  0,    0,  false },   // BAD_NEWS
};

// How busily each lifestyle posts work.
static const double kActivity [RI_LIFE_COUNT] = { 1.0, 1.8, 0.8, 1.4, 0.5, 0.9, 0.0, 0.0 };

// What each lifestyle wants. Columns are mission kinds 1..10:
// steal, destroy, find data, change data, frame user, trace user, change account,
// remove computer, remove company, remove user.
static const double kNeeds [RI_LIFE_COUNT] [10] = {
    { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 },      // STABLE
    { 2.5, 0.6, 1.8, 0.8, 0.5, 1.0, 0.6, 0.5, 1.0, 0.4 },      // EXPANDING
    { 0.6, 0.4, 2.0, 1.0, 0.6, 2.5, 0.5, 0.3, 1.0, 0.6 },      // DEFENSIVE
    { 1.0, 2.5, 0.6, 1.0, 2.5, 1.0, 1.2, 2.5, 1.0, 2.0 },      // RUTHLESS
    { 0.8, 1.8, 0.6, 1.4, 1.2, 1.0, 2.5, 1.6, 1.0, 1.0 },      // DISTRESSED
    { 0.3, 2.2, 0.4, 3.0, 1.5, 1.0, 1.0, 0.6, 1.0, 2.2 },      // INVESTIGATED
    { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 },      // ADMINISTRATION
    { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 },      // DEFUNCT
};

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }


// === RiMktCompany ===========================================================

RiMktCompany::RiMktCompany ()
    : sector ( RI_SECTOR_TECH ), size ( 1 ), alignment ( 0 ), isBank ( false ), isProtected ( false ),
      fair ( 1 ), growth ( 0 ), runway ( 12 ), security ( 70 ), image ( 0 ), research ( 60 ), perf ( 0 ),
      price ( 1 ), dayOpen ( 1 ), prevClose ( 1 ), momentum ( 0 ), volMult ( 1 ), baseVol ( 0.005 ), beta ( 1 ),
      sentiment ( 0 ), impulse ( 0 ), high ( 1 ), low ( 1 ),
      life ( RI_LIFE_STABLE ), daysInLife ( 0 ), rating ( RI_RATING_HOLD ), nextEarningsDay ( 0 ),
      breachTimer ( 0 ), scandalTimer ( 0 ), takeoverTimer ( 0 ), adminTimer ( 0 ), suspendedPrice ( 0 ),
      attacksThisMonth ( 0 ), followKind ( -1 ), followHour ( 0 ), followPrice ( 0 ),
      standing ( 0 ), heat ( 0 ), jobsDone ( 0 )
{
}

double RiMktCompany::DayChangePct () const
{
    if ( prevClose <= 0 ) return 0;
    return ( price / prevClose - 1.0 ) * 100.0;
}

double RiMktCompany::ChangePctOverDays ( int days ) const
{
    if ( daily.empty () || days <= 0 ) return 0;
    int index = (int) daily.size () - days;
    if ( index < 0 ) index = 0;
    double then = daily [index];
    if ( then <= 0 ) return 0;
    return ( price / then - 1.0 ) * 100.0;
}


// === Construction, random numbers ===========================================

RiMarket::RiMarket ()
    : shockObserver ( NULL ), hiringHook ( NULL )
{
    Reset ();
}

void RiMarket::Reset ()
{
    companies.clear ();
    events.clear ();
    seeded = false;
    lastHour = 0;
    rng = 0x9E3779B97F4A7C15ULL;
    haveSpare = false;
    spare = 0;
    index = 1000.0;
    indexDayOpen = 1000.0;
    indexBase = 0;
    indexDaily.clear ();
    regime = 0;
    regimeDays = 0;
    panic = 0;
    panicReported = false;
    for ( int i = 0; i < RI_SECTOR_COUNT; ++i ) { sectorSentiment [i] = 0; sectorHour [i] = 0; }
    notoriety = 0;
    startingCompanies = 0;
}

void RiMarket::Seed ( uint64_t seed )
{
    rng = seed ? seed : 0x9E3779B97F4A7C15ULL;
    haveSpare = false;
    for ( int i = 0; i < 8; ++i ) RandInt ( 2 );
}

void RiMarket::MarkSeeded ( int64_t hour )
{
    seeded = true;
    lastHour = hour;
    startingCompanies = NumTrading ();
    AssignRivals ();
}

uint32_t RiMarket::RandInt ( uint32_t n )
{
    // xorshift64*
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    uint64_t r = rng * 0x2545F4914F6CDD1DULL;
    if ( n == 0 ) return 0;
    return (uint32_t) ( ( r >> 33 ) % n );
}

double RiMarket::RandUnit ()
{
    return ( RandInt ( 1u << 30 ) + 0.5 ) / (double) ( 1u << 30 );
}

double RiMarket::RandRange ( double lo, double hi )
{
    return lo + ( hi - lo ) * RandUnit ();
}

double RiMarket::RandNormal ()
{
    if ( haveSpare ) { haveSpare = false; return spare; }
    double u1 = RandUnit ();
    double u2 = RandUnit ();
    double r = sqrt ( -2.0 * log ( u1 ) );
    double a = 6.283185307179586 * u2;
    spare = r * sin ( a );
    haveSpare = true;
    return r * cos ( a );
}


// === Listing ================================================================

const char *RiMarket::SectorName ( int sector )
{
    static const char *names [RI_SECTOR_COUNT] = {
        "Technology", "Finance", "Biotech", "Industrial", "Defence", "Media", "Energy", "Consumer" };
    return ( sector >= 0 && sector < RI_SECTOR_COUNT ) ? names [sector] : "Unknown";
}

const char *RiMarket::LifestyleName ( int life )
{
    static const char *names [RI_LIFE_COUNT] = {
        "Stable", "Expanding", "Defensive", "Ruthless", "Distressed", "Under investigation",
        "In administration", "Defunct" };
    return ( life >= 0 && life < RI_LIFE_COUNT ) ? names [life] : "Unknown";
}

// Set by reimagined/industry (parody companies): the sector a company's industry names, or -1.
int ( *g_riIndustrySectorHook ) ( const char *name ) = NULL;

int RiMarket::GuessSector ( const char *name, bool isBank )
{
    if ( isBank ) return RI_SECTOR_FINANCE;
    if ( !name ) return RI_SECTOR_TECH;
    int fromindustry = g_riIndustrySectorHook ? g_riIndustrySectorHook ( name ) : -1;     // ReImagined: parody companies name their sector
    if ( fromindustry >= 0 ) return fromindustry;

    std::string lower;
    for ( const char *p = name; *p; ++p ) lower += (char) tolower ( (unsigned char) *p );

    struct Key { const char *word; int sector; };
    static const Key keys [] = {
        { "bank", RI_SECTOR_FINANCE },   { "financ", RI_SECTOR_FINANCE },  { "invest", RI_SECTOR_FINANCE },
        { "insur", RI_SECTOR_FINANCE },  { "trust", RI_SECTOR_FINANCE },   { "capital", RI_SECTOR_FINANCE },
        { "media", RI_SECTOR_MEDIA },    { "bio", RI_SECTOR_BIOTECH },     { "pharm", RI_SECTOR_BIOTECH },
        { "medic", RI_SECTOR_BIOTECH },  { "genet", RI_SECTOR_BIOTECH },   { "research", RI_SECTOR_BIOTECH },
        { "lab", RI_SECTOR_BIOTECH },
        { "soft", RI_SECTOR_TECH },      { "data", RI_SECTOR_TECH },       { "system", RI_SECTOR_TECH },
        { "tech", RI_SECTOR_TECH },      { "micro", RI_SECTOR_TECH },      { "comput", RI_SECTOR_TECH },
        { "cyber", RI_SECTOR_TECH },     { "logic", RI_SECTOR_TECH },      { "digital", RI_SECTOR_TECH },
        { "indust", RI_SECTOR_INDUSTRIAL }, { "steel", RI_SECTOR_INDUSTRIAL }, { "motor", RI_SECTOR_INDUSTRIAL },
        { "engineer", RI_SECTOR_INDUSTRIAL }, { "manufact", RI_SECTOR_INDUSTRIAL }, { "construct", RI_SECTOR_INDUSTRIAL },
        { "arm", RI_SECTOR_DEFENCE },    { "defen", RI_SECTOR_DEFENCE },   { "aero", RI_SECTOR_DEFENCE },
        { "dynamic", RI_SECTOR_DEFENCE },{ "secur", RI_SECTOR_DEFENCE },
        { "tele", RI_SECTOR_MEDIA },     { "comm", RI_SECTOR_MEDIA },
        { "net", RI_SECTOR_MEDIA },      { "broadcast", RI_SECTOR_MEDIA }, { "vision", RI_SECTOR_MEDIA },
        { "oil", RI_SECTOR_ENERGY },     { "energy", RI_SECTOR_ENERGY },   { "power", RI_SECTOR_ENERGY },
        { "petro", RI_SECTOR_ENERGY },   { "electr", RI_SECTOR_ENERGY },   { "nuclear", RI_SECTOR_ENERGY },
        { "food", RI_SECTOR_CONSUMER },  { "retail", RI_SECTOR_CONSUMER }, { "store", RI_SECTOR_CONSUMER },
        { "trad", RI_SECTOR_CONSUMER },  { "leisure", RI_SECTOR_CONSUMER },
    };
    for ( size_t i = 0; i < sizeof ( keys ) / sizeof ( keys [0] ); ++i )
        if ( lower.find ( keys [i].word ) != std::string::npos ) return keys [i].sector;

    // No hint in the name: a stable hash, skipping Finance (banks only).
    uint32_t h = 2166136261u;
    for ( size_t i = 0; i < lower.size (); ++i ) { h ^= (unsigned char) lower [i]; h *= 16777619u; }
    static const int pool [] = { RI_SECTOR_TECH, RI_SECTOR_BIOTECH, RI_SECTOR_INDUSTRIAL, RI_SECTOR_DEFENCE,
                                 RI_SECTOR_MEDIA, RI_SECTOR_ENERGY, RI_SECTOR_CONSUMER };
    return pool [h % 7];
}

RiMktCompany *RiMarket::AddCompany ( const char *name, int sector, double startPrice, int growthPct,
                                     int size, int alignment, bool isBank, bool isProtected )
{
    if ( !name || !*name ) return NULL;
    if ( RiMktCompany *existing = Find ( name ) ) return existing;

    RiMktCompany c;
    c.name = name;
    c.isBank = isBank;
    c.isProtected = isProtected;
    c.sector = ( sector >= 0 && sector < RI_SECTOR_COUNT ) ? sector : GuessSector ( name, isBank );
    c.size = size > 0 ? size : 1;
    c.alignment = (int) Clamp ( alignment, -100, 100 );

    if ( startPrice < 1 ) startPrice = 1;
    c.price = c.dayOpen = c.prevClose = c.high = c.low = startPrice;
    c.growth = Clamp ( growthPct / 100.0, -0.30, 0.60 );

    // The market rarely agrees exactly with fundamentals.
    c.fair = startPrice * exp ( 0.10 * RandNormal () );
    c.runway = Clamp ( 12.0 + 40.0 * c.growth + 3.0 * RandNormal (), 4.0, 28.0 );
    c.security = Clamp ( 70.0 + 10.0 * RandNormal (), 30.0, 95.0 );
    c.image = Clamp ( c.alignment / 4.0 + 8.0 * RandNormal (), -60.0, 60.0 );
    c.research = Clamp ( 60.0 + 15.0 * RandNormal (), 10.0, 100.0 );
    c.perf = 0.3 * RandNormal ();

    // Small companies are jumpier.
    double sizeFactor = Clamp ( 20.0 / c.size, 0.5, 2.0 );
    c.baseVol = Clamp ( 0.0030 * sqrt ( sizeFactor ) * ( 1.0 + 0.15 * RandNormal () ), 0.0018, 0.006 );
    c.beta = Clamp ( 1.0 + 0.25 * RandNormal (), 0.5, 1.6 );
    if ( c.isBank ) c.beta = Clamp ( c.beta + 0.2, 0.5, 1.8 );

    c.nextEarningsDay = lastHour / 24 + 2 + RandInt ( 30 );
    // Staggered, so a new world does not hold still and then change all at once.
    c.daysInLife = tuning.lifestyleMinDays > 1 ? (int) RandInt ( tuning.lifestyleMinDays ) : 0;

    c.hourly.push_back ( (float) c.price );
    c.daily.push_back ( (float) c.price );

    companies.push_back ( c );
    return &companies.back ();
}

RiMktCompany *RiMarket::GetCompany ( int i )
{
    return ( i >= 0 && i < (int) companies.size () ) ? &companies [i] : NULL;
}

const RiMktCompany *RiMarket::GetCompany ( int i ) const
{
    return ( i >= 0 && i < (int) companies.size () ) ? &companies [i] : NULL;
}

RiMktCompany *RiMarket::Find ( const char *name )
{
    if ( !name ) return NULL;
    for ( size_t i = 0; i < companies.size (); ++i )
        if ( companies [i].name == name ) return &companies [i];
    return NULL;
}

const RiMktCompany *RiMarket::Find ( const char *name ) const
{
    return const_cast<RiMarket *> ( this )->Find ( name );
}

int RiMarket::NumTrading () const
{
    int n = 0;
    for ( size_t i = 0; i < companies.size (); ++i )
        if ( companies [i].IsTrading () ) ++n;
    return n;
}

void RiMarket::AssignRivals ()
{
    for ( size_t i = 0; i < companies.size (); ++i ) {
        RiMktCompany &c = companies [i];
        if ( !c.IsListed () ) continue;

        // Drop rivals that no longer exist.
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
            if ( c.rivals [r].empty () ) continue;
            const RiMktCompany *other = Find ( c.rivals [r].c_str () );
            if ( !other || !other->IsListed () ) c.rivals [r].clear ();
        }

        // Fill empty slots: same sector first, closest in size; then anyone close in size.
        for ( int pass = 0; pass < 2; ++pass ) {
            for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
                if ( !c.rivals [r].empty () ) continue;
                int best = -1;
                double bestScore = 1e30;
                for ( size_t j = 0; j < companies.size (); ++j ) {
                    const RiMktCompany &o = companies [j];
                    if ( j == i || !o.IsListed () ) continue;
                    if ( pass == 0 && o.sector != c.sector ) continue;
                    bool already = false;
                    for ( int k = 0; k < RI_MKT_MAX_RIVALS; ++k ) if ( c.rivals [k] == o.name ) already = true;
                    if ( already ) continue;
                    double score = fabs ( log ( ( o.MarketCap () + 1.0 ) / ( c.MarketCap () + 1.0 ) ) );
                    if ( score < bestScore ) { bestScore = score; best = (int) j; }
                }
                if ( best >= 0 ) c.rivals [r] = companies [best].name;
            }
            // Two same-sector rivals are enough before looking elsewhere.
            if ( !c.rivals [0].empty () && !c.rivals [1].empty () ) break;
        }
    }
}

RiMktCompany *RiMarket::StrongestRival ( const RiMktCompany &c, bool mustBeHealthy )
{
    RiMktCompany *best = NULL;
    for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
        if ( c.rivals [r].empty () ) continue;
        RiMktCompany *o = Find ( c.rivals [r].c_str () );
        if ( !o || !o->IsTrading () ) continue;
        if ( mustBeHealthy && ( o->life == RI_LIFE_DISTRESSED || o->life == RI_LIFE_INVESTIGATED || o->runway < 6 ) ) continue;
        if ( !best || o->MarketCap () > best->MarketCap () ) best = o;
    }
    return best;
}


// === Events out =============================================================

void RiMarket::Emit ( int type, const RiMktCompany *c, const char *other, int kind, double value, double value2, int sector )
{
    RiMarketEvent e;
    e.type = type;
    if ( c ) { e.company = c->name; e.sector = c->sector; }
    if ( sector >= 0 ) e.sector = sector;
    if ( other ) e.other = other;
    e.kind = kind;
    e.value = value;
    e.value2 = value2;
    e.hour = lastHour;
    events.push_back ( e );
    if ( events.size () > 512 ) events.erase ( events.begin (), events.begin () + 128 );
}

void RiMarket::PollEvents ( std::vector<RiMarketEvent> &out )
{
    out.swap ( events );
    events.clear ();
}


// === Price movement =========================================================

void RiMarket::Jump ( RiMktCompany &c, double logMove, double fairShare )
{
    if ( !c.IsTrading () ) return;
    c.price *= exp ( kImmediateShare * logMove );
    if ( c.price < 1 ) c.price = 1;
    c.impulse += ( 1.0 - kImmediateShare ) * logMove;
    c.fair *= exp ( fairShare * logMove );
    if ( c.fair < 1 ) c.fair = 1;
    c.volMult = Clamp ( c.volMult + fabs ( logMove ) * 12.0, 1.0, 4.0 );
    c.sentiment = Clamp ( c.sentiment + Clamp ( logMove * 3.0, -0.6, 0.6 ), -1.0, 1.0 );
    if ( c.price > c.high ) c.high = c.price;
    if ( c.price < c.low ) c.low = c.price;
}

void RiMarket::TickPrices ( int64_t hour )
{
    double rm = regime * kRegimeDrift - panic * kPanicDrift + kMarketSigma * ( 1.0 + 2.0 * panic ) * RandNormal ();

    for ( int s = 0; s < RI_SECTOR_COUNT; ++s ) {
        sectorHour [s] = sectorSentiment [s] * 0.0006 + kSectorSigma * RandNormal ();
        sectorSentiment [s] *= 0.995;
    }

    panic *= 0.97;
    if ( panic < 0.05 ) panicReported = false;

    double sum = 0;
    int count = 0;

    for ( size_t i = 0; i < companies.size (); ++i ) {
        RiMktCompany &c = companies [i];
        if ( !c.IsTrading () ) continue;

        c.fair *= exp ( c.growth / 8760.0 );

        double release = c.impulse * 0.25;
        c.impulse -= release;

        double r = kReversionPerHour * log ( c.fair / c.price )
                 + c.beta * rm
                 + sectorHour [c.sector]
                 + 0.15 * c.momentum
                 + release
                 + c.sentiment * 0.0008
                 + c.baseVol * c.volMult * RandNormal ();
        r = Clamp ( r, -kMaxHourlyMove, kMaxHourlyMove );

        c.price *= exp ( r );
        if ( c.price < 1 ) c.price = 1;
        if ( c.price > c.high ) c.high = c.price;
        if ( c.price < c.low ) c.low = c.price;

        c.momentum = 0.9 * c.momentum + 0.1 * ( r - release );
        c.volMult = 1.0 + ( c.volMult - 1.0 ) * 0.98;
        c.sentiment *= 0.99;

        c.hourly.push_back ( (float) c.price );
        if ( c.hourly.size () > RI_MKT_HOURLY_HISTORY ) c.hourly.erase ( c.hourly.begin () );

        if ( c.followKind >= 0 && hour >= c.followHour ) {
            double pct = c.followPrice > 0 ? ( c.price / c.followPrice - 1.0 ) * 100.0 : 0;
            Emit ( RI_MEV_HACK_FOLLOWUP, &c, NULL, c.followKind, pct );
            c.followKind = -1;
        }

        sum += r;
        ++count;
    }

    if ( count > 0 ) index *= exp ( sum / count );
}


// === Daily life =============================================================

void RiMarket::SetLifestyle ( RiMktCompany &c, int life )
{
    if ( c.life == life ) return;
    int old = c.life;
    c.life = life;
    c.daysInLife = 0;
    Emit ( RI_MEV_LIFESTYLE_CHANGE, &c, NULL, life, old );
}

void RiMarket::EvaluateLifestyle ( RiMktCompany &c )
{
    if ( !c.IsTrading () ) return;
    if ( c.isProtected ) return;            // story companies keep their own counsel

    double ret30 = c.ChangePctOverDays ( 30 );

    bool rivalry = c.takeoverTimer > 0;
    if ( !rivalry && ret30 < 0 ) {
        for ( int r = 0; r < RI_MKT_MAX_RIVALS && !rivalry; ++r ) {
            const RiMktCompany *o = c.rivals [r].empty () ? NULL : Find ( c.rivals [r].c_str () );
            if ( o && o->life == RI_LIFE_EXPANDING ) rivalry = true;
        }
    }

    int want = RI_LIFE_STABLE;
    bool forced = true;

    if      ( c.scandalTimer > 0 )                                              want = RI_LIFE_INVESTIGATED;
    else if ( ret30 < -30.0 || c.runway < 5.0 )                                 want = RI_LIFE_DISTRESSED;
    else if ( c.breachTimer > 0 )                                               want = RI_LIFE_DEFENSIVE;
    else if ( c.alignment < -15 && ( ret30 < -10.0 || rivalry ) )               { want = RI_LIFE_RUTHLESS; forced = false; }
    else if ( ret30 > 14.0 && c.runway > 9.0 && c.sentiment > -0.2 )            { want = RI_LIFE_EXPANDING; forced = false; }
    else                                                                        forced = false;

    if ( want == c.life ) return;

    // Hysteresis: bad news changes behaviour at once, everything else needs a good
    // while in the current state (tuning.lifestyleMinDays), and leaving distress
    // needs a real recovery.
    if ( !forced && c.daysInLife < tuning.lifestyleMinDays ) return;
    if ( c.life == RI_LIFE_DISTRESSED && ( ret30 < -18.0 || c.runway < 7.0 ) && want != RI_LIFE_INVESTIGATED ) return;
    if ( c.life == RI_LIFE_EXPANDING && want == RI_LIFE_STABLE && ret30 > 5.0 ) return;
    if ( c.life == RI_LIFE_RUTHLESS && want == RI_LIFE_STABLE && ret30 < -4.0 ) return;

    SetLifestyle ( c, want );
}

void RiMarket::EnterAdministration ( RiMktCompany &c )
{
    if ( c.isProtected || !c.IsTrading () ) { if ( c.runway < 1 ) c.runway = 1; return; }

    c.suspendedPrice = c.price;
    c.life = RI_LIFE_ADMINISTRATION;
    c.daysInLife = 0;
    c.adminTimer = 3 + (int) RandInt ( 5 );
    c.impulse = 0;
    c.momentum = 0;
    c.followKind = -1;
    if ( c.takeoverTimer > 0 ) {
        Emit ( RI_MEV_TAKEOVER_FAILED, &c, c.takeoverBidder.c_str (), 0, 0 );
        c.takeoverTimer = 0;
        c.takeoverBidder.clear ();
    }
    Emit ( RI_MEV_ADMINISTRATION, &c, NULL, 0, c.price );
}

void RiMarket::ResolveAdministration ( RiMktCompany &c )
{
    int listed = 0;
    for ( size_t i = 0; i < companies.size (); ++i ) if ( companies [i].IsListed () ) ++listed;

    bool rescue = c.isBank || c.isProtected
               || listed <= ( startingCompanies * 6 ) / 10
               || RandUnit () < ( c.attacksThisMonth == 0 ? 0.55 : 0.35 );

    if ( rescue ) {
        RiMktCompany *rescuer = ( !c.isBank && RandUnit () < 0.6 ) ? StrongestRival ( c, true ) : NULL;
        double p = c.suspendedPrice * RandRange ( 0.35, 0.60 );
        if ( p < 1 ) p = 1;
        c.price = c.dayOpen = c.prevClose = p;
        c.fair = p * 1.15;
        c.runway = 8.0;
        c.life = RI_LIFE_DISTRESSED;
        c.daysInLife = 0;
        c.volMult = 2.5;
        c.sentiment = -0.3;
        if ( c.low > p ) c.low = p;
        Emit ( RI_MEV_RESCUED, &c, rescuer ? rescuer->name.c_str () : "", 0, p );
        if ( rescuer ) Jump ( *rescuer, log ( 0.97 ), 0.5 );
    }
    else {
        std::string name = c.name;
        c.price = 0;
        c.fair = 0;
        c.life = RI_LIFE_DEFUNCT;
        c.daysInLife = 0;
        c.impulse = 0;
        c.hourly.push_back ( 0.0f );
        if ( c.hourly.size () > RI_MKT_HOURLY_HISTORY ) c.hourly.erase ( c.hourly.begin () );
        Emit ( RI_MEV_LIQUIDATED, &c, NULL, 0, c.suspendedPrice );

        // Its market goes to its rivals.
        std::string rivals [RI_MKT_MAX_RIVALS];
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) rivals [r] = c.rivals [r];
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
            RiMktCompany *o = rivals [r].empty () ? NULL : Find ( rivals [r].c_str () );
            if ( o && o->IsTrading () ) Jump ( *o, log ( 1.06 ), 1.0 );
        }
        AssignRivals ();
    }
}

void RiMarket::Earnings ( RiMktCompany &c, int64_t day )
{
    double surprise = 0.6 * RandNormal () + 1.2 * c.perf;
    double pct = Clamp ( surprise * 3.0, -14.0, 14.0 );

    Jump ( c, log ( 1.0 + pct / 100.0 ), 0.5 );
    c.runway = Clamp ( c.runway + pct * 0.1, -5.0, 30.0 );
    c.perf = 0;
    c.nextEarningsDay = day + 30;
    Emit ( RI_MEV_EARNINGS, &c, NULL, 0, pct );

    if ( pct > -2.0 && ( c.life == RI_LIFE_STABLE || c.life == RI_LIFE_EXPANDING ) && c.runway > 6.0 )
        Emit ( RI_MEV_DIVIDEND, &c, NULL, 0, c.price * 0.008 );
}

void RiMarket::CorporateEvents ( RiMktCompany &c )
{
    if ( c.takeoverTimer > 0 || c.isProtected ) return;

    double u = RandUnit ();
    double pWarn    = 0.006 * ( 1.0 + 2.0 * ( c.perf < 0 ? -c.perf : 0 ) );
    double pLaunch  = 0.006 * ( 1.0 + c.research / 100.0 );
    double pDepart  = 0.004;
    double pBid     = ( c.life == RI_LIFE_DISTRESSED || c.price < 0.8 * c.fair ) ? 0.03 : 0.0;

    if ( u < pWarn ) {
        double pct = -RandRange ( 5.0, 12.0 );
        Jump ( c, log ( 1.0 + pct / 100.0 ), 0.5 );
        c.perf -= 0.3;
        c.runway -= c.runway < 5.0 ? 2.5 : 1.0;
        Emit ( RI_MEV_PROFIT_WARNING, &c, NULL, 0, pct );
        return;
    }
    u -= pWarn;

    if ( u < pLaunch ) {
        double pct = RandRange ( 3.0, 9.0 );
        Jump ( c, log ( 1.0 + pct / 100.0 ), 0.6 );
        c.research = Clamp ( c.research - 10.0, 0.0, 100.0 );
        c.perf += 0.2;
        Emit ( RI_MEV_PRODUCT_LAUNCH, &c, NULL, 0, pct );
        return;
    }
    u -= pLaunch;

    if ( u < pDepart ) {
        double pct = -RandRange ( 2.0, 6.0 );
        Jump ( c, log ( 1.0 + pct / 100.0 ), 0.2 );
        Emit ( RI_MEV_EXEC_DEPARTURE, &c, NULL, 0, pct );
        return;
    }
    u -= pDepart;

    if ( u < 0.002 ) {
        double pct = -RandRange ( 5.0, 10.0 );
        Jump ( c, log ( 1.0 + pct / 100.0 ), 0.4 );
        c.scandalTimer = 8 + (int) RandInt ( 8 );
        c.image = Clamp ( c.image - 20.0, -100.0, 100.0 );
        Emit ( RI_MEV_REGULATOR_PROBE, &c, NULL, 0, pct );
        return;
    }
    u -= 0.002;

    if ( u < pBid && !c.isProtected ) {
        RiMktCompany *bidder = StrongestRival ( c, true );
        if ( bidder && bidder->MarketCap () > 1.2 * c.MarketCap () ) {
            double premium = RandRange ( 15.0, 30.0 );
            Jump ( c, log ( 1.0 + premium / 100.0 ), 0.3 );
            Jump ( *bidder, log ( 0.98 ), 0.2 );
            c.takeoverTimer = 6 + (int) RandInt ( 6 );
            c.takeoverBidder = bidder->name;
            Emit ( RI_MEV_TAKEOVER_APPROACH, &c, bidder->name.c_str (), 0, premium );
        }
    }
}

void RiMarket::ResolveTakeover ( RiMktCompany &c )
{
    std::string bidderName = c.takeoverBidder;
    c.takeoverTimer = 0;
    c.takeoverBidder.clear ();

    RiMktCompany *bidder = Find ( bidderName.c_str () );
    // A target that is being hacked during the battle scares the bidder off.
    double pFail = c.breachTimer > 0 ? 0.85 : 0.5;

    if ( bidder && bidder->IsTrading () && RandUnit () >= pFail ) {
        c.runway = 14.0;
        c.fair = c.price * 1.05;
        c.scandalTimer = 0;
        Emit ( RI_MEV_TAKEOVER_COMPLETED, &c, bidderName.c_str (), 0, c.price );
        SetLifestyle ( c, RI_LIFE_STABLE );
    }
    else {
        Jump ( c, log ( 0.88 ), 0.2 );
        Emit ( RI_MEV_TAKEOVER_FAILED, &c, bidderName.c_str (), 0, c.price );
    }
}

void RiMarket::DailyCompany ( RiMktCompany &c, int64_t day )
{
    if ( c.life == RI_LIFE_DEFUNCT ) return;

    ++c.daysInLife;
    c.heat *= 0.97;
    if ( c.standing > 0 )      c.standing = c.standing > 0.2 ? c.standing - 0.2 : 0;
    else if ( c.standing < 0 ) c.standing = c.standing < -0.4 ? c.standing + 0.4 : 0;

    if ( c.life == RI_LIFE_ADMINISTRATION ) {
        if ( --c.adminTimer <= 0 ) ResolveAdministration ( c );
        return;
    }

    if ( c.breachTimer > 0 ) --c.breachTimer;
    if ( c.scandalTimer > 0 ) --c.scandalTimer;
    if ( c.attacksThisMonth > 0 && day % 10 == 0 ) --c.attacksThisMonth;

    // Slow recovery of what hacks damaged.
    c.security += ( 70.0 - c.security ) * 0.02;
    c.image    += ( c.alignment / 4.0 - c.image ) * 0.02;
    c.research += ( 60.0 - c.research ) * 0.01;

    // Fortunes change: growth wanders, so some companies slide into decline.
    c.growth = Clamp ( c.growth + 0.016 * RandNormal () + ( 0.08 - c.growth ) * 0.004, -0.45, 0.60 );

    c.perf = Clamp ( c.perf * 0.97 + 0.06 * RandNormal () + 0.02 * ( c.research - 50.0 ) / 50.0, -1.5, 1.5 );

    double target = Clamp ( 11.0 + 45.0 * c.growth + 6.0 * log ( c.price / c.fair ) + c.image / 20.0 + 4.0 * c.perf, 1.0, 30.0 );
    c.runway += ( target - c.runway ) * 0.03;

    if ( c.runway <= 0 ) {
        EnterAdministration ( c );
        if ( !c.IsTrading () ) return;
    }

    if ( c.takeoverTimer > 0 && --c.takeoverTimer == 0 ) ResolveTakeover ( c );

    if ( day >= c.nextEarningsDay ) Earnings ( c, day );

    if ( RandUnit () < 0.15 ) {
        double gap = log ( c.fair / c.price );
        int want = c.rating;
        if      ( gap > 0.12 )                                  want = RI_RATING_BUY;
        else if ( gap < -0.12 )                                 want = RI_RATING_SELL;
        else if ( fabs ( gap ) < 0.04 )                         want = RI_RATING_HOLD;
        if ( want != c.rating ) {
            int old = c.rating;
            c.rating = want;
            Jump ( c, 0.012 * ( want - old ), 0.0 );
            Emit ( RI_MEV_RATING_CHANGE, &c, NULL, want, old );
        }
    }

    CorporateEvents ( c );
    EvaluateLifestyle ( c );
}

void RiMarket::CloseDay ( int64_t day )
{
    // Day statistics before the books are closed.
    const RiMktCompany *gainer = NULL, *loser = NULL;
    for ( size_t i = 0; i < companies.size (); ++i ) {
        RiMktCompany &c = companies [i];
        if ( !c.IsTrading () ) continue;
        double chg = c.DayChangePct ();
        if ( !gainer || chg > gainer->DayChangePct () ) gainer = &c;
        if ( !loser  || chg < loser->DayChangePct ()  ) loser = &c;
        if ( fabs ( chg ) >= kBigMovePct && c.followKind < 0 )
            Emit ( RI_MEV_BIG_MOVE, &c, NULL, 0, chg );
    }

    double indexChange = indexDayOpen > 0 ? ( index / indexDayOpen - 1.0 ) * 100.0 : 0;
    Emit ( RI_MEV_MARKET_WRAP, gainer, loser ? loser->name.c_str () : "", 0, indexChange, index );

    indexDaily.push_back ( (float) index );
    if ( indexDaily.size () > RI_MKT_DAILY_HISTORY ) indexDaily.erase ( indexDaily.begin () );
    indexDayOpen = index;

    for ( size_t i = 0; i < companies.size (); ++i ) {
        RiMktCompany &c = companies [i];
        if ( !c.IsListed () ) continue;
        c.daily.push_back ( (float) c.price );
        if ( c.daily.size () > RI_MKT_DAILY_HISTORY ) c.daily.erase ( c.daily.begin () );
        c.prevClose = c.price;
        c.dayOpen = c.price;
    }

    // Index loop by position: DailyCompany never adds companies, so references stay valid.
    for ( size_t i = 0; i < companies.size (); ++i )
        DailyCompany ( companies [i], day );

    // Market regime: phases last a few weeks.
    ++regimeDays;
    if ( RandUnit () < regimeDays / 600.0 ) {
        int next = regime;
        while ( next == regime ) {
            double u = RandUnit ();
            next = u < 0.3 ? -1 : ( u < 0.7 ? 0 : 1 );
        }
        regime = next;
        regimeDays = 0;
        Emit ( RI_MEV_REGIME_CHANGE, NULL, NULL, regime, 0 );
    }

    if ( RandUnit () < 0.05 ) {
        int s = (int) RandInt ( RI_SECTOR_COUNT );
        double sign = RandUnit () < 0.5 ? -1.0 : 1.0;
        SectorShock ( s, sign * RandRange ( 0.3, 0.8 ) );
        Emit ( RI_MEV_SECTOR_NEWS, NULL, NULL, (int) RandInt ( 4 ), sign, 0, s );
    }

    notoriety *= 0.985;
    if ( notoriety < 0.05 ) notoriety = 0;
}

void RiMarket::TickHour ( int64_t hour )
{
    lastHour = hour;
    TickPrices ( hour );
    if ( hour % 24 == 0 ) CloseDay ( hour / 24 );
}

void RiMarket::Advance ( int64_t hour, int maxHours )
{
    if ( !seeded ) return;
    if ( hour <= lastHour ) return;
    if ( hour - lastHour > maxHours ) lastHour = hour - maxHours;
    while ( lastHour < hour ) TickHour ( lastHour + 1 );
}


// === Outside events =========================================================

void RiMarket::SectorShock ( int sector, double amount )
{
    if ( sector < 0 || sector >= RI_SECTOR_COUNT ) return;
    sectorSentiment [sector] = Clamp ( sectorSentiment [sector] + amount, -1.5, 1.5 );
}

void RiMarket::SetPanic ( double level )
{
    level = Clamp ( level, 0.0, 1.0 );
    if ( level > panic ) panic = level;
    if ( panic >= 0.3 && !panicReported ) {
        panicReported = true;
        Emit ( RI_MEV_PANIC, NULL, NULL, 0, panic );
    }
}

void RiMarket::AddNotoriety ( double amount )
{
    notoriety = Clamp ( notoriety + amount, 0.0, 100.0 );
}

void RiMarket::ApplyShock ( const char *company, int kind, double severity,
                            bool byPlayer, bool identified, const char *beneficiary )
{
    if ( kind < 0 || kind >= RI_SHOCK_COUNT ) return;
    RiMktCompany *c = Find ( company );
    if ( !c ) return;

    const ShockSpec &spec = kShock [kind];
    severity = Clamp ( severity, 0.0, 1.0 );

    if ( shockObserver ) shockObserver ( *c, kind, spec.sign < 0, byPlayer, beneficiary );
    for ( size_t o = 0; o < extraObservers.size (); ++o ) extraObservers [o] ( *c, kind, spec.sign < 0, byPlayer, beneficiary );   // ReImagined (Batch 2)

    if ( byPlayer ) {
        c->heat = Clamp ( c->heat + spec.heat, 0.0, 100.0 );
        AddNotoriety ( identified ? spec.notorietyKnown : spec.notorietyUnknown );
        if ( identified ) c->standing = Clamp ( c->standing - spec.standingHit, -100.0, 100.0 );
    }

    if ( !c->IsTrading () ) return;

    double pct = spec.pctMin + ( spec.pctMax - spec.pctMin ) * severity;
    if ( spec.isAttack ) pct *= Clamp ( 1.0 + 0.35 * c->attacksThisMonth, 1.0, 2.5 );
    if ( pct > 70.0 ) pct = 70.0;

    double before = c->price;
    double logMove = spec.sign * -log ( 1.0 - pct / 100.0 );
    if ( spec.sign > 0 ) logMove = log ( 1.0 + pct / 100.0 );

    Jump ( *c, logMove, spec.fairShare );

    c->runway  -= spec.runwayMin + ( spec.runwayMax - spec.runwayMin ) * severity;
    c->security = Clamp ( c->security + spec.security, 0.0, 100.0 );
    c->image    = Clamp ( c->image + spec.image, -100.0, 100.0 );
    c->research = Clamp ( c->research + spec.research, 0.0, 100.0 );
    c->perf     = Clamp ( c->perf + spec.sign * pct / 40.0, -1.5, 1.5 );

    SectorShock ( c->sector, spec.sectorSentiment );

    if ( spec.isAttack ) {
        c->breachTimer = 5 + (int) RandInt ( 6 );
        ++c->attacksThisMonth;
    }
    if ( kind == RI_SHOCK_EXEC_ARRESTED )  c->scandalTimer = 10 + (int) RandInt ( 11 );
    if ( kind == RI_SHOCK_RECORDS_FORGED ) c->scandalTimer = std::max ( c->scandalTimer, 5 + (int) RandInt ( 6 ) );

    if ( spec.sign < 0 && kind != RI_SHOCK_BAD_NEWS && c->followKind < 0 ) {
        c->followKind = kind;
        c->followPrice = before;
        c->followHour = lastHour + 3 + RandInt ( 4 );
    }

    // What one company loses, others pick up.
    if ( spec.sign < 0 && spec.rivalShare > 0 ) {
        RiMktCompany *winner = beneficiary ? Find ( beneficiary ) : NULL;
        if ( winner == c ) winner = NULL;
        double gain = -logMove * spec.rivalShare;
        if ( winner && winner->IsTrading () ) {
            Jump ( *winner, gain * 0.5, 0.6 );
            gain *= 0.5;
        }
        int n = 0;
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) if ( !c->rivals [r].empty () ) ++n;
        std::string rivals [RI_MKT_MAX_RIVALS];
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) rivals [r] = c->rivals [r];
        for ( int r = 0; r < RI_MKT_MAX_RIVALS && n > 0; ++r ) {
            RiMktCompany *o = rivals [r].empty () ? NULL : Find ( rivals [r].c_str () );
            if ( o && o != winner && o->IsTrading () ) Jump ( *o, gain / n, 0.5 );
        }
    }

    // Behaviour reacts the same day, not at the next close.
    if ( c->runway <= 0 && !c->isProtected )    EnterAdministration ( *c );
    else                                        EvaluateLifestyle ( *c );
}

void RiMarket::ContractCompleted ( const char *employer, bool byPlayer )
{
    RiMktCompany *c = Find ( employer );
    if ( !c ) return;
    if ( byPlayer ) {
        c->standing = Clamp ( c->standing + 6.0, -100.0, 100.0 );
        ++c->jobsDone;
    }
    c->perf = Clamp ( c->perf + 0.05, -1.5, 1.5 );
}

void RiMarket::ContractFailed ( const char *employer, bool byPlayer )
{
    RiMktCompany *c = Find ( employer );
    if ( !c ) return;
    if ( byPlayer ) c->standing = Clamp ( c->standing - 8.0, -100.0, 100.0 );
}


// === Readings ===============================================================

double RiMarket::IndexDayChangePct () const
{
    return indexDayOpen > 0 ? ( index / indexDayOpen - 1.0 ) * 100.0 : 0;
}

double RiMarket::SectorSentiment ( int sector ) const
{
    return ( sector >= 0 && sector < RI_SECTOR_COUNT ) ? sectorSentiment [sector] : 0;
}

int RiMarket::Mood () const
{
    double week = 0;
    if ( indexDaily.size () >= 2 ) {
        size_t back = indexDaily.size () > 7 ? indexDaily.size () - 7 : 0;
        if ( indexDaily [back] > 0 ) week = ( index / indexDaily [back] - 1.0 ) * 100.0;
    }
    double mood = regime * 30.0 + week * 6.0 - panic * 100.0;
    return (int) Clamp ( mood, -100.0, 100.0 );
}

void RiMarket::Grudges ( std::vector<std::string> &out, int max ) const
{
    out.clear ();
    std::vector<std::pair<double, std::string> > scored;
    for ( size_t i = 0; i < companies.size (); ++i ) {
        const RiMktCompany &c = companies [i];
        if ( !c.IsListed () ) continue;
        double grudge = c.heat + ( c.standing < 0 ? -c.standing : 0 );
        if ( grudge >= 10.0 ) scored.push_back ( std::make_pair ( -grudge, c.name ) );
    }
    std::sort ( scored.begin (), scored.end () );
    for ( size_t i = 0; i < scored.size () && (int) i < max; ++i ) out.push_back ( scored [i].second );
}


// === Contracts ==============================================================

double RiMarket::HiringWeight ( const RiMktCompany *c ) const
{
    if ( !c || !c->IsTrading () ) return 0;
    double w = kActivity [c->life];
    w *= Clamp ( c->runway / 12.0, 0.3, 1.5 );
    w *= Clamp ( sqrt ( c->size / 20.0 ), 0.5, 2.0 );

    double s = c->standing;
    double standingFactor = s <= -60 ? 0.05 : ( s < 0 ? 1.0 + s / 63.0 : 1.0 + s / 160.0 );
    w *= Clamp ( standingFactor, 0.05, 1.6 );
    if ( hiringHook ) w *= hiringHook ( *c );        // ReImagined: living economy budgets
    return w;
}

double RiMarket::NeedWeight ( const RiMktCompany *c, int missionKind ) const
{
    if ( !c || missionKind < 1 || missionKind > 10 ) return 1.0;
    return kNeeds [c->life] [missionKind - 1];
}

RiMktCompany *RiMarket::PickEmployer ()
{
    double total = 0;
    for ( size_t i = 0; i < companies.size (); ++i ) total += HiringWeight ( &companies [i] );
    if ( total <= 0 ) return NULL;

    double u = RandUnit () * total;
    for ( size_t i = 0; i < companies.size (); ++i ) {
        double w = HiringWeight ( &companies [i] );
        if ( w <= 0 ) continue;
        if ( u < w ) return &companies [i];
        u -= w;
    }
    for ( size_t i = companies.size (); i-- > 0; )
        if ( HiringWeight ( &companies [i] ) > 0 ) return &companies [i];
    return NULL;
}

int RiMarket::ShapeMissionKind ( const RiMktCompany *c, int rolledKind, const int *allowed, int n )
{
    if ( !c || !allowed ) return rolledKind;

    double total = 0;
    for ( int k = 1; k < n && k <= 10; ++k )
        if ( allowed [k] > 0 ) total += allowed [k] * NeedWeight ( c, k );
    if ( total <= 0 ) return rolledKind;

    double u = RandUnit () * total;
    for ( int k = 1; k < n && k <= 10; ++k ) {
        if ( allowed [k] <= 0 ) continue;
        double w = allowed [k] * NeedWeight ( c, k );
        if ( w <= 0 ) continue;
        if ( u < w ) return k;
        u -= w;
    }
    return rolledKind;
}

RiPayOffer RiMarket::PriceOffer ( const RiMktCompany *c, int missionKind )
{
    RiPayOffer offer;
    offer.multiplier = 1.0;
    offer.reason = RI_PAY_NORMAL;
    if ( !c ) return offer;

    double m = 1.0;
    switch ( c->life ) {
        case RI_LIFE_EXPANDING:     m = 1.25; offer.reason = RI_PAY_EXPANDING;      break;
        case RI_LIFE_DEFENSIVE:     m = 1.10; offer.reason = RI_PAY_DEFENSIVE;      break;
        case RI_LIFE_RUTHLESS:      m = 1.15; offer.reason = RI_PAY_RUTHLESS;       break;
        case RI_LIFE_INVESTIGATED:  m = 1.30; offer.reason = RI_PAY_INVESTIGATED;   break;
        case RI_LIFE_DISTRESSED:
        {
            bool sabotage = missionKind == 2 || missionKind == 5 || missionKind == 7 || missionKind == 8;
            if ( sabotage && RandUnit () < 0.35 ) { m = 1.50; offer.reason = RI_PAY_DISTRESSED_DESPERATE; }
            else                                  { m = 0.75; offer.reason = RI_PAY_DISTRESSED_CHEAP; }
            break;
        }
        default: break;
    }

    // Valuation: where this company sits among those trading (0 smallest .. 1 largest).
    int below = 0, total = 0;
    for ( size_t i = 0; i < companies.size (); ++i ) {
        if ( !companies [i].IsTrading () ) continue;
        ++total;
        if ( companies [i].MarketCap () < c->MarketCap () ) ++below;
    }
    double rank = total > 1 ? (double) below / ( total - 1 ) : 0.5;
    m *= 0.85 + 0.35 * rank;

    double standingFactor = 1.0 + c->standing / 400.0;
    m *= standingFactor;
    if ( offer.reason == RI_PAY_NORMAL ) {
        if ( c->standing >= 30 )  offer.reason = RI_PAY_GOOD_STANDING;
        if ( c->standing <= -30 ) offer.reason = RI_PAY_POOR_STANDING;
    }

    offer.multiplier = Clamp ( m, 0.6, 1.8 );
    return offer;
}


// === Persistence ============================================================

namespace {

    void WInt ( FILE *f, int32_t v )            { fwrite ( &v, sizeof ( v ), 1, f ); }
    void WInt64 ( FILE *f, int64_t v )          { fwrite ( &v, sizeof ( v ), 1, f ); }
    void WDouble ( FILE *f, double v )          { fwrite ( &v, sizeof ( v ), 1, f ); }
    void WString ( FILE *f, const std::string &s )
    {
        WInt ( f, (int32_t) s.size () );
        if ( !s.empty () ) fwrite ( s.data (), 1, s.size (), f );
    }
    void WFloats ( FILE *f, const std::vector<float> &v )
    {
        WInt ( f, (int32_t) v.size () );
        if ( !v.empty () ) fwrite ( &v [0], sizeof ( float ), v.size (), f );
    }

    bool RInt ( FILE *f, int32_t &v )           { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
    bool RInt64 ( FILE *f, int64_t &v )         { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
    bool RDouble ( FILE *f, double &v )         { return fread ( &v, sizeof ( v ), 1, f ) == 1 && v == v; }
    bool RString ( FILE *f, std::string &s )
    {
        int32_t n;
        if ( !RInt ( f, n ) || n < 0 || n > 4096 ) return false;
        s.resize ( (size_t) n );
        return n == 0 || fread ( &s [0], 1, (size_t) n, f ) == (size_t) n;
    }
    bool RFloats ( FILE *f, std::vector<float> &v, int max )
    {
        int32_t n;
        if ( !RInt ( f, n ) || n < 0 || n > max ) return false;
        v.resize ( (size_t) n );
        return n == 0 || fread ( &v [0], sizeof ( float ), (size_t) n, f ) == (size_t) n;
    }
    bool RBool ( FILE *f, bool &b ) { int32_t v; if ( !RInt ( f, v ) ) return false; b = v != 0; return true; }
    bool RIntAs ( FILE *f, int &v ) { int32_t t; if ( !RInt ( f, t ) ) return false; v = t; return true; }

}

void RiMarket::Save ( FILE *f ) const
{
    WInt ( f, seeded ? 1 : 0 );
    WInt64 ( f, lastHour );
    WInt64 ( f, (int64_t) rng );
    WInt ( f, haveSpare ? 1 : 0 );
    WDouble ( f, spare );
    WDouble ( f, index );
    WDouble ( f, indexDayOpen );
    WFloats ( f, indexDaily );
    WInt ( f, regime );
    WInt ( f, regimeDays );
    WDouble ( f, panic );
    WInt ( f, panicReported ? 1 : 0 );
    WInt ( f, RI_SECTOR_COUNT );
    for ( int i = 0; i < RI_SECTOR_COUNT; ++i ) WDouble ( f, sectorSentiment [i] );
    WDouble ( f, notoriety );
    WInt ( f, startingCompanies );

    WInt ( f, (int32_t) companies.size () );
    for ( size_t i = 0; i < companies.size (); ++i ) {
        const RiMktCompany &c = companies [i];
        WString ( f, c.name );
        WInt ( f, c.sector );           WInt ( f, c.size );             WInt ( f, c.alignment );
        WInt ( f, c.isBank ? 1 : 0 );   WInt ( f, c.isProtected ? 1 : 0 );
        WInt ( f, RI_MKT_MAX_RIVALS );
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) WString ( f, c.rivals [r] );
        WDouble ( f, c.fair );          WDouble ( f, c.growth );        WDouble ( f, c.runway );
        WDouble ( f, c.security );      WDouble ( f, c.image );         WDouble ( f, c.research );
        WDouble ( f, c.perf );
        WDouble ( f, c.price );         WDouble ( f, c.dayOpen );       WDouble ( f, c.prevClose );
        WDouble ( f, c.momentum );      WDouble ( f, c.volMult );       WDouble ( f, c.baseVol );
        WDouble ( f, c.beta );          WDouble ( f, c.sentiment );     WDouble ( f, c.impulse );
        WDouble ( f, c.high );          WDouble ( f, c.low );
        WFloats ( f, c.hourly );        WFloats ( f, c.daily );
        WInt ( f, c.life );             WInt ( f, c.daysInLife );       WInt ( f, c.rating );
        WInt64 ( f, c.nextEarningsDay );
        WInt ( f, c.breachTimer );      WInt ( f, c.scandalTimer );     WInt ( f, c.takeoverTimer );
        WString ( f, c.takeoverBidder );
        WInt ( f, c.adminTimer );       WDouble ( f, c.suspendedPrice ); WInt ( f, c.attacksThisMonth );
        WInt ( f, c.followKind );       WInt64 ( f, c.followHour );     WDouble ( f, c.followPrice );
        WDouble ( f, c.standing );      WDouble ( f, c.heat );          WInt ( f, c.jobsDone );
    }

    // Reports not yet collected by the game (a save can land between a tick and its news).
    WInt ( f, (int32_t) events.size () );
    for ( size_t i = 0; i < events.size (); ++i ) {
        const RiMarketEvent &e = events [i];
        WInt ( f, e.type );     WString ( f, e.company );   WString ( f, e.other );
        WInt ( f, e.sector );   WInt ( f, e.kind );         WDouble ( f, e.value );
        WDouble ( f, e.value2 ); WInt64 ( f, e.hour );
    }
}

bool RiMarket::Load ( FILE *f, int version )
{
    Reset ();
    if ( version < 1 ) return false;

    int32_t n;
    int64_t r64;
    if ( !RBool ( f, seeded ) ) return false;
    if ( !RInt64 ( f, lastHour ) ) return false;
    if ( !RInt64 ( f, r64 ) ) return false;
    rng = (uint64_t) r64;
    if ( rng == 0 ) rng = 0x9E3779B97F4A7C15ULL;
    if ( !RBool ( f, haveSpare ) ) return false;
    if ( !RDouble ( f, spare ) ) return false;
    if ( !RDouble ( f, index ) ) return false;
    if ( !RDouble ( f, indexDayOpen ) ) return false;
    if ( !RFloats ( f, indexDaily, RI_MKT_DAILY_HISTORY ) ) return false;
    if ( !RIntAs ( f, regime ) ) return false;
    if ( !RIntAs ( f, regimeDays ) ) return false;
    if ( !RDouble ( f, panic ) ) return false;
    if ( !RBool ( f, panicReported ) ) return false;
    if ( !RInt ( f, n ) || n < 0 || n > 64 ) return false;
    for ( int i = 0; i < n; ++i ) {
        double v;
        if ( !RDouble ( f, v ) ) return false;
        if ( i < RI_SECTOR_COUNT ) sectorSentiment [i] = v;
    }
    if ( !RDouble ( f, notoriety ) ) return false;
    if ( !RIntAs ( f, startingCompanies ) ) return false;

    if ( !RInt ( f, n ) || n < 0 || n > 100000 ) return false;
    companies.reserve ( (size_t) n );
    for ( int i = 0; i < n; ++i ) {
        RiMktCompany c;
        int32_t nr;
        if ( !RString ( f, c.name ) ) return false;
        if ( !RIntAs ( f, c.sector ) || !RIntAs ( f, c.size ) || !RIntAs ( f, c.alignment ) ) return false;
        if ( !RBool ( f, c.isBank ) || !RBool ( f, c.isProtected ) ) return false;
        if ( !RInt ( f, nr ) || nr < 0 || nr > 16 ) return false;
        for ( int r = 0; r < nr; ++r ) {
            std::string s;
            if ( !RString ( f, s ) ) return false;
            if ( r < RI_MKT_MAX_RIVALS ) c.rivals [r] = s;
        }
        if ( !RDouble ( f, c.fair ) || !RDouble ( f, c.growth ) || !RDouble ( f, c.runway ) ) return false;
        if ( !RDouble ( f, c.security ) || !RDouble ( f, c.image ) || !RDouble ( f, c.research ) ) return false;
        if ( !RDouble ( f, c.perf ) ) return false;
        if ( !RDouble ( f, c.price ) || !RDouble ( f, c.dayOpen ) || !RDouble ( f, c.prevClose ) ) return false;
        if ( !RDouble ( f, c.momentum ) || !RDouble ( f, c.volMult ) || !RDouble ( f, c.baseVol ) ) return false;
        if ( !RDouble ( f, c.beta ) || !RDouble ( f, c.sentiment ) || !RDouble ( f, c.impulse ) ) return false;
        if ( !RDouble ( f, c.high ) || !RDouble ( f, c.low ) ) return false;
        if ( !RFloats ( f, c.hourly, RI_MKT_HOURLY_HISTORY ) || !RFloats ( f, c.daily, RI_MKT_DAILY_HISTORY ) ) return false;
        if ( !RIntAs ( f, c.life ) || !RIntAs ( f, c.daysInLife ) || !RIntAs ( f, c.rating ) ) return false;
        if ( !RInt64 ( f, c.nextEarningsDay ) ) return false;
        if ( !RIntAs ( f, c.breachTimer ) || !RIntAs ( f, c.scandalTimer ) || !RIntAs ( f, c.takeoverTimer ) ) return false;
        if ( !RString ( f, c.takeoverBidder ) ) return false;
        if ( !RIntAs ( f, c.adminTimer ) || !RDouble ( f, c.suspendedPrice ) || !RIntAs ( f, c.attacksThisMonth ) ) return false;
        if ( !RIntAs ( f, c.followKind ) || !RInt64 ( f, c.followHour ) || !RDouble ( f, c.followPrice ) ) return false;
        if ( !RDouble ( f, c.standing ) || !RDouble ( f, c.heat ) || !RIntAs ( f, c.jobsDone ) ) return false;

        if ( c.sector < 0 || c.sector >= RI_SECTOR_COUNT ) c.sector = RI_SECTOR_TECH;
        if ( c.life < 0 || c.life >= RI_LIFE_COUNT ) c.life = RI_LIFE_STABLE;
        if ( c.size < 1 ) c.size = 1;
        if ( c.IsListed () && c.price < 1 ) c.price = 1;
        if ( c.IsListed () && c.fair < 1 ) c.fair = 1;
        companies.push_back ( c );
    }

    if ( !RInt ( f, n ) || n < 0 || n > 4096 ) return false;
    for ( int i = 0; i < n; ++i ) {
        RiMarketEvent e;
        if ( !RIntAs ( f, e.type ) || !RString ( f, e.company ) || !RString ( f, e.other ) ) return false;
        if ( !RIntAs ( f, e.sector ) || !RIntAs ( f, e.kind ) || !RDouble ( f, e.value ) ) return false;
        if ( !RDouble ( f, e.value2 ) || !RInt64 ( f, e.hour ) ) return false;
        events.push_back ( e );
    }

    return true;
}


RiMarket &RiMarketGet ()
{
    static RiMarket market;
    return market;
}
