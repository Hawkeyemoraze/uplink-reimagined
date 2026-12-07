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
- **UI changes**: a UI PR is not done until (1) you have **opened and looked at** its after-screenshots and their neighbours
  (`SMOKE_SCREEN=1920x1080 SMOKE_PLAYER=1 tools/ci/smoke-linux.sh ... uitour`, plus a small size) and judged them, and (2) `uitour` and
  `uiinteract` pass (`docs/reimagined/UIQA.md`; new findings fail, never add known-list lines to hide one). Run `tools/ci/screenshot-diff.sh`;
  accept intended changes with `--update --reviewed "<what you saw>"` and commit the baselines (CI checks the review log). Say in the PR what you viewed.
- **No CI after a push?** If checks have not started within ~5 minutes, check `mergeable_state` of the PR
  (`gh api repos/<repo>/pulls/<n> --jq .mergeable_state`): `dirty` = conflict with main, so merge main into the branch.
  The Conflict watch workflow also labels such PRs `merge-conflict` and comments.
- **Tests and runs**: smoke scripts use a fixed world (`UPLINK_SEED=1`; `RI_SMOKE_RANDOM=1` or your own `UPLINK_SEED` overrides)
  and set `UPLINK_NO_DIALOGS=1` (failed asserts exit non-zero instead of showing a Windows error box). A new smoke
  mode must not depend on a lucky world: force what it needs. Windows jobs have a timeout, so a hang fails fast.

## Recurring bug patterns (detail and history: `docs/reimagined/BUG_PATTERNS.md`)
- Before pushing: `tools/dev/check-new-code.sh` (CI "Checks" runs it). It flags conflict markers, unbounded string copies,
  length asserts, POSIX-only calls, asserts on random picks and PowerShell positional binding in lines you added.
- Windows is where most first CI runs broke: no POSIX-only calls or headers unguarded, no `const char *` into a `char *`
  parameter (Linux now rejects it in `reimagined/`), and `.ps1` changes need `[CmdletBinding(PositionalBinding = $false)]`,
  paths with spaces and Windows PowerShell 5.1 in mind.
- Text goes in `std::string`, never a new `char[N]` field: translations and templates are longer than the English.
- A random pick (`GetRandom*`, accounts, contacts, links) can be empty in some worlds: handle it, don't assert.
  New or changed smoke mode: `tools/ci/seed-sweep.sh --random --count 5 <mode>` before pushing.
- Don't keep a pointer into a container or an Eclipse button across a call that can add or remove entries; look it up
  again. Timers and bot commands can fire after their screen is gone: return quietly.
- A bug fix starts with a smoke, bot or unit check that fails before the fix. Tests check what the feature itself records
  (ledger, event, flag), not a proxy like cash, and the bot reads screens through the same code the screen uses.
