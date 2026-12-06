/*

  ReImagined: the living stock market (tasks B5 + B4). Design: docs/reimagined/MARKET.md

  This file is the simulation only. It has no dependency on the game, SDL or
  OpenGL, so tests/reimagined/test_market.cpp can run years of market time in
  milliseconds. The game side (reading the World, posting news and emails,
  paying dividends, scheduling ticks) is reimagined/world/market_game.cpp.

  Time is counted in whole game hours ("hour index"). A day closes whenever
  hour index % 24 == 0.

  Mission kinds use the same numbers as MISSION_* in missiongenerator.h
  (1 steal file .. 10 remove user), so no mapping table is needed.

  */

#ifndef _included_reimagined_market_h
#define _included_reimagined_market_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>


// === Enumerations (values are saved: append only) ===========================

enum RiSector {
    RI_SECTOR_TECH = 0,
    RI_SECTOR_FINANCE,
    RI_SECTOR_BIOTECH,
    RI_SECTOR_INDUSTRIAL,
    RI_SECTOR_DEFENCE,
    RI_SECTOR_MEDIA,
    RI_SECTOR_ENERGY,
    RI_SECTOR_CONSUMER,
    RI_SECTOR_COUNT
};

enum RiLifestyle {
    RI_LIFE_STABLE = 0,
    RI_LIFE_EXPANDING,
    RI_LIFE_DEFENSIVE,
    RI_LIFE_RUTHLESS,
    RI_LIFE_DISTRESSED,
    RI_LIFE_INVESTIGATED,
    RI_LIFE_ADMINISTRATION,         // trading suspended, waiting for rescue or liquidation
    RI_LIFE_DEFUNCT,                // liquidated, delisted for good
    RI_LIFE_COUNT
};

enum RiAnalystRating { RI_RATING_SELL = -1, RI_RATING_HOLD = 0, RI_RATING_BUY = 1 };

// Things that happen *to* a company from outside the simulation (hacks, arrests).
enum RiShockKind {
    RI_SHOCK_BREACH = 0,            // break-in noticed
    RI_SHOCK_DATA_STOLEN,           // all files of a kind copied
    RI_SHOCK_DATA_DELETED,          // all files wiped
    RI_SHOCK_SYSTEM_SHUTDOWN,       // machine taken down, data salvaged
    RI_SHOCK_SYSTEM_DESTROYED,      // machine taken down and data destroyed
    RI_SHOCK_EXEC_ARRESTED,         // boss or administrator arrested
    RI_SHOCK_BANK_FRAUD,            // money moved out of one of its accounts
    RI_SHOCK_RECORDS_FORGED,        // found out that records about it were falsified
    RI_SHOCK_GOOD_NEWS,             // generic positive event, severity scales it
    RI_SHOCK_BAD_NEWS,              // generic negative event
    RI_SHOCK_COUNT
};

// Things the simulation reports back. The game turns these into news stories,
// emails, dividends and contracts.
enum RiMarketEventType {
    RI_MEV_NONE = 0,
    RI_MEV_HACK_FOLLOWUP,           // company, kind = RiShockKind, value = % change since the hack
    RI_MEV_BIG_MOVE,                // company, value = % change on the day
    RI_MEV_EARNINGS,                // company, value = % surprise (+beat / -miss)
    RI_MEV_RATING_CHANGE,           // company, kind = new rating, value = old rating
    RI_MEV_LIFESTYLE_CHANGE,        // company, kind = new lifestyle, value = old lifestyle
    RI_MEV_PROFIT_WARNING,          // company, value = % move
    RI_MEV_PRODUCT_LAUNCH,          // company, value = % move
    RI_MEV_EXEC_DEPARTURE,          // company, value = % move
    RI_MEV_TAKEOVER_APPROACH,       // company = target, other = bidder, value = % premium
    RI_MEV_TAKEOVER_COMPLETED,      // company = target, other = bidder
    RI_MEV_TAKEOVER_FAILED,         // company = target, other = bidder
    RI_MEV_ADMINISTRATION,          // company (trading suspended)
    RI_MEV_RESCUED,                 // company, other = rescuer ("" = investors / state)
    RI_MEV_LIQUIDATED,              // company (delisted, shares worthless)
    RI_MEV_DIVIDEND,                // company, value = credits per share
    RI_MEV_SECTOR_NEWS,             // sector, kind = flavour 0..3, value = +1 good / -1 bad
    RI_MEV_REGIME_CHANGE,           // kind = new regime (-1 bear, 0 flat, 1 bull)
    RI_MEV_MARKET_WRAP,             // end of day: company = top gainer, other = top loser,
                                    //   value = index % change, value2 = index level
    RI_MEV_PANIC,                   // value = panic level 0..1 crossed a threshold upward
    RI_MEV_REGULATOR_PROBE,         // company, value = % move (an investigation nobody hacked into being)
    RI_MEV_COUNT
};

struct RiMarketEvent
{
    int         type;
    std::string company;
    std::string other;
    int         sector;
    int         kind;
    double      value;
    double      value2;
    int64_t     hour;

    RiMarketEvent () : type ( RI_MEV_NONE ), sector ( -1 ), kind ( 0 ), value ( 0 ), value2 ( 0 ), hour ( 0 ) {}
};


// === One listed company =====================================================

#define RI_MKT_HOURLY_HISTORY       72
#define RI_MKT_DAILY_HISTORY        120
#define RI_MKT_MAX_RIVALS           3

struct RiMktCompany
{
    // identity
    std::string name;
    int         sector;
    int         size;                   // vanilla Company::size at listing (shares outstanding proxy)
    int         alignment;              // vanilla alignment, -100 .. 100
    bool        isBank;
    bool        isProtected;            // can never be insolvent (plot companies)
    std::string rivals [RI_MKT_MAX_RIVALS];

    // fundamentals
    double      fair;                   // fair value per share
    double      growth;                 // annual, 0.10 = +10%
    double      runway;                 // months of cash
    double      security;               // reputation 0..100
    double      image;                  // public image -100..100
    double      research;               // pipeline 0..100
    double      perf;                   // hidden performance since last earnings, about -1..1

    // market
    double      price;
    double      dayOpen;
    double      prevClose;
    double      momentum;
    double      volMult;                // >= 1, decays to 1
    double      baseVol;                // hourly sigma
    double      beta;
    double      sentiment;              // -1..1
    double      impulse;                // log return still to be released
    double      high;
    double      low;
    std::vector<float> hourly;          // newest last, at most RI_MKT_HOURLY_HISTORY
    std::vector<float> daily;           // daily closes, newest last, at most RI_MKT_DAILY_HISTORY

    // behaviour
    int         life;                   // RiLifestyle
    int         daysInLife;
    int         rating;                 // RiAnalystRating
    int64_t     nextEarningsDay;
    int         breachTimer;            // days left of "recently hacked"
    int         scandalTimer;           // days left of scandal
    int         takeoverTimer;          // days left of a takeover battle, 0 = none
    std::string takeoverBidder;         // who is bidding for this company
    int         adminTimer;             // days left in administration
    double      suspendedPrice;         // last price before suspension
    int         attacksThisMonth;       // shocks from hacks in the last ~30 days (decays)

    // pending follow-up story after a hack
    int         followKind;             // RiShockKind, -1 = none
    int64_t     followHour;
    double      followPrice;

    // relationship with the player
    double      standing;               // -100..100
    double      heat;                   // 0..100
    int         jobsDone;               // contracts the player completed for it

    RiMktCompany ();

    bool   IsTrading () const   { return life != RI_LIFE_ADMINISTRATION && life != RI_LIFE_DEFUNCT; }
    bool   IsListed  () const   { return life != RI_LIFE_DEFUNCT; }
    double MarketCap () const   { return price * ( size > 0 ? size : 1 ); }
    double DayChangePct () const;                       // vs previous close
    double ChangePctOverDays ( int days ) const;        // vs the close 'days' ago (uses what history exists)
};


// === Contract shaping results ===============================================

enum RiPayReason {
    RI_PAY_NORMAL = 0,
    RI_PAY_EXPANDING,               // flush with cash, outbidding rivals
    RI_PAY_DEFENSIVE,               // wants the problem gone quickly
    RI_PAY_RUTHLESS,                // pays for silence
    RI_PAY_DISTRESSED_CHEAP,        // short of cash
    RI_PAY_DISTRESSED_DESPERATE,    // betting what is left on this job
    RI_PAY_INVESTIGATED,            // needs it done before the investigators arrive
    RI_PAY_GOOD_STANDING,           // values past work
    RI_PAY_POOR_STANDING,           // does not trust the agent
    RI_PAY_REASON_COUNT
};

struct RiPayOffer
{
    double multiplier;              // 0.6 .. 1.8
    int    reason;                  // RiPayReason
};


// === Tuning ===================================================================
// Values a data file may change (data/market/*.json, read by market_game.cpp).

struct RiMarketTuning
{
    // Days a company keeps a behaviour before it may drift to another one by
    // itself (Stable <-> Expanding <-> Ruthless). Bad news (a scandal, a breach,
    // distress) still changes behaviour at once. 60 gives roughly one change
    // per company every two to three months in a quiet world.
    int lifestyleMinDays;

    RiMarketTuning () : lifestyleMinDays ( 60 ) {}
};


// Called from ApplyShock for every outside event, before prices move (player
// trading uses it to compare the player's positions with the player's hacks).
// 'negative' is true for events that hurt the company.
typedef void (*RiShockObserverFn) ( const RiMktCompany &company, int kind, bool negative, bool byPlayer, const char *beneficiary );


// === The market =============================================================

class RiMarket
{

public:

    RiMarket ();

    RiMarketTuning tuning;              // not saved; survives Reset
    RiShockObserverFn shockObserver;    // not saved; survives Reset; may be NULL
    // ReImagined (Batch 2): further observers (consequence receipts); called after shockObserver.
    std::vector<RiShockObserverFn> extraObservers;      // not saved; survives Reset
    // ReImagined (living economy): multiplies HiringWeight (contract availability). Not saved; may be NULL.
    double (*hiringHook) ( const RiMktCompany &company );
    void AddShockObserver ( RiShockObserverFn fn )      { if ( fn ) extraObservers.push_back ( fn ); }

    void Reset ();
    void Seed ( uint64_t seed );

    bool IsSeeded () const              { return seeded; }
    void MarkSeeded ( int64_t hour );   // call once the starting companies are added

    // Listing. startPrice in credits; growthPct is vanilla Company::growth.
    // sector < 0 lets the market choose one from the name.
    RiMktCompany *AddCompany ( const char *name, int sector, double startPrice, int growthPct,
                               int size, int alignment, bool isBank, bool isProtected );
    void AssignRivals ();               // (re)computes rivals for companies that have none

    int  NumCompanies () const          { return (int) companies.size (); }
    RiMktCompany       *GetCompany ( int index );
    const RiMktCompany *GetCompany ( int index ) const;
    RiMktCompany       *Find ( const char *name );
    const RiMktCompany *Find ( const char *name ) const;
    int  NumTrading () const;

    // Time. Advance processes every hour after the last processed one up to
    // 'hour' (at most maxHours of them; older ones are skipped).
    int64_t LastHour () const           { return lastHour; }
    void    Advance ( int64_t hour, int maxHours = 24 * 30 );
    void    TickHour ( int64_t hour );

    // Outside events.
    //   severity      0..1 inside the kind's range (0.5 = typical)
    //   byPlayer      the player did it
    //   identified    ... and was publicly connected to it (traced / caught)
    //   beneficiary   company that ordered or profits from it, may be NULL
    void ApplyShock ( const char *company, int kind, double severity,
                      bool byPlayer = false, bool identified = false, const char *beneficiary = NULL );

    void SectorShock ( int sector, double amount );         // amount -1..1 added to sector sentiment
    void SetPanic ( double level );                         // 0..1, keeps the max of current and level
    void ContractCompleted ( const char *employer, bool byPlayer );
    void ContractFailed    ( const char *employer, bool byPlayer );

    // Reports for the game. Returns and clears the queue.
    void PollEvents ( std::vector<RiMarketEvent> &out );

    // Market-wide readings.
    double Index () const               { return index; }
    double IndexDayChangePct () const;
    int    Regime () const              { return regime; }
    double Panic () const               { return panic; }
    double SectorSentiment ( int sector ) const;
    int    Mood () const;                                   // -100 panic .. 100 euphoria
    const std::vector<float> &IndexDaily () const { return indexDaily; }

    // Player / world state.
    double Notoriety () const           { return notoriety; }
    void   AddNotoriety ( double amount );
    // Fills 'out' with the companies most likely to retaliate, strongest grudge first.
    void   Grudges ( std::vector<std::string> &out, int max ) const;

    // Contracts (see contracts.h for the game-facing wrappers).
    double     HiringWeight ( const RiMktCompany *c ) const;
    double     NeedWeight   ( const RiMktCompany *c, int missionKind ) const;
    RiPayOffer PriceOffer   ( const RiMktCompany *c, int missionKind );
    // Picks an employer by hiring weight. NULL if nobody is hiring.
    RiMktCompany *PickEmployer ();
    // Re-rolls a mission kind against the employer's needs. 'allowed' lists the
    // kinds the caller can generate now (weights > 0), indexed by kind, size n.
    int  ShapeMissionKind ( const RiMktCompany *c, int rolledKind, const int *allowed, int n );

    // Random numbers from the market's own saved generator.
    uint32_t RandInt ( uint32_t n );                        // 0 .. n-1
    double   RandUnit ();                                   // 0 .. 1
    double   RandNormal ();                                 // mean 0, sd 1
    double   RandRange ( double lo, double hi );

    // Persistence (the payload of the "B5.market" save extension block).
    void Save ( FILE *file ) const;
    bool Load ( FILE *file, int version );

    static const char *SectorName    ( int sector );        // English, for logs and UT() defaults
    static const char *LifestyleName ( int life );
    static int         GuessSector   ( const char *name, bool isBank );

private:

    void Emit ( int type, const RiMktCompany *c, const char *other, int kind, double value, double value2 = 0, int sector = -1 );

    void TickPrices ( int64_t hour );
    void CloseDay ( int64_t day );
    void DailyCompany ( RiMktCompany &c, int64_t day );
    void EvaluateLifestyle ( RiMktCompany &c );
    void SetLifestyle ( RiMktCompany &c, int life );
    void EnterAdministration ( RiMktCompany &c );
    void ResolveAdministration ( RiMktCompany &c );
    void Earnings ( RiMktCompany &c, int64_t day );
    void CorporateEvents ( RiMktCompany &c );
    void ResolveTakeover ( RiMktCompany &c );
    void Jump ( RiMktCompany &c, double logMove, double fairShare );    // immediate + queued move
    RiMktCompany *StrongestRival ( const RiMktCompany &c, bool mustBeHealthy );

    std::vector<RiMktCompany>  companies;
    std::vector<RiMarketEvent> events;

    bool     seeded;
    int64_t  lastHour;
    uint64_t rng;
    bool     haveSpare;
    double   spare;

    double   index;
    double   indexDayOpen;
    double   indexBase;                 // sum of caps when the index was started
    std::vector<float> indexDaily;
    int      regime;
    int      regimeDays;
    double   panic;
    bool     panicReported;
    double   sectorSentiment [RI_SECTOR_COUNT];
    double   sectorHour [RI_SECTOR_COUNT];
    double   notoriety;
    int      startingCompanies;

};


// The game's market.
RiMarket &RiMarketGet ();


#endif
