# Rival goals

> **TL;DR** The four named rivals no longer just roll a skill number and fire a canned shock. Each one
> holds a **goal** for several days: chase contracts, raid a company in their turf, shadow a company the
> player hit, or frame the player. Raids are paid by the victim's treasury (`WORLDECON.md`), hurt its share
> price and leave a **trace** the player can follow. A frame plants a forged log that the player scrubs.

Code: `uplink/src/reimagined/rivals/` (`rivalgoals.*` rules, saved state and tuning, no engine dependencies;
`rivalgoals_game.cpp` the game side and the bot command; `rivalgoals_smoke.cpp`). Tests: `ri_rivalgoals_tests`,
smoke mode `rivalgoals`. Roster, income model and grudges stay as in `RIVALS.md`.

## Goals

Each game day an idle rival (after a 1 to 4 day pause) picks a goal:

| Goal | Chosen when | Target | Effect on others |
|---|---|---|---|
| `earn` | default, and when nothing else fits | none | the rival's claim weight on the Uplink board gets +60 (it bids harder) |
| `hit` | about half the time | a trading, unprotected company in the rival's sector or turf, richer and bigger preferred, one in a cash crunch avoided | claim weight -25 (busy raiding) |
| `shadow` | the player hit a company within 30 days (corp heat >= 5 or a completed contract against it) | that company | claim weight -25 |
| `frame` | as `shadow`, when aggression >= 55 and grudge >= 15 | that company | claim weight -25 |

Allies never shadow or frame. A goal needs 2 to 6 days of progress (higher skill, faster; `npc_agent_skill`
scales the daily chance) and is dropped if its target becomes protected, suspended.
Contracts: the global claim cap, the four-contract floor and the protected-content rules of `RIVALS.md` still
decide whether a claim happens at all; goals only move the weights.

## A raid

On completion the victim pays through `RiWorldEconAuthorise` (flow `other`), at most
`payBase + payPerSize x size + skill x 8` and never above the income cap, so a company with no cash pays
nothing and the rival gets nothing. The rival's money, score, notoriety and raid count rise. Then:

* **Log**: a log on the company's *Internal Services Machine*. A rival who is a citizen (the cover-up tick makes
  them one) leaves it under their real name as a suspicious log, so the original game notices it, writes the
  news, moves the price and may post a trace-the-hacker contract. Otherwise the log is a plain note and the
  market shock is applied directly.
* **News**: a careless trail (strength >= 60) names the handle; weak ones give an anonymous story one time in three.
* **Trace** (`rivals traces`): strength 5 to 95, mostly `100 - skill` plus luck. At strength 40 or more and
  Uplink rating >= `contact_min_rating`, an informant mails the rival's gateway (70% chance) and it joins the
  player's links, ready for the Counter_Trace / home-server flow of `RIVALS.md`. Weaker trails go cold.

## Framing the player (and scrubbing it)

A `frame` raid also plants a log that looks like the player's, plus `frame_heat` (8) corp heat on the company
and 3 feds heat when a case is open (feds tier 2 or more). An informant mails the company. The log is not
marked suspicious (the original game would arrest the player over it); the heat is the whole consequence.
Delete the log with a Log Deleter (or change it with the Log Modifier): the next daily check gives the heat back.
This is the same trade as the case file in `COVERUP.md`, seen from the other side: the player can frame a rival
there, and a rival can frame the player here. A rival framed by the player gets grudge (COVERUP) and so
becomes likelier to pick `frame` itself.

## Save

Extension block `B3.goals` v1: counters, per-rival goal (by roster id), hunts, traces. Fixture:
`tests/reimagined/fixtures/saveblocks/B3.goals.v1.rixc`. Old saves simply start with no goals.

## Bot control and automated testing

| Command | Effect |
|---|---|
| `rivals list` | per rival: status, goal, target, progress, money, score, grudge, notoriety, contracts, raids; then totals |
| `rivals traces`, `rivals hunts` | traces (strength, framed, forged log present, followed, scrubbed) and the player's remembered hits |
| `rivals hit <company>` | act as if the player just hacked it (heat and hunt) |
| `rivals goal <handle> earn\|hit\|shadow\|frame [company]` | give a rival a goal now |
| `rivals step <days>` | run the real world (10-minute steps, all notifications) |
| `rivals follow <n>` / `rivals scrub <n>` | follow trace n to the gateway / delete its forged log like the Log Deleter |
| `rivals grudge <handle> <n>` | add grudge |

Scenarios: smoke mode `rivalgoals` (`tools/ci/smoke-linux.sh build/linux/bin build/smoke rivalgoals`, and
`tools\playtest.bat -Modes rivalgoals` on Windows; also in the `standard` and `full` suites), and
`tools\bot\scenarios\rivals.ps1 -Dir C:\temp\bot` for a running, logged-in game.
