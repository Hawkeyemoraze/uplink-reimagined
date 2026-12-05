/*

  ReImagined: player trading on the living market and the FCC investigation
  database. Design: docs/reimagined/TRADING.md and TRADING2.md.

  Rules only: no engine dependencies. Money, mail, news, heat and the save
  extension live in trading_game.cpp. Values in saved enums are append-only.

*/

#ifndef _included_reimagined_trading_h
#define _included_reimagined_trading_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "reimagined/market/market.h"

enum RiTradeKind { RI_TRADE_SHARE = 0, RI_TRADE_CALL = 1, RI_TRADE_PUT = 2, RI_TRADE_SHORT = 3 };

enum RiTradeResult {
    RI_TRADE_OK = 0,
    RI_TRADE_NOT_TRADING,
    RI_TRADE_BAD_ORDER,
    RI_TRADE_NO_CASH,
    RI_TRADE_OVER_LIMIT,
    RI_TRADE_TOO_MANY,
    RI_TRADE_BANNED,
    RI_TRADE_NOT_FOUND,
    RI_TRADE_NO_MARGIN
};

enum RiRegStage { RI_REG_REVIEW = 0, RI_REG_NO_FINDING, RI_REG_FINDING, RI_REG_DELETED };
enum RiTamperAction { RI_TAMPER_DELAY = 0, RI_TAMPER_PROFIT, RI_TAMPER_TAINT, RI_TAMPER_DELETE, RI_TAMPER_INFLATE };
enum RiOrderKind { RI_ORDER_BUY = 0, RI_ORDER_SELL, RI_ORDER_STOP, RI_ORDER_OPTION_TARGET };

#define RI_TRADE_NUM_STRIKES    5
#define RI_TRADE_NUM_EXPIRIES   4
#define RI_TRADE_INDEX          "@UPLX"

struct RiTradeTuning
{
    double volScale, horizonPower, volMarkup, crashPerDay, crashDrop, spread, minPremiumPct;
    int strikePct [RI_TRADE_NUM_STRIKES];
    int expiryDays [RI_TRADE_NUM_EXPIRIES];
    double limitBase, limitPerRating;
    int maxOptions;

    int smallProfit;
    double baseChance, sizeChance, sizeFull, priorChance;
    double fineShare, finePerPrior, fineMax;
    int banAtPriors, banDays, priorDecayDays;
    double gainerWeight;
    int afterHours, reviewMinHours, reviewMaxHours;

    // Trading 2. All probabilities are per action, before difficulty scaling.
    double brokerFee;               // share/notional fee, 0.005 = 0.5%
    double impactThreshold;         // order / estimated daily volume before impact starts
    double impactCoefficient;       // square-root impact multiplier
    double impactMax;
    double impactSuspicion;         // company heat for a very large sell
    int shortFeePerDay;             // credits per 100 shares per day
    double shortMargin;             // margin as a fraction of opening notional
    double auditBase;               // base chance a tamper is detected
    double auditPerTamper;
    double auditEvasion;            // reduction per point of the existing evasion stat
    double deleteAuditChance;       // extra audit roll when a deleted file is missed
    int delayHours;
    double fabricatedChance;        // taint of an unsupported fabricated case
    double alertMovePct;
    int npcCaseChance;              // percent chance of a case from a suspicious NPC event
    int previewAccuracy;            // percent of earnings previews that are right
    int previewRarity;              // percent mission reward chance
    int tamperEditCost, tamperDeleteCost, fabricationCost;

    RiTradeTuning ();
};

struct RiOptionPos
{
    int id;
    std::string company;            // company name or @UPLX
    int kind;
    double strike;
    int qty;
    int64_t openHour, expiryHour;
    int premium;
    double notional, taint;
    bool itmAlert, expiryAlert;

    RiOptionPos () : id ( 0 ), kind ( RI_TRADE_CALL ), strike ( 0 ), qty ( 0 ), openHour ( 0 ), expiryHour ( 0 ),
                     premium ( 0 ), notional ( 0 ), taint ( 0 ), itmAlert ( false ), expiryAlert ( false ) {}
};

struct RiShareLot
{
    std::string company;
    int qty;
    double price;
    int64_t openHour;
    double taint;
    RiShareLot () : qty ( 0 ), price ( 0 ), openHour ( 0 ), taint ( 0 ) {}
};

struct RiShortPos
{
    int id;
    std::string company;
    int qty;
    double entry;
    int64_t openHour;
    int margin;
    int fees;
    int lastFeeDay;
    double taint;
    RiShortPos () : id ( 0 ), qty ( 0 ), entry ( 0 ), openHour ( 0 ), margin ( 0 ), fees ( 0 ), lastFeeDay ( 0 ), taint ( 0 ) {}
};

struct RiRegCase
{
    int id;
    std::string subject;            // PLAYER, rival handle or executive name
    std::string company;
    int kind;
    int profit;
    double taint;
    int64_t reviewHour;
    bool npc, fabricated;
    int stage, tampers;
    int64_t deletedHour;

    RiRegCase () : id ( 0 ), kind ( RI_TRADE_SHARE ), profit ( 0 ), taint ( 0 ), reviewHour ( 0 ),
                   npc ( false ), fabricated ( false ), stage ( RI_REG_REVIEW ), tampers ( 0 ), deletedHour ( 0 ) {}
};

struct RiTradeShock
{
    std::string victim;
    std::vector<std::string> gainers;
    int64_t hour;
    RiTradeShock () : hour ( 0 ) {}
};

struct RiSettlement
{
    RiOptionPos pos;
    int payout, profit;
    bool expired, opensCase;
    RiSettlement () : payout ( 0 ), profit ( 0 ), expired ( false ), opensCase ( false ) {}
};

struct RiShortSettlement
{
    RiShortPos pos;
    int payout;                     // margin returned + trading P/L - borrow fees
    int profit;
    bool forced, opensCase;
    RiShortSettlement () : payout ( 0 ), profit ( 0 ), forced ( false ), opensCase ( false ) {}
};

struct RiRegVerdict
{
    RiRegCase file;
    bool flagged;
    int fine, fedHeat, priors;
    bool banned;
    RiRegVerdict () : flagged ( false ), fine ( 0 ), fedHeat ( 0 ), priors ( 0 ), banned ( false ) {}
};

struct RiTamperResult
{
    bool detected, noticedMissing;
    int caseId;                     // new maximum-taint player case, if any
    RiTamperResult () : detected ( false ), noticedMissing ( false ), caseId ( 0 ) {}
};

struct RiWatchItem
{
    std::string company;
    int lastMoveDay;
    RiWatchItem () : lastMoveDay ( -1 ) {}
};

struct RiStandingOrder
{
    int id, kind, qty, optionId;
    std::string company;
    double target;
    RiStandingOrder () : id ( 0 ), kind ( RI_ORDER_BUY ), qty ( 0 ), optionId ( 0 ), target ( 0 ) {}
};

struct RiEarningsPreview
{
    std::string company;
    int direction;                  // +1 beat, -1 miss
    int64_t earningsDay;
    bool truthful;
    RiEarningsPreview () : direction ( 1 ), earningsDay ( 0 ), truthful ( false ) {}
};

struct RiPnlPoint
{
    int64_t hour, realised;
    RiPnlPoint () : hour ( 0 ), realised ( 0 ) {}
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

    static double OptionValue ( int kind, double spot, double strike, double sigmaT );
    static double Intrinsic ( int kind, double spot, double strike );
    static double ImpactPrice ( double spot, int qty, double dailyVolume, bool buy,
                                double threshold, double coefficient, double maximum );
    double ImpactPrice ( const RiMktCompany &c, int qty, bool buy ) const;

    double SigmaT ( const RiMktCompany &c, double hours ) const;
    double Model ( const RiMktCompany &c, int kind, double strike, double hours ) const;
    double Ask ( const RiMktCompany &c, int kind, double strike, double hours ) const;
    double Bid ( const RiMktCompany &c, int kind, double strike, double hours ) const;
    double StrikeFor ( const RiMktCompany &c, int slot ) const;
    bool Underlying ( const RiMarket &market, const char *name, RiMktCompany &synthetic ) const;
    double ProspectiveTaint ( const char *company, bool bullish, int64_t hour ) const { return TaintAtOpen ( company, bullish, hour ); }

    double NotionalLimit ( int ratingLevel ) const;
    double NotionalUsed ( const char *company ) const;
    int PremiumFor ( const RiMktCompany &c, int kind, double strike, int days, int qty ) const;
    int CheckOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                      int64_t hour, int cash, int ratingLevel, int *cost = NULL ) const;
    int BuyOption ( const RiMktCompany &c, int kind, double strike, int days, int qty,
                    int64_t hour, int cash, int ratingLevel, int *cost, int *id = NULL );
    int CloseOption ( int id, RiMarket &market, int64_t hour, RiSettlement *out );
    int OptionWorth ( const RiOptionPos &pos, const RiMarket &market, int64_t hour ) const;
    void Expire ( RiMarket &market, int64_t hour, std::vector<RiSettlement> &out );
    int NumOptions () const { return (int) options.size (); }
    const RiOptionPos *GetOption ( int index ) const;
    RiOptionPos *FindOption ( int id );
    const RiOptionPos *FindOption ( int id ) const;

    bool OnShareTrade ( const char *company, int qty, double price, int64_t hour, RiMarket &market );
    int  LotShares ( const char *company ) const;
    int  NumLots () const { return (int) lots.size (); }                                       // ReImagined (P7): cost basis for the sell-at-loss confirm
    const RiShareLot *GetLot ( int i ) const { return i >= 0 && i < (int) lots.size () ? &lots [i] : NULL; }
    int LotShares ( const char *company ) const;

    int OpenShort ( const RiMktCompany &c, int qty, int64_t hour, int cash, int *margin, int *id = NULL );
    int CoverShort ( int id, RiMarket &market, int64_t hour, bool forced, RiShortSettlement *out );
    void UpdateShorts ( RiMarket &market, int64_t hour, std::vector<RiShortSettlement> &out );
    int NumShorts () const { return (int) shorts.size (); }
    const RiShortPos *GetShort ( int index ) const;

    void OnPlayerShock ( const char *victim, const std::vector<std::string> &gainers, int64_t hour );
    void OnPlayerPump ( const char *company, int64_t hour );
    void OnNpcShock ( const char *company, const char *subject, int profit, int64_t hour, RiMarket &market );
    void EnsureNpcCaseload ( RiMarket &market, int64_t hour );
    void Review ( RiMarket &market, int64_t hour, double knob, std::vector<RiRegVerdict> &out );
    int TamperCase ( int id, int action, int amount, int64_t hour, double evasion,
                     RiMarket &market, double knob, RiTamperResult &result );
    int FabricateCase ( const char *subject, const char *company, int profit, bool plausible,
                        int64_t hour, double evasion, RiMarket &market, double knob, RiTamperResult &result );
    void GrantBurnerEdit () { ++burnerEdits; }
    int BurnerEdits () const { return burnerEdits; }

    bool Banned ( int64_t hour ) const { return hour < bannedUntil; }
    int64_t BannedUntil () const { return bannedUntil; }
    int Priors () const { return priors; }
    int NumCases () const;             // active player cases (legacy view)
    const RiRegCase *GetCase ( int index ) const;
    int NumDatabaseCases () const { return (int) cases.size (); }
    const RiRegCase *GetDatabaseCase ( int index ) const;
    RiRegCase *FindDatabaseCase ( int id );
    const RiRegCase *FindDatabaseCase ( int id ) const;
    double FlagChance ( double taint, int profit, double companyHeat, double knob ) const;

    bool SetWatched ( const char *company, bool watched );
    bool IsWatched ( const char *company ) const;
    int NumWatched () const { return (int) watch.size (); }
    const RiWatchItem *GetWatched ( int index ) const;
    void CheckAlerts ( RiMarket &market, int64_t hour, std::vector<std::string> &alerts );

    int AddOrder ( int kind, const char *company, int qty, double target, int optionId = 0 );
    bool RemoveOrder ( int id );
    int NumOrders () const { return (int) orders.size (); }
    const RiStandingOrder *GetOrder ( int index ) const;
    void TriggeredOrders ( const RiMarket &market, int64_t hour, std::vector<int> &out ) const;

    int AddPreview ( const char *company, int direction, int64_t earningsDay, bool truthful );
    int NumPreviews () const { return (int) previews.size (); }
    const RiEarningsPreview *GetPreview ( int index ) const;

    int64_t RealisedProfit () const { return realised; }
    int64_t FlaggedProfit () const { return flaggedTotal; }
    int64_t FinesPaid () const { return finesTotal; }
    void AddFinePaid ( int fine ) { finesTotal += fine; }
    int ClosedTrades () const { return closedTrades; }
    int WinningTrades () const { return winningTrades; }
    int ReviewedCases () const { return reviewedCases; }
    int NumPnlPoints () const { return (int) pnl.size (); }
    const RiPnlPoint *GetPnlPoint ( int index ) const;
    void SnapshotPnl ( int64_t hour );

    void Save ( FILE *file ) const;
    bool Load ( FILE *file, int version );

private:
    double TaintForAge ( int64_t age ) const;
    double TaintAtOpen ( const char *company, bool bullish, int64_t hour ) const;
    bool Realise ( const char *company, int kind, int profit, double taint, int64_t hour, RiMarket &market );
    int OpenCase ( const char *subject, const char *company, int kind, int profit, double taint,
                   bool npc, bool fabricated, int64_t hour, RiMarket &market );
    void Forget ( int64_t hour );
    void RecordClose ( int profit, int64_t hour );

    std::vector<RiOptionPos> options;
    std::vector<RiShareLot> lots;
    std::vector<RiShortPos> shorts;
    std::vector<RiRegCase> cases;
    std::vector<RiTradeShock> shocks;
    std::vector<RiWatchItem> watch;
    std::vector<RiStandingOrder> orders;
    std::vector<RiEarningsPreview> previews;
    std::vector<RiPnlPoint> pnl;

    int nextId, nextCaseId, nextOrderId;
    int priors, burnerEdits;
    int64_t lastFindingHour, bannedUntil;
    int64_t realised, flaggedTotal, finesTotal;
    int closedTrades, winningTrades, reviewedCases;
};

RiTrading &RiTradingGet ();

#endif
