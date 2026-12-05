/*

  ReImagined (Batch 2, legibility): the world digest, the consequence receipts and
  the threat radar inside the game.
  Rules and saved state: legrules.h. Design: docs/reimagined/LEGIBILITY.md

  Other features need nothing from here: the digest listens to the market's events
  (RiWorldSubscribe) and to hacks (market shock observer), and the radar reads the
  state other systems already keep (trace, market suspicion, C1, heat, trading
  regulator, ransom cases).

  */

#ifndef _included_legibility_game_h
#define _included_legibility_game_h

#include <string>
#include <vector>

#include "reimagined/legibility/legrules.h"

// --- digest -------------------------------------------------------------------------

bool RiDigestEnabled ();                // the agent's setting, or the game option "game_world_digest" until they set one
void RiDigestSetEnabled ( bool on );

// One printed line for an event, and the whole mail body for the picked events.
std::string RiDigestLine ( const RiDigestEvent &e );
std::string RiDigestBody ( const std::vector<RiDigestEvent> &events, const std::vector<int> &picked );

// Takes the snapshot, adds what changed, and sends the mail when one is due (or 'force').
// Returns true when a mail was sent. Not sent during the tutorial.
bool RiDigestRun ( bool force = false );

// --- receipts -------------------------------------------------------------------------

// Number of hacks waiting for the market's answer.
int  RiReceiptsPending ();

// --- radar ------------------------------------------------------------------------------

// What the radar reads. Filled from the game by RiRadarFactsFromGame; the self test fills it by hand.
struct RiRadarFacts
{
    // trace
    bool    traceActive, traced;
    int     trackerVersion;             // 0 none running, 1, 2, 3
    int     tracePercent;               // v2
    int     traceSeconds;               // v3
    bool    traceImminent;              // v1
    // companies
    struct Hot { std::string name; int heat; };
    std::vector<Hot> hot;
    // C1
    bool    threatActive;
    int     threatStage, threatStrike, threatSigns;
    std::string threatLabel;
    double  intrusionProgress;
    int     intrusionEtaMinutes;
    int     backtraceHops;
    int     floodMinutesLeft;           // < 0 none
    int     bountyMinutesLeft;          // < 0 none
    std::string bountyBy;
    bool    framePlanted;
    int     feds;                       // heat 0..100
    // trading regulator
    int     cases, priors, finesPaid;
    int     reviewMinutes;              // soonest review, < 0 unknown
    int     bannedMinutesLeft;          // < 0 not suspended
    // fines to pay (MISSION_PAYFINE), from the regulator or a trace
    int     finesDue, finesDueCredits;
    int     finesDueMinutes;            // soonest deadline, < 0 none
    // ransom
    int     ransomFeds;
    int     markedCredits;

    RiRadarFacts ();
};

void RiRadarFactsFromGame ( RiRadarFacts &facts );
void RiRadarBuild ( const RiRadarFacts &facts, std::vector<RiRadarRow> &rows );
void RiRadarCollect ( std::vector<RiRadarRow> &rows );     // facts from the game, built and sorted

const char *RiRadarSeverityWord ( int severity );
std::string RiRadarEtaText ( long long minutes );           // "about 3 h"

// In-game self test (smoke "features"): every digest event, every radar row state on a
// synthetic world, a receipt, the screen. Restores what it touches.
// A busy synthetic radar for the smoke screenshot.
void RiRadarShowcaseRows ( std::vector<RiRadarRow> &rows );

bool RiLegibilitySelfTest ( std::string &report );

#endif
