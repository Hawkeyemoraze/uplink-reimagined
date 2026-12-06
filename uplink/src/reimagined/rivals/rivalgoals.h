// ReImagined (rival goals): persistent goals for the named rivals, rules and save payload.
// No game or renderer dependencies; the engine adapter is rivalgoals_game.cpp. Design: docs/reimagined/RIVALGOALS.md
#ifndef _included_reimagined_rivalgoals_h
#define _included_reimagined_rivalgoals_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "reimagined/rivals/rivalrules.h"

enum RiGoalKind
{
    RI_GOAL_NONE = 0,
    RI_GOAL_EARN,       // chase contracts on the Uplink board (bids harder)
    RI_GOAL_HIT,        // raid a company in the rival's own turf
    RI_GOAL_SHADOW,     // raid a company the player has hit, a few days behind them
    RI_GOAL_FRAME       // like SHADOW, and plant logs that point at the player
};
const char *RiGoalKindName ( int kind );
int         RiGoalKindFromName ( const char *name );        // -1 if unknown

struct RiGoal
{
    int kind;
    std::string target;
    long long startDay, dueDay, nextGoalDay;
    int progress, needed;
    RiGoal () : kind ( RI_GOAL_NONE ), startDay ( 0 ), dueDay ( 0 ), nextGoalDay ( 0 ), progress ( 0 ), needed ( 0 ) {}
};

struct RiHuntEntry { std::string company; long long lastDay; int hits; RiHuntEntry () : lastDay ( 0 ), hits ( 0 ) {} };

struct RiTraceLead
{
    int rival;                  // index into the roster
    std::string company;
    long long day;
    int strength;               // 0..100: how much of a trail the rival left
    bool framed;                // a forged log pointing at the player was planted
    bool followed;              // the player was given the rival's gateway
    bool scrubbed;              // the forged log was deleted again
    int heat, fedsHeat;         // heat added by the frame (taken back when scrubbed)
    RiTraceLead () : rival ( -1 ), day ( 0 ), strength ( 0 ), framed ( false ), followed ( false ), scrubbed ( false ), heat ( 0 ), fedsHeat ( 0 ) {}
};

struct RiGoalCandidate { std::string name; int size; int stress; unsigned turfMask; RiGoalCandidate () : size ( 1 ), stress ( 0 ), turfMask ( 0 ) {} };   // turfMask: bit i set when roster rival i counts it as turf   // stress 0 flush .. 2 crunch

enum RiGoalEventType { RI_GOALEV_STARTED = 0, RI_GOALEV_DONE, RI_GOALEV_ABANDONED };
struct RiGoalEvent { int rival, type, kind; std::string target; int payout; RiGoalEvent () : rival ( -1 ), type ( 0 ), kind ( 0 ), payout ( 0 ) {} };

struct RiGoalTuning
{
    int huntMemoryDays, goalPauseMin, goalPauseMax, traceCap, payBase, payPerSize, frameHeat, frameMinAggression, frameMinGrudge;
    RiGoalTuning ();
};

class RiGoalBook
{
public:
    std::vector<RiGoal> goals;              // parallel to the roster
    std::vector<RiHuntEntry> hunts;         // companies the player hit
    std::vector<RiTraceLead> traces;        // newest last, capped
    RiGoalTuning tuning;
    long long completed, abandoned, framesPlanted, framesScrubbed;

    RiGoalBook ();
    void Reset ();
    void Resize ( size_t n );

    void NoteHit ( const std::string &company, long long day );
    bool Hunted ( const std::string &company, long long day ) const;          // hit within huntMemoryDays

    // One simulated day for every rival (after RiRivalWorld::AdvanceDay). Starts, advances and ends goals.
    void Step ( RiRivalWorld &w, const std::vector<RiGoalCandidate> &cands, float npcSkill, std::vector<RiGoalEvent> &events );

    // The adapter reports the outcome of a completed raid. paid == 0: the company had nothing to give.
    // Returns the trace left (strength, framed) or -1 when none.
    int Complete ( RiRivalWorld &w, int rival, int paid, float npcSkill );

    bool Force ( RiRivalWorld &w, int rival, int kind, const std::string &target );     // test/bot: start a goal now
    void ClaimBias ( const RiRivalWorld &w, std::vector<int> &out ) const;

    void Save ( FILE *file, const RiRivalWorld &w ) const;
    bool Load ( FILE *file, int version, const RiRivalWorld &w );

private:
    bool Pick ( RiRivalWorld &w, int rival, const std::vector<RiGoalCandidate> &cands, std::vector<RiGoalEvent> &events );
};

RiGoalBook &RiGoals ();

#endif
