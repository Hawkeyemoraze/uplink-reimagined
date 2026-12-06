/*

  ReImagined: cover-ups, the rules (docs/reimagined/COVERUP.md)

  Two ways out of the heat tiers of HEAT.md, both by hacking records:

    Case file   While the feds hold tier 2 or more, a case file sits on the
                servers of whoever runs the hunt. Delete every copy and the
                tier's floor clock is cut (default: halved). Heat is not
                wiped. Being traced on one of those servers costs a tier.

    Fall guy    Add a conviction to another agent's record at the Global
                Criminal Database, then rewrite your logs on the systems you
                hit so they point at that agent's gateway. When the case is
                next reviewed, heat moves off you: more forged systems, more
                heat. The agent may find out (retaliation), and being caught
                forging is a big crime of its own.

  This file is rules, tunables and the saved state only: no engine
  dependencies, unit tested (tests/reimagined/test_coverup.cpp). The game
  side is coverup_game.cpp.

  */

#ifndef _included_reimagined_coverrules_h
#define _included_reimagined_coverrules_h

#include <stdio.h>
#include <string>
#include <utility>
#include <vector>

#include "reimagined/heat/heat.h"

class RiJson;

#define RI_CASE_FILE_TITLE      "casefile"              // prefix of the data file on a holder: casefile_<handle>

// Fall guy stages (saved: never renumber).
#define RI_FALLGUY_NONE         0
#define RI_FALLGUY_PLANTED      1       // conviction added, waiting for the review
#define RI_FALLGUY_STANDING     2       // reviewed, heat moved, the agent may still find out

// How a fall guy ended (for text and stats).
#define RI_FALLGUY_END_STUCK        0   // never discovered
#define RI_FALLGUY_END_DISCOVERED   1   // the agent worked it out
#define RI_FALLGUY_END_CAUGHT       2   // the player was traced forging
#define RI_FALLGUY_END_WITHDRAWN    3   // the conviction was gone before the review

struct RiCoverServer
{
    std::string name;               // computer name; created (owned by "Government") if the world has none
    int     traceSpeed;             // seconds per hop, like the vanilla constant; smaller is faster
    int     hackDifficulty;         // password / cypher difficulty
    int     proxy, firewall, monitor;   // security system levels, 0 = none
    bool    cypher;                 // also needs an elliptic-curve cypher
    RiCoverServer ();
};

struct RiCoverConfig
{
    // ---- case file ----
    std::vector<std::string> holders [RI_HEAT_TIERS + 1];   // [2..5] computers that hold a copy at that feds tier
    std::vector<RiCoverServer> servers;                     // the agencies' servers
    double  scrubFloorFactor;       // share of the floor clock left after a scrub (0.5 = halved)
    int     caughtTierJump;         // tiers gained when traced on a holder

    // ---- fall guy ----
    int     reviewHours;            // from the planted conviction to the review
    double  gcdHeat;                // feds heat moved by the conviction alone
    double  systemHeat;             // feds heat moved per forged system
    int     maxSystems;             // forged systems that count
    double  maxHeat;                // most feds heat one fall guy can take
    double  corpHeatPerSystem;      // heat moved off the company whose system was forged
    int     watchDays;              // days the agent may still discover it
    double  discoveryChance;        // per day while standing
    double  returnFraction;         // share of the moved heat that comes back on discovery
    double  retaliationHeat;        // the agent's heat for the player is raised to at least this
    int     retaliationGrudge;      // added to a roster rival's grudge
    int     forgeryTier;            // caught forging: feds jump to at least this tier (and at least one up)
    int     cooldownDays;           // before another fall guy can be set up

    RiCoverConfig ();                                   // the defaults of data/coverup/base.json
    void Apply ( const RiJson &root );                  // patch from a data file; unknown keys ignored
    const RiCoverServer *FindServer ( const char *name ) const;
};

// ---- rules ---------------------------------------------------------------------

// Share of the floor clock left after a scrub. knob = RiDiff ( "scrub_effect" ): above 1 a scrub removes more.
double RiCoverScrubFactor ( const RiCoverConfig &cfg, double knob );
// Feds tier after being traced on a holder.
int    RiCoverCaughtTier  ( const RiCoverConfig &cfg, int tierNow );
// Feds tier after being caught forging evidence.
int    RiCoverForgeryTier ( const RiCoverConfig &cfg, int tierNow );
// Feds heat a fall guy takes: the conviction plus the forged systems, capped by max_heat and by the heat there is.
double RiCoverFedsMove    ( const RiCoverConfig &cfg, int systems, double fedsHeat );
// Chance per day that the agent finds out. knob = RiDiff ( "frame_discovery" ); skill 0 .. 100 (50 = average agent).
double RiCoverDiscoveryChance ( const RiCoverConfig &cfg, double knob, int skill );

// ---- saved state ("HEAT.cover") ---------------------------------------------------

struct RiCoverState
{
    // case file
    int     caseTier;                       // feds tier the copies were written for, 0 = no case open
    bool    scrubbed;                       // this tier's floor was already cut
    std::vector<std::string> pending;       // holders that still have their copy
    int     scrubs;                         // lifetime count
    bool    introMailed;                    // the informant explained case files once

    // fall guy
    int         stage;                      // RI_FALLGUY_*
    std::string target;                     // the agent's name
    std::string targetIp;                   // their gateway: forged logs must point here
    long long   reviewAt;                   // game minute
    long long   watchUntil;                 // game minute
    long long   cooldownUntil;              // game minute, -1 = none
    long long   lastRollDay;                // the day of the last discovery roll
    double      movedFeds;
    std::vector< std::pair<std::string, double> > movedCorp;   // heat key -> heat moved off it
    int         systems;                    // forged systems counted at the review
    int         framesStuck;                // lifetime count

    RiCoverState ();
    void Reset ();

    // The feds tier changed (or a case opens / closes). Returns true when new copies must be written:
    // caseTier and pending are then the new tier's.
    bool SyncCase ( const RiCoverConfig &cfg, int fedsTier );
    // A holder's copy is gone. Returns true when that was the last one and the floor should be cut now.
    bool CopyGone ( const char *holder );

    void BeginFallGuy ( const RiCoverConfig &cfg, const char *name, const char *ip, long long now );
    void EndFallGuy   ( const RiCoverConfig &cfg, long long now );      // clears the frame, starts the cooldown
    bool MayFrame     ( long long now ) const;

    void Save ( FILE *file ) const;
    bool Load ( FILE *file );
};

RiCoverState &RiCoverStateGet ();

#endif
