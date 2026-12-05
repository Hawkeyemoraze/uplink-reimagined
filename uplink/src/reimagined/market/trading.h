/*

  ReImagined: player trading on the living market (shares, calls, puts) and the
  regulator that watches it. Design: docs/reimagined/TRADING.md

  This file is the rules only: option pricing, the option book, share lots,
  taint (which positions line up with the player's own hacks) and the
  regulator's review. Like market.h it has no dependency on the game, so
  tests/reimagined/test_trading.cpp can run it for simulated years. Money,
  mails, heat and the save block are in trading_game.cpp.

  Shares themselves stay in the vanilla Player::shares table; this book only
  remembers when each lot was bought, so the regulator can compare dates.

  */

#ifndef _included_reimagined_trading_h
#define _included_reimagined_trading_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "reimagined/market/market.h"


// Values are saved: append only.
enum RiTradeKind { RI_TRADE_SHARE = 0, RI_TRADE_CALL = 1, RI_TRADE_PUT = 2 };

enum RiTradeResult {
    RI_TRADE_OK = 0,
    RI_TRADE_NOT_TRADING,           // suspended, delisted or unknown company
    RI_TRADE_BAD_ORDER,             // kind, strike, expiry or quantity out of range
    RI_TRADE_NO_CASH,
    RI_TRADE_OVER_LIMIT,            // exposure limit for this company reached
    RI_TRADE_TOO_MANY,              // too many open option positions
    RI_TRADE_BANNED,                // the regulator has suspended the account
    RI_TRADE_NOT_FOUND
};

#define RI_TRADE_NUM_STRIKES    5
#define RI_TRADE_NUM_EXPIRIES   4


// data/market/*.json, object "trading" (read by trading_game.cpp).
struct RiTradeTuning
{
    // Option pricing. The standard deviation of the log return over D days is
    //   volMarkup x volScale x baseVol x volMult x sqrt(24) x D^horizonPower
    // (measured against the simulation, see TRADING.md).
    double volScale;                // the company's own noise is only part of its hourly move
    double horizonPower;            // below 0.5: prices revert toward fair value
    double volMarkup;               // the desk's edge
    double crashPerDay;             // puts: chance per day that someone wrecks the company ...
    double crashDrop;               // ... and how far the price then falls
    double spread;                  // selling back before expiry pays the quote less this share
    double minPremiumPct;           // floor for a premium, as a share of the share price

    int    strikePct [RI_TRADE_NUM_STRIKES];        // strikes offered, % from the current price
    int    expiryDays [RI_TRADE_NUM_EXPIRIES];      // expiries offered

    // Exposure limits: shares x price at purchase, summed over the open options on one company.
    double limitBase;               // at Uplink rating 0
    double limitPerRating;          // more per rating level
    int    maxOptions;              // open option positions in all

    // Regulator.
    int    smallProfit;             // tainted gains below this are not worth a file
    double baseChance;              // chance to flag a fully tainted gain of no size
    double sizeChance;              // added in proportion to the gain, full at sizeFull
    double sizeFull;
    double priorChance;             // each earlier finding raises the chance by this share
    double fineShare;               // fine as a share of the gain
    double finePerPrior;
    double fineMax;
    int    banAtPriors;             // this many findings on file suspend the account
    int    banDays;
    int    priorDecayDays;          // one finding is forgotten per this many clean days
    double gainerWeight;            // taint for bets on a company that gained from the hack
    int    afterHours;              // trades this soon after the hack are tainted too
    int    reviewMinHours;
    int    reviewMaxHours;

    RiTradeTuning ();
};


struct RiOptionPos
{
    int         id;
    std::string company;
    int         kind;               // RI_TRADE_CALL / RI_TRADE_PUT
    double      strike;
    int         qty;                // shares under option
    int64_t     openHour;
    int64_t     expiryHour;
    int         premium;            // credits paid in all
    double      notional;           // qty x share price at purchase
    double      taint;              // 0 clean .. 1 opened right before the player's own hack

    RiOptionPos () : id ( 0 ), kind ( RI_TRADE_CALL ), strike ( 0 ), qty ( 0 ), openHour ( 0 ), expiryHour ( 0 ),
                     premium ( 0 ), notional ( 0 ), taint ( 0 ) {}
};

struct RiShareLot
{
    std::string company;
    int         qty;
    double      price;              // paid per share
    int64_t     openHour;
    double      taint;

    RiShareLot () : qty ( 0 ), price ( 0 ), openHour ( 0 ), taint ( 0 ) {}
};

// A gain the regulator is looking at.
struct RiRegCase
{
    std::string company;
    int         kind;               // RiTradeKind of the position that made it
    int         profit;
    double      taint;
    int64_t     reviewHour;

    RiRegCase () : kind ( RI_TRADE_SHARE ), profit ( 0 ), taint ( 0 ), reviewHour ( 0 ) {}
};

// A hack by the player that moved prices (kept for a few days).
struct RiTradeShock
{
    std::string victim;
    std::vector<std::string> gainers;
    int64_t     hour;

    RiTradeShock () : hour ( 0 ) {}
};

// What happened to an option that left the book.
struct RiSettlement
{
    RiOptionPos pos;
    int         payout;             // credits to pay the player
    int         profit;             // payout - premium
    bool        expired;            // false: sold back early
    bool        opensCase;          // the regulator opened a file on it

    RiSettlement () : payout ( 0 ), profit ( 0 ), expired ( false ), opensCase ( false ) {}
};

// The regulator's decision on one case.
struct RiRegVerdict
{
    RiRegCase   file;
    bool        flagged;
    int         fine;               // before the difficulty knob
    int         fedHeat;
    int         priors;             // findings on file after this one
    bool        banned;             // this finding suspended the account

    RiRegVerdict () : flagged ( false ), fine ( 0 ), fedHeat ( 0 ), priors ( 0 ), banned ( false ) {}
};


class RiTrading
{

public:

    RiTrading ();

    RiTradeTuning tuning;           // not saved; survives Reset

    // ReImagined (Batch 4): extra regulator risk per company (1 = none), e.g. trades in the player's
    // own front company (economy/econ_fronts.cpp). Multiplies the chance of a finding. Not saved;
    // survives Reset; may be NULL.
    double (*riskFn) ( const char *company );

    void Reset ();

    // --- Option pricing (credits per share) -----------------------------------

    // Black-Scholes with no interest: sigmaT is the standard deviation of the
    // log return to expiry. At sigmaT 0 this is the intrinsic value.
    static double OptionValue ( int kind, double spot, double strike, double sigmaT );
    static double Intrinsic   ( int kind, double spot, double strike );

    double SigmaT ( const RiMktCompany &c, double hours ) const;
    double Model ( const RiMktCompany &c, int kind, double strike, double hours ) const;  // mid value
    double Ask ( const RiMktCompany &c, int kind, double strike, double hours ) const;   // to buy
    double Bid ( const RiMktCompany &c, int kind, double strike, double hours ) const;   // to sell back

    // The strike for menu slot 0 .. RI_TRADE_NUM_STRIKES-1, rounded to a whole credit.
    double StrikeFor ( const RiMktCompany &c, int slot ) const;

    // --- Options ----------------------------------------------------------------

    double NotionalLimit ( int ratingLevel ) const;
    double NotionalUsed ( const char *company ) const;

    // Total premium for an order, or 0 when the order is not valid.
    int  PremiumFor ( const RiMktCompany &c, int kind, double strike, int days, int qty ) const;

    // Checks an order without placing it.
    int  CheckOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                       int64_t hour, int cash, int ratingLevel, int *cost = NULL ) const;
    // Places it. The caller takes *cost from the player.
    int  BuyOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                     int64_t hour, int cash, int ratingLevel, int *cost, int *id = NULL );

    // Sells a position back at the bid. The caller pays out.payout.
    int  CloseOption ( int id, RiMarket &market, int64_t hour, RiSettlement *out );

    // What selling back would pay now (0 when it cannot be sold).
    int  OptionWorth ( const RiOptionPos &pos, const RiMarket &market, int64_t hour ) const;

    // Settles everything that has reached expiry. Options on a suspended
    // company wait until it trades again or is liquidated.
    void Expire ( RiMarket &market, int64_t hour, std::vector<RiSettlement> &out );

    int                NumOptions () const      { return (int) options.size (); }
    const RiOptionPos *GetOption ( int index ) const;
    const RiOptionPos *FindOption ( int id ) const;

    // --- Shares -------------------------------------------------------------------

    // Every change to the player's vanilla holding: qty > 0 bought, < 0 sold.
    // Returns true if a sale opened a regulator case.
    bool OnShareTrade ( const char *company, int qty, double price, int64_t hour, RiMarket &market );
    int  LotShares ( const char *company ) const;
    int  NumLots () const { return (int) lots.size (); }                                       // ReImagined (P7): cost basis for the sell-at-loss confirm
    const RiShareLot *GetLot ( int i ) const { return i >= 0 && i < (int) lots.size () ? &lots [i] : NULL; }

    // --- Regulator ----------------------------------------------------------------

    // The player hit 'victim'. Puts on it, and calls and shares in the companies
    // that gain from it, are now tainted according to how recently they were opened.
    void OnPlayerShock ( const char *victim, const std::vector<std::string> &gainers, int64_t hour );

    // Decides the cases that are due. knob scales the chance (difficulty).
    void Review ( RiMarket &market, int64_t hour, double knob, std::vector<RiRegVerdict> &out );

    bool    Banned ( int64_t hour ) const       { return hour < bannedUntil; }
    int64_t BannedUntil () const                { return bannedUntil; }
    int     Priors () const                     { return priors; }
    int     NumCases () const                   { return (int) cases.size (); }
    const RiRegCase *GetCase ( int index ) const;

    // The chance a case with these numbers is flagged (shown nowhere; for tests and tuning).
    double FlagChance ( double taint, int profit, double companyHeat, double knob ) const;

    // --- Totals (for the screen) ---------------------------------------------------

    int64_t RealisedProfit () const             { return realised; }       // options and shares, all time
    int64_t FlaggedProfit () const              { return flaggedTotal; }
    int64_t FinesPaid () const                  { return finesTotal; }
    void    AddFinePaid ( int fine )            { finesTotal += fine; }

    void Save ( FILE *file ) const;
    bool Load ( FILE *file, int version );

private:

    double TaintForAge ( int64_t age ) const;
    double TaintAtOpen ( const char *company, bool bullish, int64_t hour ) const;
    bool   Realise ( const char *company, int kind, int profit, double taint, int64_t hour, RiMarket &market );
    void   Forget ( int64_t hour );

    std::vector<RiOptionPos>  options;
    std::vector<RiShareLot>   lots;
    std::vector<RiRegCase>    cases;
    std::vector<RiTradeShock> shocks;

    int     nextId;
    int     priors;
    int64_t lastFindingHour;
    int64_t bannedUntil;
    int64_t realised;
    int64_t flaggedTotal;
    int64_t finesTotal;

};


// The game's trading book.
RiTrading &RiTradingGet ();


#endif
