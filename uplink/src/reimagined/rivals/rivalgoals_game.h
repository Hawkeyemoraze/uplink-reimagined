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

// The Rivals screen's actions. Follow: a trail that is a lead or better hands over the rival's gateway (added to the
// player's links); returns its IP, or "" with the reason in why. Locate: adds the server holding a frame's forged log
// to the player's links; returns its IP, or "".
std::string RiRivalGoalsFollow ( int trace, std::string *why );
std::string RiRivalGoalsLocateFrame ( int trace, std::string *why );
// The IP of the server holding a frame's forged log, and whether it is in the player's links.
std::string RiRivalGoalsFrameServer ( int trace, bool *linked );
#endif
