// ReImagined (C7 extortion): the five-stage ransom case inside the game. Rules: extortion.h.
// Design: docs/reimagined/design/C7_EXTORTION.md
//
// Only profiles created with this feature use it (RiExtEnabled). Older profiles keep the
// lock-and-wait case in c7game.cpp.

#ifndef _included_extortgame_h
#define _included_extortgame_h

#include <string>
#include <vector>

#include "reimagined/c7/extortion.h"

class Computer;
class Data;

bool RiExtEnabled ();
void RiExtOnNewGame ();                             // game.cpp: new profiles only
void RiExtOnPlayerConnect ( Computer *comp );       // connection.cpp: places the valuable and recon files on first visit
// filecopier.cpp, when a copy lands in a memory bank. A recon file tells the player what it says;
// a valuable file copied from a monitored system may be noticed (transfer alarm).
void RiExtOnFileCopied ( Data *data, bool remote );
// Multiplies the trace speed of the system doing the trace: above 1 after a transfer alarm on it.
float RiExtAlarmTraceFactor ( const char *tracerIP );

// The valuable files of a machine (the same list every time), and how many of them are in the
// player's gateway memory right now.
std::vector<RiExtFile> RiExtValuables ( Computer *comp );
std::vector<RiExtFile> RiExtTaken ( Computer *comp );
// Places them now, whatever the profile says (smoke test). Returns the number placed.
int  RiExtPlaceOn ( Computer *comp, bool force );

// What recon shows for the system the player is connected to.
struct RiExtCaseFile
{
    std::string ip, company, machine;
    int   backups, insurance, retainer;     // as known to the player: RI_*_UNKNOWN (-1) until the recon file was copied
    int   filesTotal, filesTaken;
    float leverage;
    int   low, high;                        // expected payout band, credits
    int   demand;                           // suggested opening demand
};

// RI_C7_* (c7game.h). Fills the case file when the target is valid.
int   RiExtCheckTarget ( float version, RiExtCaseFile *out );
// Encryption time for the connected system in task manager ticks (60 a second on the starter rig).
int   RiExtEncryptTicks ( float version );
int   RiExtWipeTicks ();
// Locks the system at 'ip' (the player need not be connected any more: an interrupted
// encryption past the half-way mark still locks, partially). RI_C7_*.
int   RiExtLock ( const char *ip, float version, bool partial );
// The backup wipe, while still connected to the locked system with the backup schedule known.
bool  RiExtCanWipe ( const char *ip );
bool  RiExtWipe ( const char *ip );

int   RiExtCountActive ();
int   RiExtMarkedCredits ();                        // marked ransom money still on the books
std::string RiExtSummary ();                        // one line for the tool bar, "" when no case is open

// ---- the Ransom Desk (stage 4 and 5) ---------------------------------------------------------
// Cases are RiExtGet ().cases, by index. Closed cases stay listed while their stolen files are
// still in the gateway's memory.

#define RI_LEAK_PUBLISH     0       // free: market shock, bad press, heat
#define RI_LEAK_RIVAL       1       // sold to the company's strongest rival (dirty money)
#define RI_LEAK_EXCHANGE    2       // sold on the Exchange (its screen does this through the goods provider)

int   RiExtHeld ( const RiExtCase &c );                         // stolen files of the case still in memory
bool  RiExtDeskCanMove ( size_t index, int move );              // RI_MOVE_*
bool  RiExtDeskCanLeak ( size_t index );                        // case closed, data held, not yet leaked or sold
int   RiExtDeskHoursToAnswer ( const RiExtCase &c );
std::string RiExtDeskTitle ( size_t index );                    // "2/3  Company"
std::string RiExtDeskText  ( size_t index );                    // five lines for the window
// Both return a line for the window; ok tells whether it happened.
std::string RiExtDeskMove ( size_t index, int move, bool *ok = NULL );
std::string RiExtDeskLeak ( size_t index, int outlet, bool *ok = NULL );

// ---- incident-response contracts and NPC gangs (extortnpc.cpp) --------------------------------
// A company hit by an NPC gang, or by the player, may post "Contain the ransomware attack" on the
// Uplink BBS. Taking it puts the player on the response team: that case restores faster. Mailing
// the employer once its systems are back up pays the fee.

class Mission;
Mission *RiExtPostIrContract ( const char *company, bool ownVictim );   // NULL when the company has none or one is posted already
void     RiExtWithdrawIrContract ( const char *company );               // takes it off the BBS (not out of the player's missions)
bool     RiExtIrHeld ( const char *company );                           // the player took the contract
bool     RiExtNpcAttacked ( const char *company );                      // an NPC gang has this company's system locked now
int      RiExtNpcActive ();
// Starts an NPC attack now on a company that qualifies (smoke test). Returns the company or "".
std::string RiExtNpcStart ( const char *notCompany );
void     RiExtNpcReset ();                                              // new profile

// Recon knowledge (bit 0 backups, 1 insurance, 2 retainer) and the truth, for the smoke test and the desk.
int   RiExtKnown ( const char *company );
int   RiExtTruthBackups ( const char *company );
int   RiExtTruthInsurance ( const char *company );
bool  RiExtTruthRetainer ( const char *company );
std::string RiExtReconTitle ( const char *company, int which );    // 0 backups, 1 insurance, 2 retainer

#endif
