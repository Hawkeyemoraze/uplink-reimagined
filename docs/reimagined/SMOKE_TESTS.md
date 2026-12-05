# Smoke tests and CI (F0-4)

A fast "did I break it" signal for every branch. Two checks run the **real game**
(no mocks), driven from inside the process by `uplink/src/reimagined/smoketest/`:

| Mode | What it does | Fails when |
|---|---|---|
| `menu` | Boots to the login menu, draws a frame, saves `menu.bmp`. | Menu isn't the login screen, the "new user" button is missing, or the frame is blank. |
| `saveload` | `menu`, then: new game (script 90) → registration page of the public access server → register `SmokeTestAgent` through the real registration script (33) → **save** (encrypted `.usr`, `App::SaveGame`) → **log out** to the menu → **load** like the Proceed button (script 91) → compare handle, date, balance, rating and world/computer/people/company/location/mission/message/link counts → let the loaded game run 2 s → plain save A → load → save B → load → save C, require **B == C byte for byte**. | Any step asserts/crashes, any compared value changes, or B ≠ C. |

Screenshots: `menu.bmp`, `registration.bmp`, `loaded.bmp` (CI converts them to PNG on Linux).
Every line the harness prints starts with `[smoketest]` and goes to `debug.log`
(the game redirects stdout/stderr there). Exit code: 0 pass, 1 failed check,
2 watchdog timeout.

Why B == C and not A == B: `Load()` rebuilds a few fields instead of restoring
them (today exactly one: `RemoteInterface::previousscreenindex`, reset by
`Create()`), so A vs B is only logged. A field that is saved but not loaded (or
the reverse) misaligns the stream and fails the test.

## Run locally

Linux (needs `xvfb-run`; ImageMagick optional):

```bash
cmake --preset linux && cmake --build --preset linux
tools/ci/smoke-linux.sh                       # both modes, output in build/smoke/
tools/ci/smoke-linux.sh build/linux/bin build/smoke saveload
```

It uses a throwaway `HOME`, so your own `~/.uplink` profile is never touched.

Windows (Developer PowerShell, after `cmake --build --preset windows-release`):

```powershell
pwsh tools\ci\smoke-windows.ps1               # output in build\smoke\
```

On Windows the game still keeps its profile in `users\` next to the exe; the
script only removes `debug.log` and the `SmokeTestAgent` save there. Or by hand:
`uplink.exe -graphics_fullscreen --smoketest=saveload --smoketest-out=C:\temp\smoke`.

## CI (`.github/workflows/ci.yml`)

| Job | Runner | Blocking | Notes |
|---|---|---|---|
| Linux build + smoke tests | ubuntu-24.04 | yes | apt packages, ccache cached; both smoke modes under Xvfb (Mesa llvmpipe). |
| Windows build | windows-2022 | yes | MSVC x64 via the `windows-x64` preset, the runner's vcpkg, vcpkg binaries cached with `actions/cache` (files provider). |
| Windows smoke tests | same job | **no** (`continue-on-error`) | Hosted runners only have GDI OpenGL 1.1. Make it blocking once it has been green for a while. |

Minute budget (private repo; Windows minutes count double): runs on pushes to
`main`, on PRs and by hand only; a new push cancels the older run; doc-only
changes skip CI. Expect the first Windows run to take 20 to 30 minutes while
vcpkg builds SDL2, SDL2_mixer, FreeType, FTGL, libtiff and libmikmod; later runs
reuse the cached binaries. Linux takes a few minutes. Artifacts (screenshots,
logs, the plain round-trip saves) expire after 7 days and are private to the repo.

## Extending

Add a step function in `smoketest.cpp` and chain it with `GciTimerFunc` so real
frames run in between. A feature that adds saved data (via the F0-3 extension
chunk) should add its own value to `WorldFacts` so the round trip checks it.
