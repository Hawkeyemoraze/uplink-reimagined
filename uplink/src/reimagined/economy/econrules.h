// ReImagined (Batch 4): economy pacing rules. Money sinks (line plans and redundant
// uplinks), the fixer, front companies and named-employer contract chains.
//
// Pure: no engine dependencies, unit tested in ri_econ_tests. The game side is in
// econ_game.cpp (bills, effects), econ_fixer.cpp, econ_fronts.cpp, econ_chains.cpp.
// Tuning: data/economy/*.json (merged across mods). Design: docs/reimagined/ECONOMY.md.

#ifndef _included_reimagined_econrules_h
#define _included_reimagined_econrules_h

#include <string>
#include <vector>

class RiJson;

#define RI_ECON_LIFE_COUNT  8       // == RI_LIFE_COUNT (market.h), checked in econ_fronts.cpp
#define RI_ECON_RATINGS     17      // == NUM_UPLINKRATINGS

// ---- 4.1 line plans and redundant uplinks -------------------------------------------------

struct RiLinePlan
{
    std::string id, name;
    int    weekly;          // credits a week
    double speed;           // network part of a remote copy goes this much faster
    double floodShield;     // share of a flood's bandwidth loss this tier absorbs (0..1)
    double latency;         // multiplies the latency penalty of a bounce route (<= 1 helps)
};

struct RiUplinkTier
{
    int    weekly;
    double floodShield;
    double reroute;         // multiplies the reroute countdown when a bounce drops
};

// ---- 4.2 the fixer ---------------------------------------------------------------------------

struct RiFixerTier
{
    std::string name;
    int    rating;          // Uplink rating needed
    double pay;             // gross multiplier on the board rate
    double cut;             // the fixer's share of the gross (0..1)
};

struct RiFixerOfferDef
{
    std::string id;
    std::string entry;      // mission entry id in data/missions (the job itself)
    int    tier;            // 1-based tier needed
    double weight;
    double pay;             // extra multiplier for this offer (1 = none)
    int    hours;           // time limit from acceptance, 0 = none
    std::string tool;       // program the player must own to take it, "" = none
    double dirty;           // share of the payment that is dirty money (0..1)
    std::string pitch;      // one line for the offer mail ({employer} {pay} {hours} {tool})
    bool   enabled;
};

// ---- 4.3 front companies -------------------------------------------------------------------

struct RiFrontTuning
{
    int    stakeMin;            // credits of shares that make a controlling stake
    int    setupFee;            // lawyers and paperwork, on top of the shares
    double weeklyYield;         // share of the stake value paid a week by a healthy front
    double life [RI_ECON_LIFE_COUNT];   // income factor per lifestyle (RiLifestyle order)
    double trendMin, trendMax;  // clamp of price / 30-day average
    double distressUpkeep;      // weekly cost (share of stake value) while distressed
    double adminUpkeep;         // ... while in administration
    double loseBelow;           // front is lost when the shares held fall below this share of the stake
    double launderFee;
    int    launderDailyCap;
    int    launderSettleHours;
    double investigatedHeat;    // fed heat for laundering through a front under investigation
    double regulatorRisk;       // multiplies the regulator's chance on trades in your own front
    int    maxFronts;
    // shell company (not listed: no market risk, fixed income)
    int    shellCost;
    int    shellWeekly;
    double shellLaunderFee;
    int    shellLaunderDailyCap;
    std::vector<std::string> shellNames;
};

// ---- 4.4 named-employer chains ------------------------------------------------------------

#define RI_CHAIN_END_LOYAL      0       // the employer pays a final bonus
#define RI_CHAIN_END_BETRAYAL   1       // the employer may stiff the player (betrayChance) and tip off the feds
#define RI_CHAIN_END_CHOICE     2       // last stage: the employer's job or a rival's counter-offer

struct RiChainStageDef
{
    std::string kind;       // mission kind key (missionregistry.h)
    double pay;             // extra multiplier for this stage
    std::string brief;      // the employer's words when the stage is handed over
};

struct RiEmployerChainDef
{
    std::string id, title, flavor;
    std::string character, role;        // the employer's person
    int    ratingMin;
    double weight;
    std::vector<std::string> sectors;   // employer sectors (market names), empty = any
    std::string target;                 // "rival": stages aim at the employer's rivals where the kind accepts a target; "any"
    int    hours;                       // time limit per stage after the first, 0 = none
    double payStep;                     // trust: each completed stage adds this to the pay multiplier
    int    intelFrom;                   // from this stage (1-based) the brief carries a link to the target
    int    codeFrom;                    // ... and from this one the admin code too (0 = never)
    std::string intro;                  // first mail
    std::vector<std::string> praise;    // after a completed stage (one is picked)
    std::vector<RiChainStageDef> stages;
    int    endType;                     // RI_CHAIN_END_*
    double bonus;                       // loyal payoff: share of everything paid in the chain
    double betrayChance;                // RI_CHAIN_END_BETRAYAL
    double betrayHeat;                  // fed heat when betrayed
    std::string loyalText, betrayText;  // ending mails
    // RI_CHAIN_END_CHOICE: the rival's counter-offer
    std::string rivalKind;
    double rivalPay;                    // multiplier on the last stage's payment
    double rivalDirty;                  // dirty share of the rival's payment
    std::string rivalPitch, rivalText;  // the rival's mail, the employer's reaction when the player sides with the rival
    double rivalStanding;               // standing change with the employer when the player sides with the rival
    bool   enabled;
    std::string source;
};

// ---- tuning -----------------------------------------------------------------------------------

struct RiEconTuning
{
    // bills
    int    dueDays;                     // days to pay a line bill before it is collected
    double networkShare;                // share of a remote copy that waits on the line
    double floodShieldMax;
    std::vector<RiLinePlan>   plans;    // index 0 is the free standard line
    std::vector<RiUplinkTier> uplinks;  // index = number of redundant uplinks (0 is free)

    // fixer
    std::string fixerName, fixerContact;
    int    offerEveryHours, offerLifeHours;
    int    ignoredBackoffMax;           // balance playtest: each offer passed over in a row stretches the wait (x2, x3 .. this)
    double quietFedHeat;
    double payCap;                      // the player's net multiplier never exceeds this (~1.5x the board)
    double cutDiscountPerJob, cutDiscountMax;
    std::vector<RiFixerTier>     tiers;
    std::vector<RiFixerOfferDef> offers;

    // fronts
    RiFrontTuning fronts;

    // chains
    int    chainCooldownDays;           // after a chain ends, before the next may start
    double chainDailyChance;            // chance a day that an eligible chain starts
    std::vector<RiEmployerChainDef> chains;

    // balance (pacing smoke)
    int    pacingMidIncome;             // a mid-game player's weekly contract income
    int    pacingMidPower;              // ... and their weekly power bill (HARDWARE.md, ZION at quarter load)
    int    pacingRichIncome;            // a late-game player's weekly income

    std::vector<std::string> warnings;

    RiEconTuning ();
    const RiEmployerChainDef *FindChain ( const std::string &id ) const;
    const RiFixerOfferDef    *FindOffer ( const std::string &id ) const;
};

void RiEconTuningDefaults ( RiEconTuning &t );
// Merges one data file. "line_plans" and "uplinks" replace the lists when given; "offers" and
// "employer_chains" merge by id ("remove": true drops one). Problems become warnings.
void RiEconTuningMerge ( RiEconTuning &t, const RiJson &root, const std::string &source );

// ---- 4.1 rules ------------------------------------------------------------------------------

int    RiEconClampPlan    ( const RiEconTuning &t, int plan );
int    RiEconClampUplinks ( const RiEconTuning &t, int uplinks );
int    RiEconWeeklyLineCost ( const RiEconTuning &t, int plan, int uplinks, double knob );
// The next lower service after an unpaid bill: uplinks go first, then the plan; never below standard.
void   RiEconDegrade      ( const RiEconTuning &t, int &plan, int &uplinks );
// Multiplier on remote copy ticks (<= 1).
double RiEconCopyFactor   ( const RiEconTuning &t, int plan );
// Bandwidth share left during a flood, given the share the flood would leave on its own.
double RiEconFloodFactor  ( const RiEconTuning &t, int plan, int uplinks, double floodFactor );
double RiEconLatencyFactor ( const RiEconTuning &t, int plan );
double RiEconRerouteFactor ( const RiEconTuning &t, int uplinks );

// ---- 4.2 rules ------------------------------------------------------------------------------

// The best tier the player qualifies for (1-based), 0 when below the first, -1 when the fixer
// has gone quiet because of fed heat.
int    RiFixerTierFor  ( const RiEconTuning &t, int rating, double fedHeat );
double RiFixerCut      ( const RiEconTuning &t, int tier, int jobsDone );
// Net multiplier on the board rate for one offer (after the cut), capped at payCap.
double RiFixerNetPay   ( const RiEconTuning &t, int tier, const RiFixerOfferDef &offer, int jobsDone );
// Weighted pick among enabled offers at or below 'tier'. r in [0,1). -1 if none.
int    RiFixerPickOffer ( const RiEconTuning &t, int tier, double r );

// ---- 4.3 rules ------------------------------------------------------------------------------

// Income factor of a listed front: lifestyle x price trend. 0 or less means it pays nothing.
double RiFrontHealth ( const RiEconTuning &t, int life, double price, double avg30 );
// Weekly income (negative = upkeep the player pays) of a listed front.
int    RiFrontWeekly ( const RiEconTuning &t, int life, double stakeValue, double health );
// Shares needed for a controlling stake at this price.
int    RiFrontStakeShares ( const RiEconTuning &t, double price );
// How much of 'want' may go through this front today.
long long RiFrontLaunderAllowance ( const RiEconTuning &t, bool shell, long long launderedToday, long long want );
long long RiFrontLaunderFee ( const RiEconTuning &t, bool shell, long long amount );
// Laundering refused for this lifestyle (administration, defunct).
bool   RiFrontLaunderBlocked ( int life );

// ---- 4.4 rules ------------------------------------------------------------------------------

// Pay multiplier for stage 'stage' (0-based): the stage's own multiplier plus trust.
double RiChainStagePay ( const RiEmployerChainDef &d, int stage );
// What the loyal payoff is worth after 'paid' credits of stage payments.
int    RiChainBonus ( const RiEmployerChainDef &d, long long paid );
// Is the chain eligible at this rating (and enabled with usable stages)?
bool   RiChainEligible ( const RiEmployerChainDef &d, int rating );
// Weighted pick among the eligible chains not in 'done'. -1 if none.
int    RiChainPick ( const RiEconTuning &t, int rating, const std::vector<std::string> &done, double r );
// Replaces {key} tokens from a small table (no engine tokens; missing keys stay as they are).
std::string RiEconFill ( const std::string &text, const std::vector< std::pair<std::string, std::string> > &vars );

#endif
