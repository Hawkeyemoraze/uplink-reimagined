/*

  ReImagined (C1): defensive gameplay, the rules.
  Design: docs/reimagined/design/C1_DEFENSIVE.md, doc: docs/reimagined/DEFENSE.md

  Pure functions: when a threat may start, who attacks, with what, how long
  the warning lasts, when the strike may fire, and what it costs. No engine
  dependencies; unit tested (tests/reimagined/test_defense.cpp).

  The fairness rules live here:
    - no threat in the grace period, the tutorial or a Revelation outbreak;
    - one active threat, and a cooldown after it;
    - no strike before two distinct warning signs were shown and the warning
      time has passed;
    - a jump in game time never skips the warning: the strike moves to two
      game minutes after the jump.

  */

#ifndef _included_defenserules_h
#define _included_defenserules_h

#include <string>
#include <utility>
#include <vector>

#include "reimagined/heat/heat.h"

class RiJson;

// Strike kinds (saved: never renumber).
#define RI_STRIKE_NONE          -1
#define RI_STRIKE_INTRUSION     0       // inbound connection: steals/deletes files, corrupts software
#define RI_STRIKE_BACKTRACE     1       // walks the player's last route back, node by node
#define RI_STRIKE_FLOOD         2       // bandwidth halved for hours
#define RI_STRIKE_FRAME         3       // plants a criminal record
#define RI_STRIKE_BOUNTY        4       // a company puts a price on the player's handle
#define RI_STRIKE_RAID          5       // feds at the door: the vanilla gateway seizure
#define RI_STRIKE_COUNT         6

// Attacker classes, index into RiDefConfig::weights.
#define RI_ATTACKER_AGENT       0
#define RI_ATTACKER_CORP        1
#define RI_ATTACKER_FEDS        2
#define RI_ATTACKER_COUNT       3

// Warning signs (bitmask, saved).
#define RI_SIGN_PROBE           1       // probe entry in the Gateway Monitor log
#define RI_SIGN_MAIL            2       // mail from an informant
#define RI_SIGN_INBOUND         4       // inbound trace alert on the HUD
#define RI_SIGN_NOTICE          8       // public notice (bounty posted)
#define RI_SIGN_PROXIMITY       16      // someone near the gateway (Motion Sensor), raids only
#define RI_SIGN_LAST            RI_SIGN_PROXIMITY

// Threat levels shown instead of numbers.
#define RI_THREATLEVEL_QUIET    0
#define RI_THREATLEVEL_RUMOURS  1
#define RI_THREATLEVEL_INTEREST 2
#define RI_THREATLEVEL_HOSTILE  3

struct RiDefConfig
{
    int     graceDays;              // no threats this early in an agent's career
    double  baseRate;               // threat chance per game day at heat curve 1.0
    double  cooldownDays;           // quiet time after a threat ends
    int     warnMin, warnMax;       // recon length, game minutes
    std::vector< std::pair<double, double> > heatCurve;    // ( heat, multiplier ), ascending
    int     weights [RI_ATTACKER_COUNT][RI_STRIKE_COUNT];
    int     fedsMinHeat;            // feds do not act below this
    int     raidMinHeat;            // feds do not raid below this
    int     raidWarnMinutes;        // a raid's warning is at least this long
    double  repairFraction;         // of the software's shop price
    int     repairMinutes;
    int     intrusionMinutes;       // an unopposed intrusion takes this long
    int     backtraceHopMinutes;    // per route node
    int     floodHoursMin, floodHoursMax;
    int     frameDays;              // a planted record left this long hurts
    int     bountyDays;             // a bounty stands this long
    double  heatDecayPerDay;        // rival agents and factions; feds and corp heat cools by tier
    RiHeatTierConfig heatTiers;     // heat.tiers (docs/reimagined/HEAT.md)
    int     crimeBankFeds, crimeBankCorp, crimeGovFeds;    // tier a big crime jumps to, 0 = none
    std::vector< std::pair<std::string, int> > crimeNamed; // computer name -> feds tier
    double  crimeRepeatHeat;        // added when the crime's tier is not above the one already held

    RiDefConfig ();                                     // the defaults of data/defense/base.json
    void Apply ( const RiJson &root );                  // patch from a data file; unknown keys ignored
};

// --- pacing ---------------------------------------------------------------------

double RiDefHeatCurve    ( const RiDefConfig &cfg, double heat );                       // 0 .. 1.5
double RiDefThreatChance ( const RiDefConfig &cfg, double heat, double aggression );    // per game day, 0 .. 1

struct RiDefPacing
{
    long long nowMinute;            // game clock
    long long agentStartMinute;     // when this agent was first seen by C1
    long long lastThreatEndMinute;  // < 0: never
    bool      threatActive;
    bool      tutorialRunning;
    bool      revelationActive;
    double    cooldownKnob;         // RiDiff ( "c1_cooldown" )
};
bool   RiDefMayStartThreat ( const RiDefConfig &cfg, const RiDefPacing &p );

int    RiDefThreatLevel  ( int heat );                                                  // RI_THREATLEVEL_*
int    RiDefAttackerClass ( const char *heatkey );                                      // RI_ATTACKER_*, -1 if the key cannot attack

// Weighted pick among up to three candidates by heat. roll: any non-negative number. -1 if none.
int    RiDefPickAttacker ( const std::vector<double> &heats, int roll );

struct RiDefGatewayFacts
{
    bool modemSlowest;              // a flood would change nothing
    bool hasLoot;                   // files or software an intrusion could hit
    bool hasRoute;                  // a last route exists for a backtrace
    int  attackerHeat;
};
int    RiDefPickStrike ( const RiDefConfig &cfg, int attackerClass, const RiDefGatewayFacts &g, int roll );   // RI_STRIKE_*, or NONE

// --- warning --------------------------------------------------------------------

// Recon length in game minutes. roll01 in [0,1). warningKnob = RiDiff ( "c1_warning" ).
int    RiDefWarningMinutes ( const RiDefConfig &cfg, double roll01, double warningKnob, bool intrusionMonitor );
// A raid gets the longer of that and the raid minimum (scaled by the same knob).
int    RiDefRaidWarningMinutes ( const RiDefConfig &cfg, int warningMinutes, double warningKnob );
// At strike time: the raid goes ahead only if the feds are still this angry.
bool   RiDefRaidGoesAhead ( const RiDefConfig &cfg, int fedsHeat );

int    RiDefSignCount ( int signmask );
// The next sign to show for this strike kind given those already shown; 0 when none is left.
int    RiDefNextSign  ( int strike, int signmask );
// When ( minutes after recon start ) sign number 'index' (0, 1, 2) is due.
int    RiDefSignDueMinute ( int warningMinutes, int index );

// The fairness gate: two distinct signs and the full warning time.
bool   RiDefStrikeAllowed ( int signmask, long long nowMinute, long long reconStartMinute, int warningMinutes );

// A strike that fell inside a time jump (now - previous > jumpMinutes) fires two minutes after it.
long long RiDefStrikeTimeAfterJump ( long long strikeAt, long long previousNow, long long now, int jumpMinutes = 30 );

// --- damage ---------------------------------------------------------------------

double RiDefIntrusionSpeed  ( int firewallTier );                       // 1.0, 0.75, 0.5, 0.25
int    RiDefIntrusionLosses ( double progress01 );                      // files hit so far: one per 25%
bool   RiDefCanDisconnect   ( int firewallTier );
// Share of the gateway's bandwidth left during a flood. filterVersion 0 = not running.
double RiDefFloodFactor     ( int firewallTier, int filterVersion );

// Walks the route from the target end back to the gateway. logPresent [i] says
// whether node i (0 = the node nearest the target) still holds the player's
// log. Returns the index of the node that stopped the walk, or -1 when the
// attacker reached the gateway.
int    RiDefBacktraceWalk   ( const std::vector<bool> &logPresent );

int    RiDefRepairCost      ( const RiDefConfig &cfg, int shopPrice, bool backupArray );

// What Counter_Trace learns: 1 the attacker's kind, 2 their name, 3 their gateway address.
int    RiDefCounterTraceLevel ( float version );

#endif
