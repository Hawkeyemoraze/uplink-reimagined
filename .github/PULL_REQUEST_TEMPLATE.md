## What and why

## New-feature checklist (tick or write n/a + reason; details in docs/reimagined/DEVTOOLS.md)
- [ ] Bot commands (`RiBotRegisterCommand`) + `BOT.md`
- [ ] Smoke mode registered (smoke-linux.sh, smoke-windows.ps1, playtest suites, SMOKE_TESTS.md, triage-areas.txt)
- [ ] Windows bot scenario in `tools/bot/scenarios/`
- [ ] Save compatibility (extension chunk, reserved OIDs) + golden fixtures
- [ ] Key screens: baselines updated (`tools/ci/screenshot-diff.sh --update`)
- [ ] Tooltips under 128 chars, strings via `UT()`, `ReImagined:` marks, CRLF/Latin-1 kept
