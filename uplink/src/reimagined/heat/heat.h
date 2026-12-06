/*

  ReImagined: heat (F-HEAT, docs/reimagined/design/FRAMEWORKS.md, docs/reimagined/HEAT.md)

  How angry each enemy is at the player, 0 .. 100 per faction key:

      "feds"                  law enforcement
      "corp:<company name>"   a company whose systems the player hit
      "agent:<agent name>"    a rival Uplink agent
      "faction:<id>"          story factions

  This file is the table only: no engine dependencies, unit tested. The
  game side (hooks, daily decay, the link to the reactive world of B5, the
  "HEAT.table" save block) is heat_game.cpp.

      RiHeatAdd ( "corp:Acme Systems", 8, "hacked" );
      int total = RiHeatTotal ();           // the player's notoriety as C1 and C6 see it

  */

#ifndef _included_reimagined_heat_h
#define _included_reimagined_heat_h

#include <stdio.h>
#include <string>
#include <vector>

#define RI_HEAT_MAX             100
#define RI_HEAT_KEY_MAX         160

#define RI_HEAT_KIND_OTHER      0
#define RI_HEAT_KIND_AGENT      1
#define RI_HEAT_KIND_CORP       2
#define RI_HEAT_KIND_FEDS       3
#define RI_HEAT_KIND_FACTION    4

struct RiHeatEntry
{
    std::string key;
    double      heat;
};

int         RiHeatGet    ( const char *key );                               // 0 for unknown keys
void        RiHeatAdd    ( const char *key, double amount, const char *reason = NULL );   // clamped to 0 .. 100
void        RiHeatSet    ( const char *key, double value );
void        RiHeatRaiseTo ( const char *key, double value );                // never lowers
int         RiHeatCount  ();
int         RiHeatTop    ( int n, std::vector<RiHeatEntry> &out );          // hottest first; returns out.size ()

// One number for "how notorious": the hottest faction, plus half of the
// second and a quarter of the third, capped at 100.
int         RiHeatTotal  ();

void        RiHeatDecay  ( double amount );                                 // every faction loses this much; cold entries are dropped
void        RiHeatClear  ();

int         RiHeatKind   ( const char *key );                               // RI_HEAT_KIND_*
std::string RiHeatName   ( const char *key );                               // key without its prefix ("feds" stays "feds")
std::string RiHeatKey    ( int kind, const char *name );                    // e.g. ( RI_HEAT_KIND_CORP, "Acme" ) -> "corp:Acme"

// ---- tiers (docs/reimagined/HEAT.md) ---------------------------------------------
// "feds" and "corp:*" heat has five tiers. Reaching a tier sets a floor: for
// floorDays game days the heat cannot be lowered below the tier's entry heat,
// then the tier steps down by one. Cooling per day depends on the tier.
// Off until the game side calls RiHeatTierConfigSet with enabled = true.

#define RI_HEAT_TIERS           5

struct RiHeatTierConfig
{
    bool    enabled;
    double  entry [RI_HEAT_TIERS + 1];          // [1..5] entry heat, also the floor while the tier holds
    double  decay [RI_HEAT_TIERS + 1];          // [1..5] cooling per game day
    double  floorDays [RI_HEAT_TIERS + 1];      // [1..5] days the floor holds
    RiHeatTierConfig ();
};

typedef void (*RiHeatTierHook) ( const char *key, int from, int to );   // a tier went up (to > from)

void        RiHeatTierConfigSet ( const RiHeatTierConfig &cfg );
const RiHeatTierConfig &RiHeatTierConfigGet ();
void        RiHeatTierSetHook   ( RiHeatTierHook hook );
bool        RiHeatTiered     ( const char *key );                           // feds or corp
int         RiHeatTierOf     ( double heat );                               // tier the heat value falls in, 0 if none
int         RiHeatTier       ( const char *key );                           // the key's tier now, 0 if none
double      RiHeatFloorDaysLeft ( const char *key );
void        RiHeatRaiseToTier ( const char *key, int tier, const char *reason = NULL );   // a big crime: jump to the tier
void        RiHeatTierDaily  ( double coolingScale, double floorScale );    // cool every tiered key; others are left alone
void        RiHeatForget     ( const char *key );                           // heat and tier gone (liquidated company)
// Cover-ups (docs/reimagined/COVERUP.md). FloorScale: the floor's remaining days times factor (0 .. 1).
// MoveOff: takes heat away through the floor (the blame went elsewhere); the tier drops to the one the
// new heat falls in and keeps the shorter of the two floor clocks. Returns the heat actually removed.
void        RiHeatFloorScale ( const char *key, double factor );
double      RiHeatMoveOff    ( const char *key, double amount );

void        RiHeatTierSave   ( FILE *file );
bool        RiHeatTierLoad   ( FILE *file );
void        RiHeatTierClear  ();

void        RiHeatSave   ( FILE *file );
bool        RiHeatLoad   ( FILE *file );

#endif
