// ReImagined (GW-3): drawing primitives for the glass theme style. See themedraw.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <math.h>

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"

#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/themepalette.h"   // GW-11
#include "vanbakel.h"
#include "gucci.h"

#include "mmgr.h"

namespace {

const RiRGB kWhite = { 1.0f, 1.0f, 1.0f };

// ReImagined (GW-12): corner radius for the glass button / panel being drawn
// (Style radius N). 0 draws square corners as before.
int g_radius = 0;

int CornerInset ( int row, int r )
{
    // Horizontal inset of a rounded corner on pixel row `row` (0 = outermost).
    float dy = r - row - 0.5f;
    float dx = sqrtf ( (float) ( r * r ) - dy * dy );
    int inset = (int) ( r - dx + 0.5f );
    return inset < 0 ? 0 : inset;
}

// GW-13: Style pills N turns buttons up to N px tall (tabs, chips, small
// actions) into full pills.
int PillRadius ( int w, int h )
{
    int maxH = RiThemeStyleInt ( "pills", 0 );
    if ( maxH > 0 && h <= maxH && w >= h * 2 ) return h / 2;
    return -1;
}

int ThemeRadius ( int w, int h )
{
    int r = RiThemeStyleInt ( "radius", 0 );
    int m = ( w < h ? w : h ) / 3;
    if ( r > m ) r = m;
    return r < 0 ? 0 : r;
}

void BeginBlend ()
{
    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT );
    glDisable ( GL_TEXTURE_2D );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
}

void EndBlend ()
{
    glPopAttrib ();
}

void Quad ( int x, int y, int w, int h )
{
    glVertex2i ( x, y );
    glVertex2i ( x + w, y );
    glVertex2i ( x + w, y + h );
    glVertex2i ( x, y + h );
}

void OutlineQuads ( int x, int y, int w, int h )
{
    Quad ( x, y, w, 1 );
    Quad ( x, y + h - 1, w, 1 );
    Quad ( x, y + 1, 1, h - 2 );
    Quad ( x + w - 1, y + 1, 1, h - 2 );
}

// ButtonNormalA, ButtonHighlightedB, ... as in the original button callbacks.
RiRGB ButtonColour ( bool highlighted, bool clicked, char which )
{
    char name [64];
    const char *state = clicked ? "Clicked" : ( highlighted ? "Highlighted" : "Normal" );
    UplinkSnprintf ( name, sizeof ( name ), "Button%s%c", state, which );
    RiRGB black = { 0.0f, 0.0f, 0.0f };
    return RiThemeColour ( name, black );
}

}

RiRGB RiMix ( RiRGB a, RiRGB b, float t )
{
    RiRGB r = { a.r + ( b.r - a.r ) * t, a.g + ( b.g - a.g ) * t, a.b + ( b.b - a.b ) * t };
    return r;
}

void RiDrawVGradient ( int x, int y, int w, int h, RiRGB top, float topAlpha, RiRGB bottom, float bottomAlpha )
{
    if ( w <= 0 || h <= 0 ) return;
    int r = g_radius;
    if ( r > 0 && h >= 2 * r && w > 2 * r ) {
        // GW-12: rounded corners, the corner rows as 1 px strips.
        BeginBlend ();
        glBegin ( GL_QUADS );
        for ( int i = 0; i < h; ++i ) {
            int row = i < r ? i : ( i >= h - r ? h - 1 - i : -1 );
            if ( row < 0 ) {          // the straight middle part in one quad
                float t0 = (float) i / h, t1 = (float) ( h - r ) / h;
                RiRGB c0 = RiMix ( top, bottom, t0 ), c1 = RiMix ( top, bottom, t1 );
                glColor4f ( c0.r, c0.g, c0.b, topAlpha + ( bottomAlpha - topAlpha ) * t0 );
                glVertex2i ( x, y + i ); glVertex2i ( x + w, y + i );
                glColor4f ( c1.r, c1.g, c1.b, topAlpha + ( bottomAlpha - topAlpha ) * t1 );
                glVertex2i ( x + w, y + h - r ); glVertex2i ( x, y + h - r );
                i = h - r - 1;
                continue;
            }
            int in = CornerInset ( row, r );
            float t = ( i + 0.5f ) / h;
            RiRGB c = RiMix ( top, bottom, t );
            glColor4f ( c.r, c.g, c.b, topAlpha + ( bottomAlpha - topAlpha ) * t );
            glVertex2i ( x + in, y + i ); glVertex2i ( x + w - in, y + i );
            glVertex2i ( x + w - in, y + i + 1 ); glVertex2i ( x + in, y + i + 1 );
        }
        glEnd ();
        EndBlend ();
        return;
    }
    BeginBlend ();
    glBegin ( GL_QUADS );
        glColor4f ( top.r, top.g, top.b, topAlpha );          glVertex2i ( x, y );
                                                              glVertex2i ( x + w, y );
        glColor4f ( bottom.r, bottom.g, bottom.b, bottomAlpha ); glVertex2i ( x + w, y + h );
                                                              glVertex2i ( x, y + h );
    glEnd ();
    EndBlend ();
}

void RiDrawHGradient ( int x, int y, int w, int h, RiRGB left, float leftAlpha, RiRGB right, float rightAlpha )
{
    if ( w <= 0 || h <= 0 ) return;
    BeginBlend ();
    glBegin ( GL_QUADS );
        glColor4f ( left.r, left.g, left.b, leftAlpha );      glVertex2i ( x, y );
        glColor4f ( right.r, right.g, right.b, rightAlpha );  glVertex2i ( x + w, y );
                                                              glVertex2i ( x + w, y + h );
        glColor4f ( left.r, left.g, left.b, leftAlpha );      glVertex2i ( x, y + h );
    glEnd ();
    EndBlend ();
}

void RiDrawOutline ( int x, int y, int w, int h, RiRGB colour, float alpha )
{
    if ( w <= 1 || h <= 1 ) return;
    BeginBlend ();
    glColor4f ( colour.r, colour.g, colour.b, alpha );
    glBegin ( GL_QUADS );
    int r = g_radius;
    if ( r > 0 && h >= 2 * r && w > 2 * r ) {
        // GW-12: straight edges between the corners, then each corner row's end pixels
        Quad ( x + r, y, w - 2 * r, 1 );
        Quad ( x + r, y + h - 1, w - 2 * r, 1 );
        Quad ( x, y + r, 1, h - 2 * r );
        Quad ( x + w - 1, y + r, 1, h - 2 * r );
        for ( int row = 0; row < r; ++row ) {
            int in = CornerInset ( row, r );
            int next = row + 1 < r ? CornerInset ( row + 1, r ) : 0;
            int len = in - next; if ( len < 1 ) len = 1;
            Quad ( x + next, y + row, len, 1 );                     // top left
            Quad ( x + w - next - len, y + row, len, 1 );           // top right
            Quad ( x + next, y + h - 1 - row, len, 1 );             // bottom left
            Quad ( x + w - next - len, y + h - 1 - row, len, 1 );   // bottom right
        }
    } else {
        OutlineQuads ( x, y, w, h );
    }
    glEnd ();
    EndBlend ();
}

void RiDrawGlow ( int x, int y, int w, int h, RiRGB colour, float alpha, int radius )
{
    if ( radius <= 0 ) return;
    BeginBlend ();
    glBegin ( GL_QUADS );
    for ( int i = 1; i <= radius; ++i ) {
        float fall = 1.0f - (float) i / (float) ( radius + 1 );
        glColor4f ( colour.r, colour.g, colour.b, alpha * fall * fall );
        OutlineQuads ( x - i, y - i, w + 2 * i, h + 2 * i );
    }
    glEnd ();
    EndBlend ();
}

RiRGB RiThemeColour ( const char *name, RiRGB fallback )
{
    if ( !app || !app->GetOptions () || !app->GetOptions ()->HasColour ( (char *) name ) ) return fallback;
    ColourOption *c = app->GetOptions ()->GetColour ( (char *) name );
    RiRGB r = { c->r, c->g, c->b };
    return r;
}

void RiDrawGlassButtonGlow ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    if ( !RiThemeGlow () || !( highlighted || clicked ) ) return;
    RiRGB edge = RiMix ( ButtonColour ( true, false, 'B' ), kWhite, 0.45f );
    RiRGB glow = RiThemeColour ( "GlassGlow", edge );
    RiDrawGlow ( x, y, w, h, glow, clicked ? 0.55f : 0.40f, 5 );
}

void RiDrawGlassButton ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    float opacity = RiThemeGlassOpacity ();
    RiRGB a = ButtonColour ( highlighted, clicked, 'A' );
    RiRGB b = ButtonColour ( highlighted, clicked, 'B' );
    g_radius = PillRadius ( w, h ) >= 0 ? PillRadius ( w, h ) : ThemeRadius ( w, h );   // GW-12, GW-13 pills

    // Lighter at the top, the theme's darker colour at the bottom.
    RiDrawVGradient ( x, y, w, h, RiMix ( b, kWhite, 0.12f ), opacity, a, opacity );

    // A faint bright line just inside the top edge, like light on a glass pane.
    { int r = g_radius; g_radius = 0; RiDrawVGradient ( x + 1 + r, y + 1, w - 2 - 2 * r, 1, kWhite, 0.22f * RiThemeShine (), kWhite, 0.22f * RiThemeShine () ); g_radius = r; }

    RiRGB edge = RiThemeColour ( "GlassBorder", RiMix ( b, kWhite, 0.45f ) );
    RiDrawOutline ( x, y, w, h, edge, highlighted || clicked ? 0.95f : ( opacity > 0.65f ? opacity : 0.65f ) );   // GW-11: solid buttons get the same full border as the icon art
    g_radius = 0;
}

// baseBlurred / basePlain: how solid the dark base is over a blurred, or an unblurred, background
static void GlassPanel ( int x, int y, int w, int h, bool glow, float baseBlurred, float basePlain );

void RiDrawGlassPanel ( int x, int y, int w, int h, bool glow )
{
    GlassPanel ( x, y, w, h, glow, 0.55f, 0.92f );
}

static void GlassPanel ( int x, int y, int w, int h, bool glow, float baseBlurred, float basePlain )
{
    RiRGB a = RiThemeColour ( "PanelBackgroundA", RiPal ( RI_PAL_GLASSBOTTOM ) );
    RiRGB b = RiThemeColour ( "PanelBackgroundB", RiPal ( RI_PAL_GLASSTOP ) );
    RiRGB edge = RiThemeColour ( "GlassBorder", RiMix ( b, kWhite, 0.45f ) );

    if ( glow && RiThemeGlow () )
        RiDrawGlow ( x, y, w, h, RiThemeColour ( "GlassGlow", edge ), 0.22f, 7 );

    // ReImagined (GW-7): a dark base first. Without a blur behind the panel
    // (GW-8), text and buttons underneath would show through and fight with
    // the panel's own text, so panels are nearly opaque for now.
    // ReImagined (GW-8): with frosted glass the base can be lighter, since the
    // blurred picture underneath no longer competes with the panel's text.
    g_radius = ThemeRadius ( w, h );   // GW-12
    RiRGB base = RiThemeColour ( "GlassPanelBase", RiPal ( RI_PAL_BASE ) );
    bool blurred = RiThemeBlur ()
                   && !( app && app->GetOptions () && app->GetOptions ()->IsOptionEqualTo ( "graphics_blur", 0 ) )
                   && GciBlurRegion ( x, y, w, h );
    float baseAlpha = blurred ? baseBlurred : basePlain;
    RiDrawVGradient ( x, y, w, h, base, baseAlpha, base, baseAlpha );

    // Panels are a little more solid than buttons so body text stays readable.
    float opacity = RiThemeGlassOpacity ();
    float top = opacity * 0.75f + 0.15f;
    float bottom = opacity + ( 1.0f - opacity ) * 0.4f;
    RiDrawVGradient ( x, y, w, h, b, top, a, bottom );
    { int r = g_radius; g_radius = 0; RiDrawVGradient ( x + 1 + r, y + 1, w - 2 - 2 * r, 1, kWhite, 0.10f * RiThemeShine (), kWhite, 0.10f * RiThemeShine () ); g_radius = r; }
    RiDrawOutline ( x, y, w, h, edge, 0.55f );
    g_radius = 0;
}

bool RiGlassTaskTrack ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB track = RiThemeColour ( "TaskTrack", RiPal ( RI_PAL_TRACK ) );
    RiRGB edge = RiThemeColour ( "GlassBorder", RiPal ( RI_PAL_EDGE ) );
    RiDrawVGradient ( x, y, w, h, track, 0.80f, track, 0.80f );
    RiDrawOutline ( x, y, w, h, edge, clicked ? 0.95f : ( highlighted ? 0.70f : 0.25f ) );
    return true;
}

bool RiGlassTaskBar ( int x, int y, int w, int h, bool highlighted )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB left = RiThemeColour ( "TaskBarLeft", RiPal ( RI_PAL_CORE ) );
    RiRGB right = RiThemeColour ( "TaskBarRight", RiPal ( RI_PAL_LIGHT ) );
    if ( highlighted ) {
        left = RiMix ( left, kWhite, 0.15f );
        right = RiMix ( right, kWhite, 0.15f );
    }
    // Inset by a pixel so the track's edge stays visible around the fill.
    RiDrawHGradient ( x + 1, y + 1, w - 2, h - 2, left, 0.95f, right, 0.95f );
    RiDrawVGradient ( x + 1, y + 1, w - 2, 1, kWhite, 0.25f, kWhite, 0.25f );
    return true;
}

namespace {

bool CpuBarButton ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiDrawGlassButton ( x, y, w, h, highlighted, clicked );
    return true;
}

bool CpuBarTrack ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    return RiGlassTaskTrack ( x, y, w, h, highlighted, clicked );
}

bool CpuBarFill ( int x, int y, int w, int h, bool highlighted, bool clicked )
{
    if ( w <= 0 ) return RiThemeGlassButtons ();
    return RiGlassTaskBar ( x, y, w, h, highlighted );
}

}

void RiInstallCpuBarTheme ()
{
    SvbSetDrawHooks ( CpuBarButton, CpuBarTrack, CpuBarFill );
}

bool RiGlassPanelBox ( int x, int y, int w, int h )
{
    if ( !RiThemeGlassButtons () ) return false;
    // A window's background: solid, so a window moved over another (or over a list) never shows
    // the text behind it. The frost only tints it.
    GlassPanel ( x, y, w, h, false, 0.9f, 1.0f );
    return true;
}

bool RiGlassMemoryBlock ( int x, int y, int w, int h, int kind, bool highlighted )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB track = RiThemeColour ( "TaskTrack", RiPal ( RI_PAL_TRACK ) );
    RiRGB left, right;
    switch ( kind ) {
        case 1:  left = RiRGB { 0.07f, 0.50f, 0.49f }; right = RiRGB { 0.35f, 0.84f, 0.82f }; break;   // data: teal
        case 2:  left = RiThemeColour ( "TaskBarLeft", RiPal ( RI_PAL_CORE ) );
                 right = RiThemeColour ( "TaskBarRight", RiPal ( RI_PAL_LIGHT ) ); break;     // program: blue
        case 3:  left = RiRGB { 0.30f, 0.32f, 0.40f }; right = RiRGB { 0.55f, 0.58f, 0.68f }; break;   // other: grey
        default: left = right = track; break;
    }
    if ( highlighted ) { left = RiMix ( left, kWhite, 0.2f ); right = RiMix ( right, kWhite, 0.2f ); }
    float alpha = kind == 0 ? 0.8f : 0.9f;
    RiDrawHGradient ( x, y, w, h, left, alpha, right, alpha * 0.85f );
    if ( kind == 0 ) {
        RiRGB edge = RiThemeColour ( "GlassBorder", RiPal ( RI_PAL_EDGE ) );
        RiDrawHGradient ( x, y + h - 1, w, 1, edge, highlighted ? 0.5f : 0.15f, edge, highlighted ? 0.5f : 0.15f );
    }
    return true;
}

bool RiGlassSuperHighlight ( int x, int y, int w, int h, float pulse )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB accent = RiThemeColour ( "SuperHighlight", RiRGB { 1.0f, 0.86f, 0.30f } );
    float a = 0.35f + 0.65f * pulse;
    RiDrawGlow ( x, y, w, h, accent, 0.6f * a, 8 );
    RiDrawOutline ( x, y, w, h, accent, a );
    RiDrawOutline ( x + 1, y + 1, w - 2, h - 2, accent, a );
    RiDrawOutline ( x + 2, y + 2, w - 4, h - 4, RiMix ( accent, RiRGB { 1.0f, 1.0f, 1.0f }, 0.5f ), a * 0.8f );
    return true;
}

// ReImagined (GW-10): world map markers and routes ----------------------------

namespace {
void FillDisc ( float cx, float cy, float r, RiRGB c, float aCentre, float aEdge )
{
    glBegin ( GL_TRIANGLE_FAN );
    glColor4f ( c.r, c.g, c.b, aCentre );
    glVertex2f ( cx, cy );
    glColor4f ( c.r, c.g, c.b, aEdge );
    for ( int i = 0; i <= 20; ++i ) {
        float t = i * 6.2831853f / 20.0f;
        glVertex2f ( cx + r * cosf ( t ), cy + r * sinf ( t ) );
    }
    glEnd ();
}
}

bool RiGlassMapNode ( int cx, int cy, int kind, bool highlighted )
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB c;
    switch ( kind ) {
        case 1:  c = RiRGB { 0.35f, 1.0f, 0.55f }; break;    // mission target: green
        case 2:  c = RiRGB { 1.0f, 0.62f, 0.20f }; break;    // coloured: amber
        case 3:  c = RiPal ( RI_PAL_ACCENT ); break;    // gateway / localhost (GW-11: palette accent, was cyan)
        default: c = RiThemeColour ( "MapNode", RiPal ( RI_PAL_TEXT ) ); break;
    }
    float fx = cx + 0.5f, fy = cy + 0.5f;
    BeginBlend ();
    FillDisc ( fx, fy, highlighted ? 9.0f : 7.0f, c, 0.35f, 0.0f );           // glow
    FillDisc ( fx, fy, 3.6f, RiPal ( RI_PAL_GLASSBOTTOM ), 0.9f, 0.9f );     // dark rim
    FillDisc ( fx, fy, 2.6f, c, 1.0f, 0.9f );                                 // core
    FillDisc ( fx, fy, 1.0f, kWhite, 0.9f, 0.6f );                            // spark
    glPopAttrib ();
    return true;
}

bool RiGlassMapRoute ( const int *xy, int count, int traceFrom, float phase, int lineWidth )
{
    if ( !RiThemeGlassButtons () ) return false;
    if ( count < 2 ) return true;
    RiRGB live = RiThemeColour ( "MapRoute", RiPal ( RI_PAL_LIGHT ) );
    RiRGB traced = RiRGB { 1.0f, 0.25f, 0.25f };
    if ( RiThemeStyleIs ( "routes", "arcs" ) ) {
        // GW-12: each hop as a dashed arc bowing upwards, a packet riding it.
        BeginBlend ();
        glEnable ( GL_LINE_SMOOTH );
        const int kSteps = 40;
        float t = phase - (int) phase;
        for ( int i = 0; i + 1 < count; ++i ) {
            float x0 = (float) xy [i*2], y0 = (float) xy [i*2+1];
            float x1 = (float) xy [i*2+2], y1 = (float) xy [i*2+3];
            float dx = x1 - x0, dy = y1 - y0;
            float len = sqrtf ( dx * dx + dy * dy );
            if ( len < 1.0f ) continue;
            float nx = dy / len, ny = -dx / len;            // perpendicular
            if ( ny > 0.0f ) { nx = -nx; ny = -ny; }          // always bow up
            float bow = len * 0.22f;
            float cx = ( x0 + x1 ) * 0.5f + nx * bow, cy = ( y0 + y1 ) * 0.5f + ny * bow;
            RiRGB c = ( traceFrom >= 0 && i >= traceFrom ) ? traced : live;
            int dashes = (int) ( len / 6.0f ); if ( dashes < 4 ) dashes = 4;
            for ( int pass = 0; pass < 2; ++pass ) {
                glLineWidth ( pass == 0 ? lineWidth * 3.0f : (float) lineWidth );
                glBegin ( GL_LINES );
                for ( int k = 0; k < kSteps; ++k ) {
                    float u0 = (float) k / kSteps, u1 = (float) ( k + 1 ) / kSteps;
                    if ( ( (int) ( u0 * dashes ) ) % 2 ) continue;     // gaps
                    float a = pass == 0 ? 0.18f : 0.9f;
                    glColor4f ( c.r, c.g, c.b, a );
                    float ax = (1-u0)*(1-u0)*x0 + 2*(1-u0)*u0*cx + u0*u0*x1;
                    float ay = (1-u0)*(1-u0)*y0 + 2*(1-u0)*u0*cy + u0*u0*y1;
                    float bx = (1-u1)*(1-u1)*x0 + 2*(1-u1)*u1*cx + u1*u1*x1;
                    float by = (1-u1)*(1-u1)*y0 + 2*(1-u1)*u1*cy + u1*u1*y1;
                    glVertex2f ( ax, ay ); glVertex2f ( bx, by );
                }
                glEnd ();
            }
            float px = (1-t)*(1-t)*x0 + 2*(1-t)*t*cx + t*t*x1;
            float py = (1-t)*(1-t)*y0 + 2*(1-t)*t*cy + t*t*y1;
            FillDisc ( px, py, 2.0f + lineWidth, kWhite, 0.9f, 0.0f );
        }
        glLineWidth ( 1.0f );
        glPopAttrib ();
        return true;
    }
    BeginBlend ();
    glEnable ( GL_LINE_SMOOTH );
    for ( int pass = 0; pass < 2; ++pass ) {
        glLineWidth ( pass == 0 ? lineWidth * 3.0f : (float) lineWidth );
        glBegin ( GL_LINES );
        for ( int i = 0; i + 1 < count; ++i ) {
            RiRGB c = ( traceFrom >= 0 && i >= traceFrom ) ? traced : live;
            float a = pass == 0 ? 0.25f : 0.95f;
            glColor4f ( c.r, c.g, c.b, a ); glVertex2i ( xy [i*2], xy [i*2+1] );
            glVertex2i ( xy [i*2+2], xy [i*2+3] );
        }
        glEnd ();
    }
    glLineWidth ( 1.0f );
    // a bright packet travels along each hop
    for ( int i = 0; i + 1 < count; ++i ) {
        float t = phase - (int) phase;
        float px = xy [i*2] + ( xy [i*2+2] - xy [i*2] ) * t;
        float py = xy [i*2+1] + ( xy [i*2+3] - xy [i*2+1] ) * t;
        FillDisc ( px, py, 2.0f + lineWidth, kWhite, 0.9f, 0.0f );
    }
    glPopAttrib ();
    return true;
}
