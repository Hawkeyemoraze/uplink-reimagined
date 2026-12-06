// ReImagined (ZephyrOS): glass start animation. See startdraw.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <math.h>
#include <string.h>

#include "gucci.h"
#include "eclipse.h"
#include "app/opengl_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/ui/startdraw.h"
#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/zephyr/zdraw.h"

#include "mmgr.h"

namespace {

enum Kind { K_HOME, K_SERVER, K_GATEWAY, K_KEY, K_LOCK };

const RiRGB kW = { 1.0f, 1.0f, 1.0f };
const RiRGB kK = { 0.0f, 0.0f, 0.0f };

// Fixed accent per node.
unsigned AccentOf ( Kind k )
{
    switch ( k ) {
        case K_HOME:    return 0x4C8DFF;
        case K_SERVER:  return 0x2EC4B6;
        case K_GATEWAY: return 0x9B7BFF;
        case K_KEY:     return 0xFFB340;
        default:        return 0x34D399;
    }
}

bool KindOf ( const char *name, Kind &k )
{
    if ( !strcmp ( name, "start_localhost" ) ) k = K_HOME;
    else if ( !strcmp ( name, "start_target" ) ) k = K_SERVER;
    else if ( !strcmp ( name, "start_target2" ) ) k = K_GATEWAY;
    else if ( !strcmp ( name, "start_key" ) ) k = K_KEY;
    else if ( !strcmp ( name, "start_lock" ) ) k = K_LOCK;
    else return false;
    return true;
}

void Centred ( int cx, int y, const char *text, int font, RiRGB c, float a )
{
    int w = ZTextWidth ( text, font );
    ZText ( cx - w / 2, y, text, font, c, a );
}

// Wraps text to two lines at the space nearest the middle when it is wider than maxW.
void CentredWrapped ( int cx, int y, const char *text, int font, int maxW, RiRGB c, float a )
{
    if ( ZTextWidth ( text, font ) <= maxW ) { Centred ( cx, y, text, font, c, a ); return; }
    char buf [128];
    strncpy ( buf, text, sizeof ( buf ) - 1 ); buf [sizeof ( buf ) - 1] = 0;
    int len = (int) strlen ( buf ), best = -1;
    for ( int i = 0; i < len; ++i )
        if ( buf [i] == ' ' && ( best < 0 || abs ( i - len / 2 ) < abs ( best - len / 2 ) ) ) best = i;
    if ( best < 0 ) { Centred ( cx, y, buf, font, c, a ); return; }
    buf [best] = 0;
    Centred ( cx, y, buf, font, c, a );
    Centred ( cx, y + 16, buf + best + 1, font, c, a );
}

// A glass tile: soft shadow and glow, accent gradient, a specular band and a thin edge.
void GlassTile ( const ZRect &r, int radius, RiRGB accent )
{
    RiDrawGlow ( r.x, r.y, r.w, r.h, accent, 0.30f, 14 );
    ZFillRound ( r, radius, RiMix ( accent, kW, 0.30f ), 0.96f, RiMix ( accent, kK, 0.45f ), 0.96f );
    ZRect shine = ZRectMake ( r.x + 3, r.y + 3, r.w - 6, r.h / 2 - 2 );
    ZFillRound ( shine, radius - 3, kW, 0.30f, kW, 0.04f );
    ZOutlineRound ( r, radius, kW, 0.40f );
}

void GlassDisc ( float cx, float cy, float rad, RiRGB accent )
{
    ZDisc ( cx, cy, rad + 5.0f, accent, 0.12f );
    ZDisc ( cx, cy, rad + 2.5f, accent, 0.18f );
    ZDisc ( cx, cy, rad, RiMix ( accent, kK, 0.45f ), 0.97f );
    ZDisc ( cx, cy, rad - 1.5f, accent, 0.95f );
    ZDisc ( cx, cy - rad * 0.30f, rad * 0.62f, kW, 0.18f );
}

void Monitor ( const ZRect &t, RiRGB accent )
{
    float s = (float) t.w;
    ZRect frame = ZRectMake ( t.x + (int) ( s * 0.17f ), t.y + (int) ( s * 0.20f ), (int) ( s * 0.66f ), (int) ( s * 0.46f ) );
    ZFillRound ( frame, 4, kW, 0.95f, kW, 0.80f );
    ZRect scr = ZRectMake ( frame.x + 3, frame.y + 3, frame.w - 6, frame.h - 6 );
    ZFillRound ( scr, 2, RiMix ( accent, kK, 0.70f ), 1.0f, RiMix ( accent, kK, 0.40f ), 1.0f );
    ZDisc ( scr.x + scr.w * 0.5f, scr.y + scr.h * 0.5f, scr.h * 0.28f, RiMix ( accent, kW, 0.55f ), 0.95f );
    ZDisc ( scr.x + scr.w * 0.5f, scr.y + scr.h * 0.5f, scr.h * 0.14f, RiMix ( accent, kK, 0.60f ), 1.0f );
    ZFillRound ( ZRectMake ( frame.x + frame.w / 2 - 3, frame.y + frame.h, 6, (int) ( s * 0.08f ) ), 0, kW, 0.85f, kW, 0.85f );
    ZFillRound ( ZRectMake ( frame.x + frame.w / 2 - (int) ( s * 0.14f ), frame.y + frame.h + (int) ( s * 0.08f ), (int) ( s * 0.28f ), 4 ), 2, kW, 0.95f, kW, 0.75f );
}

void Rack ( const ZRect &t, RiRGB accent )
{
    float s = (float) t.w;
    for ( int i = 0; i < 3; ++i ) {
        ZRect bar = ZRectMake ( t.x + (int) ( s * 0.20f ), t.y + (int) ( s * ( 0.20f + 0.22f * i ) ), (int) ( s * 0.60f ), (int) ( s * 0.17f ) );
        ZFillRound ( bar, 4, kW, 0.95f, kW, 0.78f );
        ZDisc ( bar.x + 7.0f, bar.y + bar.h * 0.5f, 2.0f, i == 1 ? ZHex ( 0xFFB340 ) : RiMix ( accent, kK, 0.2f ), 1.0f );
        ZFillRound ( ZRectMake ( bar.x + bar.w - 17, bar.y + bar.h / 2 - 1, 11, 2 ), 1, RiMix ( accent, kK, 0.5f ), 0.8f, RiMix ( accent, kK, 0.5f ), 0.8f );
    }
}

void KeyGlyph ( float cx, float cy, float rad )
{
    float ring = rad * 0.34f;
    float rx = cx - rad * 0.36f;
    ZDisc ( rx, cy, ring, kW, 1.0f );
    ZDisc ( rx, cy, ring * 0.45f, RiMix ( ZHex ( 0xFFB340 ), kK, 0.35f ), 1.0f );
    ZFillRound ( ZRectMake ( (int) ( rx + ring - 1 ), (int) ( cy - 1.5f ), (int) ( rad * 0.78f ), 3 ), 1, kW, 1.0f, kW, 1.0f );
    ZFillRound ( ZRectMake ( (int) ( cx + rad * 0.34f ), (int) ( cy ), 3, (int) ( rad * 0.26f ) ), 1, kW, 1.0f, kW, 1.0f );
    ZFillRound ( ZRectMake ( (int) ( cx + rad * 0.12f ), (int) ( cy ), 3, (int) ( rad * 0.20f ) ), 1, kW, 1.0f, kW, 1.0f );
}

void LockGlyph ( float cx, float cy, float rad )
{
    float bw = rad * 0.80f, bh = rad * 0.58f;
    ZDisc ( cx, cy - rad * 0.20f, rad * 0.30f, kW, 1.0f );
    ZDisc ( cx, cy - rad * 0.20f, rad * 0.16f, RiMix ( ZHex ( 0x34D399 ), kK, 0.45f ), 1.0f );
    ZFillRound ( ZRectMake ( (int) ( cx - bw * 0.5f ), (int) ( cy - rad * 0.05f ), (int) bw, (int) bh ), 3, kW, 1.0f, kW, 0.88f );
    ZDisc ( cx, cy + rad * 0.20f, rad * 0.09f, RiMix ( ZHex ( 0x34D399 ), kK, 0.5f ), 1.0f );
}

}

void RiStartNodeDraw ( Button *button, bool highlighted, bool clicked )
{
    Kind k;
    if ( !KindOf ( button->name, k ) ) return;
    RiRGB accent = ZHex ( AccentOf ( k ) );
    int cx = button->x + button->width / 2, cy = button->y + button->height / 2;
    RiRGB text = RiPal ( RI_PAL_TEXT ), dim = RiPal ( RI_PAL_DIM );

    if ( k == K_KEY || k == K_LOCK ) {
        GlassDisc ( (float) cx, (float) cy, 15.0f, accent );
        if ( k == K_KEY ) KeyGlyph ( (float) cx, (float) cy, 15.0f );
        else              LockGlyph ( (float) cx, (float) cy, 15.0f );
        return;
    }

    ZRect tile = ZRectMake ( cx - 32, cy - 32, 64, 64 );
    GlassTile ( tile, 16, accent );
    if ( k == K_SERVER ) Rack ( tile, accent ); else Monitor ( tile, accent );

    if ( k == K_HOME ) {
        Centred ( cx, tile.y - 10, UT ( "reimagined.start.you", "You" ), HELVETICA_12, text, 1.0f );
        Centred ( cx, tile.y + tile.h + 20, UT ( "reimagined.start.localhost", "Localhost" ), HELVETICA_12, dim, 1.0f );
    }
    else if ( k == K_SERVER ) {
        Centred ( cx, tile.y - 10, "234.773.0.666", GCI_FONT_MONO, text, 1.0f );
        CentredWrapped ( cx, tile.y + tile.h + 20, UT ( "reimagined.start.publicaccess", "Uplink Public Access Server" ), HELVETICA_10, 120, dim, 1.0f );
    }
    else {
        Centred ( cx, tile.y + tile.h + 20, UT ( "reimagined.start.gateway", "Your gateway" ), HELVETICA_12, dim, 1.0f );
    }
}

static void RiStartDemoLink ( Button *button, bool highlighted, bool clicked ) { RiStartLinkDraw ( button ); }

void RiStartAssign ( char *name, char *bitmapIfClassic )
{
    if ( RiThemeGlassButtons () ) {
        EclRegisterButtonCallbacks ( name, RiStartNodeDraw, NULL, NULL, NULL );
        return;
    }
    button_assignbitmap ( name, bitmapIfClassic );
}

bool RiStartLinkDraw ( Button *button )
{
    if ( !RiThemeGlassButtons () ) return false;
    // Same three shapes as the original: horizontal (height 4), vertical (width 4), diagonal.
    float x0 = button->x + 1.0f, y0 = button->y + 1.0f, x1, y1;
    if ( button->height == 4 )      { x1 = button->x + (float) button->width; y1 = y0; }
    else if ( button->width == 4 )  { x1 = x0; y1 = button->y + (float) button->height - 1.0f; }
    else                            { x1 = button->x + (float) button->width - 1.0f; y1 = button->y + (float) button->height - 1.0f; }
    RiRGB c = RiPal ( RI_PAL_ACCENT );
    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_CURRENT_BIT );
    glDisable ( GL_TEXTURE_2D );
    glDisable ( GL_SCISSOR_TEST );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glEnable ( GL_LINE_SMOOTH );
    static const float widths [3] = { 9.0f, 5.0f, 2.0f };
    static const float alphas [3] = { 0.10f, 0.22f, 0.95f };
    for ( int p = 0; p < 3; ++p ) {
        glLineWidth ( widths [p] );
        RiRGB col = p == 2 ? RiMix ( c, kW, 0.35f ) : c;
        glColor4f ( col.r, col.g, col.b, alphas [p] );
        glBegin ( GL_LINES ); glVertex2f ( x0, y0 ); glVertex2f ( x1, y1 ); glEnd ();
    }
    glLineWidth ( 1.0f );
    glPopAttrib ();
    ZDisc ( x0, y0, 2.5f, c, 0.9f );
    ZDisc ( x1, y1, 2.5f, c, 0.9f );
    return true;
}

bool RiStartDemoBuild ()
{
    if ( EclGetButton ( "start_localhost" ) ) return false;
    EclRegisterButton ( 230, 200, 64, 78, " ", " ", "start_localhost" );
    RiStartAssign ( "start_localhost", "start/localhost_win32.tif" );
    EclRegisterButton ( 330, 220, 32, 32, " ", " ", "start_key" );
    RiStartAssign ( "start_key", "analyser/nonsecure.tif" );
    EclRegisterButton ( 287, 235, 42, 4, " ", " ", "start_keylink" );
    EclRegisterButtonCallbacks ( "start_keylink", RiStartDemoLink, NULL, NULL, NULL );
    EclRegisterButton ( 450, 340, 32, 32, " ", " ", "start_lock" );
    RiStartAssign ( "start_lock", "analyser/secure.tif" );
    EclRegisterButton ( 482, 355, 31, 4, " ", " ", "start_locklink" );
    EclRegisterButtonCallbacks ( "start_locklink", RiStartDemoLink, NULL, NULL, NULL );
    EclRegisterButton ( 490, 320, 100, 100, " ", " ", "start_target" );
    RiStartAssign ( "start_target", "start/publicaccessserver.tif" );
    return true;
}

void RiStartDemoClear ()
{
    static const char *names [] = { "start_localhost", "start_key", "start_keylink", "start_lock", "start_locklink", "start_target", NULL };
    for ( int i = 0; names [i]; ++i ) if ( EclGetButton ( (char *) names [i] ) ) EclRemoveButton ( (char *) names [i] );
}
