# Claude notes (keep this file short; put detail in `docs/`)

**Private, license-restricted source.** Never push or paste any of it anywhere public
(repos, gists, issues elsewhere, pastebins, web tools). See `docs/reimagined/LICENSE_SUMMARY.md`.

## Setup, build, test
- Fresh Linux container: `tools/dev/setup-linux.sh --build` (deps, xvfb, ccache, build).
- Build: `cmake --preset linux && cmake --build --preset linux` (Windows 11 x64: `windows-x64` presets).
- Smoke: `tools/ci/smoke-linux.sh build/linux/bin build/smoke <modes>` before waiting on CI.
  Modes: `docs/reimagined/SMOKE_TESTS.md`. Build details: `docs/reimagined/BUILDING.md`.

## Before changing code
- Skim `docs/reimagined/ARCHITECTURE.md` (engine map, hotspots) and `docs/reimagined/WORK_ORDER.md` (owners).
- Hot files (`lib/gucci`, `lib/eclipse`, `app/opengl*`, generators, `serialise.h`, ...): read
  `docs/OWNERSHIP.md` and check open PRs first.
- Extension points (registries for objects, tools, screens, notifications): `docs/reimagined/EXTENDING.md`.

## Conventions
- New subsystems go in `uplink/src/reimagined/`. Mark every edit to an original file with a `ReImagined:` comment.
- Original files are mostly **CRLF + Latin-1**: preserve both; no reformatting or whole-file rewrites.
- Saves: never add fields to existing `Save()/Load()`. Use the extension chunk and your reserved
  OID / `SCREEN_*` ranges (`docs/reimagined/SAVES.md`). A new or version-bumped block needs golden
  fixtures: run `tools/dev/gen-save-fixtures.sh` and commit them (CI `savefixtures` fails without).
- Profile files the game rewrites at runtime go through `reimagined/platform/atomicfile.h` (tmp, flush, rename).
- Drawing: only GL calls the `ri_*` shim covers (`lib/gucci/ri_gl.h`; Windows draws them with Direct3D 11,
  `docs/reimagined/RENDERER.md`). `tools/dev/check-gl-shim.sh` lists any that are not.
- Player-visible strings: `UT(key, english)` / `UtFormat` (`docs/reimagined/LOCALIZATION.md`).
- Generator changes only show up in **new** profiles.

## Dev tools (detail: `docs/reimagined/DEVTOOLS.md`)
- **Laptop playtest** (Windows): `tools\playtest-all.ps1` (pull, all modes, bot scenarios, timed session, one report).
- **Red CI**: run `tools/ci/triage.sh <pr>` first. Exit 1 = your change, fix it. Exit 2 = elsewhere: `--rerun` once;
  if it repeats, report the owning area; never skip or disable a test to get green.
- **New feature** must ship: bot commands, a smoke mode (registered in smoke scripts, playtest suites, `triage-areas.txt`),
  a `tools\bot\scenarios\*.ps1`, save compatibility + fixtures, and key-screen baselines. Checklist and pitfalls in DEVTOOLS.md.
- **UI changes**: run `tools/ci/screenshot-diff.sh` after smoke; accept intended changes with `--update` and commit baselines.
- **No CI after a push?** If checks have not started within ~5 minutes, check `mergeable_state` of the PR
  (`gh api repos/<repo>/pulls/<n> --jq .mergeable_state`): `dirty` = conflict with main, so merge main into the branch.
  The Conflict watch workflow also labels such PRs `merge-conflict` and comments.
- **Tests and runs**: smoke scripts use a fixed world (`UPLINK_SEED=1`; `RI_SMOKE_RANDOM=1` or your own `UPLINK_SEED` overrides)
  and set `UPLINK_NO_DIALOGS=1` (failed asserts exit non-zero instead of showing a Windows error box). A new smoke
  mode must not depend on a lucky world: force what it needs. Windows jobs have a timeout, so a hang fails fast.
