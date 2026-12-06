// ReImagined (GW-11): one blue palette for the glass themes. See themepalette.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <math.h>
#include <string.h>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"

#include "image.h"
#include "eclipse.h"
#include "app/opengl_interface.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/themeimage.h"

#include "mmgr.h"

namespace {

struct PalEntry { const char *name; RiRGB value; };

// The approved Glasswire Classic mockup (B+ desktop).
const PalEntry kPalette [RI_PAL_COUNT] = {
    { "PalBase",        { 0.000f, 0.004f, 0.031f } },   // #000108
    { "PalTrack",       { 0.000f, 0.016f, 0.118f } },   // #00041E
    { "PalGlassBottom", { 0.024f, 0.047f, 0.235f } },   // #060C3C
    { "PalGlassTop",    { 0.094f, 0.173f, 0.588f } },   // #182C96
    { "PalDeep",        { 0.039f, 0.086f, 0.565f } },   // #0A1690
    { "PalCore",        { 0.165f, 0.282f, 0.878f } },   // #2A48E0
    { "PalAccent",      { 0.353f, 0.510f, 1.000f } },   // #5A82FF
    { "PalEdge",        { 0.486f, 0.588f, 1.000f } },   // #7C96FF
    { "PalLight",       { 0.616f, 0.698f, 1.000f } },   // #9DB2FF
    { "PalText",        { 0.910f, 0.929f, 1.000f } },   // #E8EDFF
    { "PalDim",         { 0.773f, 0.816f, 1.000f } },   // #C5D0FF
    { "PalLink",        { 0.616f, 0.698f, 1.000f } },   // #9DB2FF
};

// ---- Backdrop: land cells of the world map, sampled once per screen size ----

const int kDotStep = 9;          // logical px between dot centres (mockup grid)
const int kDotSize = 3;

struct DotMap {
    int screenW, screenH;
    int originX, originY, cols, rows;
    std::vector<unsigned char> land;
    bool tried;
};
DotMap g_dots = { 0, 0, 0, 0, 0, 0, std::vector<unsigned char> (), false };

void BuildDotMap ( int screenW, int screenH )
{
    g_dots.screenW = screenW;
    g_dots.screenH = screenH;
    g_dots.land.clear ();
    g_dots.cols = g_dots.rows = 0;
    g_dots.tried = true;

    if ( !app || !app->GetOptions () ) return;

    // Mockup: the map spans a little wider than the screen, below the HUD.
    int mapW = screenW + screenW / 16;
    int mapH = mapW * 100 / 253;
    g_dots.originX = -screenW / 32;
    g_dots.originY = screenH * 19 / 100;
    g_dots.cols = mapW / kDotStep;
    g_dots.rows = mapH / kDotStep;
    if ( g_dots.cols <= 0 || g_dots.rows <= 0 ) return;

    char *filename = app->GetOptions ()->ThemeFilename ( (char *) "worldmapsmall.tif" );
    Image image;
    RiLoadThemeTIF ( &image, filename );
    delete [] filename;
    int iw = image.PixelWidth ();
    int ih = image.PixelHeight ();
    if ( !image.pixels || iw <= 0 || ih <= 0 ) { g_dots.cols = g_dots.rows = 0; return; }

    g_dots.land.assign ( g_dots.cols * g_dots.rows, 0 );
    for ( int r = 0; r < g_dots.rows; ++r ) {
        // Image rows run bottom-up (OpenGL order).
        int py = ih - 1 - (int) ( ( r + 0.5f ) * ih / g_dots.rows );
        if ( py < 0 ) py = 0;
        for ( int c = 0; c < g_dots.cols; ++c ) {
            int px = (int) ( ( c + 0.5f ) * iw / g_dots.cols );
            if ( px >= iw ) px = iw - 1;
            const unsigned char *p = image.pixels + 4 * ( py * iw + px );
            // Sea is dark navy (about 5,16,104); land is a much lighter blue.
            if ( p [1] > 70 ) g_dots.land [r * g_dots.cols + c] = 1;
        }
    }
}

// Two soft glows, as the mockup's radial gradients (colour at the centre,
// transparent at 70 % of the radius).
float GlowAlpha ( float x, float y, float cx, float cy, float rx, float ry, float peak )
{
    float dx = ( x - cx ) / rx, dy = ( y - cy ) / ry;
    float d = sqrtf ( dx * dx + dy * dy ) / 0.7f;
    return d >= 1.0f ? 0.0f : peak * ( 1.0f - d );
}

// GW-12: Style backdrop gradient, a diagonal three-stop wash (BackdropA at the
// top left, BackdropB through the middle, BackdropC at the bottom right).
bool g_gradient = false;
RiRGB g_gradA, g_gradB, g_gradC;

void BackdropColour ( float x, float y, float W, float H, RiRGB base, RiRGB glow )
{
    if ( g_gradient ) {
        float t = ( x / W ) * 0.65f + ( y / H ) * 0.35f;
        RiRGB c = t < 0.5f ? RiMix ( g_gradA, g_gradB, t * 2.0f ) : RiMix ( g_gradB, g_gradC, ( t - 0.5f ) * 2.0f );
        // a slight darkening towards the bottom edge, where the dock sits
        float v = y / H; if ( v > 0.7f ) c = RiMix ( c, base, ( v - 0.7f ) * 1.2f );
        glColor3f ( c.r, c.g, c.b );
        return;
    }
    float a1 = GlowAlpha ( x, y, W * 0.78f, H * 0.20f, W * 0.70f, H * 0.75f, 0.30f );
    float a2 = GlowAlpha ( x, y, W * 0.10f, H * 1.00f, W * 0.55f, H * 0.62f, 0.22f );
    RiRGB c = RiMix ( RiMix ( base, glow, a2 ), glow, a1 );
    glColor3f ( c.r, c.g, c.b );
}

}

RiRGB RiPal ( RiPalToken token )
{
    if ( token < 0 || token >= RI_PAL_COUNT ) token = RI_PAL_CORE;
    return RiThemeColour ( kPalette [token].name, kPalette [token].value );
}

const char *RiPalName ( RiPalToken token )
{
    if ( token < 0 || token >= RI_PAL_COUNT ) return "";
    return kPalette [token].name;
}

void RiPalColour ( RiPalToken token, float alpha, float r, float g, float b )
{
    if ( RiThemeGlassButtons () ) {
        RiRGB c = RiPal ( token );
        glColor4f ( c.r, c.g, c.b, alpha );
    } else {
        glColor4f ( r, g, b, alpha );
    }
}

bool RiDrawThemeBackdrop ( int x, int y, int w, int h )
{
    if ( !RiThemeGlassButtons () ) return false;
    if ( w <= 0 || h <= 0 ) return true;
    if ( !app || !app->GetOptions () ) return false;

    int W = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int H = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    if ( W <= 0 || H <= 0 ) return false;

    RiRGB base = RiPal ( RI_PAL_BASE );
    RiRGB glow = RiPal ( RI_PAL_CORE );
    g_gradient = RiThemeStyleIs ( "backdrop", "gradient" );
    if ( g_gradient ) {
        g_gradA = RiThemeColour ( "BackdropA", RiRGB { 0.055f, 0.290f, 0.278f } );   // #0E4A47 teal
        g_gradB = RiThemeColour ( "BackdropB", RiRGB { 0.043f, 0.106f, 0.149f } );   // #0B1B26 deep navy
        g_gradC = RiThemeColour ( "BackdropC", RiRGB { 0.227f, 0.118f, 0.369f } );   // #3A1E5E purple
    }

    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT );
    glDisable ( GL_TEXTURE_2D );
    glShadeModel ( GL_SMOOTH );

    // Glows: a mesh on a fixed 40 px screen grid, cut to the rectangle, so any
    // partial clear matches its neighbours exactly.
    const int cell = 40;
    int x2 = x + w, y2 = y + h;
    for ( int ya = y; ya < y2; ) {
        int yb = ( ya / cell + 1 ) * cell; if ( yb > y2 ) yb = y2;
        glBegin ( GL_QUAD_STRIP );
        for ( int xa = x; ; ) {
            BackdropColour ( (float) xa, (float) ya, (float) W, (float) H, base, glow ); glVertex2i ( xa, ya );
            BackdropColour ( (float) xa, (float) yb, (float) W, (float) H, base, glow ); glVertex2i ( xa, yb );
            if ( xa >= x2 ) break;
            xa = ( xa / cell + 1 ) * cell; if ( xa > x2 ) xa = x2;
        }
        glEnd ();
        ya = yb;
    }

    // Dotted world map in the accent colour, very faint.
    bool dots = RiThemeStyleInt ( "dots", 1 ) != 0;   // GW-12
    if ( dots && ( !g_dots.tried || g_dots.screenW != W || g_dots.screenH != H ) ) BuildDotMap ( W, H );
    if ( dots && !g_dots.land.empty () ) {
        RiRGB dot = RiPal ( RI_PAL_ACCENT );
        glEnable ( GL_BLEND );
        glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
        glColor4f ( dot.r, dot.g, dot.b, 0.18f );
        int c0 = ( x - g_dots.originX ) / kDotStep - 1, c1 = ( x2 - g_dots.originX ) / kDotStep + 1;
        int r0 = ( y - g_dots.originY ) / kDotStep - 1, r1 = ( y2 - g_dots.originY ) / kDotStep + 1;
        if ( c0 < 0 ) c0 = 0; if ( r0 < 0 ) r0 = 0;
        if ( c1 > g_dots.cols ) c1 = g_dots.cols; if ( r1 > g_dots.rows ) r1 = g_dots.rows;
        glBegin ( GL_QUADS );
        for ( int r = r0; r < r1; ++r ) {
            for ( int c = c0; c < c1; ++c ) {
                if ( !g_dots.land [r * g_dots.cols + c] ) continue;
                int dx = g_dots.originX + c * kDotStep + ( kDotStep - kDotSize ) / 2;
                int dy = g_dots.originY + r * kDotStep + ( kDotStep - kDotSize ) / 2;
                int ax = dx < x ? x : dx, ay = dy < y ? y : dy;
                int bx = dx + kDotSize > x2 ? x2 : dx + kDotSize;
                int by = dy + kDotSize > y2 ? y2 : dy + kDotSize;
                if ( ax >= bx || ay >= by ) continue;
                glVertex2i ( ax, ay ); glVertex2i ( bx, ay ); glVertex2i ( bx, by ); glVertex2i ( ax, by );
            }
        }
        glEnd ();
    }

    glPopAttrib ();
    return true;
}

void RiGlassKeyOutBlack ( const char *buttonName )
{
    if ( !RiThemeGlassButtons () ) return;
    Button *button = EclGetButton ( (char *) buttonName );
    if ( !button || !button->image_standard || !button->image_standard->pixels ) return;

    Image *image = button->image_standard;
    int w = image->PixelWidth (), h = image->PixelHeight ();
    if ( w <= 0 || h <= 0 ) return;
    unsigned char *px = image->pixels;
    const int kHard = 12, kSoft = 48;      // below kHard: clear; up to kSoft: partly clear

    std::vector<unsigned char> seen ( w * h, 0 );
    std::vector<int> stack;
    for ( int x = 0; x < w; ++x ) { stack.push_back ( x ); stack.push_back ( ( h - 1 ) * w + x ); }
    for ( int y = 0; y < h; ++y ) { stack.push_back ( y * w ); stack.push_back ( y * w + w - 1 ); }

    while ( !stack.empty () ) {
        int i = stack.back (); stack.pop_back ();
        if ( seen [i] ) continue;
        seen [i] = 1;
        unsigned char *p = px + i * 4;
        int m = p [0] > p [1] ? p [0] : p [1]; if ( p [2] > m ) m = p [2];
        if ( m > kSoft ) continue;
        p [3] = m <= kHard ? 0 : (unsigned char) ( 255 * ( m - kHard ) / ( kSoft - kHard ) );
        int x = i % w, y = i / w;
        if ( x > 0 )     stack.push_back ( i - 1 );
        if ( x < w - 1 ) stack.push_back ( i + 1 );
        if ( y > 0 )     stack.push_back ( i - w );
        if ( y < h - 1 ) stack.push_back ( i + w );
    }

    // GW-12: Style logo teal turns the blue metal of the logo teal.
    if ( RiThemeStyleIs ( "logo", "teal" ) ) {
        for ( int i = 0; i < w * h; ++i ) {
            unsigned char *p = px + i * 4;
            int r = p [0], g = p [1], b = p [2];
            if ( b <= r || b <= g ) continue;
            int ng = ( 55 * b + 45 * g ) / 100, nb = ( 70 * g + 30 * b ) / 100;
            p [1] = (unsigned char) ( ng > 255 ? 255 : ng );
            p [2] = (unsigned char) ( nb > 255 ? 255 : nb );
        }
    }

    button->RegisterDrawFunction ( imagebutton_draw_blend );
    EclDirtyButton ( (char *) buttonName );
}
