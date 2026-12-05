// ReImagined (Batch 4): economy state that goes into the save, with its own
// Save/Load so it can be round-trip tested without the game (ri_econ_tests).
// Each struct is one extension block (core/saveext.h):
//
//   "ECON.bills"   RiEconBillState    line plan, uplinks, the bill in the post
//   "ECON.fixer"   RiFixerState       the fixer: relationship, today's offer, the job in progress
//   "ECON.fronts"  RiFrontsState      front companies owned
//   "ECON.chains"  RiChainsState      the running employer chain and the finished ones

#ifndef _included_reimagined_econstate_h
#define _included_reimagined_econstate_h

#include <stdio.h>
#include <stdint.h>

#include <string>
#include <vector>

#define RI_ECON_STATE_VERSION 1

struct RiEconBillState
{
    int     plan, uplinks;          // current service (indexes into the tuning tables)
    int     weekPlan, weekUplinks;  // the most held since the last bill (what the next bill charges)
    int64_t nextBillHour;           // when the next weekly bill is posted (game hours), 0 = not scheduled yet
    int     billAmount;             // bill in the post, 0 = none
    int64_t billDueHour;            // when it is collected
    int     lastBill;               // last bill collected
    int     degraded;               // times service was cut for an unpaid bill
    int64_t paidTotal;
    int     arrears;                // unpaid bills; upgrades are refused until they are settled

    RiEconBillState () { Clear (); }
    void Clear () { plan = 0; uplinks = 0; weekPlan = 0; weekUplinks = 0; nextBillHour = 0; billAmount = 0; billDueHour = 0; lastBill = 0; degraded = 0; paidTotal = 0; arrears = 0; }
    void Save ( FILE *f ) const;
    bool Load ( FILE *f, int version );
};

struct RiFixerState
{
    bool        introduced;         // the fixer has written to the player
    int         jobsDone, jobsFailed, declined;
    int64_t     nextOfferHour;
    std::string offerId, offerEmployer;     // the offer on the table ("" = none)
    int64_t     offerExpires;
    int         offerTier;
    // the job the player took (fingerprint of the mission in the player's list)
    std::string jobDesc, jobEmployer;
    int         jobDirtyPermille;
    int         jobTier;
    int64_t     earned;             // net credits from fixer jobs
    int64_t     cutsPaid;

    RiFixerState () { Clear (); }
    void Clear ();
    bool HasOffer () const { return !offerId.empty (); }
    bool HasJob () const   { return !jobDesc.empty (); }
    void Save ( FILE *f ) const;
    bool Load ( FILE *f, int version );
};

struct RiFront
{
    std::string company;            // listed company, or the shell's name
    bool        shell;
    int         stakeShares;        // shares that make the stake (0 for a shell)
    int64_t     boughtHour;
    int64_t     incomeTotal;        // all weekly payments (negative = upkeep paid)
    int         lastWeekly;
    int64_t     launderedToday;
    int64_t     launderDay;
    int64_t     launderedTotal;

    RiFront () : shell ( false ), stakeShares ( 0 ), boughtHour ( 0 ), incomeTotal ( 0 ), lastWeekly ( 0 ),
                 launderedToday ( 0 ), launderDay ( 0 ), launderedTotal ( 0 ) {}
};

struct RiFrontsState
{
    std::vector<RiFront> fronts;
    int64_t nextPayHour;            // next weekly settlement, 0 = not scheduled

    RiFrontsState () : nextPayHour ( 0 ) {}
    void Clear () { fronts.clear (); nextPayHour = 0; }
    int  Find ( const std::string &company ) const;
    void Save ( FILE *f ) const;
    bool Load ( FILE *f, int version );
};

#define RI_CHAIN_IDLE       0       // no chain running
#define RI_CHAIN_POSTED     1       // stage 1 waits on the BBS
#define RI_CHAIN_RUNNING    2       // a stage is in the player's list
#define RI_CHAIN_CHOICE     3       // the last stage and the rival's counter-offer are both in the list

struct RiChainRun
{
    int         state;
    std::string chainId, employer, rival;
    int         stage;              // 0-based stage in progress
    int64_t     paid;               // stage payments so far
    std::string missionDesc, missionEmployer;   // the open stage (fingerprint)
    std::string rivalDesc, rivalEmployer;       // the counter-offer (RI_CHAIN_CHOICE)
    int64_t     startedHour;
    int         pendingStage;       // 1: issue 'stage' on the next update

    RiChainRun () { Clear (); }
    void Clear () { state = RI_CHAIN_IDLE; chainId.clear (); employer.clear (); rival.clear (); stage = 0; paid = 0;
                    missionDesc.clear (); missionEmployer.clear (); rivalDesc.clear (); rivalEmployer.clear (); startedHour = 0; pendingStage = 0; }
};

struct RiChainsState
{
    RiChainRun run;
    std::vector<std::string> done;          // chain ids finished (or abandoned) in this profile
    std::vector<std::string> outcomes;      // "glasshouse:loyal", "glasshouse:rival", "x:betrayed", "x:failed"
    int64_t cooldownUntilHour;
    int64_t nextRollHour;

    RiChainsState () : cooldownUntilHour ( 0 ), nextRollHour ( 0 ) {}
    void Clear () { run.Clear (); done.clear (); outcomes.clear (); cooldownUntilHour = 0; nextRollHour = 0; }
    void Save ( FILE *f ) const;
    bool Load ( FILE *f, int version );
};

#endif
