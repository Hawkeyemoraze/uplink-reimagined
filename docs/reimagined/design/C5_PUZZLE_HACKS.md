# C5: One-off puzzle hacks

> **TL;DR** Design spec for C5: hand-made one-off puzzle hacks for key story missions, each solved by thinking with a fair fallback. Slot `RI_SLOT_C5` (24), data in `data/puzzles/` and `data/security/c5_*.json`.

Contents: [1. Built on B2 (Security v2)](#1-built-on-b2-security-v2) · [2. The five kinds](#2-the-five-kinds) · [3. Where they appear (shipped placements)](#3-where-they-appear-shipped-placements) · [4. Code plan](#4-code-plan) · [5. Dependencies](#5-dependencies) · [6. Test plan](#6-test-plan)

Hand-made hacks that break the usual loop (connect, crack the password, copy, delete logs) for
key story missions. Each one appears in a few places only, is solved by thinking rather than by
buying a faster cracker, and has a fair fallback.

Slot: `RI_SLOT_C5` (24). Folder: `uplink/src/reimagined/puzzles/`. Data:
`uplink/content/data/security/c5_*.json` (same folder and loader as B2) plus
`uplink/content/data/puzzles/*.json` for the hand-made layouts. Doc on landing:
`docs/reimagined/PUZZLES.md`.

---

## 1. Built on B2 (Security v2)

B2 already has everything a single-screen puzzle needs (`uplink/src/reimagined/security/`):
* `RiPuzzle` kinds registered with `RI_REGISTER_PUZZLE_KIND ( "kind", Class )`, with
  `Generate`, `CreateWidgets`, `Update`, `Solved`, `StatusLine`, `ToolStepsLeft`/`ToolStep`;
* `SecurityPuzzleScreen` (OID in the B2 slot) placed on computers, with trace on open, trace on
  cracker, and lockout seconds;
* definitions in `data/security/*.json` (`RiSecSystemDef`: `kind`, `numbers`, `lists`, `help`,
  `software`, `grantlevel`, `placements`).

C5 adds:
1. **New kinds** (section 2), registered from C5's own files. No B2 file changes except the two
   small extensions below.
2. **Hand-made layouts**: B2 kinds generate from a seed; C5 kinds load a fixed layout from
   `data/puzzles/<id>.json` (the def names it in `lists.layout`). Seeded variation is still used
   for things like file names, so two agents don't share a walkthrough word for word.
3. **Progress that survives disconnects**: B2 puzzles regenerate on every visit, which is right
   for small locks. C5 puzzles are long, so progress is kept in the C5 save block keyed by
   `computer name + screen index` and handed to the kind through a new optional virtual
   `RiPuzzle::LoadProgress ( const char * ) / SaveProgress ( std::string & )` (**B2 extension 1**:
   default no-op, so B2 kinds are unchanged).
4. **A bigger canvas**: kinds can ask for the full remote-screen area instead of B2's box
   (**B2 extension 2**: `virtual bool WantsFullScreen () const { return false; }`).
5. **Placement by name**: puzzles are placed by F-BEATS `puzzle` actions (B3) or by C5 rules on
   *first connect to a named server while a condition holds* (F-COND), reusing B2's first-connect
   placement hook. Placement is lazy and idempotent, so it works on old saves.
6. **Multi-server coordination** (Coordinated Breach) through a small controller outside the
   screen (section 2.3).

## 2. The five kinds

Every kind follows the same fairness rules: no reflex tests, nothing that needs a fast mouse; a
**hint** mail from the mission contact after the second failure (F-MAIL), and an in-screen
**Help** line; a **fallback** after the third failure in story use (B3 beats give an alternate,
slower path such as "find the backup copy on server X"). The Script Daemon, once it exists, may
read the hint aloud (`daemon_say`), never solve.

### 2.1 Filesystem Maze (`c5_fsmaze`)
A directory tree drawn as a terminal listing. Directories may be **locked** by a permission
token found as a file elsewhere in the tree, **symlinked** (moving there costs a trace step), or
**decoys** (they log your visit: trace +1 hop). The goal file sits deep in the tree.
* Layout (`data/puzzles/<id>.json`): nodes `{ "path", "kind": "dir|file|link|token", "needs":
  "token id", "target": "path", "decoy": bool }`; a `budget` of moves before a lockout.
* Commands are buttons: `open`, `back`, `read` (shows file text, where tokens and clues live),
  `take` (goal file, copied as a normal file to the gateway so vanilla "steal file" checks work).
* Use: Echoes E2 fallback, generic side storylines; good first C5 to build (simplest UI).

### 2.2 Memory Dump Search (`c5_memdump`)
A hex/ASCII dump of a crashed process (16 x 24 rows on screen, scrollable, 4 to 16 KB). The
player must find a **key** by following a pointer chain: a header points to a table, the table
holds offsets, one entry spells the key. Search box (hex or text) and a "jump to offset" box.
* Layout: generated from a seed plus a fixed "story" of strings planted at chosen offsets
  (`plants: [{ "offset": "auto|0x...", "text": "..." }]`, `chain: [...]`).
* New software `Dump_Analyser` (V1 highlights printable strings, V2 also marks likely pointers):
  it helps, it never solves. Shop row in `data/software/c5.json`.
* Solving: type the key into the screen's key box. Wrong key: lockout as B2 (trace hop closer).

### 2.3 Coordinated Breach (`c5_breach`)
Two to four servers must each be **armed** (each has a short local puzzle: a B2 lights-out or
progression lock, or a password) and then all **fired** inside one window (default 90 game
seconds; C6 knob `c5_window`). Arming one starts nothing; firing the first starts the window.
* An in-screen **sequencer** on each node shows the state of all nodes. The player can
  pre-schedule "fire at T+0, T+20s, T+40s" on each node; after arming all, one click on the last
  node runs the schedule. So the challenge is planning routes (each node may need its own bounce
  route, saved with A4) and the order, not clicking fast.
* State lives in `RiBreachController` (C5 save block): nodes, armed flags, schedule, window
  start. Firing a node writes a loud log there; failing the window disarms all and starts traces
  on every node with a monitor.
* The Script Daemon may execute the player's written schedule ("fire node 2 at T+20") because it
  is an explicit order, matching the brief's rule.
* Use: Echoes E5, Sinkhole S5 (3 nodes during the Revelation outbreak).

### 2.4 Switchboard (`c5_switchboard`)
A telecom patch panel: incoming trunks on the left, outgoing regions on the right, patch points in
between (a small graph). Each trunk carries a label read from Meridian call records. Goal: route
the listed trunks into the sinkhole port without breaking any emergency line (patching over an
emergency line gives a lockout and fed heat +10).
* Layout: `{ "trunks": [...], "ports": [...], "patches": [[a,b],...], "emergency": [...],
  "goal": {...} }`. Pure graph rules, unit tested.
* Use: Sinkhole S3.

### 2.5 Log Forensics (`c5_forensics`)
A shuffled set of 12 to 20 log lines from several systems (time stamps in different time zones,
some forged). The player drags them into a timeline and tags the one that cannot be true; the
correct timeline names a person. Submitting a name finishes the puzzle with that name (B3 decides
what naming each person does: right answer, or framing a rival).
* Layout: `{ "events": [{ "time", "zone", "system", "text", "forged": bool }], "answer":
  "{cast:role}", "suspects": [...] }`. Time zones come from the world map city of each system.
* Use: Echoes E4. Accessibility: lines can be moved with up/down buttons as well as dragged.

## 3. Where they appear (shipped placements)

| Puzzle id | Kind | Server | Condition | Fallback |
|---|---|---|---|---|
| `echoes_ledger_maze` | fsmaze | IBI Case Files Database | `mission echoes.E2 accepted` | case file also on a slower archive server |
| `echoes_inquiry` | forensics | IBI Case Files Database | `mission echoes.E4 accepted` | none (it is the mission) |
| `echoes_lastcell` | breach | Andromeda cell 1 to 3 (4 in NG+) | `mission echoes.E5 accepted` | none; failing resets after 1 game hour |
| `sinkhole_switch` | switchboard | Meridian Switching Centre | `mission sinkhole.S3 accepted` | after 3 failures Wren mails a partial patch plan |
| `sinkhole_carrier` | breach | Backbone nodes 1 to 3 | `mission sinkhole.S5 accepted` | none: S5 can fail, see B3 |
| `classic_darwin_dump` | memdump | the vanilla Darwin research server | vanilla Darwin special mission accepted, option `c5_classic_story` on | vanilla path still works if option off |
| `classic_arc_maze` | fsmaze | ARC Central Mainframe | vanilla ARCInfiltration accepted, option on | as above |

The two `classic_` placements change vanilla missions, so they sit behind a new option
`c5_classic_story` (default **on** for new agents, off for agents created before C5). This is a
design decision for the owner: flag it in the PR.

## 4. Code plan

| File | What |
|---|---|
| `reimagined/puzzles/puzzles_ids.h` | `OID_RI_C5_BREACHEVENT` (+0, window timer as an `UplinkEvent`) |
| `reimagined/puzzles/kind_fsmaze.cpp`, `kind_memdump.cpp`, `kind_breach.cpp`, `kind_switchboard.cpp`, `kind_forensics.cpp` | Kinds, each with a pure `*_logic.{h,cpp}` beside it for tests |
| `reimagined/puzzles/layouts.{h,cpp}` | Loads `data/puzzles/*.json` with `RiForEachDataFile` |
| `reimagined/puzzles/breach.{h,cpp}` | `RiBreachController` |
| `reimagined/puzzles/placement.{h,cpp}` | Rules by server name + F-COND; `RiPuzzlePlace ( server, def id )` for F-BEATS |
| `reimagined/puzzles/hints.cpp` | Failure counting, hint mail through F-MAIL, fallback flag |
| `reimagined/taskmanager/dumpanalyser.cpp` | Tool |
| `uplink/content/data/security/c5.json` | Defs (`kind`, `grantlevel`, trace rules, no random `placements`) |
| `uplink/content/data/puzzles/*.json` | Layouts |
| `uplink/content/data/software/c5.json` | `Dump_Analyser` V1, V2 |

B2 file changes (small, coordinate with whoever owns `reimagined/security/` then): the two
optional virtuals in `securityv2.h`, and calling them from `puzzlescreen_interface.cpp`.

No vanilla file changes except `options.cpp` (one default line for `c5_classic_story`).

Save block `"C5.puzzles"` v1: per placed puzzle `{ computer, screen index, def id, solved,
failures, progress blob }`, breach controllers, hint flags.

Strings: `reimagined.c5.<kind>_*` for UI (`fsmaze_open`, `fsmaze_back`, `fsmaze_read`,
`fsmaze_take`, `memdump_search`, `memdump_goto`, `memdump_key`, `breach_arm`, `breach_fire`,
`breach_schedule`, `breach_window`, `switch_patch`, `switch_emergency`, `forensics_submit`,
`forensics_suspect`, `hint_subject`, `hint_body_<id>`). Puzzle file text in layout JSON with keys.

Stats: `c5.solved`, `c5.failures`, `c5.hints`, `c5.fallbacks`, `c5.breach_perfect` (all nodes
fired in under half the window). Achievements: "No hints needed" (solve all five kinds without a
hint), "Clockwork" (perfect breach).

## 5. Dependencies

* **B2** (merged): kinds and screens; two small virtuals added.
* **B3**: places most puzzles; C5 can ship first with the `classic_` placements and a test-only
  placement in a debug mod.
* **F-COND / F-MAIL**: placement conditions and hint mails. If B3 has not built them yet, C5
  builds F-COND and uses a plain `Message` for hints.
* **C6**: knobs `c5_window` (breach window), `c5_budget` (maze moves), `c5_lockout`.
* **A4**: Coordinated Breach is much nicer with saved routes; already merged.
* **Script Daemon**: optional hint voice and schedule executor.

## 6. Test plan

* **Unit (`ri_c5_tests`)**: each kind's logic: maze token gating and budget; dump chain resolves
  to the key and the seeded variant keeps the chain valid; breach window maths and schedule order;
  switchboard emergency rule and goal check; forensics forged-line detection and answer. Layout
  JSON validation (every path reachable, chain complete, goal reachable).
* **Smoke mode `puzzles`**: `UPLINK_SMOKE_PUZZLE=<def id>` places the puzzle on a test server,
  connects, screenshots it; `UPLINK_SMOKE_PUZZLE_AUTOSOLVE=1` calls the kind's test solver and
  checks the grant. One run per kind in CI.
* **Save/load**: maze half-solved, breach with two armed nodes: progress survives.
* **Manual**: each puzzle solved cold by someone who did not write it, with the time noted in the
  PR (target 3 to 10 minutes each).
