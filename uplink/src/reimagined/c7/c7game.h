// ReImagined (C7): Ransomware, Botnet_Controller and Update_Implant inside the game.
// Rules: c7rules.h. Design: docs/reimagined/design/C7_CYBERCRIME.md

#ifndef _included_c7game_h
#define _included_c7game_h

#include <string>

// Absolute game time.
long long RiC7MinuteNow ();
int       RiC7DayNow ();

// ---- ransomware ---------------------------------------------------------------------

#define RI_C7_OK            0
#define RI_C7_NOTCONNECTED  1   // not connected to a remote system
#define RI_C7_NOACCESS      2   // needs admin access
#define RI_C7_BADTARGET     3   // wrong kind of system or company
#define RI_C7_LIMIT         4   // too many cases / nodes / implants for this version
#define RI_C7_COOLDOWN      5   // company hardened after an earlier attack
#define RI_C7_EXISTS        6   // already locked / already a node / already implanted
#define RI_C7_SPENT         7   // botnet recovering after a flood
#define RI_C7_TOOSMALL      8   // not enough nodes

// Checks the system the player is connected to; fills a short name for the confirmation.
int  RiRansomCheckTarget ( float version, std::string *name );
int  RiRansomLock        ( float version );                  // RI_C7_*
// One line for the tool bar ("2 cases open, best 41% restored"), "" when none.
std::string RiRansomSummary ();

// ---- botnet (c7botnet.cpp) ---------------------------------------------------------

int  RiBotCheckRecruit ( float version, std::string *name );
int  RiBotRecruit      ( float version );
bool RiBotRenting      ();
void RiBotSetRenting   ( bool on );
int  RiBotCheckFlood   ( std::string *name );                // aims at the connected system, no access needed
int  RiBotFlood        ();
std::string RiBotSummary ();
// Player::TimeToTrace divides by this: 1 normally, the flood's trace multiplier (0.5) while the
// system doing the trace is being flooded.
float RiC7TraceDivisor ( const char *tracerIP );

// ---- supply-chain implant (c7implant.cpp) ------------------------------------------

int  RiImplantCheckTarget ( float version, std::string *vendor );   // admin on a Technology company's internal services machine
int  RiImplantPlant       ( float version );
int  RiImplantSellable    ();                                       // credits the next list would fetch, 0 if none
int  RiImplantSell        ();                                       // credits paid
std::string RiImplantSummary ();
// An incident-response team is combing this company's systems (C7 extortion): an implant not yet
// shipped is found, and the open backdoors of a shipped one are closed. Returns how many things were found.
int  RiImplantSweep ( const char *company );

// ---- shared by the three tools (c7game.cpp) -----------------------------------------

class Computer;

#define RI_RANSOM_LOG_TEXT  "Files encrypted by remote process"      // matched, not translated

void  RiC7LoadTuning ();
float RiC7PayKnob ();                                       // C6 payment x New Game+
void  RiC7Mail ( const char *from, const char *subject, const char *body );
void  RiC7LeaveLog ( Computer *comp, const char *text );    // suspicious log from the player's ghost
bool  RiC7HasLog ( Computer *comp, const char *text );
bool  RiC7RemoveLog ( Computer *comp, const char *text );
void  RiC7CorpHeat ( const char *company, int amount, const char *why );
void  RiC7Fine ( const char *company, int credits, const char *reason );
void  RiC7Pay ( int credits, const char *reason, const char *source );   // account + C8 dirty money
bool  RiC7ProtectedCompany ( const char *name );            // agency, player, state, banks, plot companies
int   RiC7ConnectedAdmin ( Computer **out );                // RI_C7_OK when admin on the connected system
Computer *RiC7ComputerAt ( const char *ip );
int   RiC7HighestSecurity ( Computer *comp );             // highest security system level, 0..5
int   RiC7LifestylePayMod ( const char *company );        // % from the company's B5 lifestyle
void  RiC7AttackNoticed ( const char *company );          // pentest feature: the player attacked this company

// Work that runs once a game day / every frame, registered by each tool's engine file.
typedef void (*RiC7HookFn) ();
struct RiC7DailyRegistrar { RiC7DailyRegistrar ( RiC7HookFn fn ); };
#define RI_C7_DAILY(fn) static RiC7DailyRegistrar g_c7daily_##fn ( fn )
struct RiC7HourlyRegistrar { RiC7HourlyRegistrar ( RiC7HookFn fn ); };
#define RI_C7_HOURLY(fn) static RiC7HourlyRegistrar g_c7hourly_##fn ( fn )

#endif
