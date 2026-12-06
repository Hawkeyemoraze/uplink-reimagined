// ReImagined: real-time trace pursuit, the part that touches the game. See docs/reimagined/PURSUIT.md.
// All state is per live connection and not saved: a loaded game starts a fresh pursuit.

#ifndef _included_reimagined_pursuit_game_h
#define _included_reimagined_pursuit_game_h

#include <string>

class Connection;

// Multiplier on TimeToTrace for the hop routerIP (tracerIP = the target doing the tracing).
float RiPursuitHopFactor ( const char *tracerIP, const char *routerIP );
// The trace just advanced onto 'hopIp': maybe compromise it, maybe the target responds.
void  RiPursuitOnHop ( Connection *connection, const char *hopIp );
void  RiPursuitOnConnect ();
void  RiPursuitUpdate ();                       // every Player::Update: runs the lockout countdown

bool  RiPursuitPenaltyPending ();               // a loaded save was over halfway through a trace
std::string RiPursuitSavedInfo ();
void  RiPursuitExpireLockout ();                // smoke tests: run the countdown out
bool  RiPursuitIsCompromised ( const char *ip );
void  RiPursuitCompromise ( const char *ip );
int   RiPursuitLastResponse ();                 // RI_PURSUIT_RESP_*
bool  RiPursuitForceResponse ( int response, std::string &err );
void  RiPursuit_RegisterBot ();                 // called from RiBot_Start
std::string RiPursuitReport ();                 // text used by the bot "trace" command

#endif
