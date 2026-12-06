// ReImagined: bot control mode, for scripted play and debugging. See docs/reimagined/BOT.md.
// Off unless the environment variable UPLINK_BOT_DIR names a folder.

#ifndef _included_ri_bot_h
#define _included_ri_bot_h

#include <string>

typedef std::string (*RiBotCommandFunc) ( const std::string &args );

// Lets other features (debug actions, cheats) add commands. 'name' must be a string literal.
void RiBotRegisterCommand ( const char *name, RiBotCommandFunc func );

std::string RiBotExecute ( const std::string &line );   // run one bot command in-process and return its reply

// Exact money ledger: every change to the player's balance (description from ChangeBalance), plus hacked companies and peak heat.
// Read with the bot command "ledger" (docs/reimagined/BOT.md).
void RiBotLedgerNote ( int amount, const char *description );
void RiBotLedgerHacked ( const char *company );
void RiBotLedgerJob ( const char *employer, const char *company, int pay, const char *how );   // how = "play" or "job" (shortcut)
void RiBotLedgerSampleHeat ();

void RiBot_Start ();        // call once, after graphics are up

#endif
