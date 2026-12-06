# File ownership between parallel threads

Several threads work in this repo at once. Most conflicts and redone work come from two
threads editing the same hot file. This page is the lightweight protocol. See also
`reimagined/ARCHITECTURE.md` (hotspots) and `reimagined/WORK_ORDER.md` (waves).

## Hot files

Treat these as "one owner at a time":

- UI renderer / widgets: `lib/gucci/*`, `lib/eclipse/*`, `uplink/src/app/opengl*`
- Generators: `uplink/src/mission/missiongenerator.cpp`, `uplink/src/world/generator/worldgenerator.cpp`
  (and the rest of `world/generator/*`)
- Plumbing registries: `taskmanager.cpp`, `remoteinterface.cpp`, `localinterface.cpp`, HUD code,
  `serialise.h`, `CMakeLists.txt`, `vcpkg.json`, `.github/workflows/ci.yml`

New subsystems go in `uplink/src/reimagined/` and rarely collide; prefer adding there plus a
one-line registration over editing a hot file.

## Claiming a file

1. **Check before starting.** List open PRs and branches touching the file:
   `gh api 'repos/hawkeyemoraze/uplink-reimagined/pulls?state=open&per_page=100'` then
   `gh api repos/hawkeyemoraze/uplink-reimagined/pulls/<n>/files`, or search the PR titles.
   Also read the table below.
2. **Claim it.** Add or update your row in the table below in your first small PR (or ask the
   coordinator to). Name the thread, the files or directories, and what you are doing.
3. **If someone holds it,** keep your change minimal, put new code in a new file, or wait for
   their PR to merge and rebase. Don't fix the same bug in parallel.
4. **Release it** by deleting your row in the PR that finishes the work.
5. Keep PRs small and merge them promptly; a held file is a blocker for everyone else.

## Current holders

| Thread / feature | Holds | Notes |
|---|---|---|
| Trading 2 (PR 127) | `reimagined/market/trading*`, `reimagined/market/market_monitor.cpp` | FCC database, advanced trading; see `reimagined/TRADING.md`. Delete the row when it merges |
| Glasswire restyle | UI renderer files (`lib/gucci`, `lib/eclipse`, `app/opengl*`) | see `reimagined/GLASSWIRE.md` |
| Hardware overhaul | hardware/gateway data, task manager hardware code | |
| Stock and options trading | `reimagined/market/trading*`, `reimagined/market/market_monitor.cpp` | see `reimagined/TRADING.md` |
| Endgame goals (E5) | `reimagined/endgame/`, `data/endgame/` | leaderboard, titles, retirement, NG+ variants, difficulty raise; see `reimagined/ENDGAME.md` |
| Opening day | `reimagined/opening/`, `data/opening/`, `data/story/opening.json` | guided first-hour chain and starting backgrounds; see `reimagined/OPENING.md` |
| Legibility (digest, receipts, radar) | `reimagined/legibility/`, `data/manual/legibility.json` | new files only; one new observer hook in `market.h`/`market.cpp`; see `reimagined/LEGIBILITY.md` |
| Economy pacing (Batch 4) | `reimagined/economy/`, `data/economy/`, `data/contacts/econ.json` | sinks, fixer, fronts, employer chains; see `reimagined/ECONOMY.md` |
| Persistent rival agents | `reimagined/rivals/*`, `data/rivals/*`; pacing report, one trace-timing line, one C1 report guard | see `reimagined/RIVALS.md`; no other feature owns these files |
| Cover-ups (case file, fall guy) | `reimagined/coverup/`, `data/coverup/`, `data/manual/coverup.json`; two helpers in `heat.cpp`, one call in `heat_game.cpp`, one export in `defense_game.cpp`, one marked line in `criminalscreen_interface.cpp` | see `reimagined/COVERUP.md` |
| FCC investigation database | `reimagined/market/fcc_game.cpp`, `data/servers/fcc.json`, Trading 2 tuning | see `reimagined/TRADING2.md` |
| ZephyrOS shell | `reimagined/zephyr/`, `uplink/content/glasswire/zephyr/`, `tools/art/zephyr_icons.py`; the HUD-update hook in `reimagined/core/hooks.*` | hides the classic HUD buttons at runtime (no HUD file edits); a new classic HUD button needs adding to `IsClassicHudButton` in `zshell.cpp`; see `reimagined/ZEPHYR.md` |

Keep this table current; stale rows are worse than none.
