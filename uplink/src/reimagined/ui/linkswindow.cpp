// ReImagined (ZephyrOS): glass link screens. See linkswindow.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <stdio.h>
#include <string.h>

#include "eclipse.h"
#include "gucci.h"

#include "interface/localinterface/worldmap/worldmap_interface.h"
#include "reimagined/ui/linkswindow.h"
#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/ui/windowdrag.h"

#include "mmgr.h"

namespace {

const RiRGB kW = { 1.0f, 1.0f, 1.0f };
const RiRGB kK = { 0.0f, 0.0f, 0.0f };

// The Network app's large map covers this screen: its panel, delete and show buttons would poke out around it.
bool MapCovers () { return WorldMapInterface::IsVisibleWorldMapInterface () == WORLDMAP_LARGE; }

void Grow ( bool &any, int &x0, int &y0, int &x1, int &y1, const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || b->x < 0 ) return;
    if ( !any ) { x0 = b->x; y0 = b->y; x1 = b->x + b->width; y1 = b->y + b->height; any = true; return; }
    if ( b->x < x0 ) x0 = b->x;
    if ( b->y < y0 ) y0 = b->y;
    if ( b->x + b->width > x1 ) x1 = b->x + b->width;
    if ( b->y + b->height > y1 ) y1 = b->y + b->height;
}

// The glass rectangle around the screen (false: nothing to draw)
bool GlassRect ( ZRect &r )
{
    if ( MapCovers () ) return false;
    bool any = false;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    Grow ( any, x0, y0, x1, y1, "linksscreen_maintitle" );
    Grow ( any, x0, y0, x1, y1, "linksscreen_subtitle" );
    Grow ( any, x0, y0, x1, y1, "riwin_rgrip_l" );
    Grow ( any, x0, y0, x1, y1, "riwin_rgrip_r" );
    Grow ( any, x0, y0, x1, y1, "linksscreen_filtertext" );
    char name [64];
    for ( int i = 0; i < 200; ++i ) {
        snprintf ( name, sizeof ( name ), "linksscreen_link %d", i );
        if ( !EclGetButton ( name ) ) break;
        Grow ( any, x0, y0, x1, y1, name );
        snprintf ( name, sizeof ( name ), "linksscreen_deletelink %d", i ); Grow ( any, x0, y0, x1, y1, name );
        snprintf ( name, sizeof ( name ), "linksscreen_showlink %d", i );   Grow ( any, x0, y0, x1, y1, name );
        snprintf ( name, sizeof ( name ), "linksscreen_addlink %d", i );    Grow ( any, x0, y0, x1, y1, name );
    }
    if ( !any ) return false;
    int left = x0 - 16, top = y0 - 14;
    if ( left < 6 ) left = 6;                                  // stay on screen and below the menu bar
    if ( top < ZOS_MENUBAR_H + 6 ) top = ZOS_MENUBAR_H + 6;
    r = ZRectMake ( left, top, ( x1 + 16 ) - left, ( y1 + 14 ) - top );
    return true;
}

// The window follows the screen: the box around the title, the rows and the resize grips.
void PanelDraw ( Button *button, bool highlighted, bool clicked )
{
    ZRect r;
    if ( !GlassRect ( r ) ) return;
    RiDrawGlow ( r.x, r.y, r.w, r.h, kK, 0.35f, 12 );
    RiRGB base = RiPal ( RI_PAL_BASE );
    ZFillRound ( r, 12, base, 1.0f, base, 1.0f );              // solid: nothing behind the window shows through
    ZGlass ( r, 12, 1.0f );
    ZOutlineRound ( r, 12, kW, 0.18f );
}

}

bool RiLinksWindowRect ( int &x, int &y, int &w, int &h )
{
    if ( !EclGetButton ( (char *) "linksscreen_panel" ) ) return false;
    ZRect r;
    if ( !GlassRect ( r ) ) return false;
    x = r.x; y = r.y; w = r.w; h = r.h;
    return true;
}

bool RiLinksGlass ()
{
    return RiThemeGlassButtons ();
}

void RiLinksPanelCreate ()
{
    if ( !RiThemeGlassButtons () ) return;
    WindowLayoutSetRemoteFrame ( 16, 14 );                    // the glass around the buttons (PanelDraw)
    if ( EclGetButton ( (char *) "linksscreen_panel" ) ) return;
    // no size: only its drawing matters, so it is not part of the window's box and never moves off screen
    EclRegisterButton ( 0, 0, 0, 0, (char *) "", (char *) "", (char *) "linksscreen_panel" );
    EclRegisterButtonCallbacks ( (char *) "linksscreen_panel", PanelDraw, NULL, NULL, NULL );
    EclButtonSendToBack ( (char *) "linksscreen_panel" );
}

void RiLinksPanelRemove ()
{
    if ( EclGetButton ( (char *) "linksscreen_panel" ) ) EclRemoveButton ( (char *) "linksscreen_panel" );
}

bool RiLinksDrawRow ( Button *button, int index, const char *ip, const char *name, bool highlighted )
{
    if ( !RiThemeGlassButtons () ) return false;
    ZRect row = ZRectMake ( button->x, button->y, button->width, button->height );
    if ( highlighted ) {
        RiRGB a = RiPal ( RI_PAL_ACCENT );
        ZFillRound ( row, 5, RiMix ( a, kK, 0.25f ), 0.55f, RiMix ( a, kK, 0.45f ), 0.55f );
        ZOutlineRound ( row, 5, a, 0.55f );
    }
    else if ( index % 2 == 0 ) ZFillRound ( row, 5, kW, 0.05f, kW, 0.05f );
    RiRGB text = RiPal ( RI_PAL_TEXT );
    ZText ( button->x + 10, button->y + 11, ip, GCI_FONT_MONO, highlighted ? kW : RiPal ( RI_PAL_DIM ), 1.0f );
    ZText ( button->x + 130, button->y + 11, name, HELVETICA_12, highlighted ? kW : text, 1.0f );
    return true;
}

bool RiLinksDrawDelete ( Button *button, bool highlighted, bool clicked )
{
    if ( !RiThemeGlassButtons () ) return false;
    if ( MapCovers () ) return true;
    float cx = button->x + button->width * 0.5f, cy = button->y + button->height * 0.5f;
    RiRGB red = { 1.0f, 0.37f, 0.34f };
    ZDisc ( cx, cy, 6.5f, highlighted ? red : kW, highlighted ? ( clicked ? 0.95f : 0.80f ) : 0.10f );
    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_CURRENT_BIT );
    glDisable ( GL_TEXTURE_2D );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glEnable ( GL_LINE_SMOOTH );
    glLineWidth ( 1.5f );
    glColor4f ( 1.0f, 1.0f, 1.0f, highlighted ? 1.0f : 0.75f );
    glBegin ( GL_LINES );
    glVertex2f ( cx - 2.5f, cy - 2.5f ); glVertex2f ( cx + 2.5f, cy + 2.5f );
    glVertex2f ( cx + 2.5f, cy - 2.5f ); glVertex2f ( cx - 2.5f, cy + 2.5f );
    glEnd ();
    glPopAttrib ();
    return true;
}

bool RiLinksDrawShow ( Button *button, int state, bool highlighted )
{
    if ( !RiThemeGlassButtons () ) return false;
    if ( MapCovers () ) return true;
    float cx = button->x + button->width * 0.5f, cy = button->y + button->height * 0.5f;
    RiRGB c = state == 2 ? ZHex ( 0xFFB340 ) : ( state == 1 ? RiPal ( RI_PAL_ACCENT ) : RiPal ( RI_PAL_DIM ) );
    if ( highlighted ) ZDisc ( cx, cy, 7.0f, kW, 0.14f );
    float a = state == 0 ? 0.65f : 1.0f;
    ZOutlineRound ( ZRectMake ( (int) cx - 6, (int) cy - 3, 7, 7 ), 3, c, a );
    ZOutlineRound ( ZRectMake ( (int) cx - 1, (int) cy - 3, 7, 7 ), 3, c, a );
    return true;
}
