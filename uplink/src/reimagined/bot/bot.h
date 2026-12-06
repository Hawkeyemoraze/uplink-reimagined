// ReImagined: bot control mode, for scripted play and debugging. See docs/reimagined/BOT.md.
// Off unless the environment variable UPLINK_BOT_DIR names a folder.

#ifndef _included_ri_bot_h
#define _included_ri_bot_h

#include <string>

typedef std::string (*RiBotCommandFunc) ( const std::string &args );

// Lets other features (debug actions, cheats) add commands. 'name' must be a string literal.
void RiBotRegisterCommand ( const char *name, RiBotCommandFunc func );

void RiBot_Start ();        // call once, after graphics are up

#endif
