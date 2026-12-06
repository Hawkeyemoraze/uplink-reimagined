# Renderer: native Direct3D 11 behind the ri_* shim

> **TL;DR** On Windows the game draws natively with Direct3D 11. Every GL call it makes goes
> through `lib/gucci/ri_gl.h` to a recorder (`ri_render.cpp`) that keeps the fixed-function state,
> turns immediate mode, images and text into batches of triangles, and hands them to a backend.
> OpenGL is the fallback (automatic if Direct3D 11 cannot start) and the in-game switch
> (`graphics_d3d11` = 0). A GL call outside the shim draws nothing under Direct3D 11:
> `tools/dev/check-gl-shim.sh` (CI) lists them.

## Why

Before: the game drew with OpenGL into an off-screen buffer, read every frame back to the CPU and
copied it into a Direct3D 11 flip-model swap chain (the "presenter", added because GL windows flash
black or flicker under the volume pop-up, alt-tab and notifications). That copy cost a GPU stall and a
full-frame upload every frame, and the drawing itself was about 1,500 immediate-mode calls plus one
`glDrawPixels` per glyph (PERFORMANCE.md). Now the game's drawing becomes a few hundred batched draw
calls straight into a D3D11 render target, and nothing is copied.

## Renderers

| `UPLINK_RENDERER` | What draws | Where |
|---|---|---|
| `d3d11` | recorder + Direct3D 11 backend (`ri_backend_d3d11.cpp`), no GL context | Windows default (`graphics_d3d11` 1). Hardware device, else WARP. |
| `gl` | plain OpenGL, immediate mode, exactly the old code path | `graphics_d3d11` 0, safe mode, Linux default, fallback |
| `present` | plain OpenGL copied into D3D11 every frame (the old presenter) | Windows, for comparisons only |
| `batch` | recorder + OpenGL vertex arrays (`ri_backend_gl.cpp`) | any platform; CI checks the recorder with it |

`UPLINK_D3D11=0/1` still works. The log says which one started (`Graphics: ...` lines in debug.log).

## How the recorder stays faithful

* Vertices go through projection x modelview and the viewport like GL, then stay in scene pixels
  (logical size x render scale, origin top left).
* Aliased lines are quads one line width tall (x-major) or wide (y-major), the shape GL's
  diamond-exit rule fills, half open at the far end. `GL_LINE_SMOOTH` with blending gets a one-pixel
  feathered edge. Stipple is per pixel along the major axis and continues along strips.
* `glDrawPixels` (Image::Draw) is a textured quad at the raster position; textures are cached by
  pixel pointer and a content hash, so images changed in place are re-uploaded.
* Text (`ri_text.cpp`) uses the same FreeType face, size, load flags and render mode as the FTGL font
  in the slot, and FTGL's pen arithmetic, from a glyph atlas. FTGL still measures (`GciTextWidth`).
  FTGL's `FaceSize(size, 96)` really sizes at 72 dpi (it passes the previous resolution, 0, to
  FreeType); the atlas does the same, or text comes out a third larger.
* `glTexImage2D` hashes the source and skips the conversion, upload, mipmaps and batch flush when the
  same picture goes into the same texture again (the gateway map uploads its art every frame).
* `glPushAttrib`/`glPopAttrib` restore only the groups in the mask; `glClear` honours the scissor.
* Frosted glass (`GciBlurRegion`) runs the same downsample/upsample taps on backend render targets.
* `glReadPixels` (screenshots, smoke tests) reads the scene back from the backend.
* GLU's `gluScaleImage` needs a GL context, so `Image::Scale` uses an area-average scaler instead
  when there is none.

## Checks

* Linux CI: `tools/ci/renderer-compare.sh` runs menu, zephyr, hardware and ui with
  `UPLINK_RENDERER=batch` and compares every shot with the plain OpenGL run (fails above 1.5% of pixels;
  today they differ by 0.00 to 0.04%, the moving map dot and the clock).
* Windows CI: the smoke modes run on Direct3D 11 (WARP on the runner) and fail if the game fell back to
  OpenGL; menu, saveload, features and ui also run on OpenGL. `tools/ci/frametime-windows.ps1` prints
  frame times per renderer to the job summary (advisory: software rendering on the runner).
* Frame time on a real PC: `pwsh tools/ci/frametime-windows.ps1 -BinDir <game folder>`. With the
  batching renderer the perf mode's frame line also gives draw calls and vertices per frame
  (gateway about 60 calls and 8,500 vertices, world map about 90 and 15,500).

## Adding drawing code

Use the GL calls the game already uses. A new GL entry point needs a forwarder in `ri_gl.h` and an
implementation in `ri_render.cpp` (or it is a no-op under Direct3D 11); `check-gl-shim.sh` tells you.
Libraries that draw need the force-included `gucci_pixel.h` (CMakeLists.txt does this for `uplink`
and `vanbakel`).
