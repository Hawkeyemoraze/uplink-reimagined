// ReImagined (HW): modern hardware, game side. Rules are in hwmodel.h (pure, tested).
//
// Hooks in original code (one line each, marked "ReImagined (HW)"):
//   TaskManager::Update          RiHwTaskCycle         CPU rate, per-tool core caps, GPU ticks
//   TaskManager::CheckCanRun     RiHwProgramBonus      RAM adds program slots
//   InstallHardwareEvent::Run    RiHwInstall           GPU / RAM install, CPU socket check
//   HWSalesScreenInterface       RiHwCanBuy            dims and refuses parts that do not fit
//   Gateway::ExchangeGateway...  RiHwOnGatewayChanged  parts that do not fit the new gateway
//   Game::Load / Game::NewGame   RiHwOnGameLoaded / RiHwOnNewGame  migration, shop resync
//   (tick, core/hooks.h)         power use, heat, the weekly bill

#ifndef _included_reimagined_hwgame_h
#define _included_reimagined_hwgame_h

#include <stddef.h>
#include <string>

class Gateway;
class DataBank;
class Data;
class Sale;
class RiHwModel;
struct RiHwRig;

const RiHwModel &RiHw ();                         // loaded on first use (base data + mods)
RiHwRig          RiHwPlayerRig ();                // what the player's gateway adds up to

// Task manager: sets every running task's hardware ceiling and GPU bonus, returns the CPU
// ticks to hand out this cycle (SvbCycle). cyclespersecond as in TaskManager::Update.
int  RiHwTaskCycle ( int cyclespersecond );
int  RiHwProgramBonus ();                         // extra programs from RAM (can be negative)

// Shop. false + a reason if the part does not fit the player's gateway (or no room).
bool RiHwCanBuy ( const Sale *sale, std::string *reason );

// Install event for hardware types this module owns (CPU check, GPU, RAM). Returns true if it
// handled the sale; 'success' and 'failure' are then set like the original code expects
// (a refused part is refunded 'cost').
bool RiHwInstall ( const Sale *sale, int cost, bool &success, char *failure, size_t failuresize );

// ---- storage and bandwidth -------------------------------------------------------
// File Copier: ticks for a copy that the original charged 'baseticks' for at 1 Gq/s.
int  RiHwCopyTicks  ( int baseticks, bool remote );
// File Deleter, Defrag: ticks for work on 'bank'. Only the player's own banks use the drive.
int  RiHwLocalTicks ( int baseticks, DataBank *bank );
double RiHwStorageFactor ();                      // 1.0 = hard disk
double RiHwFloodFactor ();                        // C7 botnet flood length by bandwidth: 0.8 (1 Gq/s) .. 1.25 (10 Gq/s)

// Auto-arrange (the "Arrange" switch on the Memory screen). When on, a file that does not
// fit any gap although there is enough free space makes the banks close up first, and a
// local delete closes the gap it leaves. Nothing moves while another file tool is working.
bool RiHwAutoArrange ();
void RiHwSetAutoArrange ( bool on );
int  RiHwFindPlacement ( DataBank *bank, Data *file );      // like DataBank::FindValidPlacement, -1 = no room
void RiHwAfterLocalDelete ( DataBank *bank );
void RiHwCreateArrangeButton ( int x, int y, int w, int h );   // Memory screen: "Auto-arrange: ON / OFF", click toggles
void RiHwRemoveArrangeButton ();

// ---- power and heat ----------------------------------------------------------------
// A tick (core/hooks.h) follows the game clock: the gateway's draw is metered and billed
// weekly, and a gateway that draws more than its cooler handles for a minute slows down.
double RiHwThrottle ();                           // 1.0, or the speed factor while overheating
double RiHwPowerDraw ();                          // watts at the last tick
int    RiHwPowerDebt ();                          // unpaid bills; hardware is not sold while this is above 0
int    RiHwLastBill ();
void   RiHwPowerAdvance ( double gameseconds );   // what the tick does, for the smoke test

void RiHwOnGatewayChanged ( Gateway *gateway );   // after ExchangeGatewayComplete
void RiHwOnGameLoaded ();
void RiHwOnNewGame ();

// HW screen: the CPU line ("CPU rating: 218 (8C / 16T)") and the parts block
// (processors, graphics cards, RAM) shown above the devices list.
std::string RiHwCpuLine ( int maxWidth = 0 );    // maxWidth > 0: picks a shorter form that fits (pixels)
std::string RiHwPartsText ();
// Platform line for the gateway purchase screen.
std::string RiHwPlatformText ( const char *gatewayname, int maxcpus );

#endif
