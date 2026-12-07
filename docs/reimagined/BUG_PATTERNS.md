# Bug patterns: what past fixes have in common

**TL;DR** In late 2026, about 45 bugs were fixed across uplink-reimagined's 206 pull requests and their branch commits. Most of them come from six root causes. Each cause now has a guard: a lint rule (`tools/dev/check-new-code.sh`, run by CI "Checks"), a build flag, a nightly seed sweep (`tools/ci/seed-sweep.sh`), or a short rule in `CLAUDE.md`. If you fix a bug that fits none of these causes, add a row here and decide whether it needs a guard.

How this was built: every PR title, body and branch commit in uplink-reimagined up to PR 206 was read. For each fix, `git blame` on the lines it removed found the commit that introduced the bug, and that commit's `Claude-Session` trailer found the session that wrote it. (The session transcripts can be read, but they were not read in full. Commits, diffs and PR text were enough.) Where the blame leads to the original 2001 code, the table says "original".

Contents: [1 Windows-only failures](#1-code-that-only-ever-ran-on-linux-before-ci) · [2 Fixed-size text](#2-fixed-size-text-buffers-and-assert-as-crash) · [3 Random worlds](#3-world-dependent-crashes-and-flaky-checks) · [4 Lifetimes](#4-stale-pointers-and-late-callbacks) · [5 Tests checking proxies](#5-tests-and-bot-checking-a-proxy-or-copying-game-logic) · [6 Unrun changes](#6-changes-that-were-never-run-and-merge-leftovers)

## 1. Code that only ever ran on Linux before CI

Sessions build and test in a Linux container, so Windows-only code, MSVC rules and PowerShell were first run by Windows CI or on the laptop. This was the largest group.

| Fix | Bug | Introduced by |
|---|---|---|
| #3, 57092c7 | MSVC build: VC6 `#define for` hack, first MSVC build | original |
| #64 | `Fail()` varargs signature rejected by MSVC | #64 ui smoke |
| #108, #131 | `const char *` passed to the engine's `char *` parameters | #108, #131 |
| #122 | type and function share a name (`RiOpeningBackground`) | #122 |
| #146 | link error: static input handlers called from bot code | #146 |
| #183, #185 | `strcasecmp` (POSIX only) | #183 |
| #201 | `glu.h` include order on Windows | #201 |
| #164, #186 | a tooltip over 128 chars asserted; on Windows the assert is a modal box, so CI hung | #158 (D3D11 option) |
| #62 | save slot named `con`/`nul` became a device; PS 5.1 aborted on `gh` stderr | #6, #12 |
| #145 | game split `--smoketest-out` on spaces in the path | #137 |
| #151 | `bot.ps1` bound the first command word to `-TimeoutSec` | #146 |
| #176 | `bot.ps1` echo lines broke scenario parsing | #146, #167 |

**Guards.** The Linux build compiles `uplink/src/reimagined/` without `-fpermissive` (GCC), so the `const char *` class fails locally as it does on MSVC. Reverting #131's fix now fails the Linux build. Lint `posix-only` / `posix-header` catches `strcasecmp` and its kind: run against #183's first commit, it flags the line that broke. Lint `ps-positional` flags #146's `bot.ps1`. `UPLINK_NO_DIALOGS` (#186) already turns asserts into exits.

## 2. Fixed-size text buffers and assert-as-crash

The engine keeps text in `char[N]` and asserted, or deliberately crashed in `UplinkStrncpy`, when text did not fit. New content (translations, templates, smooth fonts, longer tooltips) is longer than the 2001 English.

| Fix | Bug | Introduced by |
|---|---|---|
| #46 | a longer translation tripped the 128-byte description assert | original limit + D1 |
| #164, #194 | option and menu tooltips over 128/64 chars asserted | original limit |
| #196 | `UtArg` cut every string argument at 31 bytes | #4 (D1-core) |
| #197 | `UplinkStrncpy` crashed on overlong text; 69 length asserts | original |
| #200 | mission and news text cut at 127 chars | original limit |
| #118 | word wrap counted characters, not pixels (smooth fonts) | original + #88 |
| #195, #132 | labels and captions clipped by their button width | #91, #66/#68 |
| #138 | `SetThemeName` copied onto itself (overlapping `strncpy`) | #130 |

**Guards.** Upstream already replaced the crash with a cut (#197) and widened or replaced the worst buffers (#194, #196, #200). Lint `unsafe-copy`, `raw-strncpy`, `length-assert` and `fixed-text-field` stop new code from adding more.

## 3. World-dependent crashes and flaky checks

Generators assert on a random pick that some worlds do not have, and tests assume the world contains what they need. CI's fixed seeds (#186) made runs stable, but the same five worlds were tested on every run, so these were found by luck (a rerun, a laptop run).

| Fix | Bug | Introduced by |
|---|---|---|
| #51/#55 | story shell companies picked as employers had no contact | #53 (Act 7) |
| #140 | `dns_lan` contracts with no link crashed `Generate_TraceHacker` | #46 (B8 LANs) |
| #141 | a bank with no accounts asserted in four generators | original asserts |
| #149 | bare criminal records for roster rivals crashed world gen | #149 (caught by a sweep) |
| #180 | `mission gen` picked one random employer with no target | #169 |
| #134 | ransom smoke: a random NPC attack changed the counts | #125 |
| #127, #49 | trading and Phantom Trader self-tests depended on the day's roll | #127, #49 |
| #193 | pentest finding skipped when the admin code was already held | #77 |

**Guards.** The "Nightly seed sweep" workflow runs the world-dependent smoke modes on 8 new seeds every night (`tools/ci/seed-sweep.sh --daily`) and prints a replay command for each failure. `tools/ci/seed-sweep.sh --random --count 5 <mode>` is the flake check for a new mode. Lint `random-assert` flags `UplinkAssert` on a value just taken from `GetRandom*`.

## 4. Stale pointers and late callbacks

The engine owns objects through raw pointers, `DArray`s and Eclipse buttons, and runs deferred timers. New code kept a pointer or a fingerprint across a call that could change it.

| Fix | Bug | Introduced by |
|---|---|---|
| #132 | notes page pointers invalidated when a second page was added | #10 (A5) |
| #138 | `SvbCycle` use-after-free when a task removes itself in `Tick` | found by ASan |
| #202 | start animation timer fired after `newagent` left the screen | original script, bot speed |
| #174 | ScrollBox kept its old geometry after a panel moved | original + #173 |
| #172 | remembered positions not re-applied to tools without `MoveTo` | #160 |
| #191 | an observer rewrote descriptions after they were fingerprinted | #169 |
| open | `HUDInterface::~HUDInterface` frees a highlighted button's image twice when a game loads with a toolbar screen open (reported in #162, not fixed) | original |

**Guards.** The ASan/UBSan smoke job (#138) catches use-after-free when a mode reaches it. The rule in `CLAUDE.md`: look things up again after a call that can add or remove, and let timers and bot commands return quietly when their screen is gone. The bot and the Godot front end drive the game much faster than a person, so they reach these windows more often.

## 5. Tests and bot checking a proxy or copying game logic

| Fix | Bug | Introduced by |
|---|---|---|
| #177 | rivals scenario compared cash, which income regrows | #170 |
| #178 | bot `files` counted data rows, the screen counts free-space rows too | #152 |
| #176 | economy scenario bought shares a new agent can't afford | #167 |
| #203 | smoke modes ran the classic HUD, not the UI players see | #168/#179 |
| #167 | news list order assumed by the smoke and `econ news` | #167 |

**Guard.** The rule in `CLAUDE.md`: check what the feature itself records (ledger, event, flag), and have the bot read screens through the code the screen uses.

## 6. Changes that were never run, and merge leftovers

Several fixes and features said "not built or run locally; relying on CI" (for example #31, #62, #118, #153). #153 is the clearest case: the Training Range gate had no `admin` account, so the starting tools silently did nothing. Merges also left conflict markers (#196) and a duplicate declaration after a rebase (#127).

**Guards.** Lint `conflict-marker` (it flags #196's merge commit). The rule in `CLAUDE.md`: a bug fix starts with a check that fails before the fix.

## A crash under `UPLINK_NO_DIALOGS` left no ERRORLOG.TXT / CRASH.DMP (Dec 7)
`RunUplinkExceptionHandling` calls `App::CoreDump`, which exits at once when `UPLINK_NO_DIALOGS=1` (bot, smoke and playtest runs), so the WinMain handler that writes `ERRORLOG.TXT` and `CRASH.DMP` never ran: the log had only "unrecognised Uplink Internal Error". The inner filter now calls `RiCrashCapture` first: it logs the exception code, address and module+offset (and the access-violation address) to `debug.log` and writes the report and minidump into the user data folder.
