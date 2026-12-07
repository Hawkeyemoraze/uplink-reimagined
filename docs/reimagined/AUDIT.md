# Audit report (Dec 7, 2026)

Measured, not guessed. Nothing here has been fixed yet; the owner picks what to act on. Method and caveats are listed
per section. Numbers come from three recent green CI runs on main (Dec 6, 20:18, 21:41 and 23:26 UTC), a full local
Linux smoke run (Xvfb, llvmpipe software GL, shared container), and `git log` over Dec 4-7.

## 1. Build and CI times (3 CI runs on main, averages)

Wall time of a CI run is set by the slowest job: the Windows job (about 23 min). Jobs run in parallel.

| Job | Avg | Note |
|---|---|---|
| Windows build (MSVC x64, vcpkg) | 1373 s | critical path |
| Linux build + smoke tests | 1163 s | |
| Linux ASan/UBSan smoke tests | 971 s | |

Slowest steps, ranked:

| # | Step | Avg | Why it matters |
|---|---|---|---|
| 1 | Windows: `playtest-all.ps1` quick suite (menu, saveload, tutorial, opening) | 672 s | half of the Windows job. It repeats four modes that the Windows smoke step already runs (324 s). |
| 2 | ASan: all smoke modes under ASan/UBSan | 623 s | the whole suite runs a second time. |
| 3 | Linux: smoke tests (all modes) | 549 s | |
| 4 | Windows: smoke tests | 324 s | |
| 5 | Linux: seed sweep | 317 s | |
| 6 | ASan: configure and build | 304 s | still slow with ccache (header edits rebuild most of it). |
| 7 | Windows: Build | 195 s | no compiler cache on Windows (only vcpkg binaries are cached). |
| 8 | Linux: Build | 126 s | ccache works (restore takes 7 s). |
| 9 | Windows: smoke (OpenGL fallback) / frame time | 79 s / 76 s | |

Ideas, ranked by saving (not done): (1) drop or trim the Windows quick playtest suite where it duplicates smoke modes,
up to about 10 min off the critical path; (2) run ASan on a subset of modes, or split it into two parallel jobs (up to
about 5 min off that job, which is not the critical path); (3) shard the Windows smoke modes over two jobs; (4) add
sccache or clcache on Windows (up to about 2 min).
Not measured: ccache hit rate (the stats go to the log but were not parsed), and queue time before jobs start.

## 2. In-game frame times

Tools: `tools/ci/frametime-windows.ps1` (CI step, 200 frames) and the Linux `perf` smoke mode.

| Where | Screen | Display mean / p95 | Present mean |
|---|---|---|---|
| Windows CI, OpenGL | gateway | 5.48 / 5.98 ms | 0.52 ms |
| Windows CI, OpenGL | world map | 6.64 / 7.09 ms | 0.37 ms |
| Windows CI, Direct3D 11 | gateway | 16.08 / 16.38 ms (49 draw calls, 17.8k vertices) | 13.52 ms |
| Windows CI, Direct3D 11 | world map | 15.95 / 16.05 ms (78 draw calls, 25.5k vertices) | 13.22 ms |
| Linux llvmpipe (software) | gateway | 12.15 / 14.91 ms | 2.53 ms |
| Linux llvmpipe (software) | world map | 18.52 / 22.80 ms | 1.64 ms |

Findings:
1. The world map is the most expensive key screen on every path (about 20% more than the gateway, 50% on Linux).
2. On the CI runner Direct3D 11 shows about 16 ms with a 13 ms present, which looks like a 60 Hz vsync or a software
   adapter (the runner has no real GPU). It cannot be compared with OpenGL there. It needs a run on the laptop with
   `tools\playtest-all.ps1`, which is where the flicker was fixed and where a real number exists.
3. Game update is cheap: 0.08-0.3 ms per frame. Cost is all drawing. Simulation: 4436 steps in 371 ms (15 game days,
   24.7 ms per game day, slowest step 2.9 ms, slowest day 54 ms). Encrypted save 35-38 ms, load 111 ms, save size 2.6-2.9 MB.
4. Gap: only the gateway and the world map are measured. Zephyr dock with several windows open, Memory screen, a file
   server and the market screens have no frame-time number. A `frames` list in the perf mode would cover them.

## 3. Slowest tests and smoke modes (local Linux, sequential, 40 modes, 621 s total, no failures)

| Mode | Time |
|---|---|
| timetrial | 83 s |
| botplay | 47 s |
| demo | 45 s |
| tutorial | 39 s |
| puzzles | 28 s |
| features, bounce | 18 s each |
| zephyr, security, hardware | 16 s each |
| ui | 15 s |
| ransom | 14 s |

The top four are 214 s (34%) of the total. `timetrial` is a timed human-pace run and is mostly waiting by design;
`botplay` and `demo` replay real play. Unit tests (`tests/reimagined`) take 11 s in CI, so they are not a cost.
Screenshot diff on Linux reports two baseline diffs (`rivalsui/rivals-trails` 2.25%, `zephyr/zephyr-menu-hover` 3.13%,
tolerance 1.5%) identically on main and on the refactor branches here, so they come from the Linux renderer rather than from code
changes. Worth a baseline decision. (CI passes them, so the baselines may be Windows-specific or CI has a looser setting.)

## 4. Code health (src/reimagined, 460 files, 93k lines; generators and original code measured separately)

Good: only 10 uses of `strcpy/sprintf/strcat` in new code, 7 fixed `char[N]` fields, 14 TODO/FIXME, 12 `UplinkAssert`.

Ranked:
1. **Fixed buffers and unbounded copies in new code: fixed (PR 219).** The 10 unbounded calls now use `snprintf`; each was
   already length-checked, so this was hardening. The first version of this audit overstated the rest: the five `char name[48]` in
   `taskmanager/c7bar.h` are local button names for the Eclipse API, and `systemid` / `puzzleid` in the puzzle screens are tied to
   the saved screen layout, so they stay.
2. **Very large files.** Original: `plotgenerator.cpp` 4990 lines, `worldgenerator.cpp` 4259, `missiongenerator.cpp` 4134 (356
   `ReImagined` edits in the last one), `worldmap_interface.cpp` 2063, `opengl_interface.cpp` 2027. New: `defense_game.cpp` 1880,
   `windowdrag.cpp` 1470, `c5logic.cpp` 1398, `worlddata.cpp` 1328, `smoketest.cpp` 1305, `market.cpp` 1253.
   `missiongenerator.cpp` is the best next split by edit density.
3. **Conflict hot spots** (files edited by the most commits since Dec 4): `smoketest.cpp` 27 (now a registry, the history is old
   edits), `options.cpp` 25 (fixed in this round), `opengl.cpp` 19, `uplink.cpp` 14, `ui_smoke.cpp` 13, `ids.h` 13, `gucci_sdl.cpp` 12,
   `gucci.h` 12, `windowdrag.cpp` 11. `connection.cpp` had 9, all in `Connect()` (fixed in this round).
4. **Static state.** 28 file-level `static ... s_*` variables in `reimagined/`; fine while single-threaded, but they are what
   the "pointer across a call" bug pattern grows from. Not measured per use.
5. **Not measured:** dead code and duplicated code. No `cppcheck` or duplicate finder is installed in the container and the
   build does not enable `-Wunused-function` for `reimagined/`. Suggested next step: a one-off `-Wunused` build plus `jscpd`
   run on a machine where they can be installed.

## Status of the findings (Dec 7)

| Item | Result |
|---|---|
| CI: Windows quick suite repeated smoke modes; ASan ran every mode on PRs | Fixed in PR 218. Measured on its own run: Windows job 1373 s to 1135 s, ASan job 971 s to 646 s. Main still runs ASan on all modes. |
| Fixed buffers / unbounded copies | Fixed in PR 219 (see section 4). |
| `missiongenerator.cpp` size | Split in PR 220 into core (353 lines), generate (2683) and complete (1209). The lint now skips lines that were only moved. |
| Frame times: more screens | PR 221 adds hardware, memory, finance, status and threat radar. CI (OpenGL): 7.9, 9.1, 8.0, 7.9, 8.0 ms against gateway 5.8 and world map 7.0. |
| D3D11 reads one refresh interval | PR 227: `UPLINK_NOVSYNC=1` / `-NoVsync` measure draw cost. Needs a laptop run. |
| Not done | Dead code and duplication measurement; screenshot baseline question (rivals-trails, zephyr-menu-hover); the HUD split (hud_interface.cpp is rarely edited; `worldmap_interface.cpp` at 2063 lines and 11 recent edits is the better candidate, once the open UI PRs land). |

## What this round changed

- PR 210: `Connection::Connect` runs player-connect hooks from a registry (`RI_REGISTER_PLAYER_CONNECT`).
- PR 212: 16 ReImagined option defaults moved from `Options::CreateDefaultOptions` to `RI_REGISTER_OPTION_DEFAULT`.
- Not split yet: the main HUD file (`hud_interface.cpp`, 917 lines, rarely edited since ZephyrOS). It is on hold while three UI threads change the HUD;
  by edit count it is not a hot spot.
