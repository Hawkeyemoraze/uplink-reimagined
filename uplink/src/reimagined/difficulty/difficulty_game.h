// ReImagined (C6): difficulty in the running game. Rules: difficultyrules.h, knob reads: difficulty.h.
//
// Hooks (one line each in original files):
//   Game::NewGame, after RiNgOnNewGame        RiDiffOnNewGame ()
//   LoginInterface::Create / Remove           RiDiffPanelCreate ( x, y, draw ) / RiDiffPanelRemove ()
//
// The preset is chosen on the login screen for a NEW agent (option "game_difficulty": the position in
// RiDiffChoiceId order) and latched into the save block "C6.difficulty" with the full knob table.
// A save without the block plays as Agent.

#ifndef _included_reimagined_difficulty_game_h
#define _included_reimagined_difficulty_game_h

#include <map>
#include <string>

#include "reimagined/difficulty/difficultyrules.h"

class Button;

const RiDiffData &RiDiffGetData ();                         // data/difficulty/*.json, loaded on first use

// ---- the choices on offer: presets by rank, then "custom" --------------------------------------
int         RiDiffChoiceCount ();
std::string RiDiffChoiceId ( int index );
std::string RiDiffChoiceLabel ( const std::string &id );    // localized
std::string RiDiffChoiceTip ( const std::string &id );
std::string RiDiffKnobLabel ( const RiDiffKnobDef &k );     // localized

// ---- the choice made on the login screen --------------------------------------------------------
int  RiDiffPendingIndex ();                                 // option game_difficulty, clamped; default Agent
void RiDiffSetPendingIndex ( int index );
std::map<std::string, float> &RiDiffPendingCustom ();       // knob values for Custom (a full table once opened)
void RiDiffCustomReset ();                                  // back to Agent values
void RiDiffCustomSave ();                                   // <userdir>/difficulty_custom.txt
void RiDiffOnNewGame ();

// ---- this agent -----------------------------------------------------------------------------------
std::string RiDiffAgentPreset ();                           // latched preset id
bool        RiDiffAgentLowered ();
std::string RiDiffLowerTargetId ();                         // "" when already as easy as it gets
bool        RiDiffLower ();                                 // one step down; false if not possible
const RiDiffTable &RiDiffAgentTable ();                     // ReImagined (E5): the latched table (Agent's when none)
bool        RiDiffRaiseTo ( const std::string &presetId );  // ReImagined (E5): the one-time raise (rules in endgame/); keeps 'lowered'

// ---- the world and rivals ---------------------------------------------------------------------------------------
bool RiDiffNpcAttemptFails ();                              // rival agent mission attempt (AttemptMissionEvent::Run)
int  RiDiffAdjustSecurity ();                               // new worlds: returns how many systems moved (smoke test)

void RiDiffOnEnding ();                                     // any ending reached: difficulty achievements

// ---- screens (difficulty_panel.cpp) ----------------------------------------------------------------
void RiDiffPanelCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) );
void RiDiffPanelRemove ();
bool RiDiffCustomPanelOpen ();
void RiDiffCustomPanelClose ();

#endif
