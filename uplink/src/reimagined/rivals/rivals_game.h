// ReImagined: engine API for persistent named rivals.
#ifndef _included_reimagined_rivals_game_h
#define _included_reimagined_rivals_game_h
#include <string>

void RiRivalsTick ();
void RiRivalsEnsureData ();        // ReImagined (rival goals): roster data is loaded

void RiRivalsDaily ();
double RiRivalsTraceRisk (); // 1.0 normally, up to 1.12 while rivals snoop

bool RiRivalsExpose ( int index, std::string *why = NULL );
bool RiRivalsAlly   ( int index, std::string *why = NULL );
bool RiRivalsHasCaseNotes ( int index );
const char *RiRivalsStatus ( int index );
bool RiRivalsAllowDefenseReport ( const char *agentKey, std::string *why ); // shared C1 guard

// Integration hook for the FCC investigation database and other siblings.
// Called after a successful exposure; no trading-branch dependency is required.
void RiRivalsOnExposed ( const char *handle, const char *name, int notoriety );

// Pacing/smoke adapter. Runs one day using the real market and mission hooks.
void RiRivalsPacingDay ();
void RiRivalsPacingReport ( std::string &out );
#endif
