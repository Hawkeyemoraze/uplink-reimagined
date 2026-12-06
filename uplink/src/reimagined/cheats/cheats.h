// ReImagined (cheats): optional cheat / debug / test menu. Off by default.
//
//   Enable:  Options screen toggle "game_cheat_menu", or start the game with the environment
//            variable RI_CHEATS=1 (or the command line flag -cheats).
//   Open:    F1 in game, or the "Cheats" entry of the Ops menu.
//   Flag:    the first action run on an agent marks that agent as having cheated (saved in the
//            "CHEAT.used" extension block, never cleared). Achievement checks and the lifetime
//            stats derived with them are off for that agent from then on.
// Design: docs/reimagined/CHEATS.md

#ifndef _included_cheats_h
#define _included_cheats_h

#include <string>

bool RiCheatsEnabled ();                        // the menu may be opened
void RiCheatsSetEnabled ( bool on );            // the option (saved with the options file)
bool RiCheatsUsed ();                           // this agent has used a cheat
void RiCheatsMarkUsed ();

#define RI_CHEAT_PAGES  4

struct RiCheatAction
{
    const char *id;                             // stable key, also used by the smoke test
    int         page;                           // 0 Player, 1 Heat, 2 World, 3 Missions and mail
    const char *label;
    const char *tip;
    void      (*run) ( std::string &result );   // one line for the status row
};

int                  RiCheatCount ();
const RiCheatAction *RiCheatAt ( int index );
const char          *RiCheatPageName ( int page );
// Runs an action: marks the agent as a cheater first, then returns the status line.
std::string          RiCheatRun ( int index );

// Same by stable id ("credits10k", "fedtier", "crash", ...): the command layer shared with scripted callers.
bool RiCheatRunById ( const char *id, std::string &result );

// F1 handler: toggles the menu when the menu is enabled and a game is running.
void RiCheatsHotkey ();

#endif
