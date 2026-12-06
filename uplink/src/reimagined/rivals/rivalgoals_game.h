// ReImagined (rival goals): engine side. Design: docs/reimagined/RIVALGOALS.md
#ifndef _included_reimagined_rivalgoals_game_h
#define _included_reimagined_rivalgoals_game_h
#include <string>

// One simulated day of goals for every rival. Called by RiRivalsDaily after the income model.
void RiRivalGoalsDaily ();

// The bot command "rivals ..." (smoke tests call it like the bot does).
std::string RiRivalGoalsBot ( const std::string &args );

// Test/smoke: the forged log of a framing trace exists / is still there.
bool RiRivalGoalsFrameLogPresent ( int trace );
#endif
