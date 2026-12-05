# Conditions, correspondence and story beats (F-COND, F-MAIL, F-BEATS)

> **TL;DR** Story is data: conditions (F-COND), mail/phone correspondence (F-MAIL) and story beats (F-BEATS) are JSON under `data/`. Read section 1 first (everything else uses it), then 3 for writing a storyline. Sections 4 and 5 describe the shipped storylines and New Game+. *Hooks in original files* lists the engine edits.

Contents: [1. Conditions](#1-conditions) · [2. Correspondence](#2-correspondence) · [3. Storylines](#3-storylines) · [4. The shipped storylines (B3)](#4-the-shipped-storylines-b3) · [5. Endings, playing on and New Game+](#5-endings-playing-on-and-new-game) · [Hooks in original files](#hooks-in-original-files) · [Testing](#testing) · [Story delay option](#story-delay-option)

Three small frameworks that let a storyline be written as data. The specs are in
`design/FRAMEWORKS.md`; this page is the reference for what was built.

| Part | Code | Data | Save block |
|---|---|---|---|
| Conditions | `reimagined/cond/` | used inside the other two | none (`CORE.agentstats` for per-agent counters) |
| Correspondence: contacts, mail with replies, phone calls | `reimagined/corresp/` | `data/contacts/*.json` | `CORRESP.state` |
| Story beats and story missions | `reimagined/story/` | `data/story/*.json`, `data/story/servers/*.json` | `B3.story` |
| Endings and New Game+ | `reimagined/ngplus/` | `data/ngplus/*.json` | `B3.ngplus` (profile: `ngplus.txt`) |

The rules of each part (`cond.cpp`, `corresp.cpp`, `replies.cpp`, `phonecall.cpp`,
`storyrules.cpp`, `actions.cpp`) have no engine dependencies and are unit tested
(`ri_cond_tests`, `ri_corresp_tests`, `ri_story_tests`). The game side is in the
`*_game.cpp` files. The smoke mode `story` runs a built-in storyline in the real game.

Mods use the same folders: a mod's `data/story/x.json` adds a storyline, and an entry
with the same `id` replaces the base one (`"remove": true` deletes it).

## 1. Conditions

A condition is JSON. `true` and `false` are constants; an object with several keys means
all of them; `{"all": [...]}`, `{"any": [...]}` and `{"not": ...}` combine. A key nobody
registered makes the whole condition false and prints one `DATA` warning.

| Key | Arguments | True when |
|---|---|---|
| `flag` | name, or `{name, value / min / max}` | the story flag is set (or in range) |
| `stat` / `agent_stat` | `{key, min, max}` | lifetime (profile) / per-agent counter is in range |
| `connected_to` | server name or IP | the player is connected to it |
| `route_through` | `{server}` | the current bounce route passes through it |
| `logged_in` | `{server, security_max}` | connected with that access level or better |
| `file_on` | `{server, title / prefix}` | a file is in the server's databank |
| `file_on_gateway` | `{title / prefix}` | a file is in the player's memory |
| `log_on` | `{server, from_ip, contains}` | a log on the server matches (`from_ip: "player"`) |
| `record` | `{server, name, field, equals / contains}` | a record field matches |
| `person` | `{name / role, status}` | `alive`, `jailed` or `dead` |
| `money` | `{min, max}` | the player's balance is in range |
| `rating` | `{uplink_min, neuromancer_min, neuromancer_max}` | rating numbers or names |
| `software` / `hardware` | `{name, version_min}` / `{name}` or `{type, value_min}` | the player owns it |
| `running` | program name | a task with that name is running |
| `screen_open` / `remote_screen` | name / `{server, type, index}` | a local panel / remote screen is showing |
| `mail_received` | `{from, subject_contains}` | such a mail is in the inbox |
| `mission` | `"storyline.id"` or `{id, state}` | story mission is `offered`, `accepted`, `done` (default), `failed`, `none` |
| `date_after` | `"+2d"` (after the current beat or storyline start) or `{year, month, day, hour, minute}` | game time has passed |
| `loyalty` | `arc`, `arunmor`, `lattice`, `none` | the player's side |
| `heat` | `{faction, min, max}` | company heat (B5 world state) or a story faction's heat |
| `difficulty` | `{min, max}` of `story`, `agent`, `veteran`, `elite` | C6 level (provider hook; `agent` until C6 lands) |
| `beat` / `storyline` / `var` | `"id"` / `"id"` / `{name, equals}` | a beat has run / a storyline has started / a storyline variable matches |
| `vanilla_act` | `{act, scene}` or `{at_least: [act, scene]}` | where the Revelation plot is |
| `plot` | `arc_busted`, `release_failed`, `release_uncontrolled` | a plot outcome |
| `infected_count` | `{min, max}` | number of machines carrying Revelation |
| `tap_on` | server name or IP | a C3 Route Tap of the player's is installed there |

Text arguments expand `{cast:role}`, `{var:name}`, `{player}`, `{date}`, `{ip:Server Name}`
and `{money:12000}`. Durations are `+30m`, `+3h`, `+2d` or a number of minutes.

C++: `RiCondParse` once, `RiCondEval` often; `RiCondCheck ( json )` for one-off checks.
A new key is one line in its own file: `RI_REGISTER_COND ( "my_key", MyFn );`.

## 2. Correspondence

`data/contacts/*.json` (and the same three arrays inside a storyline file):

```json
{ "contacts": [ {
    "id": "lattice.wren", "name": "Wren", "address": "wren@lattice.net",
    "photo": 7, "voice": 2, "phone": "auto",
    "known": false,
    "answers_calls": { "flag": "b3.lattice.joined" },
    "calls": [ { "dialogue": "wren.second", "when": { "flag": "x" } }, "wren.first" ],
    "default_reply": { "subject": "Not now", "body": "Later, {player}.", "delay": "+30m" },
    "expects": [ { "id": "log", "once": true,
                   "when": { "attachment_title": "Export log" },
                   "do": [ { "set_flag": "got_log" }, { "mail": "wren.thanks" } ] } ] } ],
  "dialogues": [ { "id": "wren.first", "contact": "lattice.wren", "lines": [
      { "id": "a", "say": "Do you want in?", "choices": [
          { "text": "I'm in.", "next": "b", "actions": [ { "set_flag": "joined" } ] },
          { "text": "No.", "end": true } ] },
      { "id": "b", "say": "Good.", "end": true } ] } ],
  "mails": [ { "id": "wren.thanks", "from": "lattice.wren", "subject": "Thanks",
               "body": [ "Paragraph one.", "Paragraph two." ], "delay": "+1h",
               "give_link": "Night Owl Exchange",
               "give_code": { "server": "Night Owl Exchange", "account": "admin" },
               "attach": { "title": "key", "size": 2, "encrypted": 0 } } ] }
```

- A contact is an ordinary `Person` created on first use, so older saves gain it. An
  **exclusive** contact (the default, except for `internal@...` addresses) takes every mail
  the player sends to it. Mail that matches no `expects` entry gets the default reply. A
  non-exclusive contact passes unmatched mail on to the original game.
- `expects.when` matches the player's mail: `subject_contains`, `body_contains`,
  `attachment_title`, `attachment_prefix`, `allow_encrypted`, and `cond` (a condition).
  An encrypted attachment that would otherwise match gets a "decrypt it first" reply.
- Mail with a `delay` waits in a saved queue. `{ "mail": "id" }` or
  `{ "mail": { "template": "id", "subject": "override" } }` sends one.
- The **Phone** toolbar button appears once a contact is known. It lists known contacts
  with Mail and Call. `{ "call": { "dialogue": "id" } }` rings the player; an ignored call
  can be returned from the list. A contact who is dead or jailed does not answer.
- Actions: `mail`, `call`, `know_contact`, `hostile`.

## 3. Storylines

`data/story/<id>.json`:

```json
{ "storyline": {
    "id": "echoes", "act": 107,
    "start": { "vanilla_act": { "at_least": [ 6, 3 ] } },
    "cast": { "mole": "random_agent", "chief": "contact:arunmor.chief" },
    "on_start": [ { "set_var": { "name": "target", "value": "Some Server" } } ],
    "missions": [ {
        "id": "e1", "title": "Trace the residue", "employer": "Arunmor", "contact": "{cast:chief}",
        "payment": 12000, "difficulty": 6, "min_rating": 0, "bbs": false,
        "details": "BBS text", "full_details": "Text after acceptance",
        "complete": { "not": { "file_on": { "server": "{var:target}", "title": "Revelation" } } },
        "fallback": { "flag": "x" },
        "reply": { "to": "{cast:chief}", "attachment_title": "Ledger" },
        "fail_when": { "flag": "blown" }, "deadline": "+2d",
        "on_accept": [], "on_done": [], "on_fail": [],
        "links": [ "Some Server" ] } ],
    "beats": [
      { "id": "intro", "do": [ { "mail": "e.intro" }, { "mission": "e1" } ] },
      { "id": "next", "after": { "mission": "e1", "state": "done", "delay": "+3h" },
        "when": { "flag": "y" }, "do": [ ] } ] } }
```

- `start`: `"new_game"` (always, also on older saves), a condition, or `"manual"` (only the
  `start` action or `RiStoryStart`).
- A **beat** runs once (or every time with `"repeat": true`) when its `after` (a beat id, or
  a mission state, plus `delay`) has passed and `when` is true. Beats are polled against times
  kept in the save, so editing a storyline never corrupts a save.
- A **mission** is a normal entry in the player's mission list (or on the BBS with
  `"bbs": true`). It completes on a condition (`complete`), or when the player mails the
  contact something matching `reply`. `fallback` is only used in place of `complete` in a build
  without a puzzle provider (the game always has one, `story_puzzles.cpp`). Completion pays, raises the rating and sends the
  thank-you mail. Story missions never touch `missiongenerator.cpp`, and NPC agents never
  take them.
- `cast` roles: `random_person`, `random_agent`, `plot:act1scene3agent`,
  `plot:act1scene4agent`, `plot:act2scene1agent`, `contact:<id>`, `name:<text>`.
  `{var:<role>.phone}` is the phone number of whoever fills a role.

Actions (`"do"` lists; `{ "if": cond, "then": [...], "else": [...] }` branches):

| Action | Effect |
|---|---|
| `set_flag`, `clear_flag`, `set_var` | story state |
| `start`, `run_beat` | start another storyline, run a beat now |
| `mission`, `complete_mission`, `fail_mission` | give (or post) and settle story missions |
| `mail`, `call`, `know_contact`, `hostile` | correspondence |
| `news` | `{headline, body}` on the news server |
| `server` | create a lazy server from `data/story/servers/` (D2-b format with `"lazy": true`) |
| `file`, `record` | add or remove a file, set a record field (`{server, remove_all: true}` wipes a server's records) |
| `person` | `{role / name, do: arrest / kill / release}` |
| `money`, `rating`, `link` | pay the player, change ratings, add a link |
| `pick_server`, `pick_person` | choose a server or person and store it in a variable or role |
| `stat`, `agent_stat` | add to a lifetime or per-agent counter |
| `heat` | `{faction, amount}`: company heat (B5) or a story faction |
| `daemon_say` | a line from the Script Daemon, when installed |
| `puzzle` | place a C5 puzzle in front of a server's files: `{ "id", "server" }`, or `"servers": [...]` (one per node of a Coordinated Breach), plus `"vars"` for the puzzle's text variables. Sets the flags `c5.solved.<id>`, `c5.correct.<id>` (forensics: right name), `c5.fallback.<id>` (three failures) and the storyline variable `c5.answer.<id>` (`story_puzzles.cpp`). `"remove": true` takes an unsolved puzzle away again |
| `vanilla` | `{act, scene, delay}`: hand control back to the Revelation plot |
| `ending` | record an ending (`b3.ending.<id>`), for play-on and New Game+ |
| `game_over` | end the game with a reason |

A new action is one line in its own file: `RI_REGISTER_ACTION ( "my_action", MyFn );`.

## 4. The shipped storylines (B3)

| File | What |
|---|---|
| `data/story/echoes.json` | Act 7 "Echoes": five Arunmor missions after the Arunmor victory (or after Revelation fails for an agent with no side). Ending `echoes`. |
| `data/story/sinkhole.json` | "Sinkhole": six missions for the Lattice, engineers inside Meridian Telecom. Invite one day after Act 1 Scene 8 for an agent with no side and rating Experienced. Joining blocks the ARC and Arunmor offers. Ending `sinkhole`. |
| `data/contacts/b3.json` | Arunmor Security, Wren, Halfwave (the inside man), the IBI tip line, the buyer |
| `data/story/servers/b3.json` | Lazy servers: Lattice Sinkhole, Meridian Switching Centre, three backbone nodes, four Andromeda cell servers |
| `data/achievements/b3.json` | Five achievements |

How each mission completes today:

| Mission | Completion |
|---|---|
| E1 Residue | delete `Revelation` from three picked systems |
| E2 Ledger | C5 *Filesystem Maze* (`echoes_ledger_maze`) in front of the IBI evidence store: Take copies `IBI case <name>` to the gateway; mail it to Arunmor. After three lockouts the same file is also on the IBI Records Annex (a harder server, no maze). If E2 ends with the maze unsolved, the maze is removed so E4 can use the evidence store. |
| E3 Leak | Route Tap on the Night Owl Exchange, then mail `FAITH-SRC buyer list` to Arunmor (loyal) or to the buyer (35,000c, Arunmor heat +40, the Arunmor job fails) |
| E4 Inquiry | C5 *Log Forensics* (`echoes_inquiry`) in front of the IBI Case Files: the person the player names is charged. Right name: the mole. Wrong name: that person is arrested (framed). After three failed timelines Arunmor also accepts a name by mail. |
| E5 Last Cell | C5 *Coordinated Breach* (`echoes_lastcell`) across the three cell servers, then delete `Andromeda core` on each. No slower path; failures and progress are forgotten one game hour after the first failure (`"reset_after": 3600` on the `puzzle` action). |
| S1 Dial Tone | mail `Intercept export log` (Subscriber Database file server) to Wren |
| S2 Wrong Number | edit the Address of `cdr-export.meridian-li.net` in DNS Root Server B to the sinkhole IP |
| S3 Switchboard | C5 *Switchboard* (`sinkhole_switch`) in front of the Switching Centre's trunk files. After three bad commits Wren offers the slow way: copy `Trunk routing backup` from the Subscriber Database. The panel stays until solved, so the "burn" ending of S6 still needs it. |
| S4 Night Owl | board post → unregistered line 0733 in the call records → mail Wren the name → phone call: turn him (informant) or expose him (arrested) |
| S5 Carrier | starts when the vanilla outbreak begins; C5 *Coordinated Breach* (`sinkhole_carrier`) across the three backbone nodes within two days. After three failed schedules Wren mails `Sinkhole route` to copy onto the Subscriber Database instead. Success: Revelation fails, no Game Over. Failure: Game Over. |
| S6 Hang Up | mail `Director export history` to tips@ibi.gov, or delete the three CDR archives (wipes the call records, so Device Tracker finds nobody) |

Differences from the spec, all because of what exists today: S1's log is on the Subscriber
Database (the Call Records system has no file server); E3 uses a `tap_on` condition instead
of a capture template inside C3's tap engine.

Fallbacks follow `design/C5_PUZZLE_HACKS.md` section 3 for E2, S3 and E5 (E5 has none by
design). E4 and S5 are listed there as "none" too, but ship with a slower path after three
failures; remove the `inquiry_fallback` / `carrier_fallback` beats to go back to the spec.

Owner's choice: `b3.config.burn_disables_tracker` (set to 1 in `sinkhole.json` `on_start`)
makes burning the archive wipe the call records. Set it to 0 to keep Device Tracker working.

## 5. Endings, playing on and New Game+

| Ending | Where | Game continues |
|---|---|---|
| `arc_revelation` | vanilla Act 5 Scene 7 | no |
| `arc_busted` | vanilla Act 5 Scene 6, ARC loyalist | no |
| `arunmor` | vanilla Act 6, Arunmor loyalist | yes |
| `echoes`, `sinkhole` | the `ending` action | yes |

Every ending is written to the profile file `ngplus.txt` (next to `lifetime_stats.txt`):
`ending.<id> 1`, `ngplus.max_level N`, and who reached it last. After an ending that
continues, the flag `b3.postgame` is set and Uplink mails the agent once about New Game+.
The agent simply keeps playing.

**New Game+** (`reimagined/ngplus/`, data in `data/ngplus/base.json`, save block `B3.ngplus`):

- The login screen shows a **New Game+** button once any ending is on record. It cycles
  off, level 1 ... up to one above the highest level already finished (at most 3). Below
  level 1 nothing else appears.
- Perks: one, plus one per further distinct ending on record, at most three. Shipped:
  `seed_money` (+8,000c), `old_tools` (Log Deleter v3, Trace Tracker v2), `hardened`
  (Firewall Bypass v1; the spec's gateway firewall arrives with C1), `contacts` (links to the
  Night Owl Exchange and DNS Root Server B, and Wren calls whatever your rating),
  `reputation` (two ratings up). Perks are data: money, software, links, flags, rating steps.
- The world at level N, applied once when the new world is generated: trace time x (1 - 0.1N)
  and security levels +N (capped at 5) on corporate systems, story mission pay x (1 + 0.1N).
  `RiNgScalePayment ( payment )` and `RiNgAggressionScale ()` are there for the mission
  generator and C1 to use; they are not wired into those yet.
- Conditions: `ngplus_level` (`{min, max}`), `ngplus_ending` (an earlier agent reached it),
  `ngplus_perk`.
- Variations shipped: after a `sinkhole` ending Wren half recognises you in her first call;
  after `arc_revelation`, Echoes E5 has a fourth server; at any level the HALCYON-7 cluster
  holds a file `RUN <previous agent> / <ending>`.
- New Game+ never touches an existing save. The choice applies to the next new agent only.

## Hooks in original files

| File | Hook |
|---|---|
| `world/message.cpp` `Message::Send` | `RiCorrespOnSend`: player mail to a contact |
| `world/world.cpp` `World::Update` | `RiStoryUpdate` (throttled to every 2 real seconds) |
| `world/generator/plotgenerator.cpp` `Run_Scene` | `RiStoryRunScene` for acts 100 and up |
| `plotgenerator.cpp` Act 2 offers | `RiStoryBlocksVanillaOffers`: no ARC / Arunmor offers to a Lattice agent |
| `plotgenerator.cpp` Act 5 Scene 2 / 7 | `RiStoryTakesOverOutbreak`, `RiStoryContainsOutbreak` |
| `plotgenerator.cpp` endings | `RiStoryEndingReached ( "arc_revelation" / "arc_busted" / "arunmor" )` |
| `game/game.cpp` `Game::NewGame` | `RiNgOnNewGame`: latch the New Game+ choice, world overlay |
| `game/scriptlibrary.cpp` script 33 | `RiNgApplyPerks`: once the agent's bank account exists |
| `mainmenu/login_interface.cpp` | `RiNgPanelCreate` / `RiNgPanelRemove` |

Plug-in points for later features: `RiStorySetPuzzleHook` (C5), `RiStorySetHeatHook`,
`RiStorySetDaemonHook`, `RiStorySetEndingHook` (New Game+), `RiCondSetHeatProvider`,
`RiCondSetDifficultyProvider` (C6), `RiCondRegisterScreenName`.

## Testing

```
cmake -S tests/reimagined -B build/tests-reimagined -G Ninja
cmake --build build/tests-reimagined --target ri_cond_tests ri_corresp_tests ri_story_tests ri_ngplus_tests
tools/ci/smoke-linux.sh build/linux/bin build/smoke story b3 ngplus
```

A feature can add its own smoke mode without editing the harness:
`RI_REGISTER_SMOKE_MODE ( kMode );` (see `smoketest/smoketest.h`, example in
`story/story_smoke.cpp`).

## Story delay option

Option `game_story_delay_days` (Options, Game, shown as **story_delay_days**; 0 to 365, default 0)
makes the main plot, and with it the Revelation outbreak, run that many days later
(`story/story_delay.cpp`).

* The value is the **total** delay an agent should have. Each agent remembers how many days it
  already received (save block `"B3.storydelay"` v1); only the difference is applied.
* A new agent's plot starts that many days later. An agent already in play gets the difference
  when it is next loaded: 0 to 30 moves the waiting plot events 30 days on, 30 to 10 brings them
  20 days back (never into the past, at the earliest one hour from now).
* It works by moving the plot scenes waiting in the scheduler. Every scene schedules the next one
  from the day it runs, so the rest of the plot follows. Sinkhole and Echoes start from the
  vanilla acts and their own missions, so they follow too. Mission deadlines, C6 difficulty and
  New Game+ are not touched.
* If no plot scene is waiting (the plot waits for the player, or is over), the change is kept and
  applied to the next scene that is scheduled.
* The option is global: every agent loaded while it is set receives it.
