// ReImagined (C7 extortion): rules for the five-stage ransom case (recon, exfiltration,
// encryption, negotiation, leaks). Pure arithmetic, no engine dependencies, unit tested in
// tests/reimagined/test_extortion.cpp (ri_c7x_tests).
// Design: docs/reimagined/design/C7_EXTORTION.md. Tuning: data/c7/extortion.json.
//
// Profiles from before this feature keep the old lock-and-wait case (c7rules.h); new profiles
// use these rules. Every random choice comes from the case's own seed, so a loaded game plays
// the same way and the tests are deterministic. All numbers are game credits, hours and odds.

#ifndef _included_extortion_h
#define _included_extortion_h

#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

class RiJson;

// ---- what the company holds and what was taken ----------------------------------------

#define RI_DATA_CUSTOMERS   0       // customer records
#define RI_DATA_SECRETS     1       // trade secrets, designs, formulae
#define RI_DATA_FINANCIALS  2
#define RI_DATA_EXECMAIL    3       // executive mail
#define RI_DATA_RESEARCH    4
#define RI_DATA_KINDS       5

#define RI_BACKUP_UNKNOWN  -1       // recon has not found out yet (only the player's view)
#define RI_BACKUP_NONE      0
#define RI_BACKUP_STALE     1
#define RI_BACKUP_NIGHTLY   2
#define RI_BACKUP_OFFSITE   3

#define RI_INSURE_UNKNOWN  -1
#define RI_INSURE_NONE      0
#define RI_INSURE_CAPPED    1
#define RI_INSURE_GENEROUS  2

#define RI_LOCK_FILESERVER  0       // file server or public access server
#define RI_LOCK_MAINFRAME   1
#define RI_LOCK_INTERNAL    2       // internal services machine

// ---- tuning -----------------------------------------------------------------------------

struct RiExtTuning
{
    int    reserveBase;             // credits for a size-20 company, valuation 1.0, at V1
    float  tierMult [3];
    float  lockWeight, leakWeight;  // reserve = base x ... x (lockWeight x lock + leakWeight x leverage x sensitivity)
    float  sensitivity [RI_DATA_KINDS];
    float  insuranceMult [3];
    float  machineMult [3];         // pay pressure by locked machine type
    float  machineHeat [3];         // heat multiplier by machine type
    int    demandMin, demandCap;
    int    demandCapHigh [3];       // by tool version, only with high leverage
    float  highLeverage;            // leverage that unlocks demandCapHigh
    float  restoreRate;             // % per game hour, x (1 + 0.15 x security level) x 1.25 for large companies
    float  tierResist [3];          // divides the restore rate, by tool version
    float  backupRestore [4];       // restore multiplier by backup quality
    float  wipedBackups [3];        // restore multiplier when the player wiped the backups, by tool version
    float  partialLock;             // restore multiplier when the player disconnected mid-encryption
    float  irRestore;               // restore multiplier once an incident-response team arrives
    float  irChanceSmall, irChanceLarge;    // per case, size below / at or above 30
    int    irHoursMin, irHoursMax;
    float  fedsChance, fedsChanceLeaked;    // per case at open / when a leak threat goes out
    float  fedsReserve;             // reserve multiplier once the feds are involved
    float  markedChance;            // chance a feds-arranged payment is marked
    float  refuseBase [3];          // chance the company refuses to talk at all, by tool version
    float  refuseLeverageCut;       // ... x (1 - this x leverage): stolen data brings them to the table
    float  refuseExpandingAdd;      // ... + this for Expanding companies
    float  threatReengage;          // chance a company that refused answers a public leak threat
    float  refuseAtProgress;        // a company with little to fear refuses once restore passes this
    float  refuseLeverage;          // ... unless leverage is at least this
    int    roundHours;
    int    deadlineChoices [3];
    float  openMin, openMax;        // company's first offer, share of reserve
    float  concede;                 // share of the gap closed each round
    float  concedeDeadline;         // extra concession at the deadline (linear in time)
    float  meetAt;                  // the company pays the demand once its offer reaches this share of it
    float  concedeAfterLower;       // concession multiplier the round after the player lowers
    float  lowerStep, raiseStep;
    float  raiseMinLeverage;
    float  raiseWalkBonus;
    float  walkOverReserve;         // demand above this x reserve risks a walk-away each round
    float  walkChance;
    float  proofReserve;            // reserve multiplier after a proof file
    float  threatReserve;           // reserve multiplier in the last round after a public threat
    int    threatHours;
    int    payDelayMin, payDelayMax, payDelayInsurer;
    float  suggestOver;             // suggested opening demand, x the estimated reserve
    float  saleExchange, saleRival; // leak sale price, x base x size x valuation x tier x leverage x sensitivity
    float  leakShockMin, leakShockMax;
    int    credStart, credPaid, credBetray;
    float  credPer10;               // reserve change per 10 points from the start value
    float  transferAlarmPerGq;      // chance per Gq copied from a monitored system, at security 3
    float  encryptSecondsMin, encryptSecondsMax;    // starter rig, small to large machine
    float  encryptTierSpeed [3];
    float  encryptMinSeconds;
    float  wipeSeconds;
    int    fileCountMin, fileCountMax;      // valuable files placed on a company machine (new profiles)
    int    fileSizeMin, fileSizeMax;        // Gq each
    int    fileValueMin, fileValueMax;      // value points each
    int    backupOdds [4];                  // % of companies: none, stale, nightly, offsite
    int    insuranceOdds [3];               // % of companies: none, capped, generous
    float  alarmTraceSpeed;                 // trace speed multiplier after a transfer alarm
    int    npcDailyChance;                  // per mille a day that an NPC gang locks a company
    int    npcMinDays, npcMax;              // days between attacks, attacks at once
    int    npcHoursMin, npcHoursMax;        // how long an NPC attack lasts
    float  npcPaidChance;                   // chance the victim pays when nobody helps
    float  irOwnChance;                     // chance the victim of the player's attack hires a freelance responder
    int    irFeeBase, irFeePerSize;         // incident-response contract fee
    int    bountyHeat;                      // corp heat at which a traced or leaked-on company posts a bounty
    int    markedDailyHeat;                 // feds heat a day while marked money is unlaundered
    float  markedLeadMult;                  // multiplies the tumbler lead chance while marked money is in the mix
    int    heatLock, heatExfil, heatLeakCorp, heatLeakFeds, heatWipe, heatFeds, heatSaleExchange, heatSaleRival;

    RiExtTuning ();
};

RiExtTuning &RiExtTune ();
void RiExtTuneReset ();
// Merges the "extortion" section of one data file. Unknown keys are ignored; bad values keep the
// previous value and add a warning.
void RiExtTuneMerge ( const RiJson &root, const std::string &source, std::vector<std::string> &warnings );

// ---- stage 2: exfiltration --------------------------------------------------------------

struct RiExtFile
{
    std::string name;
    int         kind;           // RI_DATA_*
    int         value;          // relative value points
    int         sizeGq;
};

// Leverage 0..1 = value taken / valuable data on the machine.
float RiExtLeverage     ( int valueTaken, int valueTotal );
// Value-weighted sensitivity of what was taken (1.0 when nothing was).
float RiExtSensitivity  ( const std::vector<RiExtFile> &taken );
// Per mille chance that copying one more Gq from a monitored system is noticed.
// flood: a botnet flood is running on the target (halves it).
int   RiExtTransferAlarm ( int security, bool monitored, bool flood );

// ---- stage 3: encryption ------------------------------------------------------------------

// Game seconds on the starter rig; the task manager speeds it up like any other tool.
// machineSize: 0 small .. 2 large (by the company's size).
float RiExtEncryptSeconds ( int machineSize, int tier );

// ---- the case -----------------------------------------------------------------------------

#define RI_EXT_OPEN         0
#define RI_EXT_PAID         1       // a deal was struck, payment pending or landed
#define RI_EXT_RESTORED     2
#define RI_EXT_REFUSED      3       // the company refused or walked away
#define RI_EXT_WALKED       4       // the player walked away
#define RI_EXT_EXPIRED      5       // deadline passed with no deal

#define RI_MOVE_HOLD        0
#define RI_MOVE_LOWER       1
#define RI_MOVE_RAISE       2
#define RI_MOVE_PROOF       3
#define RI_MOVE_ACCEPT      4
#define RI_MOVE_EXTEND      5
#define RI_MOVE_WALK        6
#define RI_MOVE_THREATEN    7       // after a refusal: public threat, one last round

#define RI_MOVE_OK          0
#define RI_MOVE_NOT_ALLOWED 1

struct RiExtCaseSetup           // what the engine knows when the lock lands
{
    std::string ip, company, machine;
    int    tier;                // 1..3
    int    companySize;         // vanilla Company::size
    int    security;            // highest security level on the machine, 0..5
    float  valuation;           // C8 valuation factor, 0.6..2.0
    int    payMod;              // % from the company's lifestyle (100 = normal, 0 = never pays)
    int    lockType;            // RI_LOCK_*
    int    backups;             // RI_BACKUP_* (the truth)
    int    insurance;           // RI_INSURE_* (the truth)
    int    retainer;            // incident-response retainer: 1 yes, 0 no, -1 roll by company size
    bool   partialLock;
    bool   wipedBackups;
    bool   expanding;           // lifestyle Expanding: may refuse outright
    int    valueTotal;          // valuable data on the machine
    std::vector<RiExtFile> taken;
    int    deadlineHours;       // one of deadlineChoices
    float  payKnob;             // C6 payment knob x NG+
    int    credibility;         // the player's current credibility
    uint32_t seed;

    RiExtCaseSetup ();
};

struct RiExtCase
{
    std::string ip, company, machine;
    int    tier, companySize, security, payMod, lockType, backups, insurance;
    float  valuation, payKnob;
    bool   partialLock, wipedBackups;
    int    valueTotal, valueTaken;
    float  leverage, sensitivity;
    std::vector<std::string> takenFiles;

    int    state;               // RI_EXT_*
    int    hours, deadline;
    float  progress;            // restore, 0..100
    float  restoreStep;         // % per hour before the IR team
    int    demand, offer;       // player's ask, company's offer (0 before the first round)
    int    rounds;
    bool   extended, proofSent, lowered, threatened, leaked, sold;
    int    walkBonus;           // per mille added to the next walk-away check
    int    irHour;              // hour the IR team arrives, -1 never
    bool   irArrived;
    bool   feds, marked, refuseAtOpen;
    int    credAtOpen;
    int    paid;                // credits agreed, 0 if none
    int    payHour;             // hour the money lands
    bool   payLanded;
    bool   settled;             // the engine has applied the outcome (money, news, system back up)
    uint32_t rng;

    RiExtCase ();
};

// Opens a case. Rolls IR team, feds, open refusal and the first offer from the seed.
RiExtCase RiExtOpen ( const RiExtCaseSetup &s );

// Most the company will pay right now (credits, before the demand cap).
int   RiExtReserve      ( const RiExtCase &c );
int   RiExtDemandCap    ( const RiExtCase &c );
// What the tool suggests as the opening demand, from what recon shows (unknown = average).
int   RiExtSuggestDemand ( const RiExtCaseSetup &s, int knownBackups, int knownInsurance );
// Expected payout band shown on the case file (credits), from what recon shows.
void  RiExtEstimateBand ( const RiExtCaseSetup &s, int knownBackups, int knownInsurance, int *lo, int *hi );

// The backup wipe, done after the lock while still connected. False if this version cannot wipe,
// there is nothing to wipe or it was done already.
bool  RiExtCanWipe      ( const RiExtCase &c );
bool  RiExtApplyWipe    ( RiExtCase &c );

// The player's move for this round. Returns RI_MOVE_OK or RI_MOVE_NOT_ALLOWED.
int   RiExtMove         ( RiExtCase &c, int move );
// Advances one game hour: restore, IR arrival, a negotiation round every roundHours, deadline,
// payment landing. Returns the case state.
int   RiExtHour         ( RiExtCase &c );
// True while the case still needs hourly steps (open, or paid with money still to land).
bool  RiExtActive       ( const RiExtCase &c );

// ---- stage 5: leaks -------------------------------------------------------------------------

int   RiExtSalePrice    ( const RiExtCase &c, bool rival );
float RiExtLeakShock    ( const RiExtCase &c );     // B5 shock severity of a published leak
bool  RiExtCanLeak      ( const RiExtCase &c );     // data taken and not already leaked or sold

// ---- credibility ----------------------------------------------------------------------------

int   RiExtCredibility  ();
void  RiExtCredSet      ( int value );
void  RiExtCredOnPaid   ();
void  RiExtCredOnBetray ();                         // leaked or sold after being paid
float RiExtCredMult     ( int credibility );

// ---- state and saves ------------------------------------------------------------------------

struct RiExtState
{
    std::vector<RiExtCase> cases;       // open cases and closed ones that still hold data
    int credibility;
    RiExtState () { Clear (); }
    void Clear ();
};

RiExtState &RiExtGet ();

void RiExtSave ( FILE *f );
bool RiExtLoad ( FILE *f, int version );

#endif
