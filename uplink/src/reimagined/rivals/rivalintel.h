// ReImagined (rival trails screen): what the player has learned about each rival, from the evidence
// already in the rival goals book. Nothing new is saved: knowledge follows the trails, frames and
// exposures the game keeps anyway. No game or renderer dependencies (unit tested in
// tests/reimagined/test_rivalgoals.cpp). Design: docs/reimagined/RIVALGOALS.md, "Rivals screen".
#ifndef _included_reimagined_rivalintel_h
#define _included_reimagined_rivalintel_h

#include <string>
#include <vector>

#include "reimagined/rivals/rivalgoals.h"

#define RI_TRAIL_LEAD_STRENGTH   40     // an informant can follow it; it names the rival
#define RI_TRAIL_CLEAR_STRENGTH  60     // the news names the rival
#define RI_INTEL_RECENT_DAYS     30     // a clear trail this recent shows what the rival is after now

enum RiTrailGrade { RI_TRAIL_COLD = 0, RI_TRAIL_LEAD, RI_TRAIL_CLEAR };

enum RiIntelLevel
{
    RI_INTEL_NONE = 0,      // no evidence: the goal is unknown
    RI_INTEL_KIND,          // what kind of job they are on (a lead, a frame against you, contracts on the board)
    RI_INTEL_TARGET,        // and which company (a followed trail, or a clear one in the last 30 days)
    RI_INTEL_FULL           // and how far along it is (exposed, or an ally who talks)
};

struct RiRivalIntel
{
    int level;                  // RiIntelLevel
    int kind;                   // RiGoalKind as far as known; RI_GOAL_NONE when unknown or idle
    std::string target;         // set from RI_INTEL_TARGET
    int progress, needed;       // set at RI_INTEL_FULL
    long long dueDay;           // set at RI_INTEL_FULL
    bool framedYou;             // this rival has framed the player and the player knows it was them
    int trails;                 // trails this rival left that are still on record
    RiRivalIntel () : level ( RI_INTEL_NONE ), kind ( RI_GOAL_NONE ), progress ( 0 ), needed ( 0 ), dueDay ( 0 ), framedYou ( false ), trails ( 0 ) {}
};

int  RiTrailGradeOf ( int strength );
// A trail names the rival behind it once it is a lead, once it has been followed, or once the rival was exposed or became an ally.
bool RiTrailNamesRival ( const RiTraceLead &t, const RiRivalWorld &w );
// The trail can be followed to the rival's gateway: a lead or better, not followed yet, and the rival is still at large.
bool RiTrailFollowable ( const RiTraceLead &t, const RiRivalWorld &w );

RiRivalIntel RiRivalIntelFor ( const RiRivalWorld &w, const RiGoalBook &b, int rival, long long today );

// Trails for the screen, most useful first: ones that can be followed (newest first), then followed ones, then cold ones.
void RiTrailOrder ( const RiRivalWorld &w, const RiGoalBook &b, std::vector<int> &out );
// Frames against the player: forged logs still live first (newest first), then scrubbed ones.
void RiFrameOrder ( const RiGoalBook &b, std::vector<int> &out );

#endif
