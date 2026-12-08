// ReImagined (ZephyrOS, phase 1): drawing for the ZephyrOS shell. See zdraw.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <math.h>
#include <stdio.h>

#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"

#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zicons.h"

#include "mmgr.h"

namespace {

const RiRGB kWhite = { 1.0f, 1.0f, 1.0f };
const RiRGB kBlack = { 0.0f, 0.0f, 0.0f };

void Begin ()
{
    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_LINE_BIT );
    glDisable ( GL_TEXTURE_2D );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glEnable ( GL_LINE_SMOOTH );		// ReImagined: feathered outlines and strokes
}

void End ()
{
    glPopAttrib ();
}

void Colour ( RiRGB c, float a ) { glColor4f ( c.r, c.g, c.b, a ); }

int ClampRadius ( const ZRect &r, int radius )
{
    int m = ( r.w < r.h ? r.w : r.h ) / 2;
    if ( radius > m ) radius = m;
    return radius < 0 ? 0 : radius;
}

// Horizontal inset of a rounded corner on pixel row `row` (0 = outermost).
float Inset ( int row, int r )
{
    float dy = r - row - 0.5f;
    float dx = sqrtf ( (float) ( r * r ) - dy * dy );
    return r - dx;
}

// Points around a rounded rectangle (clockwise from the top-left corner), for outlines.
void RoundPath ( const ZRect &r, int radius )
{
    const int seg = 6;
    float x0 = r.x + 0.5f, y0 = r.y + 0.5f, x1 = r.x + r.w - 0.5f, y1 = r.y + r.h - 0.5f;
    float rr = (float) radius;
    struct C { float cx, cy, a0; } corners [4] = {
        { x0 + rr, y0 + rr, 3.14159265f },          // top-left: 180..270
        { x1 - rr, y0 + rr, 4.71238898f },          // top-right: 270..360
        { x1 - rr, y1 - rr, 0.0f },                 // bottom-right: 0..90
        { x0 + rr, y1 - rr, 1.57079633f },          // bottom-left: 90..180
    };
    for ( int c = 0; c < 4; ++c )
        for ( int i = 0; i <= seg; ++i ) {
            float a = corners[c].a0 + 1.57079633f * i / seg;
            glVertex2f ( corners[c].cx + rr * cosf ( a ), corners[c].cy + rr * sinf ( a ) );
        }
}

void CircleLine ( float cx, float cy, float r, int seg = 24 )
{
    glBegin ( GL_LINE_LOOP );
    for ( int i = 0; i < seg; ++i ) {
        float a = 6.2831853f * i / seg;
        glVertex2f ( cx + r * cosf ( a ), cy + r * sinf ( a ) );
    }
    glEnd ();
}

bool BlurAllowed ()
{
    if ( !RiThemeBlur () ) return false;
    if ( app && app->GetOptions () && app->GetOptions ()->IsOptionEqualTo ( "graphics_blur", 0 ) ) return false;
    return true;
}

}

RiRGB ZHex ( unsigned hex )
{
    RiRGB c;
    ZHexToRGB ( hex, c.r, c.g, c.b );
    return c;
}

// ReImagined: anti-aliased fill. The shape is a triangle fan over a polygon inset by half a pixel, plus a one
// pixel feathered fringe (full alpha to zero) around it, so rounded corners and circles are smooth at any
// scale and on both renderers without relying on multisampling. Vertex colours follow y, so the vertical
// gradient is exact across the fan.
namespace {

int CornerSegs ( float rr )
{
    int n = (int) ( rr * 1.6f );
    return n < 6 ? 6 : ( n > 32 ? 32 : n );
}

// Points of a rounded rectangle path (x0,y0)-(x1,y1) with corner radius rr; nx/ny are the outward unit
// directions (the corner angle), identical in topology for every call with the same segs.
void RoundPoly ( float x0, float y0, float x1, float y1, float rr, int segs, float *px, float *py, float *nx, float *ny, int &n )
{
    struct C { float cx, cy, a0; } corners [4] = {
        { x0 + rr, y0 + rr, 3.14159265f }, { x1 - rr, y0 + rr, 4.71238898f },
        { x1 - rr, y1 - rr, 0.0f },        { x0 + rr, y1 - rr, 1.57079633f },
    };
    n = 0;
    for ( int c = 0; c < 4; ++c )
        for ( int i = 0; i <= segs; ++i ) {
            float a = corners[c].a0 + 1.57079633f * i / segs;
            nx[n] = cosf ( a ); ny[n] = sinf ( a );
            px[n] = corners[c].cx + rr * nx[n]; py[n] = corners[c].cy + rr * ny[n];
            ++n;
        }
}

}

void ZFillRound ( const ZRect &r, int radius, RiRGB top, float topAlpha, RiRGB bottom, float bottomAlpha )
{
    if ( r.w <= 0 || r.h <= 0 ) return;
    float rr = (float) ClampRadius ( r, radius );
    int segs = CornerSegs ( rr );
    float ix [140], iy [140], ox [140], oy [140], nx [140], ny [140], dummyx [140], dummyy [140];
    int n = 0, m = 0;
    float in = 0.5f, rin = rr - in < 0.0f ? 0.0f : rr - in;
    RoundPoly ( r.x + in, r.y + in, r.x + r.w - in, r.y + r.h - in, rin, segs, ix, iy, nx, ny, n );
    RoundPoly ( r.x - in, r.y - in, r.x + r.w + in, r.y + r.h + in, rr + in, segs, ox, oy, dummyx, dummyy, m );
    Begin ();
    glDisable ( GL_LINE_SMOOTH );
    float h = (float) r.h;
    #define ZCOL(yy, aMul) { float t = ( (yy) - r.y ) / h; if ( t < 0 ) t = 0; if ( t > 1 ) t = 1; RiRGB c = RiMix ( top, bottom, t ); \
                            glColor4f ( c.r, c.g, c.b, ( topAlpha + ( bottomAlpha - topAlpha ) * t ) * ( aMul ) ); }
    glBegin ( GL_TRIANGLE_FAN );
    ZCOL ( r.y + h * 0.5f, 1.0f ); glVertex2f ( r.x + r.w * 0.5f, r.y + h * 0.5f );
    for ( int i = 0; i <= n; ++i ) { int k = i % n; ZCOL ( iy[k], 1.0f ); glVertex2f ( ix[k], iy[k] ); }
    glEnd ();
    glBegin ( GL_TRIANGLE_STRIP );
    for ( int i = 0; i <= n; ++i ) {
        int k = i % n;
        ZCOL ( iy[k], 1.0f ); glVertex2f ( ix[k], iy[k] );
        ZCOL ( oy[k], 0.0f ); glVertex2f ( ox[k], oy[k] );
    }
    glEnd ();
    #undef ZCOL
    End ();
}

void ZOutlineRound ( const ZRect &r, int radius, RiRGB colour, float alpha )
{
    if ( r.w <= 1 || r.h <= 1 ) return;
    int rad = ClampRadius ( r, radius );
    Begin ();
    glLineWidth ( 1.0f );
    Colour ( colour, alpha );
    glBegin ( GL_LINE_LOOP );
    RoundPath ( r, rad );
    glEnd ();
    End ();
}

void ZDisc ( float cx, float cy, float radius, RiRGB colour, float alpha )
{
    // ReImagined: solid core to radius - 0.5, feathered ring out to radius + 0.5 (anti-aliased edge)
    int seg = (int) ( radius * 4.0f );
    if ( seg < 24 ) seg = 24;
    if ( seg > 96 ) seg = 96;
    float rin = radius - 0.5f < 0.0f ? 0.0f : radius - 0.5f, rout = radius + 0.5f;
    Begin ();
    glDisable ( GL_LINE_SMOOTH );
    Colour ( colour, alpha );
    glBegin ( GL_TRIANGLE_FAN );
    glVertex2f ( cx, cy );
    for ( int i = 0; i <= seg; ++i ) {
        float a = 6.2831853f * i / seg;
        glVertex2f ( cx + rin * cosf ( a ), cy + rin * sinf ( a ) );
    }
    glEnd ();
    glBegin ( GL_TRIANGLE_STRIP );
    for ( int i = 0; i <= seg; ++i ) {
        float a = 6.2831853f * i / seg;
        float c = cosf ( a ), sn = sinf ( a );
        glColor4f ( colour.r, colour.g, colour.b, alpha );
        glVertex2f ( cx + rin * c, cy + rin * sn );
        glColor4f ( colour.r, colour.g, colour.b, 0.0f );
        glVertex2f ( cx + rout * c, cy + rout * sn );
    }
    glEnd ();
    End ();
}

void ZText ( int x, int y, const char *text, int font, RiRGB colour, float alpha )
{
    if ( !text || !text[0] ) return;
    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    Colour ( colour, alpha );
    GciDrawText ( x, y, (char *) text, font );
    glPopAttrib ();
}

int ZTextWidth ( const char *text, int font )
{
    if ( !text || !text[0] ) return 0;
    return GciTextWidth ( (char *) text, font );
}

void ZGlass ( const ZRect &r, int radius, float strength )
{
    bool blurred = BlurAllowed () && GciBlurRegion ( r.x, r.y, r.w, r.h );
    RiRGB base = RiPal ( RI_PAL_BASE );
    float baseAlpha = blurred ? 0.45f : 0.86f;
    ZFillRound ( r, radius, base, baseAlpha, base, baseAlpha );
    ZFillRound ( r, radius, RiPal ( RI_PAL_GLASSTOP ), 0.55f * strength, RiPal ( RI_PAL_GLASSBOTTOM ), 0.75f * strength );
}

// ---- dock ---------------------------------------------------------------------------------

void ZDrawDockShelf ( const ZRect &shelf )
{
    RiDrawGlow ( shelf.x, shelf.y, shelf.w, shelf.h, kBlack, 0.30f, 8 );
    ZGlass ( shelf, 16, 0.9f );
    // a faint light line along the top edge, then the border
    ZRect shine = ZRectMake ( shelf.x + 14, shelf.y + 1, shelf.w - 28, 1 );
    ZFillRound ( shine, 0, kWhite, 0.10f, kWhite, 0.10f );
    ZOutlineRound ( shelf, 16, kWhite, 0.14f );
}

void ZDrawDockTile ( const ZRect &tile, const char *art, unsigned accent, int icon, bool hovered, bool pressed )
{
    int rad = tile.w * 24 / 100;

    // soft shadow under the tile
    ZFillRound ( ZRectMake ( tile.x + 1, tile.y + 3, tile.w - 2, tile.h - 1 ), rad, kBlack, 0.0f, kBlack, 0.35f );

    // phase 1b: the hi-res art when the theme ships it. It is translucent glass, so hover only
    // lifts the top a touch (a full white wash turns it milky); magnification does the rest.
    if ( art && ZIconDrawArt ( art, tile, 1.0f ) ) {
        if ( hovered ) ZFillRound ( tile, rad, kWhite, 0.07f, kWhite, 0.0f );
        if ( pressed ) ZFillRound ( tile, rad, kBlack, 0.28f, kBlack, 0.28f );
        return;
    }

    RiRGB c = ZHex ( accent );
    if ( hovered ) c = RiMix ( c, kWhite, 0.10f );
    if ( pressed ) c = RiMix ( c, kBlack, 0.25f );

    // the face: lighter at the top, deeper at the bottom
    ZFillRound ( tile, rad, RiMix ( c, kWhite, 0.22f ), 1.0f, RiMix ( c, kBlack, 0.18f ), 1.0f );
    // gloss over the top half
    ZRect gloss = ZRectMake ( tile.x + 1, tile.y + 1, tile.w - 2, tile.h / 2 );
    ZFillRound ( gloss, rad, kWhite, 0.22f, kWhite, 0.0f );
    ZOutlineRound ( tile, rad, kWhite, hovered ? 0.30f : 0.16f );

    ZDrawIcon ( icon, tile );
}

void ZDrawRunningDot ( const ZRect &tile, int baselineY )
{
    ZDisc ( tile.x + tile.w * 0.5f, baselineY - 3.5f, 2.0f, RiPal ( RI_PAL_TEXT ), 0.90f );
}

void ZDrawBadge ( const ZRect &tile, int count )
{
    if ( count <= 0 ) return;
    char text [8];
    if ( count > 9 ) snprintf ( text, sizeof ( text ), "9+" );
    else             snprintf ( text, sizeof ( text ), "%d", count );
    int tw = ZTextWidth ( text, HELVETICA_10 );
    int w = tw + 8 < 16 ? 16 : tw + 8;
    ZRect b = ZRectMake ( tile.x + tile.w - w + 5, tile.y - 5, w, 16 );
    ZFillRound ( b, 8, ZHex ( 0xFF4D5E ), 1.0f, ZHex ( 0xD9293C ), 1.0f );
    ZOutlineRound ( b, 8, kWhite, 0.35f );
    ZText ( b.x + ( b.w - tw ) / 2, b.y + 12, text, HELVETICA_10, kWhite, 1.0f );
}

void ZDrawLabel ( const ZRect &label, const char *text )
{
    RiDrawGlow ( label.x, label.y, label.w, label.h, kBlack, 0.25f, 5 );
    ZFillRound ( label, 6, RiPal ( RI_PAL_GLASSTOP ), 0.96f, RiPal ( RI_PAL_BASE ), 0.96f );
    ZOutlineRound ( label, 6, kWhite, 0.16f );
    int tw = ZTextWidth ( text, HELVETICA_10 );
    ZText ( label.x + ( label.w - tw ) / 2, label.y + label.h / 2 + 4, text, HELVETICA_10, RiPal ( RI_PAL_TEXT ), 1.0f );
}

// ---- icons --------------------------------------------------------------------------------
//
// Drawn from scratch as white strokes on a 0..1 grid inside the tile, so they stay sharp
// at any size and need no art files.

namespace {

struct IconBox { float x, y, s; };

inline float IX ( const IconBox &b, float u ) { return b.x + u * b.s; }
inline float IY ( const IconBox &b, float v ) { return b.y + v * b.s; }
inline void  V  ( const IconBox &b, float u, float v ) { glVertex2f ( IX ( b, u ), IY ( b, v ) ); }

void Rect ( const IconBox &b, float u0, float v0, float u1, float v1 )
{
    glBegin ( GL_LINE_LOOP ); V ( b, u0, v0 ); V ( b, u1, v0 ); V ( b, u1, v1 ); V ( b, u0, v1 ); glEnd ();
}

void Line ( const IconBox &b, float u0, float v0, float u1, float v1 )
{
    glBegin ( GL_LINES ); V ( b, u0, v0 ); V ( b, u1, v1 ); glEnd ();
}

void Dot ( const IconBox &b, float u, float v, float r )
{
    glBegin ( GL_TRIANGLE_FAN );
    V ( b, u, v );
    for ( int i = 0; i <= 12; ++i ) {
        float a = 6.2831853f * i / 12;
        glVertex2f ( IX ( b, u ) + r * b.s * cosf ( a ), IY ( b, v ) + r * b.s * sinf ( a ) );
    }
    glEnd ();
}

}

void ZDrawIcon ( int icon, const ZRect &tile )
{
    // the glyph's 0..1 grid covers the middle 60% of the tile
    IconBox b = { tile.x + tile.w * 0.2f, tile.y + tile.h * 0.2f, tile.w * 0.6f };

    Begin ();
    glEnable ( GL_LINE_SMOOTH );
    glLineWidth ( tile.w >= 48 ? 2.0f : 1.5f );
    glColor4f ( 1.0f, 1.0f, 1.0f, 0.95f );

    switch ( icon ) {

        case ZOS_ICON_GATEWAY:              // a chip with pins
            Rect ( b, 0.22f, 0.22f, 0.78f, 0.78f );
            Rect ( b, 0.38f, 0.38f, 0.62f, 0.62f );
            for ( int i = 0; i < 3; ++i ) {
                float p = 0.32f + 0.18f * i;
                Line ( b, p, 0.05f, p, 0.22f );  Line ( b, p, 0.78f, p, 0.95f );
                Line ( b, 0.05f, p, 0.22f, p );  Line ( b, 0.78f, p, 0.95f, p );
            }
            break;

        case ZOS_ICON_TERMINAL:             // a prompt in a window
            Rect ( b, 0.02f, 0.12f, 0.98f, 0.88f );
            glBegin ( GL_LINE_STRIP ); V ( b, 0.18f, 0.36f ); V ( b, 0.36f, 0.50f ); V ( b, 0.18f, 0.64f ); glEnd ();
            Line ( b, 0.46f, 0.66f, 0.76f, 0.66f );
            break;

        case ZOS_ICON_BROWSER:              // a globe
        {
            float cx = IX ( b, 0.5f ), cy = IY ( b, 0.5f ), r = 0.46f * b.s;
            CircleLine ( cx, cy, r );
            Line ( b, 0.04f, 0.5f, 0.96f, 0.5f );
            Line ( b, 0.12f, 0.27f, 0.88f, 0.27f );
            Line ( b, 0.12f, 0.73f, 0.88f, 0.73f );
            glBegin ( GL_LINE_LOOP );
            for ( int i = 0; i < 24; ++i ) {
                float a = 6.2831853f * i / 24;
                glVertex2f ( cx + r * 0.42f * cosf ( a ), cy + r * sinf ( a ) );
            }
            glEnd ();
            break;
        }

        case ZOS_ICON_MAIL:                 // an envelope
            Rect ( b, 0.04f, 0.20f, 0.96f, 0.80f );
            glBegin ( GL_LINE_STRIP ); V ( b, 0.04f, 0.20f ); V ( b, 0.50f, 0.56f ); V ( b, 0.96f, 0.20f ); glEnd ();
            break;

        case ZOS_ICON_NETWORK:              // three linked nodes
            Line ( b, 0.50f, 0.18f, 0.16f, 0.80f );
            Line ( b, 0.50f, 0.18f, 0.84f, 0.80f );
            Line ( b, 0.16f, 0.80f, 0.84f, 0.80f );
            Dot ( b, 0.50f, 0.18f, 0.12f );
            Dot ( b, 0.16f, 0.80f, 0.12f );
            Dot ( b, 0.84f, 0.80f, 0.12f );
            break;

        case ZOS_ICON_MISSIONS:             // a target
        {
            float cx = IX ( b, 0.5f ), cy = IY ( b, 0.5f );
            CircleLine ( cx, cy, 0.42f * b.s );
            CircleLine ( cx, cy, 0.22f * b.s );
            Dot ( b, 0.5f, 0.5f, 0.07f );
            Line ( b, 0.5f, 0.0f, 0.5f, 0.16f );  Line ( b, 0.5f, 0.84f, 0.5f, 1.0f );
            Line ( b, 0.0f, 0.5f, 0.16f, 0.5f );  Line ( b, 0.84f, 0.5f, 1.0f, 0.5f );
            break;
        }

        case ZOS_ICON_TOOLS:                // </>
            glBegin ( GL_LINE_STRIP ); V ( b, 0.30f, 0.24f ); V ( b, 0.04f, 0.50f ); V ( b, 0.30f, 0.76f ); glEnd ();
            glBegin ( GL_LINE_STRIP ); V ( b, 0.70f, 0.24f ); V ( b, 0.96f, 0.50f ); V ( b, 0.70f, 0.76f ); glEnd ();
            Line ( b, 0.58f, 0.14f, 0.42f, 0.86f );
            break;

        case ZOS_ICON_MONITOR:              // a pulse line
            glBegin ( GL_LINE_STRIP );
            V ( b, 0.00f, 0.55f ); V ( b, 0.24f, 0.55f ); V ( b, 0.34f, 0.30f ); V ( b, 0.46f, 0.86f );
            V ( b, 0.58f, 0.12f ); V ( b, 0.68f, 0.55f ); V ( b, 1.00f, 0.55f );
            glEnd ();
            break;

        case ZOS_ICON_MARKET:               // rising bars and a trend line
            glBegin ( GL_QUADS );
            V ( b, 0.08f, 0.62f ); V ( b, 0.26f, 0.62f ); V ( b, 0.26f, 0.92f ); V ( b, 0.08f, 0.92f );
            V ( b, 0.41f, 0.46f ); V ( b, 0.59f, 0.46f ); V ( b, 0.59f, 0.92f ); V ( b, 0.41f, 0.92f );
            V ( b, 0.74f, 0.28f ); V ( b, 0.92f, 0.28f ); V ( b, 0.92f, 0.92f ); V ( b, 0.74f, 0.92f );
            glEnd ();
            glBegin ( GL_LINE_STRIP ); V ( b, 0.04f, 0.44f ); V ( b, 0.42f, 0.24f ); V ( b, 0.62f, 0.32f ); V ( b, 0.96f, 0.06f ); glEnd ();
            break;

        case ZOS_ICON_CONNECTION:           // a server stack
            for ( int i = 0; i < 3; ++i ) {
                float v0 = 0.08f + 0.30f * i;
                Rect ( b, 0.10f, v0, 0.90f, v0 + 0.24f );
                Dot ( b, 0.24f, v0 + 0.12f, 0.045f );
                Line ( b, 0.50f, v0 + 0.12f, 0.78f, v0 + 0.12f );
            }
            break;

        default:
            Dot ( b, 0.5f, 0.5f, 0.2f );
            break;
    }

    End ();
}

// ---- menu bar -----------------------------------------------------------------------------

void ZDrawMenuBar ( int screenW )
{
    ZRect bar = ZRectMake ( 0, 0, screenW, ZOS_MENUBAR_H );
    ZGlass ( bar, 0, 0.8f );
    ZFillRound ( ZRectMake ( 0, ZOS_MENUBAR_H - 1, screenW, 1 ), 0, kWhite, 0.08f, kWhite, 0.08f );
}

void ZDrawLogo ( int x, int y, int size, bool highlighted )
{
    // The ZephyrOS mark: a teal-to-violet rounded square with a white "Z" drawn as one gust.
    ZRect r = ZRectMake ( x, y, size, size );
    if ( ZIconDrawArt ( "logo", r, 1.0f ) ) {                       // phase 1b: hi-res art
        if ( highlighted ) ZFillRound ( r, size / 4, kWhite, 0.18f, kWhite, 0.06f );
        return;
    }
    RiRGB teal = ZHex ( 0x2EE6A8 ), violet = ZHex ( 0x7C5CFF );
    if ( highlighted ) { teal = RiMix ( teal, kWhite, 0.2f ); violet = RiMix ( violet, kWhite, 0.2f ); }
    ZFillRound ( r, size / 4, teal, 1.0f, violet, 1.0f );

    IconBox b = { x + size * 0.22f, y + size * 0.22f, size * 0.56f };
    Begin ();
    glEnable ( GL_LINE_SMOOTH );
    glLineWidth ( 1.5f );
    glColor4f ( 1.0f, 1.0f, 1.0f, 0.97f );
    glBegin ( GL_LINE_STRIP );
    V ( b, 0.05f, 0.10f ); V ( b, 0.95f, 0.10f ); V ( b, 0.05f, 0.90f ); V ( b, 0.95f, 0.90f );
    glEnd ();
    End ();
}

void ZDrawPill ( const ZRect &r, RiRGB colour, float alpha )
{
    if ( alpha <= 0.0f ) return;
    ZFillRound ( r, r.h / 2, colour, alpha, RiMix ( colour, kBlack, 0.2f ), alpha );
    ZOutlineRound ( r, r.h / 2, RiMix ( colour, kWhite, 0.3f ), alpha * 0.6f );
}

void ZDrawSpeedControl ( const ZRect &r, int selected, int hover )
{
    ZFillRound ( r, r.h / 2, kBlack, 0.25f, kBlack, 0.25f );
    ZOutlineRound ( r, r.h / 2, kWhite, 0.12f );
    RiRGB accent = RiPal ( RI_PAL_ACCENT );
    for ( int i = 0; i < ZOS_SPEED_SEGMENTS; ++i ) {
        ZRect seg = ZRectMake ( r.x + i * ZOS_SPEED_SEG_W + 1, r.y + 1, ZOS_SPEED_SEG_W - 2, r.h - 2 );
        if ( i == selected )   ZFillRound ( seg, seg.h / 2, accent, 0.85f, RiMix ( accent, kBlack, 0.25f ), 0.85f );
        else if ( i == hover ) ZFillRound ( seg, seg.h / 2, kWhite, 0.14f, kWhite, 0.10f );

        float cx = seg.x + seg.w * 0.5f, cy = seg.y + seg.h * 0.5f;
        Begin ();
        if ( i == selected ) glColor4f ( 0.02f, 0.08f, 0.06f, 0.95f );
        else                 glColor4f ( 1.0f, 1.0f, 1.0f, 0.85f );
        if ( i == 0 ) {                                 // pause: two bars
            glBegin ( GL_QUADS );
            glVertex2f ( cx - 3.5f, cy - 3.5f ); glVertex2f ( cx - 1.5f, cy - 3.5f ); glVertex2f ( cx - 1.5f, cy + 3.5f ); glVertex2f ( cx - 3.5f, cy + 3.5f );
            glVertex2f ( cx + 1.5f, cy - 3.5f ); glVertex2f ( cx + 3.5f, cy - 3.5f ); glVertex2f ( cx + 3.5f, cy + 3.5f ); glVertex2f ( cx + 1.5f, cy + 3.5f );
            glEnd ();
        }
        else {                                          // 1, 2 or 3 small triangles
            int n = i;
            float w = 4.0f, total = n * w;
            float x0 = cx - total * 0.5f;
            glBegin ( GL_TRIANGLES );
            for ( int k = 0; k < n; ++k ) {
                float x = x0 + k * w;
                glVertex2f ( x, cy - 3.5f ); glVertex2f ( x + w, cy ); glVertex2f ( x, cy + 3.5f );
            }
            glEnd ();
        }
        End ();
    }
}

void ZDrawMenu ( const ZRect &menu, const char *const *rows, const bool *enabled, int count, int hover )
{
    RiDrawGlow ( menu.x, menu.y, menu.w, menu.h, kBlack, 0.30f, 8 );
    ZGlass ( menu, 8, 1.0f );
    ZOutlineRound ( menu, 8, kWhite, 0.16f );
    for ( int i = 0; i < count; ++i ) {
        bool on = !enabled || enabled [i];
        ZRect row = ZRectMake ( menu.x + 4, menu.y + ZOS_MENU_PAD + i * ZOS_MENU_ROW_H, menu.w - 8, ZOS_MENU_ROW_H );
        bool lit = on && i == hover;
        if ( lit ) ZFillRound ( row, 5, RiMix ( RiPal ( RI_PAL_ACCENT ), kBlack, 0.30f ), 0.95f, RiMix ( RiPal ( RI_PAL_ACCENT ), kBlack, 0.50f ), 0.95f );		// ReImagined: deeper highlight, light text
        RiRGB colour = lit ? kWhite : ( on ? RiPal ( RI_PAL_TEXT ) : RiPal ( RI_PAL_DIM ) );
        // ReImagined: the global text shadow smeared dark text on the highlight; the lit row is drawn crisp, without it
        bool shadow = GciGetTextShadow ();
        if ( lit && shadow ) GciSetTextShadow ( false );
        ZText ( row.x + 10, row.y + 15, rows [i], HELVETICA_10, colour, on ? 1.0f : 0.7f );
        if ( lit && shadow ) GciSetTextShadow ( true );
    }
}

void ZDrawMenuTitle ( const ZRect &r, const char *text, bool bold, bool highlighted )
{
    if ( highlighted ) ZFillRound ( ZRectMake ( r.x, 2, r.w, ZOS_MENUBAR_H - 4 ), 5, kWhite, 0.12f, kWhite, 0.08f );
    int tw = ZTextWidth ( text, HELVETICA_10 );
    int tx = r.x + ( r.w - tw ) / 2;
    // the bold title (the app name) is brighter rather than double-drawn, which smears once sharp
    // scaling draws text at 2x and more
    ZText ( tx, 15, text, HELVETICA_10, bold ? kWhite : RiPal ( RI_PAL_TEXT ), 1.0f );
}

// ---- window chrome ------------------------------------------------------------------------

// ReImagined: the three round window controls on their own (also used by the Gateway and server windows).
void ZDrawWindowLights ( const ZChrome &chrome, bool focused, int hoverPart )
{
    static const unsigned kLights [3] = { 0xFF5F57, 0xFEBC2E, 0x28C840 };
    bool showSymbols = hoverPart == ZOS_HIT_CLOSE || hoverPart == ZOS_HIT_MINIMISE || hoverPart == ZOS_HIT_ZOOM;
    for ( int k = 0; k < 3; ++k ) {
        RiRGB c = focused || showSymbols ? ZHex ( kLights[k] ) : ZHex ( 0x4A5560 );
        float cx = (float) chrome.lightX[k], cy = (float) chrome.lightY;
        ZDisc ( cx, cy, (float) ZOS_LIGHT_R, c, 1.0f );
        if ( !showSymbols ) continue;
        Begin ();
        glEnable ( GL_LINE_SMOOTH );
        glLineWidth ( 1.2f );
        glColor4f ( 0.15f, 0.08f, 0.05f, 0.75f );
        glBegin ( GL_LINES );
        float s = ZOS_LIGHT_R * 0.5f;
        if ( k == 0 ) { glVertex2f ( cx - s, cy - s ); glVertex2f ( cx + s, cy + s ); glVertex2f ( cx + s, cy - s ); glVertex2f ( cx - s, cy + s ); }
        else          { glVertex2f ( cx - s, cy ); glVertex2f ( cx + s, cy ); }
        if ( k == 2 ) { glVertex2f ( cx, cy - s ); glVertex2f ( cx, cy + s ); }
        glEnd ();
        End ();
    }
}

void ZDrawWindowChrome ( const ZChrome &chrome, const char *title, unsigned accent, bool focused, int hoverPart )
{
    const ZRect &f = chrome.frame;
    const int rad = 10;

    RiDrawGlow ( f.x, f.y, f.w, f.h, kBlack, focused ? 0.40f : 0.25f, 12 );
    // ReImagined: nearly solid underneath, so whatever is behind the window (link icons, text) never shows through
    ZFillRound ( f, rad, RiPal ( RI_PAL_BASE ), 0.93f, RiPal ( RI_PAL_BASE ), 0.93f );
    ZGlass ( f, rad, 1.0f );

    // title bar a shade lighter, a hairline of the app's accent at the very top, a divider below
    ZFillRound ( ZRectMake ( chrome.title.x, chrome.title.y, chrome.title.w, chrome.title.h + rad ), rad,
                 kWhite, 0.06f, kWhite, 0.02f );
    ZFillRound ( ZRectMake ( f.x + rad, f.y, f.w - 2 * rad, 1 ), 0, ZHex ( accent ), focused ? 0.85f : 0.35f,
                 ZHex ( accent ), focused ? 0.85f : 0.35f );
    ZFillRound ( ZRectMake ( f.x, chrome.body.y, f.w, 1 ), 0, kWhite, 0.08f, kWhite, 0.08f );
    ZOutlineRound ( f, rad, kWhite, focused ? 0.18f : 0.10f );

    // window controls: close, minimise, zoom
    ZDrawWindowLights ( chrome, focused, hoverPart );

    if ( title && title[0] ) {
        int tw = ZTextWidth ( title, HELVETICA_10 );
        int tx = f.x + ( f.w - tw ) / 2;
        int minX = chrome.lightX[2] + ZOS_LIGHT_R + 10;
        if ( tx < minX ) tx = minX;
        ZText ( tx, chrome.lightY + 4, title, HELVETICA_10, focused ? RiPal ( RI_PAL_TEXT ) : RiPal ( RI_PAL_DIM ), 1.0f );
    }
}
