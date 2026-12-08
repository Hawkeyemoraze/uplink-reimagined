// ReImagined (ZephyrOS, phase 1): drawing for the ZephyrOS shell.
//
// Immediate-mode GL in logical pixels, like reimagined/ui/themedraw.*, so it goes
// through the render overhaul's ri_* shim (lib/gucci/ri_gl.h) and works with
// sharp scaling, the D3D11 presenter and the software renderer CI uses. Every
// call saves and restores the GL state it changes. Neutral colours come from the
// GlassWire palette (themepalette.h); each app brings its own accent.

#ifndef RI_ZEPHYR_ZDRAW_H
#define RI_ZEPHYR_ZDRAW_H

#include "reimagined/ui/themedraw.h"
#include "reimagined/zephyr/zlayout.h"

RiRGB ZHex ( unsigned hex );

// Rounded rectangle, top colour fading to bottom colour.
void ZFillRound    ( const ZRect &r, int radius, RiRGB top, float topAlpha, RiRGB bottom, float bottomAlpha );
// 1 px rounded outline.
void ZOutlineRound ( const ZRect &r, int radius, RiRGB colour, float alpha );
// Filled circle.
void ZDisc         ( float cx, float cy, float radius, RiRGB colour, float alpha );
// Text in the given gucci font (HELVETICA_10, GCI_FONT_MONO, ...); y is the baseline.
void ZText         ( int x, int y, const char *text, int font, RiRGB colour, float alpha );
int  ZTextWidth    ( const char *text, int font );

// Frosted glass behind a shelf, bar or window: blurs what is underneath when the theme and
// the graphics_blur option allow it, then lays the tinted glass on top.
void ZGlass        ( const ZRect &r, int radius, float strength );

// ---- dock ----
void ZDrawDockShelf  ( const ZRect &shelf );
// art: hi-res icon name (zicons.h, "zephyr/<art>.tif"); falls back to the vector icon in the accent.
void ZDrawDockTile   ( const ZRect &tile, const char *art, unsigned accent, int icon, bool hovered, bool pressed );
void ZDrawRunningDot ( const ZRect &tile, int baselineY );
void ZDrawBadge      ( const ZRect &tile, int count );
void ZDrawLabel      ( const ZRect &label, const char *text );

// The app's glyph, white, inside the tile.
void ZDrawIcon       ( int icon, const ZRect &tile );

// ---- menu bar ----
void ZDrawMenuBar    ( int screenW );
// The ZephyrOS mark (left end of the menu bar); size is the box it fits in.
void ZDrawLogo       ( int x, int y, int size, bool highlighted );
// A status pill: rounded, tinted with colour (alpha 0 draws plain text only).
void ZDrawPill       ( const ZRect &r, RiRGB colour, float alpha );

// Pause / normal / fast / very fast; selected and hover are segment indices (-1 for none).
void ZDrawSpeedControl ( const ZRect &r, int selected, int hover );
// A drop-down menu (ZMenuRect) with one text row per item; hover is the row under the mouse.
// enabled may be NULL (every row enabled); disabled rows are dimmed and never highlighted.
void ZDrawMenu       ( const ZRect &menu, const char *const *rows, const bool *enabled, int count, int hover );
// A menu bar title ("Utilities"), highlighted while its menu is open or the mouse is over it;
// bold titles are drawn brighter.
void ZDrawMenuTitle  ( const ZRect &r, const char *text, bool bold, bool highlighted );

// ---- window chrome ----
// hoverPart is a ZChromeHitPart: the round controls show their symbols while the mouse
// is over any of them, as on the reference desktop.
void ZDrawWindowChrome ( const ZChrome &chrome, const char *title, unsigned accent, bool focused, int hoverPart );
// ReImagined: just the close / minimise / zoom controls of a chrome (see ZDrawWindowChrome).
void ZDrawWindowLights ( const ZChrome &chrome, bool focused, int hoverPart );

#endif
