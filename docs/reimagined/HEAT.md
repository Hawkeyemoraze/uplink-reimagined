# Heat (F-HEAT) and difficulty knobs (F-DIFF)

Shared frameworks from `design/FRAMEWORKS.md`, built with C1.

## Heat

How angry each enemy is at the player, 0 to 100 per faction key:
`feds`, `corp:<company name>`, `agent:<agent name>`, `faction:<id>`.

```cpp
#include "reimagined/heat/heat.h"
RiHeatAdd ( "corp:Acme Systems", 8, "hacked" );
int heat  = RiHeatGet ( "feds" );
int total = RiHeatTotal ();            // hottest + half the second + a quarter of the third, max 100
#include "reimagined/heat/heat_game.h"
int notoriety = RiHeatNotoriety ();    // the hotter of RiHeatTotal and the reactive world's notoriety (B5)
```

| Source | Hook | Heat |
|---|---|---|
| Break-in noticed | `ConsequenceGenerator::ComputerHacked` | corp +8 |
| Traced | `ConsequenceGenerator::CaughtHacking` | corp +15, feds +5 |
| Mission against a company's system | `ConsequenceGenerator::MissionCompleted` | corp +5 |
| Mission that harmed an agent (frame, remove, trace) | same | agent +25 |
| B5 grudges | daily | corp heat is at least `RiWorldCompanyHeat` for the five worst grudges |
| Share price crashed after your hack, ruined company's revenge, professional jealousy | C1 (`DEFENSE.md`) | corp +10, agent +30, agent +12 |

### Tiers (feds and corp heat)

`feds` and every `corp:*` key has five tiers. Reaching a tier sets a **floor**: for a while the
heat cannot be lowered below the tier's entry heat (not by daily cooling, and not by effects that
halve heat, such as a raid). When the floor period ends the tier steps down by one and its own
(shorter) floor starts. Cooling per day also depends on the tier. Values are in
`data/defense/base.json` under `heat.tiers`:

| Tier | Lore | Entry heat = floor | Cooling/day | Floor holds | Threats |
|---|---|---|---|---|---|
| 1 | petty, not worth chasing | 1 | 9 | none | none |
| 2 | local police | 20 | 4 | 10 days | feds may backtrace (`min_heat` 20) |
| 3 | regional police | 40 | 2.5 | 20 days | same, more often as notoriety grows |
| 4 | national agency | 60 | 1.5 | 40 days | same |
| 5 | international | 80 | 0.75 | 90 days | feds may raid (`raid_min_heat` 80) |

A tier 5 manhunt takes roughly five months to cool completely. The `heat_cooling` difficulty knob
(C6) scales both cooling and how fast a floor lapses (Story 1.5, Veteran 0.85, Elite 0.7).

**Big crimes jump tiers.** `heat.tiers.crimes` in the data file: hacking a bank sends feds and
that bank's company to tier 2, a government system sends feds to tier 3, and "named" systems
(Global Criminal Database) go to tier 4. The jump raises heat to the tier's entry heat. A crime
at or below the tier you already hold adds `repeat_heat` (2) instead, so repeat offences do not
snowball. A tier going up posts a news item and a Script Daemon line (feds from tier 2, a
company from tier 3). Rival agents and factions keep the flat `decay_per_day` (2).

API: `RiHeatTier ( key )`, `RiHeatFloorDaysLeft ( key )`, `RiHeatRaiseToTier ( key, tier )`,
`RiHeatTierDaily ( coolingScale, floorScale )`, `RiHeatForget ( key )`. The tier state is saved in
its own block, `"HEAT.tiers"` (v1); `"HEAT.table"` is unchanged. An old save with no tier block
starts every floor fresh at the heat it already has. A liquidated company and a jailed or dead
agent drop to 0 (and lose their tier). `heat.cpp` has no engine dependencies and is covered by
`ri_c1_tests`. There is no screen of its own: the Gateway Monitor shows words, not numbers.

### Getting out early

Two cover-ups work on the tiers (`COVERUP.md`): deleting the case file from the agency that holds it
cuts the floor clock (`RiHeatFloorScale`), and a fall guy takes heat away through the floor so the tier
drops with it (`RiHeatMoveOff`).

## Difficulty knobs

```cpp
#include "reimagined/difficulty/difficulty.h"
float aggression = RiDiff ( "c1_aggression" );     // 1.0 until C6 adds presets
int   minutes    = RiDiffI ( "c1_warning", 15 );
```

Only the API exists so far: every knob is 1.0 unless set with `RiDiffSet`
(tests, and later C6's presets, which will also save them per agent).
