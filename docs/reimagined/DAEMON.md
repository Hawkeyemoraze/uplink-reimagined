# Script Daemon (C3-AI, work order W3-4)

> **TL;DR** Script Daemon (C3-AI) is implemented: a resident program with a chat panel and command executor, three tiers, voice and save support. Code `reimagined/daemon/`, tests `ri_c3ai_tests`, slot `RI_SLOT_C3AI` (23). Section 1 explains the two halves.

Contents: [1. What it is](#1-what-it-is) · [2. Tiers (purchasable)](#2-tiers-purchasable) · [3. Command language](#3-command-language) · [4. Voice](#4-voice) · [5. Architecture](#5-architecture) · [6. Look](#6-look) · [7. Tests](#7-tests) · [8. Later](#8-later)

Status: **implemented** (all three tiers, voice, save, tests). Code: `uplink/src/reimagined/daemon/`.
Tests: `tests/reimagined/test_daemon.cpp` (`ri_c3ai_tests`). Slot `RI_SLOT_C3AI` (23).

## 1. What it is

A resident program the player buys from Uplink Internal Services. It has two halves:

1. **A voice.** A terse, dry companion in the HOLMES tradition. It greets you, remarks on
   where you connect, reads out the news wire, reacts to missions, promotions and story
   beats, and gives an optional hint when asked. Flavour only: it never reveals anything
   the game has not already shown you.
2. **A hand.** An obedient command layer. You type an order, it does exactly that, and it
   says what it did. No judgement, no improvisation.

### The hard rule (balance)

The daemon **never plays the game**. This is enforced by construction, not by taste: the
executor can only call the verbs of `DaemonHost` (section 5), and none of them takes a
server, file, password, account or person as an argument.

| It can | It cannot |
|---|---|
| start software you own, by name | pick or click a target (cursor tools still wait for your click) |
| close running programs | choose which tool a situation needs |
| hold a CPU split you dictated | build or alter a bounce route |
| redial your last route, or a route **you** saved and named | choose a destination |
| disconnect, when told or when a rule **you** wrote fires | decide when to bail out on its own |
| tell you what your own Trace Tracker can see | see a trace better than your Trace Tracker version does |
| write a line in your notes | read passwords, open files, move money |

If an order is ambiguous (`run log` with Log_Deleter and Log_Modifier installed) it
refuses and lists the candidates. It does not guess.

## 2. Tiers (purchasable)

Sold as software `Script_Daemon`, three versions, in `uplink/content/data/software/daemon.json`
(D2-a data file, so mods can re-price it). The installed version in the gateway's memory
is the tier. Delete it and the daemon is gone; your scripts stay in the save.

| Version | Fiction | Cost | Memory | Unlocks |
|---|---|---|---|---|
| 1.0 | "Script Daemon" | 4,000c | 2 Gq | **Basic commands**: `run`, `stop`, `monitor trace`, `cpu`, `reconnect`, `disconnect`, `note`, `status`, `hint`, `help`, `name`, `quiet`/`chatty` |
| 2.0 | "Script Daemon: Automation" | 14,000c | 3 Gq | **Macros**: `macro`, `do`, `wait`, `connect <saved route>`, and `when ... do ...` rules (6) |
| 3.0 | "Script Daemon: Loadouts" | 32,000c | 4 Gq | **Preset loadouts**: `loadout save/load`, 12 rules, 24 macros |

A command above your tier is answered in character ("that needs the Automation upgrade")
and not executed.

## 3. Command language

One line, case-insensitive. Several orders may be chained with `;`. Program names match
installed software by exact name, then by unique prefix, ignoring case, spaces and `_`
(`trace tracker`, `trace_tracker`, `trace`). `vN` picks a version; the default is the
highest you own.

```
help [order]                      status            clear            abort
run <program> [vN] [, <program> ...]
stop <program> | stop all
monitor trace [on|off]            (needs Trace Tracker installed)
cpu <program> <percent> [, <program> <percent> ...]     cpu off
cpu preset <name>                                       cpu presets
reconnect                         disconnect
note <text>                       hint
name <new name>                   quiet | chatty

-- v2 --
macro <name>: <order>; <order>; ...        do <name>      macros      forget macro <name>
wait <seconds>                              (inside a macro, 1..60)
connect <saved route name>
when <event> do <order or macro name>       rules          forget rule <n>
    events:  trace starts | trace <percent> | trace imminent | connected | disconnected

-- v3 --
loadout save <name>               loadout <name>       loadouts      forget loadout <name>
```

Details that matter:

- **run** starts the program exactly as the software menu would (`TaskManager::RunSoftware`).
  A cursor tool (File Copier, Log Deleter, bypassers ...) attaches to the mouse and waits
  for the player's click, as always.
- **monitor trace** makes the daemon call out the trace in the chat log, at the precision of
  the best Trace Tracker installed: v1 "trace begun / trace imminent"; v2 adds 25/50/75/90%;
  v3+ adds seconds remaining. No tracker installed: it says it is blind and does nothing.
  `when trace <percent>` rules need v2+ of the tracker for the same reason.
- **cpu** holds the dictated shares for as long as those programs run, re-applying them
  when a program is restarted. Shares above 100% in total are refused. It uses A7's
  `SvbHoldShare` / `SvbClearLimits` (floor = ceiling), which is not gated by the Task Manager
  Scheduler hardware: the daemon is the software route to a pinned split.
- **macros** run one step per 300 ms, in order, and stop at the first step that fails. A macro
  may call another macro (depth 4). Macros cannot define macros or rules. A typed line may
  chain orders too (`run decrypter; wait 5; stop all`). `abort` drops whatever is queued.
- **when** rules fire once per occurrence (once per trace, once per connection). They are the
  only way the daemon ever acts unprompted, and each one is a line the player typed.
- **loadout save** records the programs running now (name and version) and the current CPU
  hold. **loadout <name>** starts whichever of them are not running and re-applies the hold.

Limits: 12 (v2) / 24 (v3) macros of 12 steps, 6 / 12 rules, 8 loadouts of 10 programs.

## 4. Voice

- Lines live in `daemon_voice.cpp` as `UT()` strings (`reimagined.c3ai.*`), several variants
  per event, picked round-robin so it does not repeat itself.
- Triggers, polled once a second in the tick: boot/first run, connect (flavour by server
  kind), trace begun, mission accepted/completed, rating promotion, a new news headline,
  new email, large balance changes, plot act changes, and rare idle remarks.
- Rate limited (one unprompted remark per 20 s, idle remarks minutes apart). `quiet` mutes
  everything except command replies and trace call-outs. `chatty` restores it.
- **hint** gives general guidance for the type of the mission you last looked at. It never
  names a server, file or password the mission text did not.
- Other features feed it through `daemon_api.h`:
  `RiDaemonSay ( "b4.blackout", text )` posts a remark (rate limited, respects `quiet`).
  B4/B5/C1 will use this for world events, stock crashes and gateway attacks.

## 5. Architecture

```
daemon_lang.{h,cpp}     tokeniser + parser: text -> DaemonOrder          (pure, tested)
daemon_core.{h,cpp}     state, tiers, executor, macro queue, rules, trace
                        call-outs, CPU hold, transcript, save payload    (pure, tested)
daemon_voice.{h,cpp}    line pools                                       (pure, tested)
daemon_host.h           DaemonHost: the only door to the game
daemon_game.{h,cpp}     DaemonHost over the real game; tick; event polling; save
                        extension; HUD button; software-menu entry
daemon_interface.{h,cpp} chat panel (local screen)
daemon_api.h            RiDaemonSay / RiDaemonTier / RiDaemonOpenPanel for other features
daemon_ids.h            SCREEN_RI_DAEMON = RI_LOCALSCREEN_FIRST(RI_SLOT_C3AI)
```

`DaemonHost` (everything the executor may do to the world):

```cpp
struct DaemonHost {
    virtual int  Tier () = 0;                                        // installed Script_Daemon version
    virtual void OwnedSoftware   ( std::vector<DaemonProgram> &out ) = 0;   // name, version
    virtual void RunningPrograms ( std::vector<DaemonRunning> &out ) = 0;   // pid, name, version, share
    virtual bool Run  ( const char *name, float version, std::string &err ) = 0;
    virtual bool Stop ( int pid ) = 0;
    virtual bool HoldCpu    ( int pid, double share ) = 0;
    virtual void ReleaseCpu ( int pid ) = 0;
    virtual bool Connected () = 0;
    virtual bool ReconnectLast ( std::string &err ) = 0;
    virtual bool ConnectRoute  ( const char *name, std::string &err ) = 0;
    virtual bool Disconnect () = 0;
    virtual DaemonTrace Trace () = 0;       // active, traced, imminent, percent, seconds, tracker version
    virtual bool        AddNote ( const char *text ) = 0;
    virtual std::string Hint () = 0;
};
```

Plumbing it uses, and the only edits outside its folder:

| Need | How |
|---|---|
| Chat panel | `RI_REGISTER_LOCAL_SCREEN_FN`, right-hand panel like Notes; `RI_REGISTER_HUD_BUTTON` ("Dmn", shown only while installed; the caption gets a `*` when there are unread lines) |
| Open from the software menu | `RI_REGISTER_TOOL ( "Script_Daemon", ... )`: a task that opens the panel and exits |
| Per-frame tick | new `reimagined/core/hooks.h` (`RI_REGISTER_TICK`), one `ReImagined:` line in `Game::Update`. B4/C1 can reuse it. |
| Return key in the prompt | `RI_REGISTER_RETURN_KEY` in the same header, one `ReImagined:` line in `app/opengl.cpp` (before the remote screen gets Return, like the existing IRC case) |
| Route dialling | `RiRouteReconnectLastQuiet` and `RiRouteConnectNamed` added to `routes_game.h` (A4): the same actions as the buttons, with the refusal returned as text |
| Saved state | extension block `C3AI.daemon` v1: name, verbosity, monitor flag, CPU hold, macros, rules, loadouts, last 40 transcript lines, voice counters |
| Strings | `UT()` everywhere, keys `reimagined.c3ai.*` |
| Counters | `c3ai.orders` |

## 6. Look

2001 terminal: the standard panel frame, monospace-style text buttons, daemon lines
prefixed with its name (`DAEMON> trace at 50%.`), player lines echoed with `>`, a single
prompt line at the bottom, `^`/`v` to scroll. No portraits, no colour beyond the palette
the HUD already uses.

## 7. Tests

- `tests/reimagined/test_daemon.cpp` (`ri_c3ai_tests`): the grammar, name matching (never guesses),
  tier gating, macro timing and nesting, rules firing once per trace at the tracker's precision,
  trace call-outs per tracker version, the CPU hold, loadouts, the voice pools and rate limit, and a
  save round trip, all against a fake `DaemonHost`.
- Smoke test mode `features`: installs Script_Daemon v3, runs orders through the real Task Manager
  (`run pb`, a 60% CPU hold checked with `SvbGetShare`, an ambiguous order that must start nothing),
  stores a macro, a rule and a loadout, draws the panel (`feat-daemon.png`), and requires all of it
  back after the real save, log out and load.

## 8. Later

- B4/B5/C1 call `RiDaemonSay` for world events, stock crashes and gateway attacks.
- B3/C5 can add story-specific remarks the same way.
- Owner-approved design choice: `when trace <percent> do disconnect` lets a v2 daemon bail out for
  you. It is a rule the player writes, it is limited by Trace Tracker precision, and it costs 14,000c.
