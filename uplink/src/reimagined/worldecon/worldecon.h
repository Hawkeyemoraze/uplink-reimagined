/*

  ReImagined: the living economy (backbone). Design: docs/reimagined/WORLDECON.md

  One simulation that sits over the market (market.h) and the money the player
  moves. It has no dependency on the game, so tests/reimagined/test_worldecon.cpp
  can run years of economy in milliseconds. The game side is worldecon_game.cpp.

  The market already owns each company's runway (months of cash). The economy
  treats that number as the company's treasury: cash = runway x monthly burn.
  Money the player spends (bills, broker fees) is paid into treasuries, money
  that leaves the player's pocket as income (contracts, ransoms, data buy-back)
  is drawn out of the paying company's treasury, so it can run dry:

      player spends -> treasuries of the sector -> contract budgets -> player income
                                  ^                                         |
                                  +-- payouts shrink the treasury <---------+
                                      (and raise distress, news, hiring)

  Every consumer (mission generation, rival AI, the stock market) reads one API:
  RiWorldEcon::Cash / ContractBudget / HiringFactor / PayFactor / Stress, and
  writes through PlayerSpent / Authorise / EscrowContract. Time is whole game
  hours, as in market.h.

  */

#ifndef _included_reimagined_worldecon_h
#define _included_reimagined_worldecon_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "reimagined/market/market.h"

// Values are saved: append only.
enum RiEcoFlow {
    RI_ECO_SINK_BILL = 0,       // line plan bills
    RI_ECO_SINK_TRADE_FEE,      // broker fees
    RI_ECO_SINK_OTHER,          // any other spending routed through PlayerSpent
    RI_ECO_PAY_CONTRACT,        // contract payment from an employer
    RI_ECO_PAY_RANSOM,          // ransom paid by a victim
    RI_ECO_PAY_BUYBACK,         // stolen data sold back to its owner
    RI_ECO_PAY_OTHER,
    RI_ECO_FLOW_COUNT
};

enum RiEcoStress { RI_ECO_FLUSH = 0, RI_ECO_TIGHT, RI_ECO_CRUNCH };

enum RiEcoEventType {
    RI_ECOEV_NONE = 0,
    RI_ECOEV_CRUNCH,            // company, value = months of cash left
    RI_ECOEV_RECOVERED,         // company, value = months of cash
    RI_ECOEV_BUDGET_EXHAUSTED,  // company stopped posting contracts for the week
    RI_ECOEV_SECTOR_BOOM,       // sector, value = share of companies flush
    RI_ECOEV_SECTOR_SLUMP,      // sector, value = share of companies in a crunch
    RI_ECOEV_COUNT
};

struct RiEcoEvent
{
    int         type;
    std::string company;
    int         sector;
    double      value;
    int64_t     hour;
    RiEcoEvent () : type ( RI_ECOEV_NONE ), sector ( -1 ), value ( 0 ), hour ( 0 ) {}
};

struct RiEcoAccount
{
    std::string name;
    double      budget;         // credits it may still commit to new contracts this week
    int64_t     paidOut;        // credits it paid the player
    int64_t     receivedIn;     // credits the player's spending brought in
    int         stress;         // RiEcoStress
    int         contracts;      // contracts posted since the last refill
    RiEcoAccount () : budget ( 0 ), paidOut ( 0 ), receivedIn ( 0 ), stress ( RI_ECO_FLUSH ), contracts ( 0 ) {}
};

struct RiEcoTuning
{
    double burnPerSize;         // credits a month a company burns per point of Company::size
    double budgetPerSize;       // weekly contract budget per point of size at 12 months of cash
    double maxPayShare;         // one payout may take at most this share of the cash above the floor
    double floorMonths;         // a company never pays itself below this many months of cash
    double minPayShare;         // a payout is never cut below this share of what was asked (0 = may refuse)
    double tightMonths, crunchMonths;
    RiEcoTuning () : burnPerSize ( 16000 ), budgetPerSize ( 1500 ), maxPayShare ( 0.5 ), floorMonths ( 1.0 ),
                     minPayShare ( 0.0 ), tightMonths ( 5.0 ), crunchMonths ( 2.5 ) {}
};

struct RiEcoTotals
{
    int64_t flow [RI_ECO_FLOW_COUNT];
    int64_t refused;            // asked for but the company could not pay
    RiEcoTotals () { Clear (); }
    void Clear () { for ( int i = 0; i < RI_ECO_FLOW_COUNT; ++i ) flow [i] = 0; refused = 0; }
    int64_t PlayerOut () const  { return flow [RI_ECO_SINK_BILL] + flow [RI_ECO_SINK_TRADE_FEE] + flow [RI_ECO_SINK_OTHER]; }
    int64_t PlayerIn () const   { return flow [RI_ECO_PAY_CONTRACT] + flow [RI_ECO_PAY_RANSOM] + flow [RI_ECO_PAY_BUYBACK] + flow [RI_ECO_PAY_OTHER]; }
};

class RiWorldEcon
{
public:

    RiWorldEcon ();

    RiEcoTuning tuning;                 // not saved; survives Reset

    void Reset ();

    // Time: processes every hour after the last one up to 'hour' (weekly budget refill,
    // daily stress check). The market must already be advanced to 'hour'.
    void Tick ( RiMarket &market, int64_t hour, int maxHours = 24 * 30 );
    int64_t LastHour () const           { return lastHour; }

    // Writes (the player's side of the loop).
    // Money the player spent. 'company' may be NULL: it goes to the sector's companies by size.
    void PlayerSpent ( RiMarket &market, int flow, int credits, const char *company = NULL, int sector = -1 );
    // A company is about to pay the player 'wanted'. Returns what it will pay (0 .. wanted),
    // takes it out of its treasury and counts it. Unknown or protected companies pay in full.
    int  Authorise ( RiMarket &market, const char *company, int wanted, int flow );
    // The money was already paid by other code (a vanilla contract completing): take it out of the
    // treasury without a cap, and count it.
    void Record ( RiMarket &market, const char *company, int credits, int flow );
    // Same question without taking the money.
    int  CanPay ( const RiMarket &market, const char *company, int wanted ) const;
    // A contract worth 'credits' is posted: commits budget. Returns false if the budget is spent
    // (the caller may still post it; it is then flagged as an overdraft).
    bool EscrowContract ( const char *company, int credits );

    // Reads (what mission generation, rivals and the market ask).
    double MonthlyBurn ( const RiMktCompany &c ) const;
    double Cash ( const RiMktCompany &c ) const;             // credits, may be 0
    double ContractBudget ( const char *company ) const;
    double WeeklyBudgetCap ( const RiMktCompany &c ) const;
    double HiringFactor ( const RiMktCompany &c ) const;     // multiplies the market's hiring weight
    double PayFactor ( const RiMktCompany &c ) const;        // multiplies a contract's payment, 0.8 .. 1.15
    int    Stress ( const RiMktCompany &c ) const;           // RiEcoStress
    const RiEcoAccount *Account ( const char *company ) const;
    int    NumAccounts () const         { return (int) accounts.size (); }
    const RiEcoAccount &AccountAt ( int i ) const { return accounts [i]; }
    const RiEcoTotals &Totals () const  { return totals; }
    // Credits in all treasuries of listed companies, and how many are in each stress level.
    double TotalCash ( const RiMarket &market ) const;
    void   StressCounts ( const RiMarket &market, int counts [3] ) const;

    void PollEvents ( std::vector<RiEcoEvent> &out );        // returns and clears

    void Save ( FILE *file ) const;
    bool Load ( FILE *file, int version );

private:

    RiEcoAccount *Find ( const char *name );
    RiEcoAccount &Ensure ( const char *name );
    void Emit ( int type, const char *company, int sector, double value, int64_t hour );
    void WeeklyRefill ( RiMarket &market, int64_t hour );
    void DailyCheck ( RiMarket &market, int64_t hour );

    std::vector<RiEcoAccount> accounts;
    std::vector<RiEcoEvent>   events;
    RiEcoTotals totals;
    int64_t     lastHour;
    int         sectorMood [RI_SECTOR_COUNT];        // -1 slump, 0, +1 boom (to report changes only)
};

RiWorldEcon &RiWorldEconGet ();

// Hiring hook for RiMarket::hiringHook.
double RiWorldEconHiringHook ( const RiMktCompany &c );

#endif
