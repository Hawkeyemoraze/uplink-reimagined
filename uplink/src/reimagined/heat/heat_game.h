// ReImagined: heat (F-HEAT), the part that touches the game. See heat.h.
#ifndef _included_reimagined_heat_game_h
#define _included_reimagined_heat_game_h

class Person;
class Computer;
class AccessLog;
class Mission;

// Hooks in world/generator/consequencegenerator.cpp. Only the player's deeds count.
void RiHeatOnComputerHacked   ( Computer *comp, AccessLog *al );        // break-in noticed: corp +8
void RiHeatOnCaughtHacking    ( Person *person, Computer *comp );       // traced: corp +15, feds +5
void RiHeatOnMissionCompleted ( Mission *mission, Person *person );     // corp +5, or agent +25 when it harmed an agent

// Once a game day (called by the C1 daily event): decay, the grudges of the
// reactive world (B5) become corp heat, bankrupt companies and jailed or dead
// agents cool to nothing.
void RiHeatDaily ( double decayPerDay );          // decayPerDay is for rival agents and factions; feds and corp heat cools by tier (HEAT.md)

// The player's notoriety as C1 and C6 see it: the hotter of RiHeatTotal and
// the reactive world's notoriety.
int  RiHeatNotoriety ();

#endif
