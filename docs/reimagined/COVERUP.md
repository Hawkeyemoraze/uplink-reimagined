# Cover-ups: case file scrubbing and fall guys

> **TL;DR** Two ways out of the heat tiers of `HEAT.md`, both done by hacking records. Deleting your
> **case file** from the agency that holds it halves the time the tier is locked in. Planting evidence
> on another agent (a **fall guy**) moves heat off you, and the tier drops with it. Both can go wrong.

Code: `uplink/src/reimagined/coverup/` (`coverrules.*` rules and saved state, no engine dependencies;
`coverup_game.cpp` the game side; `coverup_smoke.cpp`). Tunables: `data/coverup/base.json`.
Tests: `ri_coverup_tests`, smoke mode `coverup`. In-game help: Manual, "Case files and fall guys".

## Case file

While the feds hold **tier 2 or more**, a data file `casefile_<handle>` sits in the *Case archive*
(a normal file server) of every agency running the hunt:

| Feds tier | Copies on | Getting in |
|---|---|---|
| 2, 3 (local, regional police) | Metropolitan Police Records | password, monitor 1, slow trace, a fine if traced |
| 4 (national agency) | National Crime Directorate | password + elliptic-curve cypher, proxy 2, firewall 2, monitor 3 |
| 5 (international) | International Warrant Registry, National Crime Directorate, Metropolitan Police Records | the Registry: cypher, proxy 4, firewall 4, monitor 5, fast trace |

The servers belong to "Government" and are created the first time a case needs them, so existing
profiles get them too. When a case opens or moves up, an informant mails where the file is and the
links are added.

- **Scrub**: once every copy for the current tier is deleted, the tier's remaining floor days are
  multiplied by `scrub_floor_factor` (0.5). Heat itself does not change. A news item reports lost
  police records. Detection runs on the hourly tick.
- **Once per tier**: a scrubbed tier is not given a new file. When the tier steps down (or goes up),
  a new file is opened and can be scrubbed again. Scrubbing every step of a tier 4 case takes about
  35 days of floors instead of 70.
- **Traced** (caught, by active trace or through the logs) on a holder while the case is open: the
  feds go up `caught_tier_jump` (1) tier, with a full new floor, and the file is rewritten for the
  new tier. At tier 5 it adds 10 heat instead.
- The holders are government systems, so the existing big-crime rule applies as well: logs left
  behind and noticed send the feds to tier 3.

Corporate heat has no case file; only the feds keep one.

## Fall guy

1. **Name them.** At the Global Criminal Database, add a conviction to another agent's record
   (the existing *Add* box). Any free world agent works, and so do the four roster rivals of
   `RIVALS.md`: the hourly tick makes each of them a citizen the way the world generator does
   (home computer, phone, records in all three databases), because the original mission generator
   expects a person behind every criminal record. They stay plain people, not `Agent` objects. An informant mails the agent's gateway
   address; the gateway is created if needed and added to the links (as Counter_Trace V3 would).
2. **Make the logs agree.** Before the review `review_hours` (24) later, use the Log Modifier on
   systems you hit and rewrite your own entries so they come from that address. A system counts
   when it holds a visible log by the player whose source is the fall guy's gateway.
3. **Review.** Feds heat moves off the player: `gcd_heat` (10) + `system_heat` (6) per forged
   system, up to `max_systems` (5), at most `max_heat` (40). It goes through the floor: the tier
   becomes the one the new heat falls in, keeping the shorter floor clock. Each company that owns
   a forged system loses `corp_heat_per_system` (12) heat per system. News names the agent as a
   suspect. If the conviction was removed before the review, nothing happens.
4. **Watch.** For `watch_days` (21) the agent may find out: per day
   `discovery_chance_per_day` (0.03) x `frame_discovery` knob x (0.5 + skill / 100). Skill is the
   roster rival's skill, or Uplink rating x 6 for other agents. That is about 47% over the three
   weeks for an average agent, 61% on Elite, 32% on Story.

| Outcome | What happens |
|---|---|
| Never discovered | The moved heat stays moved. |
| **Discovered** | `return_fraction` (0.5) of the moved heat comes back. The agent's heat for the player is raised to `retaliation_heat` (60), a roster rival gains `retaliation_grudge` (40) and stops being an ally, and they start a C1 threat at once with the short warning (if another threat is running, their heat brings them later). They mail the player; news reports the forged evidence. |
| **Caught forging** | Traced at the GCD, or on a system that holds a forged log, while a fall guy is planted or standing: all moved heat comes back, the feds jump to at least tier `forgery_tier` (4) and at least one tier up, and the agent retaliates as above. |

One fall guy at a time, and `cooldown_days` (30) between them.

## Difficulty knobs

| Knob | Effect | Story / Veteran / Elite |
|---|---|---|
| `scrub_effect` | scales the part of the floor a scrub removes (left = 1 - (1 - 0.5) x knob, at least 0.1) | 1.3 / 0.9 / 0.75 |
| `frame_discovery` | scales the daily discovery chance | 0.6 / 1.2 / 1.5 |

Agent is 1.0 for both.

## Script Daemon and news

Daemon topics: `cover.case_open`, `cover.copy_gone`, `cover.scrubbed`, `cover.case_caught`,
`cover.planted`, `cover.reviewed`, `cover.stuck`, `cover.discovered`, `cover.caught`,
`cover.withdrawn`, `cover.one_at_a_time`. Everything the player must know also arrives by mail,
because the Daemon may not be installed. News: lost police records, the agent questioned, the agent
cleared, the hacker caught planting evidence. All text goes through `UT()` (`reimagined.cover.*`).

## API

```cpp
#include "reimagined/coverup/coverup_game.h"
RiCoverOnConvictionAdded ( name );      // GCD record screen (one marked line)
RiCoverOnCaughtHacking ( comp );        // from RiHeatOnCaughtHacking
RiCoverTick ();                         // hourly notification (F-HEAT slot)
#include "reimagined/heat/heat.h"
RiHeatFloorScale ( "feds", 0.5 );       // floor days left x factor
RiHeatMoveOff ( "feds", 22 );           // lowers heat through the floor, returns what was removed
```

## Saves

Block **`HEAT.cover` v1**: the open case (tier, holders that still have a copy, scrubbed flag), the
fall guy (stage, name, gateway, clocks, heat moved) and counters. Golden fixture:
`tests/reimagined/fixtures/saveblocks/HEAT.cover.v1.rixc`. An old save without the block opens a
case on the first tick if the feds are at tier 2 or more. The case files and servers are ordinary
world objects in the vanilla save.

## Files outside `reimagined/coverup/`

- `reimagined/heat/heat.cpp`, `heat.h`: `RiHeatFloorScale`, `RiHeatMoveOff`; `heat_game.cpp`: one call.
- `reimagined/defense/defense_game.cpp`: `RiDefenseRivalGateway` (gateway of any agent).
- `interface/remoteinterface/criminalscreen_interface.cpp`: one marked line in `AddConvictionClick`.
- `data/difficulty/base.json`: two knobs. `data/manual/coverup.json`: the manual topic.

## Verification

```sh
cmake -S tests/reimagined -B build/tests-reimagined -G Ninja
cmake --build build/tests-reimagined --target ri_coverup_tests && build/tests-reimagined/ri_coverup_tests
tools/ci/smoke-linux.sh build/linux/bin build/smoke coverup
```
