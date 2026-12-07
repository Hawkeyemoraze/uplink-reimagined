# Performance: measuring and findings

## Measuring

`--smoketest=perf` (`uplink/src/reimagined/perf/perf_smoke.cpp`) is a measuring mode, not a CI
check. After the usual new game and registration it measures, in the real game:

| Part | How |
|---|---|
| Save | `App::SaveGame` (encrypted, median of 3) and a plain `Game::Save`: time, size, hash. At the start and after the run. |
| World tick | `RI_PERF_DAYS` game days (default 30). The date steps `RI_PERF_STEP` game seconds (default 303, the FAST speed), stopping at each scheduled event like `Date::Update`, and `Game::Update` runs once a step: world objects, scheduler, plot, story, view, interface and every feature tick. Logs cost per step and per game day, the slowest step and day, and world growth every 10 days. |
| Frames | `RI_PERF_FRAMES` frames (default 200) of `Game::Update` + `display()` on the gateway and the large world map, then on the hardware, memory, finance, status and threat radar screens (`RI_PERF_SCREENS=0` skips those five). The Windows frame-time CI step picks every `frames (...)` line up. |
| Load | The real path: log out, then script 91 (the Proceed button). |

```
UPLINK_SEED=101 RI_PERF_DAYS=90 tools/perf/run-perf.sh build/linux/bin build/perf
# under a profiler:
UPLINK_SEED=101 tools/perf/run-perf.sh build/linux/bin build/perf perf record -g -o build/perf.data
```

Results: `build/perf/perf.log`. The run reseeds and rounds the date before simulating, so with
the same `UPLINK_SEED` the plain save after the run (`perf-end.sav`) is the same on every run and
every build that does not change game behaviour. Check an optimisation with
`python3 tools/perf/savecmp.py before/perf-end.sav after/perf-end.sav`. It skips the
`HUBS.state` chunk, whose upkeep runs on a real-time clock (`Hubs_Tick`) and so differs run to run.

Frame times under Xvfb come from Mesa's software renderer (llvmpipe), so they compare builds but
are not what a GPU gives.

Each frame line names the renderer and splits out `present` (GciSwapBuffers: submitting batches,
scaling, the swap). `UPLINK_RENDERER=gl|batch|d3d11|present` picks the renderer (RENDERER.md); on Windows
`tools/ci/frametime-windows.ps1` runs all of them. Batching renderer, Linux llvmpipe, December 2026:
gateway 14.8 to 6.7 ms, world map 22.4 to 8.5 ms per `display()` (most of what is left is llvmpipe
filling pixels inside `present`). The biggest single cost was the gateway map uploading its hi-res
art into a texture every frame (64% of drawing time); the recorder now skips unchanged uploads.

## Findings (December 2026, Linux, RelWithDebInfo)

World at the start: 426 computers, 438 locations, 137 companies, 137 people. Save 1.5 MB at the
start, 1.96 MB after 30 days, 2.2 MB after 120 days (news and mission lists level off).

| Area | Before | After | Notes |
|---|---|---|---|
| World tick, per step | 0.346 ms | 0.043 ms | `UpdateBTree` copied every world tree into a `DArray` one item at a time, and `DArray` grew by one slot per item (copy everything) after scanning for a free slot from 0: O(n²) every 2 game seconds. Fixed in `lib/tosser/darray.cpp`. |
| World tick, per game day | 102 ms | 12.6 ms | Same fix. 120 days: 107 → 14.3 ms a day. |
| Encrypted save | 13 to 20 ms | same | Autosave runs every real minute. |
| Load (script 91) | 55 to 70 ms | same | |
| `display()`, gateway | 5 ms | same | llvmpipe. Renderer, see below. |
| `display()`, world map | 6 to 8 ms | same | |

After the fix, game logic is about 1% of a frame. What is left in the world tick: per-computer
`Computer::Update` (two `rand()` calls each, which must stay for identical behaviour), the HUD's
per-frame button lookups by name, and the remaining tree-to-array copies in `UpdateBTree` and
`WorldGenerator::GetRandom*`.

Renderer (owned by the Glasswire restyle; reported there, not changed here): 77% of
`EclDrawAllButtons` is text through FTGL pixmap glyphs (one `glDrawPixels` per glyph), 14% is
`Image::Draw` (`glDrawPixels`). Every button is redrawn every frame. `EclGetButton` is a linear
`strcmp` search over all buttons; `HUDInterface::Update` calls it once per message and mission each
frame.

## No-vsync measuring (`UPLINK_NOVSYNC=1`)

With vertical sync on, Direct3D 11 reads about one refresh interval (16.4 ms at 60 Hz on the laptop, about 15 ms of it waiting
for vsync), which hides the real cost. `UPLINK_NOVSYNC=1` (or `tools\ci\frametime-windows.ps1 -NoVsync`) turns sync off for every
path: Direct3D 11 presents with interval 0 and, after each present, waits for a GPU event query so "present" includes the
GPU's drawing time; OpenGL sets swap interval 0. The perf log labels the lines ", no vsync". For measuring only, never for play.
