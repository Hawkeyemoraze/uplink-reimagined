// ReImagined (A11): rules for the "weak software" rework. Pure functions, unit tested.
//
//   Dictionary Hacker   fast, but LOUD: starting it leaves a suspicious log on the target
//                       ("repeated failed logins") that the company will notice and
//                       investigate unless the player deletes it. Newer versions test
//                       more words per tick. Fails (visibly) on passwords that are not
//                       in the dictionary. Password Breaker is the quiet, slow, sure one.
//   Firewall/Proxy      LASTING but LOUD: a successful run disables every system of its
//   Disable             type on the machine until the next maintenance, so you can
//                       disconnect and come back without a bypasser running (no task
//                       slot, no CPU, no Connection Analysis upgrade). It leaves a
//                       suspicious log. Bypassers leave no log but only last while they
//                       run, one system each.
//
// See docs/reimagined/SOFTWARE.md.

#ifndef _included_reimagined_softwarerules_h
#define _included_reimagined_softwarerules_h

// How many times faster than V1 a Dictionary Hacker of this version tests words:
// V1 1.0, V2 1.5, V3 2.0, V4 and above 3.0. Unknown or odd versions fall back to V1.
float RiDictionaryHackerSpeed ( float version );

// Ticks per word for the Dictionary Hacker, given the base ticks per word of the game.
float RiDictionaryHackerTicksPerWord ( float basetickssperword, float version );

// File_Copier / File_Deleter: work time is (size x base ticks) / speed. V1 1.0 (the starting
// tools keep their old pace), V2 1.5, V3 2.0, V4 and above 3.0. Odd versions fall back to V1.
float RiFileToolSpeed ( float version );
int   RiFileToolTicks ( int baseticks, float version );      // at least 1

// Size in GigaQuads of the file in a single-file steal/destroy contract. Early jobs get small
// files (difficulty 2 = day one: always 1) and size grows only slowly with difficulty. Only a
// "large" story (a whole research archive, crucial mainframe data) gets a big one, and not on
// the first days.
int RiMissionFileSize ( int difficulty, bool large, int roll );   // roll 0 or 1: small variety from d3 up

// The text of the suspicious log the tools leave. buffer is always terminated.
// kind: 0 = dictionary hacker, 1 = firewall disable, 2 = proxy disable, 3 = credential stuffing (C8)
// ReImagined (software balance): speed multipliers for the newer versions.
float RiPasswordBreakerSpeed ( float version );      // V1 1.0, V2 1.6, V3 2.5, V4+ 4.0
float RiLogModifierSpeed ( float version );          // V3+ 2.0, else 1.0
float RiLogUnDeleterSpeed ( float version );         // V2+ 2.0, else 1.0
float RiGatewayScanSpeed ( float version );          // V2+ 2.0, else 1.0
float RiFrameDiscoveryScale ( float logModifierVersion );   // V3+ 0.6 (a framed fall guy notices less), else 1.0
// Highest version of a program in the player's memory banks, 0 when none (game state needed).
float RiOwnedToolVersion ( const char *name );

void RiSecurityToolLogText ( int kind, char *buffer, int buffersize );

#define RI_LOGKIND_DICTIONARY   0
#define RI_LOGKIND_FIREWALL     1
#define RI_LOGKIND_PROXY        2
#define RI_LOGKIND_STUFFING     3       // C8 Cred_Stuffer

#endif
