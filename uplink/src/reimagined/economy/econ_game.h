// ReImagined (Batch 4): economy pacing in the game. Rules in econrules.h, saved state in
// econstate.h, design in docs/reimagined/ECONOMY.md.
//
//   econ_game.cpp     tuning, the hourly step, line plans and their bills, effect getters
//   econ_fixer.cpp    the fixer (contact, offers by mail, phone actions, jobs)
//   econ_fronts.cpp   front companies (stakes, shells, weekly income, laundering, regulator risk)
//   econ_chains.cpp   employer chains (named employer, trust, endings)
//   econ_screen.cpp   the Accounts screen (toolbar button "Accounts")
//
// Hooks in other code (one marked line each): File_Copier ticks (hwgame.cpp), flood bandwidth
// (defense_game.cpp), route latency and the reroute window (bounce_game.cpp), the regulator's
// chance (trading.cpp, via RiTrading::riskFn), "Make it a front" on the Stock screen's trade page.

#ifndef _included_reimagined_econ_game_h
#define _included_reimagined_econ_game_h

#include <stdint.h>
#include <string>
#include <vector>

#include "reimagined/economy/econrules.h"
#include "reimagined/economy/econstate.h"

const RiEconTuning &RiEconGetTuning ();          // data/economy/*.json, loaded on first use
// Data text through UT: key is "reimagined.econ.<key>", English is the text from the JSON, so a mod without a locale entry keeps its own words.
std::string RiEconTr ( const std::string &key, const std::string &english );
std::string RiEconPlanName ( const RiLinePlan &lp );
void   RiEconReloadTuning ();

bool    RiEconGameUp ();
int64_t RiEconHourNow ();                         // game hours (30-day months), like the market
int     RiEconPlayerRating ();
int     RiEconPlayerBalance ();
void    RiEconMail ( const char *from, const std::string &subject, const std::string &body );
std::string RiEconMoney ( long long credits );    // "12,000c"
std::string RiEconDateIn ( int64_t hours );        // short date this many game hours from now

class Company;
class Computer;
class Mission;
// A listed, trading company (market data), preferring the given sectors; NULL if none.
// 'exclude' is never picked. 'shady' prefers ruthless / investigated / distressed companies.
Company  *RiEconPickCompany ( const std::vector<std::string> &sectors, const char *exclude, bool shady = false );
// A running computer of one of the COMPUTER_TYPE_* bits in 'mask' owned by 'company'; NULL if none.
Computer *RiEconCompanyComputer ( const char *company, int mask );
Mission  *RiEconFindPlayerMission ( const std::string &desc, const std::string &employer );
bool      RiEconPlayerHasProgram ( const std::string &name );
void      RiEconRemoveFromBBS ( Mission *m );

// Runs every economy step due up to now (bills, fronts, fixer, chains). The hourly notification
// calls it; the pacing smoke and tests call it after moving the clock.
void RiEconHourly ();

// ---- 4.1 line plans and redundant uplinks ----------------------------------------------------
RiEconBillState &RiEconBills ();
int  RiEconPlan ();
int  RiEconUplinks ();
// Changes the service from now on. The weekly bill follows what is set when it is posted.
bool RiEconSetService ( int plan, int uplinks, std::string *message );
double RiEconBillGrowth ();                      // ReImagined: bills grow with the Uplink rating (pick 6B)
int  RiEconWeeklyCostNow ();                       // with the difficulty knob
void RiEconBillsStep ( int64_t hour );

// Effects (1.0 = no change). Safe to call outside a game.
double RiEconCopyFactorNow ();                     // remote File_Copier ticks
double RiEconFloodFactorNow ( double floodFactor ); // bandwidth left during a flood
double RiEconLatencyFactorNow ();                  // bounce latency penalty
double RiEconRerouteFactorNow ();                  // reroute countdown

// ---- 4.2 the fixer -----------------------------------------------------------------------------
RiFixerState &RiFixer ();
int  RiFixerTierNow ();                            // RiFixerTierFor for the player now
void RiFixerStep ( int64_t hour );
bool RiFixerMakeOffer ( std::string *why );        // force an offer now (smoke, cheats)
bool RiFixerAccept ( std::string *why );           // the phone's "I'll take it"
void RiFixerDecline ();
std::string RiFixerStatusLine ();

// ---- 4.3 fronts ----------------------------------------------------------------------------------
RiFrontsState &RiFronts ();
bool RiFrontOwned ( const char *company );
int  RiFrontStakeCost ( const char *company, int *shares );   // credits to buy what is missing + the setup fee; -1 if not possible
bool RiFrontBuyStake ( const char *company, std::string *message );
bool RiFrontCreateShell ( std::string *message );
bool RiFrontGiveUp ( int index, std::string *message );
long long RiFrontLaunder ( int index, long long want, std::string *message );
int  RiFrontWeeklyNow ( int index, double *health );  // what it would pay this week
void RiFrontsStep ( int64_t hour );
void RiFrontsSettleWeek ();                        // one weekly settlement now (pacing)

// ---- 4.4 employer chains ------------------------------------------------------------------------
RiChainsState &RiChains ();
bool RiChainStart ( const char *chainid, std::string *why );   // post stage 1 now (smoke, cheats)
void RiChainsStep ( int64_t hour );
void RiChainsUpdate ();                            // every frame-ish: issue pending stages, notice vanished missions
std::string RiChainStatusLine ();

// ---- pacing (market_pacing.cpp, RI_PACING_ECON=1) ------------------------------------------------
void RiEconPacingBegin ( std::vector<std::string> &lines );
void RiEconPacingDay ( int day );
bool RiEconPacingReport ( std::vector<std::string> &lines, std::string &error );

#endif
