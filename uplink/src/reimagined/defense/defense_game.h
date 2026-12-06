/*

  ReImagined (C1): defensive gameplay inside the game.
  Design: docs/reimagined/design/C1_DEFENSIVE.md, doc: docs/reimagined/DEFENSE.md

  Rivals and the companies the player hit come after the player's gateway.
  Rules are in defenserules.h, saved state in threats.h; this is everything
  that touches the World: the clock, warning signs (monitor log, informant
  mail, inbound trace alert), the strikes, damage and repair, hardening
  hardware, the rival's gateway for the counter-hack, daemon commentary and
  the daily roll.

  Other features:

      RiDefenseStartThreat ( "corp:Acme Systems" );             // B4/B5: someone hires a rival out of spite
      if ( RiDefenseUnderAttack () ) ...                        // Script Daemon, HUD

  */

#ifndef _included_defense_game_h
#define _included_defense_game_h

#include <string>

#include "reimagined/defense/threats.h"

// --- clock and configuration --------------------------------------------------------

long long          RiDefenseNow ();                 // game minutes (30-day months, like the market's hours)
const RiDefConfig &RiDefenseConfig ();              // data/defense/*.json over the defaults

// --- for other features ---------------------------------------------------------------

// Starts a threat by this heat key ("agent:<name>", "corp:<name>", "feds").
// strike = RI_STRIKE_NONE lets the rules choose. Refused (false) while another
// threat is active or when no strike fits. The warning signs always come first.
bool RiDefenseStartThreat ( const char *heatkey, int strike = RI_STRIKE_NONE, bool shortWarning = false );

// C3 Route Tap V3: a captured rival's traffic reveals their gateway. Creates it if needed,
// adds it to the links and returns its address ("" when this agent is not a known rival).
std::string RiDefenseLearnRivalIp ( const char *agentName );

// COVERUP: the gateway of any agent the player wants to pin a crime on. Makes them a known rival,
// creates the gateway if needed and adds the link. "" when they are in jail.
std::string RiDefenseRivalGateway ( const char *agentName, const char *alias );

bool RiDefenseUnderAttack ();                       // a strike is running right now
bool RiDefenseInboundTrace ();                      // the HUD should show an inbound trace
int  RiDefenseThreatLevel ();                       // RI_THREATLEVEL_*, what the monitor's Threat line says

// --- hooks in the original code -----------------------------------------------------------

double RiDefenseBandwidthFactor ();                                 // Gateway::GetBandwidth: 1.0 unless flooded
bool   RiDefenseRefuseRun ( const char *name, float version );      // TaskManager::RunSoftware: true = corrupted, message shown

// --- the player's gateway ---------------------------------------------------------------------

int  RiDefenseFirewallTier ();                      // 0 .. 3
bool RiDefenseHasIntrusionMonitor ();
bool RiDefenseHasBackupArray ();

// --- actions (Gateway Monitor, tools) -----------------------------------------------------------

bool RiDefenseDisconnectIntruder ( std::string *why = NULL );
int  RiDefenseRepairCost ( int damageIndex );                           // -1: cannot be repaired
bool RiDefenseRepair     ( int damageIndex, std::string *why = NULL );
bool RiDefenseBuyHardware ( const char *name, std::string *why = NULL );
bool RiDefenseOwnsHardware ( const char *name );
bool RiDefenseReportRival ( int rivalIndex, std::string *why = NULL );  // needs their case notes on the gateway
bool RiDefenseHasCaseNotes ( int rivalIndex );

void RiDefenseNoteFilterRunning ( float version );                      // Traffic_Filter, every tick while it runs
// Counter_Trace: adds work (0 .. 1 of one level). Returns the level reached so
// far, or -1 when there is nothing to trace.
int  RiDefenseCounterTrace ( float version, double work );
// Gateway_Scan: returns the number of problems found (corrupted programs,
// planted files, which it removes).
int  RiDefenseGatewayScan ();
bool RiDefenseFrameStanding ();                 // a frame record is planted and not yet cleared

// --- text ---------------------------------------------------------------------------------------

std::string RiDefenseAttackerLabel ();                      // as much as the player knows about the attacker
std::string RiDefenseLogText ( const RiDefLog &entry );     // one monitor log line
std::string RiDefenseStrikeName ( int strike );
bool        RiDefenseMonitorUnlocked ();                    // HUD button: any C1 hardware or any threat so far

// --- engine ----------------------------------------------------------------------------------------

void RiDefenseUpdate ( long long now );             // the state machine (frame tick, self test)
void RiDefenseDaily ();                             // once a game day

// In-game self test for the smoke tests. Restores its own state, the heat
// table, the inbox, the balance and the gateway's files.
bool RiDefenseSelfTest ( std::string &report );

// Headless simulation: plays 'days' game days of a notorious agent who never
// defends, minute by minute through the real engine (with two eight-hour time
// jumps a week), and checks every strike against the fairness rules: two
// distinct warning signs and the full warning time, one threat at a time, the
// cooldown. One line per threat goes to the log ("C1SIM ..."); 'report' gets
// the summary. Raids are left out (a real seizure would end the game it runs
// in). Restores the clock, its own state, heat, inbox, missions, balance, the
// gateway's files and the criminal record.
struct RiDefenseSimResult
{
    int threats, strikes [RI_STRIKE_COUNT];
    int unfair;                     // strikes that broke a fairness rule (must be 0)
    int minWarning, maxWarning;     // game minutes from first notice to strike
    int minSigns;
    int jumps;                      // time jumps made
    int landed, stopped;            // strikes that did damage / that were beaten by the world (clean logs)
    int daysToFirst;                // game days before the first threat, -1 if none
};
bool RiDefenseSimulate ( int days, double aggression, RiDefenseSimResult &result, std::string &report );

// Smoke-test helpers. Showcase: a made-up attack in progress for a screenshot
// of the Gateway Monitor (on), then the real state again (off). LeaveThreat:
// heat and a threat in its warning stage for the save/load round trip;
// Facts: one number that must be the same after loading.
void RiDefenseSmokeShowcase ( bool on );
void RiDefenseSmokeLeaveThreat ();
int  RiDefenseSmokeFacts ();

#endif
