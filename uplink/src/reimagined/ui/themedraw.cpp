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
        OutlineQuads ( x, y, w, h );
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

    // Lighter at the top, the theme's darker colour at the bottom.
    RiDrawVGradient ( x, y, w, h, RiMix ( b, kWhite, 0.12f ), opacity, a, opacity );

    // A faint bright line just inside the top edge, like light on a glass pane.
    RiDrawVGradient ( x + 1, y + 1, w - 2, 1, kWhite, 0.22f, kWhite, 0.22f );

    RiRGB edge = RiThemeColour ( "GlassBorder", RiMix ( b, kWhite, 0.45f ) );
    RiDrawOutline ( x, y, w, h, edge, highlighted || clicked ? 0.95f : ( opacity > 0.65f ? opacity : 0.65f ) );   // GW-11: solid buttons get the same full border as the icon art
}

void RiDrawGlassPanel ( int x, int y, int w, int h, bool glow )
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
    RiRGB base = RiThemeColour ( "GlassPanelBase", RiPal ( RI_PAL_BASE ) );
    bool blurred = RiThemeBlur ()
                   && !( app && app->GetOptions () && app->GetOptions ()->IsOptionEqualTo ( "graphics_blur", 0 ) )
                   && GciBlurRegion ( x, y, w, h );
    float baseAlpha = blurred ? 0.55f : 0.92f;
    RiDrawVGradient ( x, y, w, h, base, baseAlpha, base, baseAlpha );

    // Panels are a little more solid than buttons so body text stays readable.
    float opacity = RiThemeGlassOpacity ();
    float top = opacity * 0.75f + 0.15f;
    float bottom = opacity + ( 1.0f - opacity ) * 0.4f;
    RiDrawVGradient ( x, y, w, h, b, top, a, bottom );
    RiDrawVGradient ( x + 1, y + 1, w - 2, 1, kWhite, 0.10f, kWhite, 0.10f );
    RiDrawOutline ( x, y, w, h, edge, 0.55f );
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
    RiDrawGlassPanel ( x, y, w, h, false );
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
