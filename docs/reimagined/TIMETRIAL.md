# Time trial: a human and the bot on the same day-one job

> **TL;DR** `tools\timetrial.bat -Who human` drops you at the target's login with the bot's route and the trace live. `-Who bot` plays the identical setup with the real-play bot. `-Who compare` prints both side by side.

Code: `uplink/src/reimagined/timetrial/` (`timetrial.cpp`, `timetrial_smoke.cpp`), launcher `tools/timetrial.ps1`.

## What the setup is

`uplink.exe --timetrial=<relays> --seed=<n> [--who=human|bot]` (the launcher passes these; `UPLINK_SEED` also works). The game waits for the login menu (a first run goes straight into the intro game, which is replaced), then:

1. `srand(seed)`, bot `newagent` (new world, registered agent "TimeTrial");
2. `job take steal` (a copy job, never a destroy job) in the same call, before any game time passes, so the contract board is the one the generator made: **a seed gives the same job to a human run and a bot run** (the result file names target and file; the compare table warns if they differ);
3. the bot's own `play auto` (`bot_play.cpp`): buys Password_Breaker + Log_Deleter, adopts that job (`play set adopt 1`), builds a bounce route of `<relays>` relays (default 5, the bot's default) and connects. First-run dialogs are clicked through as the bot does;
4. the game is set to normal speed and the clock arms. The human then has the login screen, nothing else; the bot run adds `play step` calls (about every 0.7 s, as in `tools\bot\session.ps1`).

No shortcuts: real screens, real tools, real trace. The trace starts when a cracking tool starts, exactly as for the bot (`Connection::BeginTrace`), and runs at the gateway's normal trace speed. A pinned note at the top of the screen shows the file, its size and the target, the live clock, the trace seconds left and the stage.

## What is recorded (all times from Password_Breaker start)

A passive 100 ms recorder (same for both players): `trace_start`, `crack_start` (Password_Breaker window opens), `crack_end` (window closed with the code filled in), `puzzle_start`/`puzzle_end` (a Security v2 screen, OID 2400+, between login and menu), `login` (the target's menu), `copy_start` (File_Copier window), `copy_end` (the file is on the gateway), `end`. Each has wall seconds, game seconds and trace seconds left, **measured from `trace_start`** (clock zero: Password_Breaker starts the trace when it is aimed at the login box, which for a person can be well after its window opens; `aim_delay_s` is that gap). `find_tools_s` is how long the player took to find and start Password_Breaker after the login screen came up, reported but not counted. The headline is `total_to_copy_s` (crack start to file copied). The pinned note has quick-launch buttons for Password_Breaker and File_Copier (they run the tool, as the software menu does; click its target next). The run **ends** when the file is copied (`outcome=copied`), the trace lands (`traced`), or the line drops otherwise (`disconnected`, for example the bot bailing out near the end of the trace or failing a login).

The result is written to `timetrial-<who>.txt` in the Uplink user folder (and `UPLINK_BOT_DIR`, and the smoke output folder); `tools\timetrial.ps1` copies it to `<PlayDir>\timetrial-results\<who>-seed<n>-<stamp>.txt`.

## Commands

    tools\timetrial.ps1 -Who human   [-Seed 3] [-Relays 5]
    tools\timetrial.ps1 -Who bot     [-Seed 3] [-Relays 5]
    tools\timetrial.ps1 -Who compare [-Seed 3]

Bot commands: `timetrial setup [hops=<n>] [seed=<n>] [who=human|bot]`, `timetrial status`, `timetrial result`, `timetrial reset`. Smoke mode `timetrial` (the bot as the player), scenario `tools\bot\scenarios\timetrial.ps1`.

## Seeds

Seeds 3, 5, 6, 7 give plain jobs on Linux; seeds 1, 2, 4 put a Security v2 puzzle (`after_login`) between the login and the file server, which the starting tools cannot pass (the bot reports `blocked ... oid=2400`). The launcher's default seed is 3. A different platform may give a different world for the same seed: compare only runs whose result shows the same target and file.

## Why the bot used to lose (found with this mode)

File_Copier does not finish when the download bar fills: it then shows "Select memory slot" and waits until a free block on the Memory screen is clicked. The bot never did, so no steal job it started could finish (0 paid). `bot_play.cpp` now picks the slot (auto placement, what clicking a free block does). With that, seed 3 copies in about 17 s with 36 s of trace left. The result file also lists every hop the trace reaches (`trace_hop=`), so two runs' traces can be compared. In a time trial the bot does not bail out early (`play set bail 0`), like a person.
