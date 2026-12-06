// ReImagined (ZephyrOS, phase 1): layout maths for the ZephyrOS shell. See zlayout.h.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "reimagined/zephyr/zlayout.h"

bool ZRectContains ( const ZRect &r, int px, int py )
{
    return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

ZRect ZRectMake ( int x, int y, int w, int h )
{
    ZRect r = { x, y, w, h };
    return r;
}

static ZRect Union ( const ZRect &a, const ZRect &b )
{
    int x0 = a.x < b.x ? a.x : b.x;
    int y0 = a.y < b.y ? a.y : b.y;
    int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return ZRectMake ( x0, y0, x1 - x0, y1 - y0 );
}

// ---- dock ---------------------------------------------------------------------------------

void ZDockCompute ( ZDockLayout &out, int screenW, int screenH, int count,
                    int mouseX, int mouseY, float magnify )
{

    memset ( &out, 0, sizeof ( out ) );
    out.hover = -1;

    int n = count < 0 ? 0 : ( count > ZOS_DOCK_MAX ? ZOS_DOCK_MAX : count );
    out.count = n;

    if ( magnify < 0.0f ) magnify = 0.0f;
    if ( magnify > 1.0f ) magnify = 1.0f;

    const int T = ZOS_DOCK_TILE, G = ZOS_DOCK_GAP, P = ZOS_DOCK_PAD;
    const int shelfH  = T + 2 * P;
    const int baseline = screenH - ZOS_DOCK_MARGIN;          // bottom edge of the shelf
    const int rise    = ZOS_DOCK_TILE_MAX - T;

    int restW = n > 0 ? n * T + ( n - 1 ) * G : 0;
    int restX = ( screenW - restW ) / 2;

    // The mouse magnifies the dock while it is over the resting shelf or the space a
    // magnified tile can rise into.
    ZRect restZone = ZRectMake ( restX - P, baseline - shelfH - rise, restW + 2 * P, shelfH + rise );
    bool active = n > 0 && magnify > 0.0f && ZRectContains ( restZone, mouseX, mouseY );

    int sizes [ZOS_DOCK_MAX];
    int total = 0;
    for ( int i = 0; i < n; ++i ) {
        float f = 0.0f;
        if ( active ) {
            float centre = restX + i * ( T + G ) + T * 0.5f;
            float d = fabsf ( (float) mouseX - centre ) / (float) ZOS_DOCK_RANGE;
            if ( d < 1.0f ) {
                float c = cosf ( d * 1.5707963f );
                f = c * c;
            }
        }
        sizes [i] = T + (int) ( rise * f * magnify + 0.5f );
        total += sizes [i];
    }
    if ( n > 1 ) total += ( n - 1 ) * G;

    int x = ( screenW - total ) / 2;
    out.shelf = ZRectMake ( x - P, baseline - shelfH, total + 2 * P, shelfH );
    out.zone  = Union ( restZone, out.shelf );

    for ( int i = 0; i < n; ++i ) {
        int s = sizes [i];
        out.tiles [i] = ZRectMake ( x, baseline - P - s, s, s );
        out.zone = Union ( out.zone, out.tiles [i] );

        int hx0 = i == 0     ? out.shelf.x                  : x - G / 2;
        int hx1 = i == n - 1 ? out.shelf.x + out.shelf.w    : x + s + ( G - G / 2 );
        int hy0 = out.tiles [i].y < out.shelf.y ? out.tiles [i].y : out.shelf.y;
        out.hits [i] = ZRectMake ( hx0, hy0, hx1 - hx0, baseline - hy0 );

        x += s + G;
    }

    if ( active )
        for ( int i = 0; i < n; ++i )
            if ( ZRectContains ( out.hits [i], mouseX, mouseY ) ) { out.hover = i; break; }

}

ZRect ZDockLabelRect ( const ZRect &tile, int textW, int textH, int screenW )
{
    int w = textW + 2 * 9;
    int h = textH + 2 * 5;
    int x = tile.x + tile.w / 2 - w / 2;
    int y = tile.y - h - 8;
    if ( x > screenW - w - 4 ) x = screenW - w - 4;
    if ( x < 4 ) x = 4;
    return ZRectMake ( x, y, w, h );
}

// ---- menu bar -----------------------------------------------------------------------------

int ZMenuBarPackRight ( int screenW, const int *widths, int count, int *xs )
{
    int x = screenW - ZOS_MENUBAR_MARGIN;
    for ( int i = count - 1; i >= 0; --i ) {
        x -= widths [i];
        xs [i] = x;
        if ( i > 0 ) x -= ZOS_MENUBAR_GAP;
    }
    return x;
}

int ZMenuBarPackRightAvoid ( int screenW, const int *widths, int count,
                             int avoidL, int avoidR, int leftLimit, int *xs )
{
    int x = screenW - ZOS_MENUBAR_MARGIN;         // right edge of the next item
    int leftmost = x;
    bool full = false;
    for ( int i = count - 1; i >= 0; --i ) {
        xs [i] = -1;
        if ( full ) continue;
        int left = x - widths [i];
        if ( avoidR > avoidL && left < avoidR && x > avoidL ) {
            x = avoidL;
            left = x - widths [i];
        }
        if ( left < leftLimit ) { full = true; continue; }
        xs [i] = left;
        leftmost = left;
        x = left - ZOS_MENUBAR_GAP;
    }
    return leftmost;
}

int ZSpeedControlWidth ()
{
    return ZOS_SPEED_SEGMENTS * ZOS_SPEED_SEG_W;
}

int ZSpeedSegmentAt ( const ZRect &r, int px, int py )
{
    if ( !ZRectContains ( r, px, py ) ) return -1;
    int seg = ( px - r.x ) / ZOS_SPEED_SEG_W;
    return seg < ZOS_SPEED_SEGMENTS ? seg : -1;
}

ZRect ZMenuRect ( int x, int width, int rows )
{
    return ZMenuRectAt ( x, ZOS_MENUBAR_H + 2, width, rows );
}

ZRect ZMenuRectAt ( int x, int y, int width, int rows )
{
    if ( rows < 0 ) rows = 0;
    return ZRectMake ( x, y, width, rows * ZOS_MENU_ROW_H + 2 * ZOS_MENU_PAD );
}

ZRect ZPopupAbove ( const ZRect &tile, int aboveY, int width, int rows, int screenW )
{
    ZRect r = ZMenuRectAt ( 0, 0, width, rows );
    r.x = tile.x + tile.w / 2 - width / 2;
    if ( r.x > screenW - width - 4 ) r.x = screenW - width - 4;
    if ( r.x < 4 ) r.x = 4;
    r.y = aboveY - 8 - r.h;
    if ( r.y < ZOS_MENUBAR_H + 2 ) r.y = ZOS_MENUBAR_H + 2;
    return r;
}

int ZMenuWidth ( int widestText )
{
    int w = widestText + 2 * 14;
    if ( w < ZOS_MENU_MIN_W ) w = ZOS_MENU_MIN_W;
    if ( w > ZOS_MENU_MAX_W ) w = ZOS_MENU_MAX_W;
    return w;
}

int ZMenuBarPackLeft ( int startX, const int *widths, int count, int pad, int *xs )
{
    int x = startX;
    for ( int i = 0; i < count; ++i ) {
        xs [i] = x;
        x += widths [i] + 2 * pad;
    }
    return x;
}

void ZEllipsize ( const char *text, int maxChars, char *out, int size )
{
    if ( !out || size <= 0 ) return;
    out [0] = '\0';
    if ( !text ) return;
    int len = (int) strlen ( text );
    if ( maxChars < 4 ) maxChars = 4;
    if ( len <= maxChars ) { snprintf ( out, size, "%s", text ); return; }
    int cut = maxChars - 3;
    while ( cut > 0 && ( (unsigned char) text [cut] & 0xC0 ) == 0x80 ) --cut;    // UTF-8 continuation byte
    while ( cut > 0 && text [cut - 1] == ' ' ) --cut;
    snprintf ( out, size, "%.*s...", cut, text );
}

int ZMenuRowAt ( const ZRect &menu, int rows, int px, int py )
{
    if ( !ZRectContains ( menu, px, py ) ) return -1;
    int dy = py - menu.y - ZOS_MENU_PAD;
    if ( dy < 0 ) return -1;
    int row = dy / ZOS_MENU_ROW_H;
    return row < rows ? row : -1;
}

// ---- window chrome ------------------------------------------------------------------------

void ZChromeCompute ( ZChrome &out, const ZRect &frame )
{
    out.frame = frame;
    int th = frame.h < ZOS_TITLE_H ? frame.h : ZOS_TITLE_H;
    out.title = ZRectMake ( frame.x, frame.y, frame.w, th );
    out.body  = ZRectMake ( frame.x, frame.y + th, frame.w, frame.h - th );
    out.lightY = frame.y + th / 2;
    for ( int k = 0; k < 3; ++k ) out.lightX [k] = frame.x + ZOS_LIGHT_X0 + k * ZOS_LIGHT_STEP;
}

int ZChromeHit ( const ZChrome &chrome, int px, int py )
{
    if ( !ZRectContains ( chrome.frame, px, py ) ) return ZOS_HIT_NONE;
    const int r = ZOS_LIGHT_R + 2;          // a little slack around each control
    for ( int k = 0; k < 3; ++k ) {
        int dx = px - chrome.lightX [k], dy = py - chrome.lightY;
        if ( dx * dx + dy * dy <= r * r ) return ZOS_HIT_CLOSE + k;
    }
    if ( ZRectContains ( chrome.title, px, py ) ) return ZOS_HIT_TITLE;
    return ZOS_HIT_BODY;
}

// ---- text helpers -------------------------------------------------------------------------

void ZFormatMoney ( int amount, char *buf, int size )
{
    if ( !buf || size <= 0 ) return;
    long long v = amount;
    bool neg = v < 0;
    if ( neg ) v = -v;

    char digits [32];
    snprintf ( digits, sizeof ( digits ), "%lld", v );
    int len = (int) strlen ( digits );

    char tmp [48];
    int o = 0;
    if ( neg ) tmp [o++] = '-';
    tmp [o++] = '$';
    for ( int i = 0; i < len; ++i ) {
        if ( i > 0 && ( len - i ) % 3 == 0 ) tmp [o++] = ',';
        tmp [o++] = digits [i];
    }
    tmp [o] = '\0';

    snprintf ( buf, size, "%s", tmp );
}

void ZFormatClock ( int hour, int minute, char *buf, int size )
{
    if ( !buf || size <= 0 ) return;
    if ( hour < 0 ) hour = 0;
    if ( minute < 0 ) minute = 0;
    snprintf ( buf, size, "%02d:%02d", hour % 24, minute % 60 );
}

void ZHexToRGB ( unsigned hex, float &r, float &g, float &b )
{
    r = ( ( hex >> 16 ) & 0xFF ) / 255.0f;
    g = ( ( hex >> 8 ) & 0xFF ) / 255.0f;
    b = ( hex & 0xFF ) / 255.0f;
}
