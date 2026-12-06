/*

  ReImagined: cover-ups inside the game (rules: coverrules.h, doc: docs/reimagined/COVERUP.md)

    Case file   RiCoverTick keeps a copy of the player's case file on the servers of whoever
                runs the hunt (by feds tier), notices when the copies are deleted and cuts the
                tier's floor clock. RiCoverOnCaughtHacking: traced on such a server, a tier up.

    Fall guy    RiCoverOnConvictionAdded (the GCD record screen) names the agent; the review
                counts the systems whose logs were rewritten to the agent's gateway and moves
                heat off the player; after that the agent may discover it.

  */

#ifndef _included_reimagined_coverup_game_h
#define _included_reimagined_coverup_game_h

#include <string>

#include "reimagined/coverup/coverrules.h"

class Computer;

const RiCoverConfig &RiCoverConfigGet ();          // data/coverup/*.json over the defaults

// Hooks.
void RiCoverOnConvictionAdded ( const char *recordName );   // interface/remoteinterface/criminalscreen_interface.cpp
void RiCoverOnCaughtHacking   ( Computer *comp );           // from RiHeatOnCaughtHacking: the player was traced on comp

// The hourly notification. Safe to call at any time (the smoke mode does).
void RiCoverTick ();

// The data file that is the player's case file ("casefile_<handle>").
std::string RiCoverCaseFileTitle ();

// Smoke mode and tests: run the review now / make the agent find out now. False when there is nothing to do.
bool RiCoverForceReview ();
bool RiCoverForceDiscovery ();

#endif
