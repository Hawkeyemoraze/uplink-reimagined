// ReImagined (ZephyrOS, phase 1): layout maths for the ZephyrOS shell.
//
// Pure functions with no GL and no game state, so they are unit tested
// (tests/reimagined/test_zephyr.cpp). zdraw.* draws what these compute and
// zshell.cpp feeds them the screen size and the mouse.
//
//   Dock       a floating shelf centred at the bottom. Tiles grow towards the
//              mouse (magnification) and push their neighbours apart; the
//              hovered tile shows its name in a label above it.
//   Menu bar   a thin strip across the top; status items are packed from the
//              right edge.
//   Chrome     the frame of a ZephyrOS window: title bar with three round
//              window controls (close, minimise, zoom) and a body.
//
// See docs/reimagined/ZEPHYR.md.

#ifndef RI_ZEPHYR_ZLAYOUT_H
#define RI_ZEPHYR_ZLAYOUT_H

#define ZOS_DOCK_MAX        16      // most tiles the dock lays out
#define ZOS_DOCK_TILE       40      // resting tile size (px, logical)
#define ZOS_DOCK_TILE_MAX   58      // tile size right under the mouse
#define ZOS_DOCK_GAP        8       // space between tiles
#define ZOS_DOCK_PAD        8       // shelf padding around the resting tiles
#define ZOS_DOCK_RANGE      120     // distance from a tile centre where magnification fades out
#define ZOS_DOCK_MARGIN     6       // gap between the shelf and the bottom of the screen
#define ZOS_DOCK_RESERVED   ( ZOS_DOCK_MARGIN + ZOS_DOCK_TILE_MAX + 2 * ZOS_DOCK_PAD )   // strip windows keep clear of: the shelf and the room its tiles rise into (the dock takes clicks there)

#define ZOS_MENUBAR_H       22      // menu bar height
#define ZOS_MENUBAR_GAP     16      // space between status items
#define ZOS_MENUBAR_MARGIN  10      // space after the last item at the right edge

#define ZOS_TITLE_H         28      // window title bar height
#define ZOS_LIGHT_R         6       // radius of the round window controls
#define ZOS_LIGHT_STEP      20      // centre to centre
#define ZOS_LIGHT_X0        16      // first control's centre from the left edge

struct ZRect { int x, y, w, h; };

bool  ZRectContains ( const ZRect &r, int px, int py );
ZRect ZRectMake     ( int x, int y, int w, int h );

// ---- dock ---------------------------------------------------------------------------------

struct ZDockLayout
{
    int   count;
    ZRect shelf;                    // the glass shelf (resting height; magnified tiles rise above it)
    ZRect tiles [ZOS_DOCK_MAX];     // where each tile is drawn (square)
    ZRect hits  [ZOS_DOCK_MAX];     // what each tile answers to: its column, gaps split between neighbours
    int   hover;                    // tile under the mouse, or -1
    ZRect zone;                     // area where the mouse makes the dock magnify (and Eclipse button size)
};

// Lays out `count` tiles centred on a screen `screenW` wide whose bottom edge is `screenH`.
// The mouse at (mouseX, mouseY) magnifies the tiles near it when it is inside the dock zone;
// magnify (0..1) scales the effect (0 = flat dock, for tests and a future option).
void ZDockCompute ( ZDockLayout &out, int screenW, int screenH, int count,
                    int mouseX, int mouseY, float magnify );

// The name label above a tile: textW x textH text, padded, centred over the tile and kept on screen.
ZRect ZDockLabelRect ( const ZRect &tile, int textW, int textH, int screenW );

// ---- menu bar -----------------------------------------------------------------------------

// Packs `count` items of the given widths from the right edge of a screen `screenW` wide,
// last item rightmost. Writes each item's left edge to xs. Returns the leftmost x used
// (screenW - ZOS_MENUBAR_MARGIN when count is 0).
int ZMenuBarPackRight ( int screenW, const int *widths, int count, int *xs );

// Like ZMenuBarPackRight, but no item overlaps [avoidL, avoidR) (the classic CPU meter, which
// stays in front of the bar): an item that would is placed left of it instead. Items that would
// start left of leftLimit are not shown (xs = -1); the rightmost items win. Returns the leftmost
// x used.
int ZMenuBarPackRightAvoid ( int screenW, const int *widths, int count,
                             int avoidL, int avoidR, int leftLimit, int *xs );

// The game-speed control in the menu bar: pause, normal, fast, very fast, side by side.
#define ZOS_SPEED_SEGMENTS  4
#define ZOS_SPEED_SEG_W     18

int ZSpeedControlWidth ();
// Segment of a speed control drawn in r under (px, py), or -1.
int ZSpeedSegmentAt ( const ZRect &r, int px, int py );

// A drop-down menu under the menu bar: rows of ZOS_MENU_ROW_H, padded.
#define ZOS_MENU_ROW_H      22
#define ZOS_MENU_PAD        5

#define ZOS_MENU_MAX_ROWS   16
#define ZOS_MENU_MIN_W      150
#define ZOS_MENU_MAX_W      360

ZRect ZMenuRect   ( int x, int width, int rows );                      // under the menu bar at x
ZRect ZMenuRectAt ( int x, int y, int width, int rows );
// A dock menu: centred over the tile, its bottom 8 px above aboveY (the shelf top), kept on screen.
ZRect ZPopupAbove ( const ZRect &tile, int aboveY, int width, int rows, int screenW );
int   ZMenuRowAt  ( const ZRect &menu, int rows, int px, int py );     // -1 outside a row
// Menu width for the widest label: padded and kept between ZOS_MENU_MIN_W and ZOS_MENU_MAX_W.
int   ZMenuWidth  ( int widestText );

// Menu bar titles packed from the left: x of each title (its hit area is widths[i] + 2 * pad
// wide). Returns the x after the last title.
int   ZMenuBarPackLeft ( int startX, const int *widths, int count, int pad, int *xs );

// Shortens text to at most maxChars bytes, ending in "..." when cut (never splits a UTF-8
// character). Always NUL terminates.
void  ZEllipsize  ( const char *text, int maxChars, char *out, int size );

// ---- window chrome ------------------------------------------------------------------------

enum ZChromeHitPart { ZOS_HIT_NONE = 0, ZOS_HIT_CLOSE, ZOS_HIT_MINIMISE, ZOS_HIT_ZOOM, ZOS_HIT_TITLE, ZOS_HIT_BODY };

struct ZChrome
{
    ZRect frame, title, body;
    int   lightX [3];               // centres of close, minimise, zoom
    int   lightY;
};

void ZChromeCompute ( ZChrome &out, const ZRect &frame );
int  ZChromeHit     ( const ZChrome &chrome, int px, int py );    // ZChromeHitPart

// ---- text helpers -------------------------------------------------------------------------

// "$1,234,567", "-$50". Always NUL terminates.
void ZFormatMoney ( int amount, char *buf, int size );

// "09:05"
void ZFormatClock ( int hour, int minute, char *buf, int size );

// 0xRRGGBB to 0..1 components.
void ZHexToRGB ( unsigned hex, float &r, float &g, float &b );

#endif
