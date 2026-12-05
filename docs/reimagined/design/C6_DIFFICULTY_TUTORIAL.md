# C6: Difficulty and tutorial rework

> **TL;DR** Design spec for C6: difficulty presets (Story, Agent = vanilla, Veteran, Elite, Custom) and an interactive tutorial plus manual. Two parts that ship separately (C6-a, C6-b).

Two parts that can ship separately:

* **C6-a Difficulty**: presets chosen when an agent is created (Story, Agent, Veteran, Elite,
  Custom) that scale trace speed, payments, cracking time and AI aggression. The **Agent** preset
  is exactly vanilla.
* **C6-b Tutorial and manual**: a new interactive, data-driven tutorial on a safe practice
  server, chapters for every system including the new ones, and an in-game manual that explains
  each tool and screen.

Slot: `RI_SLOT_C6` (25). Folders: `uplink/src/reimagined/difficulty/` (F-DIFF, see
FRAMEWORKS.md) and `uplink/src/reimagined/tutorial/`. Docs on landing:
`docs/reimagined/DIFFICULTY.md`, `docs/reimagined/TUTORIAL.md`.

The **F-DIFF API** (`RiDiff`) should land early, as its own small PR, with every knob at 1.0, so
features built in Waves 3 and 4 (C1, C5, B4/B5, Script Daemon) read their knobs from the start.
Presets, UI and the vanilla hooks come in C6-a proper.

---

## C6-a Difficulty

### Presets (`data/difficulty/base.json`)
| Knob | Meaning (where it applies) | Story | Agent (vanilla) | Veteran | Elite |
|---|---|---|---|---|---|
| `trace_speed` | divides time between trace hops (`Player::TimeToTrace`) | 0.6 (40% slower traces) | 1.0 | 1.25 | 1.5 |
| `trace_min_seconds` | floor on time per hop (vanilla 2) | 4 | 2 | 2 | 1 |
| `payment` | mission payment and max payment at generation | 1.25 | 1.0 | 0.9 | 0.8 |
| `crack_time` | password breaker, decrypter, B2 cracker ticks | 0.75 | 1.0 | 1.15 | 1.3 |
| `fine` | fines (Pay Fine missions, C3 tap fines) | 0.5 | 1.0 | 1.25 | 1.5 |
| `rating_gain` | Uplink and Neuromancer score changes from missions | 1.0 | 1.0 | 1.0 | 1.0 |
| `security_level` | added to generated corporate systems' security level (new worlds only) | -1 | 0 | +1 | +1 |
| `npc_agent_skill` | NPC agents' mission success chance (AttemptMissionEvent) | 0.8 | 1.0 | 1.1 | 1.25 |
| `c1_aggression` | C1 threat chance | 0.4 | 1.0 | 1.3 | 1.6 |
| `c1_warning` | C1 warning time | 2.0 | 1.0 | 0.9 | 0.75 (never under the C1 minimum) |
| `c1_damage` | C1 strike damage | 0.5 | 1.0 | 1.0 | 1.25 |
| `c3_suspicion_decay` | C3 Social Engineer suspicion fade | 2.0 | 1.0 | 1.0 | 0.75 |
| `c3_tap_discovery` | C3 Route Tap discovery chance | 0.6 | 1.0 | 1.2 | 1.4 |
| `c5_window` | C5 breach window | 1.5 | 1.0 | 1.0 | 0.8 |
| `c5_budget` | C5 maze move budget | 1.5 | 1.0 | 1.0 | 0.85 |
| `b5_consequence` | B5 reactive world severity (news, stock reaction to your hacks) | 0.75 | 1.0 | 1.2 | 1.4 |

**Custom** starts from Agent and shows a slider per knob in a scrolling list (range 0.25 to 2.0,
steps of 0.05). Every knob has a `min`/`max` in the data so mods cannot set nonsense.

Data form:
```json
{ "format": 1,
  "knobs": { "trace_speed": { "min": 0.25, "max": 2.0, "label": "Trace speed", "key": "reimagined.c6.knob_trace_speed" } },
  "presets": [ { "id": "story", "label": "Story", "values": { "trace_speed": 0.6, "payment": 1.25 } } ] }
```
A mod can add knobs (for its own features) and presets.

### Choosing, changing, and achievements
* **Where**: the login screen's new-agent panel, beside A3's Hardcore toggle and B3's NG+ toggle:
  a **Difficulty** button cycling Story / Agent / Veteran / Elite / Custom (Custom opens the
  slider panel). Default: Agent. Option `game_difficulty` remembers the last choice.
* **Latched** in save block `"C6.difficulty"` v1 at the agent's first save (like A3 latches
  Hardcore): preset id + the full knob table (so a later data change does not alter an existing
  agent).
* **Lowering**: in game, the Options screen offers "Lower difficulty" (one step at a time,
  confirmation). Raising is not allowed (it would make achievements cheap the other way round and
  is not needed). Lowering sets `c6.lowered` in the block.
* **Achievements**: A10 rows can require `{"difficulty": {"min": "veteran"}}` (F-COND) and
  `not lowered`. Ship: "By the book" (finish any storyline on Agent or harder), "Elite" (finish
  any storyline on Elite without lowering).
* Hardcore and difficulty are independent.

### Vanilla hooks (one line each, `ReImagined (C6):`)
| File | Where | Change |
|---|---|---|
| `world/player.cpp` | `Player::TimeToTrace` (around line 280 to 305) | divide by `RiDiff("trace_speed")` before the floor; floor uses `RiDiffI("trace_min_seconds", 2)` |
| `world/generator/missiongenerator.cpp` | `MissionGenerator::GenerateMission ( int type )`, after the type switch returns a mission | scale `payment` and `maxpayment` by `RiDiff("payment")`. **Owned by D2-c/B6 in Wave 3**: coordinate, or ask that thread to add the line |
| `interface/taskmanager/passwordbreaker.cpp` | where `numticksrequired` is set (line ~220) | multiply by `RiDiff("crack_time")` |
| `interface/taskmanager/decrypter.cpp` | same idea | same |
| `world/generator/worldgenerator.cpp` | where random company systems get security levels | add `RiDiffI("security_level", 0)` clamped to 1..5 (new worlds only) |
| `world/scheduler/attemptmissionevent.cpp` | NPC success roll | scale by `npc_agent_skill` |
| `world/generator/consequencegenerator.cpp` | fine amounts | scale by `fine` |
| `reimagined/security/securityv2_tools.cpp` (B2) | cracker ticks | `crack_time` |
| `reimagined/c3/serules.cpp`, `taprules.cpp` (C3) | decay and discovery | their knobs |

In the Agent preset every multiplier is exactly 1.0 and every addend 0, and the hooks are written
so that `x * 1.0` is skipped (`if ( k != 1.0f )`), so float rounding can never change vanilla
numbers. A unit test checks this.

### Files
`reimagined/difficulty/{difficulty.h,difficulty.cpp,difficulty_save.cpp,difficulty_panel.cpp,customdiff_interface.cpp}`;
`uplink/content/data/difficulty/base.json`.
Strings: `reimagined.c6.difficulty`, `diff_story`, `diff_agent`, `diff_veteran`, `diff_elite`,
`diff_custom`, `diff_<id>_tip`, `knob_<name>`, `lower`, `lower_confirm`, `custom_title`,
`custom_reset`.
Stats: `c6.agents_<preset>` (created per preset), `c6.lowered`.

### Tests
* Unit (`ri_c6_tests`): preset merge and clamps; Agent preset returns exactly 1.0/0 for every
  knob; latched table survives a data change; lowering order.
* Smoke: `UPLINK_SMOKE_DIFFICULTY=elite` creates an agent; dump of the latched knobs; a connection
  to a traced test server compares hop time with the Agent run (ratio within 5%).
* Save/load: old save without the block plays as Agent.

---

## C6-b Tutorial and in-game manual

### What is wrong with the current one
`interface/taskmanager/tutorial.cpp` (2,123 lines) is three hard-coded scripted tutorials
(`RunTutorial1..3`, steps moved by **Next** clicks and absolute screen positions). It knows nothing
about the new UI (A1 scaling, A4 routes, A5 notes, A7 task manager, B2, C3...), and it is text the
player reads rather than things the player does.

### New design
* **Interactive**: each step says what to do, **highlights** the control to use (a pulsing border
  drawn around an Eclipse button by name) and **waits** until the player has done it (F-COND
  condition), with **Skip step** and **Show me** (Show me moves the highlight and, where safe, opens
  the screen for the player).
* **Safe**: the practice chapters run against the **Uplink Training Range**, a set of servers
  created lazily from `data/servers/c6_training.json` (D2-b format): traces there never complete
  (trace action `disconnect` only, no logs kept against the player, no heat, no fines, `listed:
  false`). Missions are practice missions with 0 pay, flagged so they never count for rating.
* **Chapters** (each 3 to 8 minutes, any order after chapter 1, progress shown as a checklist):

| # | Chapter | Teaches | Practice task |
|---|---|---|---|
| 1 | Your gateway | HUD, clock/date (A6), windows (A8), notes (A5), Save button (A3) | open each panel; write a note |
| 2 | Connecting and bouncing | map (A12), bounce routes, saving and redialling a route (A4) | build a 3-node route to the range, save it, redial |
| 3 | Getting in | password screens, Password Breaker, remembered logins (A4) | break the range's login |
| 4 | Covering tracks | trace tracker, logs, Log Deleter | delete your log on two range servers before a slow trace |
| 5 | Files and missions | file server, copy/delete, BBS missions, mission tracker | complete a practice steal-file mission |
| 6 | Money | bank accounts, transfers, finance screen | move money between two range accounts |
| 7 | Task manager | CPU split, pins, floors/ceilings, starvation (A7) | run two crackers and pin one |
| 8 | Security systems | proxies, firewalls, monitors, Security v2 locks (B2) | bypass a lattice lock |
| 9 | LANs | LAN view, probes, spoofing | reach the range LAN's main server |
| 10 | Records and lookups | DNS Lookup (B8), records, phones (B8), Device Tracker (C3) | find a range person's city |
| 11 | Social and interception tools | Social Engineer, Route Tap (C3) | phish the range company (always succeeds here) |
| 12 | Defence | warning signs, Gateway Monitor, repair (C1; shown once C1 exists) | a scripted harmless intrusion you stop |

* **Entry**: new agents are asked once "Run the tutorial?" (Yes / Later / Classic tutorial). The
  tutorial also has a HUD button (`ri_c6_tutorial`, hidden after all chapters are done unless
  re-enabled in Options) and can be reopened from the manual. **Classic tutorial** runs the old
  `Tutorial` task unchanged.
* **Manual**: a local screen `SCREEN_RI_C6_MANUAL` (C6 local +1) with topics: every software item,
  every hardware type, every remote screen type, and every system feature. Text comes from a new
  optional `"manual"` field on software and hardware rows (`data/software/*.json`, an array of
  lines, D2-a merge rules apply, so mods document their tools) and from
  `data/manual/*.json` for screens and systems. The software shop's description pane gains a
  **Manual** link to the same entry.

### Data form (`data/tutorial/*.json`)
```json
{ "format": 1, "chapters": [
  { "id": "routes", "title": "Connecting and bouncing", "order": 2,
    "setup": [ { "server": "c6_training_gate" }, { "server": "c6_training_relay" } ],
    "steps": [
      { "id": "open_map", "text": "Open the world map.", "highlight": "hud_map",
        "until": { "screen_open": "map" } },
      { "id": "three_hops", "text": "Click three Training Range relays to add them to your route.",
        "highlight": "worldmap_*", "until": { "route_length": { "min": 3 } } },
      { "id": "save_route", "text": "Save the route as 'training'.", "highlight": "ri_a4_save",
        "until": { "stat": "a4.routes_saved", "min": 1, "since_step": true } } ],
    "done": [ { "stat": "c6.chapter_routes" } ] } ] }
```
`highlight` may end with `*` to match a family of button names. `since_step` compares a stat with
its value when the step started. C6 registers the extra conditions it needs (`route_length`,
`since_step`) with `RI_REGISTER_COND`.

### Files
| File | What |
|---|---|
| `reimagined/tutorial/tutorialrunner.{h,cpp}` | Chapter and step state machine, polls F-COND every 0.5 s while a step is active |
| `reimagined/tutorial/tutorial_interface.{h,cpp}` | The floating instruction panel (Skip step, Show me, chapter list), a local screen `SCREEN_RI_C6_TUTORIAL` (C6 local +0) |
| `reimagined/tutorial/highlight.{h,cpp}` | Draws the highlight border after Eclipse draws (one hook in the display path, coordinate with T1/A1 owner) |
| `reimagined/tutorial/manual_interface.{h,cpp}` | Manual screen |
| `reimagined/tutorial/training.{h,cpp}` | Creates the Training Range servers on demand; keeps them out of missions, news, heat, C1 |
| `uplink/content/data/tutorial/*.json`, `data/manual/*.json`, `data/servers/c6_training.json` | Content |

Vanilla hooks: the first-login path where the vanilla tutorial is offered (find it through
`scriptlibrary.cpp`'s tutorial script and `taskmanager.cpp` "Tutorial") gets one line to ask the
new question; `app/opengl.cpp` display (or the A1 present step) gets the highlight draw call.
Heat (F-HEAT), C1 and consequences skip computers flagged as training (`RiIsTrainingServer`).

Save block `"C6.tutorial"` v1: chapters done, current chapter/step, "don't ask again". Profile
file note in `lifetime_stats.txt`: `c6.tutorial_completed 1`, so later agents are not asked again.

Strings: `reimagined.c6.tut_*` for the panel (`tut_title`, `tut_skip`, `tut_showme`,
`tut_chapters`, `tut_done`, `tut_ask`, `tut_ask_yes`, `tut_ask_later`, `tut_ask_classic`),
`reimagined.c6.manual_*` for the manual frame. Chapter text in data with keys
`tutorial.<chapter>.<step>`.

Stats: `c6.chapter_<id>`, `c6.tutorial_completed`, `c6.manual_opened`. Achievement: "Read the
manual" (complete all chapters).

### Dependencies
The tutorial describes the final UI, so it is the last thing built (Wave 5), after A1/A2/A8 and
the C1/C3 tools. F-COND must exist (built by B3 or here). The manual can land earlier: the
`manual` field on software rows can be filled in by each feature as it lands.

### Tests
* Unit (`ri_c6_tests`): chapter JSON validation (every `highlight` names a pattern, every `until`
  parses, chapter order); runner advances on condition; Skip works; save/restore of position.
* Smoke mode `tutorial`: `UPLINK_SMOKE_TUTORIAL=routes` runs chapter 2 with a scripted player
  (the smoke harness clicks the highlighted buttons) and screenshots each step; every chapter in
  CI must finish in under 60 real seconds with the scripted player.
* Manual check: every software row in `data/software/base.json` has a `manual` entry (unit test
  warns, CI does not fail on mod rows).
