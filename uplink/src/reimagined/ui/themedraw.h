// ReImagined (GW-3): drawing primitives for the glass theme style.
//
// Plain OpenGL 1.x quads with alpha blending, in logical screen pixels, so they
// work with A1 scaling, safe mode and the software renderer CI uses. Each call
// saves and restores the GL state it changes.

#ifndef RI_UI_THEMEDRAW_H
#define RI_UI_THEMEDRAW_H

struct RiRGB { float r, g, b; };

// Mix of two colours; t = 0 gives a, t = 1 gives b.
RiRGB RiMix ( RiRGB a, RiRGB b, float t );

// Filled rectangle, top colour fading to bottom colour.
void RiDrawVGradient ( int x, int y, int w, int h, RiRGB top, float topAlpha, RiRGB bottom, float bottomAlpha );

// ReImagined (GW-7): filled rectangle, left colour fading to right colour.
void RiDrawHGradient ( int x, int y, int w, int h, RiRGB left, float leftAlpha, RiRGB right, float rightAlpha );

// 1 px outline inside the rectangle, drawn as quads (no glLineWidth).
void RiDrawOutline ( int x, int y, int w, int h, RiRGB colour, float alpha );

// Soft glow around the outside of the rectangle, radius px wide.
void RiDrawGlow ( int x, int y, int w, int h, RiRGB colour, float alpha, int radius );

// A theme colour by name, or fallback if the theme does not define it (no warning).
RiRGB RiThemeColour ( const char *name, RiRGB fallback );

// Glass button or text box background in the theme's button colours. Draws the
// glow outside the rectangle, so call it before setting a scissor box.
void RiDrawGlassButtonGlow ( int x, int y, int w, int h, bool highlighted, bool clicked );
void RiDrawGlassButton ( int x, int y, int w, int h, bool highlighted, bool clicked );

// ReImagined (GW-6): glass panel (message boxes, scrolling text boxes) in the
// theme's PanelBackground colours, with the GlassBorder edge and a soft glow.
// The glow is outside the rectangle, so draw before setting a scissor box.
void RiDrawGlassPanel ( int x, int y, int w, int h, bool glow );

// ReImagined (GW-7): task manager rows (Log Deleter, Decrypter, ...). The track
// is the full row behind the bar, the bar is the progress fill. Both draw only
// when the theme has glass buttons and return false otherwise, so callers keep
// their original drawing:  if ( RiGlassTaskTrack ( ... ) ) return;
// Colours: TaskTrack, TaskBarLeft, TaskBarRight (with fallbacks from the mockup).
bool RiGlassTaskTrack ( int x, int y, int w, int h, bool highlighted, bool clicked );
bool RiGlassTaskBar ( int x, int y, int w, int h, bool highlighted );

// ReImagined (GW-7): hands the glass drawing above to the CPU bar (vanbakel)
// through SvbSetDrawHooks. Safe to call more than once; the hooks keep the
// original look whenever the theme has no glass buttons.
void RiInstallCpuBarTheme ();

// ReImagined (GW-7): the PanelBackground box many screens draw behind their text
// (BBS, news, sales lists, local screens, scroll bars, ...). Draws a glass panel
// and returns true when the theme has glass buttons, else returns false.
bool RiGlassPanelBox ( int x, int y, int w, int h );

// ReImagined (GW-9): one row of the memory banks screen. kind: 0 empty, 1 data,
// 2 program, 3 other. Returns false (draw nothing) without glass buttons.
bool RiGlassMemoryBlock ( int x, int y, int w, int h, int kind, bool highlighted );

// ReImagined (GW-10): the tutorial's flashing highlight ring around a button
// (rectangle includes the 3 px ring). pulse 0..1. False without glass buttons.
bool RiGlassSuperHighlight ( int x, int y, int w, int h, float pulse );

// ReImagined (GW-10): world map. Node marker centred on (cx, cy); kind 0 server,
// 1 mission target, 2 coloured, 3 your gateway. Route through count points
// (xy pairs); hops from traceFrom on are drawn as traced (-1: none); phase
// animates the travelling packet. Both return false without glass buttons.
bool RiGlassMapNode ( int cx, int cy, int kind, bool highlighted );
bool RiGlassMapRoute ( const int *xy, int count, int traceFrom, float phase, int lineWidth );

#endif
