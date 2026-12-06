# Glasswire Classic UI theme

The approved restyle: the original layout and deep blue palette, with translucent
glass panels, glow on live and alert elements, and smooth type. It ships as a new
theme next to the original look, which stays selectable. Every engine feature below
is switched on by the theme or an option and falls back to the original drawing.

Plan (one small PR each): GW-1 smooth text, GW-2 theme fonts, GW-3 theme style flags
and draw primitives, GW-4 the Glasswire theme folder, GW-5 sharp scaling, GW-6
icons and glass panels, GW-7 per-screen passes, GW-8 background blur, GW-9 make it
the default.

## GW-1 Smooth text

| Option | Default | Meaning |
|---|---|---|
| `graphics_smoothtext` | `1` | Antialiased glyphs. `0` draws the original 1-bit pixel glyphs. Applies at once from Options → Graphics. |

`lib/gucci` holds each font slot as an `FTFont`: an `FTGLPixmapFont` (antialiased,
alpha-blended in the current colour) or the original `FTGLBitmapFont`.
`GciSetSmoothText()` picks the kind for fonts loaded afterwards; `Init_Fonts` reads
the option. Text widths and baselines are the same in both modes.

## GW-2 Theme fonts

A theme's `theme.txt` may name fonts, one line per slot:

```
Font <slot> <file> [pixel size]
```

| Slot | Used by | Default (Dungeon) |
|---|---|---|
| `small` | `HELVETICA_10`, most text | 9 px |
| `normal` | `HELVETICA_12` | 11 px |
| `large` | `HELVETICA_18`, titles | 16 px |
| `mono` | `GCI_FONT_MONO` (new), logs, IPs, tables | 11 px |
| `display` | `GCI_FONT_DISPLAY` (new), big screen titles | 22 px |

`<file>` is relative to the theme folder and must stay inside it. A missing or broken
font falls back to Dungeon at the default size. A locale that brings its own font
(for its glyphs) wins over the theme. Changing the theme reloads the fonts at once.
Parsing lives in `uplink/src/reimagined/ui/themefonts.*` (tests: `ri_gw2_tests`).

## GW-3 Theme style switches and glass drawing

`theme.txt` may also contain `Style <key> <value>` lines:

| Key | Values | Meaning |
|---|---|---|
| `buttons` | `classic` (default), `glass` | Glass buttons and text boxes: a translucent vertical gradient in the theme's `Button*A/B` colours, a light line inside the top edge and a 1 px border. |
| `glow` | `0` (default), `1` | With glass buttons, a soft glow around highlighted and clicked buttons. |
| `opacity` | `10` to `100` (default `70`) | Glass fill opacity in percent. |

Optional colours used by the glass style: `GlassBorder`, `GlassGlow` (derived from the
button colours when missing). Drawing primitives are plain OpenGL 1.x quads with
blending in `uplink/src/reimagined/ui/themedraw.*`; `button_draw` and `textbox_draw`
in `opengl_interface.cpp` call them only when the theme asks. Parsing:
`reimagined/ui/themestyle.*` (tests: `ri_gw3_tests`).

## GW-4 The Glasswire theme folder

`uplink/content/glasswire/` ships next to the exe (staged with the other loose content)
and appears in Options → Theme as **Glasswire Classic**. It sets the fonts (Exo 2 for
text, JetBrains Mono for data, Michroma for display titles; all SIL Open Font License,
licences in `fonts/`), glass buttons with glow, and a deeper blue palette. Images not in
the folder come from the original `graphics/`, so the theme can grow screen by screen.
The original theme stays the default until GW-9.

## GW-5 Sharp scaling

| Option | Default | Meaning |
|---|---|---|
| `graphics_sharpscale` | `1` | Draw an enlarged interface at full resolution. `0` enlarges the original-size picture as A1 did. Needs a restart. |

With A1 the game draws a logical-size picture which is then enlarged, so text and lines
get soft or blocky. Now gucci makes the off-screen scene **k** times the logical size,
where k is the enlargement rounded up to a whole number (at most 4), and shrinks or shows
it 1:1 in the window. The projection is still in logical pixels, so game drawing code is
unchanged; only pixel-based calls need help:

- `glScissor` and `glLineWidth` take window pixels. The game target force-includes
  `lib/gucci/gucci_pixel.h`, which routes them to `GciScissor` / `GciLineWidth`
  (multiplied by k).
- Images (`glDrawPixels`) use `glPixelZoom(k, k)`.
- Fonts are rasterised at k times their size and drawn without zoom; `GciTextWidth`
  still returns logical pixels, so layouts do not move.
- Screenshots (`GciSaveScreenshot`, the smoke tests) capture the full-resolution scene.

At k = 1 (no enlargement, option off, safe mode, no framebuffers) nothing changes.
`GciGetRenderScale()` reports k.

## GW-6 Icons and glass panels

The Glasswire folder now ships its own button images, drawn from scratch by
`tools/art/glasswire_icons.py` (Pillow; run it again after changing a glyph). Each is
an uncompressed RGB TIFF at the original file's pixel size, so layouts do not move:

- HUD toolbar (`hud/*.tif`), game speed buttons, close / add / back / link / up / down.
- The square bullet beside remote menu options (`menuscreenoption*.tif`), teal as in the
  mockup.
- `accessdenied.tif`, `accessgranted.tif` and `proceed*.tif`. The original files bake
  these English words into the image; these do the same with the same words.

With `Style buttons glass`, scrolling text boxes and scroll boxes use the glass button
face, and message boxes and the Dictionary Hacker borders use a new glass panel
(`RiDrawGlassPanel`: PanelBackground colours, GlassBorder edge, soft GlassGlow).


## GW-7a CPU bar and task rows

With `Style buttons glass`:

- The 14 task programs with a row and a progress bar (Log Deleter, Decrypter, File
  Copier, LAN tools, ...) draw a dark track (`TaskTrack`) and a left-to-right gradient
  bar (`TaskBarLeft` to `TaskBarRight`) through `RiGlassTaskTrack` / `RiGlassTaskBar`.
  Each `BorderDraw` returns early, and each `ProgressDraw` skips only its quads, so
  captions are unchanged.
- The CPU bar in the HUD (`lib/vanbakel`) gets the same look through
  `SvbSetDrawHooks`, installed by `RiInstallCpuBarTheme()` from the TaskManager
  constructor. vanbakel stays independent of the game: with no hooks, or a theme
  without glass, it draws exactly as before. A CPU-starved task stays red.

## GW-7b Panels on screens

With `Style buttons glass`, the PanelBackground box that many screens draw behind
their text (local screens such as email and hardware, BBS details, news, software and
hardware sales, rankings, scroll bars, the theme and graphics option lists, and the
ReImagined save slot, tutorial, difficulty, hardware preset and routes panels) is drawn
by `RiGlassPanelBox`. Each call site wraps its original quads in
`if ( !RiGlassPanelBox ( ... ) )` and skips its border when the panel was drawn.

Glass panels now start with a nearly opaque dark base (`GlassPanelBase`), because
without the GW-8 blur, text underneath a translucent panel competes with the panel's
own text. GW-8 can lower that base once the blur exists.

## GW-8 Frosted glass

| Option | Default | Meaning |
|---|---|---|
| `graphics_blur` | `1` | Blur what is behind glass panels in themes with `Style blur 1`. `0` draws the panels nearly solid instead. Applies at once. |

`GciBlurRegion(x, y, w, h)` (gucci) blurs, in place, what has been drawn so far this
frame inside a rectangle. It uses no shaders: the region is copied to a texture, shrunk
into a small scratch framebuffer with a few offset taps, copied back and stretched over
the region with linear filtering and more taps. It needs the off-screen scene that
scaling uses; without it (safe mode, a driver with no framebuffer objects) or after a GL
error it returns false, and `RiDrawGlassPanel` falls back to the nearly opaque base from
GW-7b. With the blur the base is lighter (0.55 instead of 0.92). It works at any render
scale (GW-5).

Glass panels are the only callers, so the cost is a few small passes per visible panel
per frame.

## GW-9 Full coverage
- `Image::density`: a theme image can ship `name@2x.tif` / `@3x` / `@4x`. `RiLoadThemeTIF`
  (`reimagined/ui/themeimage.*`) picks the variant that matches the render scale, so art stays
  sharp at any window size. `Width()/Height()` stay logical; GL uploads use `PixelWidth()/PixelHeight()`.
- New world maps (`worldmaplarge.tif`, `worldmap.tif`) drawn from Natural Earth public-domain land
  data, warped to the game's city positions: `tools/art/glasswire_map.py`.
- `tools/art/glasswire_icons.py` now covers every image under `graphics/` the game loads (main menu,
  software, upgrades, analyser, dialler, gateway, LAN, login panels), at 1x to 4x, LZW compressed.
- Memory banks draw as glass blocks (`RiGlassMemoryBlock`).

## GW-10 Default theme
Glasswire is the default. `Init_Graphics` moves a Classic (`graphics`) profile to Glasswire once,
marked by the hidden option `theme_glasswire_default`; the Theme menu's Default button still picks Classic.
- Tutorial highlight: `superhighlight_draw` hands Glasswire to `RiGlassSuperHighlight`, a bright
  pulsing ring (theme colour `SuperHighlight`); the old dark-to-yellow ramp was invisible on the dark theme.
- Large world map: height is capped so the Save/Load/zoom/Cancel/Connect/Close row stays on screen
  at wide resolutions (it fell off the bottom at 16:9); the map is centred and the row follows it.
  The `features` smoke mode now captures `feat-worldmap.bmp`.
- Map markers and routes: `RiGlassMapNode` (glowing discs: server, mission green, coloured amber,
  gateway cyan) and `RiGlassMapRoute` (glowing line with a packet travelling each hop; traced hops red),
  on both maps. Layout positions use the map's real left edge (`RiWorldMapLargeX1`) instead of 23.

## GW-11 One palette

Every colour the Glasswire look draws comes from a short token ramp
(`reimagined/ui/themepalette.*`): `PalBase`, `PalTrack`, `PalGlassBottom`, `PalGlassTop`,
`PalDeep`, `PalCore`, `PalAccent`, `PalEdge`, `PalLight`, `PalText`, `PalDim`, `PalLink`, set as
colour lines in `theme.txt`. Custom screens call `RiPalColour(token, alpha, classic r, g, b)`,
which keeps the classic colour when the theme has no glass buttons. `clear_draw` paints the
backdrop (`RiDrawThemeBackdrop`).

## GW-12 Slate and teal restyle

New `Style` keys: `radius` (rounded glass corners), `shine` (top-edge highlight),
`backdrop glow|gradient` (gradient uses `BackdropA/B/C`), `dots 0|1`, `routes straight|arcs`
(dashed arcs on the world map), `logo blue|teal`. The theme's blue art was moved onto the slate
ramp with `tools/art/glasswire_recolour.py` (run once; idempotent).

## GW-13 Pills and a darker map

`Style pills N` draws glass buttons up to N px tall (tabs, chips, small actions) as pills.
The world maps' land was pulled towards the sea colour once with
`tools/art/glasswire_recolour.py --darken-maps`.
