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
- Player-visible strings: `UT(key, english)` / `UtFormat` (`docs/reimagined/LOCALIZATION.md`).
- Generator changes only show up in **new** profiles.
