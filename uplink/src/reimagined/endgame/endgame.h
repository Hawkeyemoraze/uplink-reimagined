// ReImagined (E5): endgame goals and New Game+ variants in the running game. Rules: endgamerules.h,
// design: docs/reimagined/ENDGAME.md.
//
// Hooks (one line each):
//   RiDiffOnNewGame (difficulty_game.cpp), first line      RiEndgameOnNewGame ()      latch variant and legacy choice
//   RiDiffOnNewGame / RiDiffLower / RiDiffRaise            RiEndgameOverlayTable ( t ) the variant over a difficulty table
//   RiNgApplyPerks (ngplus.cpp), first line                RiEndgameOnRegistered ()   variant start and legacy bonus
//   RiNgEndingReached (ngplus.cpp)                         RiEndgameOnEnding ()       remember the score for Nameless
//   RiNoteDeath (saveslots/profile.cpp)                    RiEndgameOnDeath ( soft )  Hardcore deaths enter the Hall
//   New Game+ panel (ngplus.cpp)                           RiEndgameVariantPanelRefresh ()
//   LoginInterface::Create / Remove                        RiEndgameMenuCreate ( x, y, draw ) / RiEndgameMenuRemove ()
//   StatusInterface::Create / Remove                       RiEndgameStatusCreate ( x, y, w ) / RiEndgameStatusRemove ()
//
// Agent state: save block "E5.endgame" v1. Profile state: <userdir>/endgame.txt (never in a save).

#ifndef _included_reimagined_endgame_h
#define _included_reimagined_endgame_h

#include <string>
#include <vector>

#include "reimagined/endgame/endgamerules.h"

class Button;

const RiEgData &RiEndgameData ();                   // data/endgame/*.json, loaded on first use

// ---- the profile -----------------------------------------------------------------------------------
const RiEgProfile &RiEndgameProfile ();             // read from endgame.txt on first use
void RiEndgameReloadProfile ();

// ---- login screen choices for the next new agent ------------------------------------------------------
int  RiEndgameVariantCount ();                      // "standard" plus the data variants
std::string RiEndgameVariantId ( int index );       // 0: "standard"
int  RiEndgamePendingVariant ();
void RiEndgameSetPendingVariant ( int index );
int  RiEndgameLegacyCount ();                       // "none" plus the data options
std::string RiEndgameLegacyId ( int index );        // 0: "none"
int  RiEndgamePendingLegacy ();
void RiEndgameSetPendingLegacy ( int index );

// ---- new game -----------------------------------------------------------------------------------------
void RiEndgameOnNewGame ();
void RiEndgameOverlayTable ( RiDiffTable &table );
void RiEndgameOnRegistered ();
bool RiEndgameSkipPerks ();                          // the variant keeps New Game+ perks off

// ---- this agent -----------------------------------------------------------------------------------------
std::string RiEndgameVariant ();                     // "" for an ordinary game
std::string RiEndgameLegacyUsed ();                  // the legacy option this agent started with, "" for none
double RiEndgameWorldDay ();                         // game days since 24 March 2010
std::vector<RiEgRow> RiEndgameStandings ();          // now, best first
int  RiEndgameRank ();
int  RiEndgameTitle ();                              // index into RiEndgameData ().titles, -1 for none
void RiEndgameUpdate ();                             // titles, overtakes, rank stats (also run from the game tick)

// ---- difficulty raise -------------------------------------------------------------------------------------
std::string RiEndgameRaiseTargetId ();               // "" when nothing is harder
bool RiEndgameRaiseAllowed ();
bool RiEndgameRaised ();
bool RiEndgameRaise ();                              // false if not allowed

// ---- the end of an agent ---------------------------------------------------------------------------------
void RiEndgameOnEnding ();
void RiEndgameOnDeath ( bool soft );
RiEgHallEntry RiEndgameArchiveRetired ();            // the Hall entry and legacy only (the smoke test stays in the game)
bool RiEndgameRetire ();                             // archive, earn a legacy, move the save to usersold, back to the menu

// ---- screens (endgame_panel.cpp) ---------------------------------------------------------------------------
void RiEndgameVariantPanelRefresh ();                 // shows the variant choice while New Game+ is on (called by the New Game+ panel)
void RiEndgameMenuCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) );
void RiEndgameMenuRemove ();
void RiEndgameMenuRefresh ();                        // after endgame.txt changed while the login screen is up
bool RiEndgameHallOpen ();
void RiEndgameStatusCreate ( int x, int y, int w );
void RiEndgameStatusRemove ();
bool RiEndgameStandingOpen ();
void RiEndgameStandingToggle ();

#endif
