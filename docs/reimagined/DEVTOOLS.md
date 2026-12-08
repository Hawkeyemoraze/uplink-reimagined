# Dev tools: playtest, CI triage, feature checklist, screenshot diff

> **TL;DR** `tools\playtest-all.ps1` plays everything on the laptop and writes one report. `tools/ci/triage.sh <pr>` classifies a red CI as "this PR" or "elsewhere" and re-runs flakes once. Every feature follows the checklist below. `tools/ci/screenshot-diff.sh` compares key screens with committed baselines.

## 1. Laptop playtest (Windows 11)

    tools\playtest-all.ps1 [-Minutes 10] [-Suite full] [-Seed N] [-SkipUpdate] [-SkipBot]

1. fast-forwards `main` (skipped when the checkout has changes) and refreshes the play build (`tools\update\update.ps1`, via `tools\playtest\playtest.ps1`);
2. runs every smoke mode of the suite in the real `uplink.exe` (`tools\playtest\playtest.ps1`, throwaway profiles);
3. `tools\bot\session.ps1` starts the game with `UPLINK_BOT_DIR`, runs every script in `tools\bot\scenarios\`, then a timed bot session: **real play** for `-Minutes` (`play auto` about once a second at normal speed: real screens, real tools, live trace; `BOT.md`), then `-ShortcutMinutes` (default 1) of the **shortcut** `job auto` (no cracking, no trace), reported separately; money, hacks and heat come from the exact bot `ledger`;
4. writes `<PlayDir>\playtest-results\ALL-<stamp>\REPORT.md` (+ `report.json`): verdict, bugs (modes not PASS), money, companies hacked, peak heat, and PASS/FAIL/SKIP per mode and scenario. The last line printed is `PLAYTEST-ALL: PASS|FAIL`.

The bot steps create their own agent with the bot command `newagent` (no saved agent needed); `RI_BOT_AGENT_ARGS="background=thief city=Tokyo"` picks background and city. Money, heat and hacks come from the timed session, otherwise from the balance `playtest` mode's `playtest.log`.

Time trial (a human against the real-play bot on the same day-one job, with timestamps): `tools\timetrial.bat -Who human|bot|compare`, see `TIMETRIAL.md`.

## 2. CI flake triage

    tools/ci/triage.sh <pr> [--rerun]

Uses only `gh api`. For each failed check run on the PR head it fetches the job log, lists the failing smoke modes and first error lines and says **in this PR** or **elsewhere**:
- in this PR: the log names a file the PR changed, a failing mode's owning paths (`tools/ci/triage-areas.txt`) overlap the PR's changed files, or it is a compile error;
- elsewhere: anything else. Today's examples: `missiontemplates` flaking on an unrelated PR (world-dependent; fixed in #180), and an option tooltip of 128+ characters freezing Windows at startup (modal assert).

Procedure for a thread whose PR is red: run it. Exit 1 = fix your own change. Exit 2 = rerun with `--rerun` (one `rerun-failed-jobs`); if the same check fails again it is real: tell the owning area (printed) with the log excerpt, do not skip or disable the test. Add a line to `triage-areas.txt` when a smoke mode is added.

## 3. New-feature checklist

Copy into the PR (the PR template has it). A feature is not done until each box is ticked or marked n/a with a reason:

- [ ] **Bot commands**: `RiBotRegisterCommand` (`reimagined/bot/bot.h`) to read state and drive the feature; documented in `BOT.md`.
- [ ] **Smoke mode**: `RI_REGISTER_SMOKE_MODE`; added to the default list in `tools/ci/smoke-linux.sh` and `tools/ci/smoke-windows.ps1`, to the suites in `tools/playtest/playtest.ps1`, to `SMOKE_TESTS.md`, and to `tools/ci/triage-areas.txt`.
- [ ] **Windows bot scenario**: `tools\bot\scenarios\<feature>.ps1` (see `economy.ps1`) that drives it only through bot commands and exits 1 on a failed check.
- [ ] **Save compatibility**: extension chunk, reserved OID/`SCREEN_*` range, load of an old save works (`SAVES.md`); new or bumped block has golden fixtures (`tools/dev/gen-save-fixtures.sh`).
- [ ] **Screens**: a new key screen gets a line in `tools/ci/screenshot-keys.txt` and a baseline (`tools/ci/screenshot-diff.sh --update`).
- [ ] Strings via `UT()`; original-file edits marked `ReImagined:`; CRLF/Latin-1 kept.

Known pitfalls:
- Option and menu tooltips and captions have no length limit any more (they are `std::string`). Saves keep the old on-disk layout.
- Fixed `char[]` buffers are byte sizes (`SIZE_MISSION_DESCRIPTION 128` ...); check string lengths in the other languages too.
- Smoke modes must not depend on the random world (the `missiontemplates` flake): force the setup or sweep seeds (`SMOKE_TESTS.md`, *Seed sweeps*).
- The game splits its command line on spaces and ignores quotes: pass paths relative or without spaces.
- Generator changes show only in new profiles.

## 4. Screenshot diff

    tools/ci/smoke-linux.sh build/linux/bin build/smoke menu saveload zephyr hardware
    tools/ci/screenshot-diff.sh build/smoke build/screenshot-diff
    tools/ci/screenshot-diff.sh --update build/smoke      # accept an intended UI change, then commit tests/reimagined/screenshots

The key screens (menu, loaded desktop, ZephyrOS dock/menu/about, hardware memory and panel) are in `tools/ci/screenshot-keys.txt`, baselines in `tests/reimagined/screenshots/<mode>/<name>.png`. A shot fails when more than `SHOT_TOLERANCE` percent (1.5) of pixels differ by more than `SHOT_FUZZ` percent (8) in a channel. CI runs it after the Linux smoke tests (advisory for now: `continue-on-error`, flip it once baselines have proven stable) and uploads `screenshot-diff` with baseline | now | mask images for each difference. The baselines are Linux Xvfb 1024x768 renders, so they say nothing about the Windows renderer.

## 5. CI hygiene (fixed world, no dialogs, conflicts, PowerShell on CI)

- **Fixed world**: `smoke-linux.sh` and `smoke-windows.ps1` set `UPLINK_SEED=1` unless `UPLINK_SEED` is set or `RI_SMOKE_RANDOM=1`. Random-world flakes (`missiontemplates`, economy, the c7 botnet ASan test) came from a world that lacked something; a mode must force what it needs. The seed sweep in `ci.yml` still tries other seeds on purpose.
- **No modal boxes**: `UPLINK_NO_DIALOGS=1` (`reimagined/platform/nodialogs.h`) makes `App::CoreDump`, the graphics-init error and the data-load error log and exit (code 3 for a crash) instead of a Windows message box that waits for a click. The smoke scripts, `playtest.ps1` and the bot session set it. The Windows smoke step also has a 30 minute `timeout-minutes`.
- **Conflicts**: `.github/workflows/conflicts.yml` labels (`merge-conflict`) and comments on open PRs that conflict with main, on every push to main and every 30 minutes. If CI has not started within ~5 minutes, check `mergeable_state` yourself.
- **PowerShell on CI**: the Windows job parses every `tools/**/*.ps1` (blocking) and runs `playtest-all.ps1 -SkipUpdate -Suite quick -Mode tutorial -Minutes 1` (the quick suite minus the modes the smoke step already ran; blocking; report uploaded as `playtest-all-windows`; a runner has no audio device, so that warning is ignored).

Playtest worlds: `playtest-all.ps1` / `playtest.ps1` use a random world on purpose (variety finds bugs), but record the seed (printed, and in the report) so any failure replays with `-Seed <n>`. CI smoke uses seed 1. The report lists credits at start, spent, earned and at end separately (spent/earned are drops and rises between 15 s samples of the bot session).

## 6. Bug-pattern checks (new-code lint, seed sweep)

Most bug-fix PRs so far trace back to a handful of patterns (`BUG_PATTERNS.md`). Two tools guard them:

- `tools/dev/check-new-code.sh [base | --all]`: lints only the lines added since the merge base with `origin/main` (or `<base>`). Rules: `conflict-marker`, `unsafe-copy`, `raw-strncpy`, `length-assert`, `fixed-text-field`, `posix-only`, `posix-header`, `random-assert`, `ps-positional`. A deliberate use carries `lint-ok: <reason>` on the same line. CI: the "Checks" workflow, on every pull request, in seconds.
- `tools/ci/seed-sweep.sh [--daily | --random | --seeds "a b"] [--count N] [modes...]`: runs smoke modes on new worlds and prints a replay command for each failure. The nightly "Nightly seed sweep" workflow runs it on main with 8 date-derived seeds over the world-dependent modes. Before pushing a new or changed smoke mode: `tools/ci/seed-sweep.sh --random --count 5 <mode>`.
- The Linux build compiles `uplink/src/reimagined/` without `-fpermissive` (GCC), so a `const char *` passed where the engine wants `char *` fails locally, as it does on MSVC, instead of first on Windows CI.

## Verify-build run (is the build playable and every mission finishable?)

- `missionsweep` smoke mode (every contract kind and both chains, any world; `MISSIONS.md`, *Mission sweep*): runs in the Linux, ASan and Windows smoke steps and in `seed-sweep.sh`.
- UI: `uitour` / `uiinteract` on Windows (D3D11, the runner's 800x600) are in the default Windows smoke step; for 1080p run
  `SMOKE_SCREEN=1920x1080 SMOKE_PLAYER=1 tools/ci/smoke-linux.sh ... uitour uiinteract` and look at the pictures.
- Real play on Windows (cracking, game time, live trace, no shortcuts): put `[verify-build]` in a PR title (or use Run workflow) and the Windows job
  adds an 8-minute `tools\bot\session.ps1` run; artifact `verify-play-windows` has bot-results.json (money, hacks, peak heat, paid / traced / bailed).
