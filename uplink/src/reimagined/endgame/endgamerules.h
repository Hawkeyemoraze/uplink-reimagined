// ReImagined (E5): endgame goals and New Game+ variants. Rules only, no engine dependencies
// (unit tested in ri_endgame_tests). Design: docs/reimagined/ENDGAME.md.
//
//   * Leaderboard   simulated agent personas whose Uplink score rises on a tunable curve
//                   score(day) = start + per_day * day ^ exponent; the player is ranked among them.
//   * Titles        motivational names at Uplink score thresholds (mail + achievement each).
//   * Legacy        retiring at a high score earns one small bonus for the next agent.
//   * Variants      New Game+ rulesets layered over the difficulty knob table (Burned, Nameless).
//   * Raise         difficulty can be raised once per agent after reaching the top 10 or a score.
//   * Hall of Agents  the profile file endgame.txt (retired and fallen agents, the pending legacy).
//
// Data: data/endgame/*.json, merged by id in layer order ("remove": true drops a row).

#ifndef _included_reimagined_endgamerules_h
#define _included_reimagined_endgamerules_h

#include <map>
#include <string>
#include <vector>

#include "reimagined/difficulty/difficultyrules.h"

class RiJson;

struct RiEgPersona
{
    RiEgPersona () : start ( 0.0 ), perDay ( 0.0 ), exponent ( -1.0 ), notable ( false ) {}
    std::string id, handle;
    double start, perDay;
    double exponent;                    // < 0: the leaderboard's exponent
    bool   notable;                     // the Script Daemon remarks when the player overtakes them
};

struct RiEgTitle
{
    RiEgTitle () : score ( 0 ) {}
    std::string id, title, line;        // line: one sentence for the mail
    int score;                          // Uplink score needed
};

struct RiEgSoftware
{
    RiEgSoftware () : version ( 1.0 ), size ( 1 ) {}
    std::string name, type;             // type: fileutil, security, crackers, bypasser, lantool, other
    double version;
    int size;
};

struct RiEgLegacyOption
{
    RiEgLegacyOption () : money ( 0 ) {}
    std::string id, title, tip;
    int money;
    std::vector<RiEgSoftware> software;
    std::vector<std::string>  links;    // server names
};

struct RiEgVariant
{
    RiEgVariant () : heatFeds ( 0 ), notoriety ( 0 ), zeroMoney ( false ), noPerks ( false ), keepRating ( false ) {}
    std::string id, title, tip;
    std::map<std::string, float> knobs; // multiplied onto multiplier knobs, added to addend knobs (step >= 1), then clamped
    int  heatFeds;                      // feds heat raised to at least this at registration
    int  notoriety;                     // added to the reactive world's notoriety at registration
    bool zeroMoney;                     // the starting balance is taken away
    bool noPerks;                       // New Game+ perks are not applied
    bool keepRating;                    // the new agent starts with the previous agent's Uplink score
    std::vector<std::string> flags;     // story flags set to 1
};

struct RiEgCompetent
{
    RiEgCompetent () : missionsPerDay ( 3.0 ), gainBase ( 1.0 ), gainPerGrade ( 0.5 ) {}
    double missionsPerDay, gainBase, gainPerGrade;     // a competent player's daily Uplink score gain (pacing model)
};

struct RiEgData
{
    RiEgData () : exponent ( 0.9 ), raiseTop ( 10 ), raiseMinScore ( 300 ), legacyMinScore ( 220 ), legacyMaxMoney ( 3000 ) {}
    double exponent;
    int raiseTop, raiseMinScore;
    int legacyMinScore, legacyMaxMoney; // legacyMaxMoney: about one hour of early income (balance cap for options)
    std::vector<RiEgPersona>      personas;
    std::vector<RiEgTitle>        titles;       // sorted by score
    std::vector<RiEgLegacyOption> legacy;
    std::vector<RiEgVariant>      variants;
    RiEgCompetent competent;

    const RiEgPersona      *FindPersona ( const std::string &id ) const;
    const RiEgLegacyOption *FindLegacy  ( const std::string &id ) const;
    const RiEgVariant      *FindVariant ( const std::string &id ) const;
};

void RiEgMerge ( const RiJson &root, const std::string &source, RiEgData &data, std::vector<std::string> &warnings );

// ---- leaderboard ---------------------------------------------------------------------------------

double RiEgPersonaScore ( const RiEgData &data, const RiEgPersona &p, double day );

struct RiEgRow
{
    RiEgRow () : score ( 0 ), player ( false ) {}
    std::string id, handle;
    int  score;
    bool player;
};

// Everyone on day 'day', best first. The player wins ties (a tie is an overtake).
std::vector<RiEgRow> RiEgStandings ( const RiEgData &data, double day, int playerScore, const std::string &playerHandle );
int RiEgPlayerRank ( const std::vector<RiEgRow> &rows );       // 1-based; 0 if the player is not in the list

// ---- titles ----------------------------------------------------------------------------------------

int RiEgTitleIndex ( const RiEgData &data, int score );        // highest title reached, -1 for none

// ---- the Uplink rating table (the vanilla thresholds, copied so the rules stay engine-free) -------

int RiEgGradeForScore ( int score );                           // 0 .. 16, as Rating::ChangeUplinkScore computes it

// ---- pacing model ------------------------------------------------------------------------------------

double RiEgCompetentGain ( const RiEgData &data, int score );  // Uplink score a competent player gains in a game day
// The first game day the model player reaches #1 at 'gainScale' (rating_gain knob), or -1 within maxDays.
int RiEgOvertakeDay ( const RiEgData &data, double gainScale, int maxDays );

// ---- difficulty raise and variants ------------------------------------------------------------------

// Once per agent, after the top 'raiseTop' or 'raiseMinScore', and only if there is a harder preset.
bool RiEgRaiseAllowed ( const RiEgData &data, int score, int rank, bool alreadyRaised, bool hasTarget );
// The preset the player moves to when raising: the next higher rank for a preset; for Custom the
// easiest preset that is at least as hard in every knob and not the same table. "" when none.
std::string RiEgRaiseTarget ( const RiDiffData &data, const std::string &presetId, const RiDiffTable &table );

void RiEgApplyVariant ( const RiDiffData &diff, RiDiffTable &table, const RiEgVariant &v );

// ---- legacy ----------------------------------------------------------------------------------------------

bool RiEgLegacyEarned ( const RiEgData &data, int score );

// ---- the profile (endgame.txt next to lifetime_stats.txt) ---------------------------------------------

struct RiEgHallEntry
{
    RiEgHallEntry () : score ( 0 ), balance ( 0 ), systems ( 0 ), people ( 0 ), highsec ( 0 ), days ( 0 ), ngLevel ( 0 ) {}
    std::string handle, cause;          // cause: "retired" or "died"
    int score, balance, systems, people, highsec, days, ngLevel;
    std::string difficulty, variant, date;
};

struct RiEgProfile
{
    RiEgProfile () : legacyAvailable ( false ), lastScore ( -1 ) {}
    std::vector<RiEgHallEntry> hall;    // oldest first
    bool        legacyAvailable;
    std::string legacyFrom;             // the agent who earned it
    int         lastScore;              // Uplink score of the last agent to retire, fall or reach an ending; -1: none
    std::string lastHandle;
};

std::string RiEgProfileToText   ( const RiEgProfile &p );
void        RiEgProfileFromText ( const std::string &text, RiEgProfile &out );
bool RiEgProfileRead  ( const std::string &path, RiEgProfile &out );        // false if there is no file
bool RiEgProfileWrite ( const std::string &path, const RiEgProfile &p );

#endif
