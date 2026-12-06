// ReImagined (ZephyrOS, phase 1): the ZephyrOS desktop shell at runtime. See zshell.h.

#include "stdafx.h"

#include <GL/gl.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "options/options.h"

#include "world/world.h"
#include "world/date.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/core/hooks.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"

#include "mmgr.h"

#define ZOS_OPTION          "zephyr_shell"
#define ZOS_MENU_LEFT       10          // the ZephyrOS mark, at the left end of the menu bar
#define ZOS_DOCK_LIFT       44          // phase 1: the dock floats above the classic bottom toolbar
#define ZOS_ACCENT          0x2EE6A8    // ZephyrOS's own accent (About window, mark)

namespace {

ZDockLayout g_dock;
int         g_hover = -1;

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int ScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

LocalInterface *LI () { return game->GetInterface ()->GetLocalInterface (); }

// In a game, paused or not (Game::IsRunning is false while paused). The shell's buttons only
// exist while the in-game HUD does: logging off resets Eclipse.
bool InGame ()
{
    return game && ( game->IsRunning () || game->GameSpeed () == GAMESPEED_PAUSED )
        && game->GetWorld ()->GetPlayer () && game->GetInterface ()->GetLocalInterface ();
}

std::vector<const ZApp *> VisibleApps ()
{
    std::vector<const ZApp *> out;
    for ( int i = 0; i < ZAppCount (); ++i ) {
        const ZApp *a = ZGetApp ( i );
        if ( a && ( !a->visible || a->visible () ) ) out.push_back ( a );
    }
    return out;
}

bool AppRunning ( const ZApp &a )
{
    if ( a.running ) return a.running ();
    return a.screencode != 0 && InGame () && LI ()->InScreen () == a.screencode;
}

void OpenApp ( const ZApp &a )
{
    if ( a.open ) { a.open (); return; }
    if ( a.screencode == 0 ) { ZosComingSoon ( UT ( a.nameKey, a.name ) ); return; }
    LocalInterface *li = LI ();
    if ( li->InScreen () == a.screencode ) li->RunScreen ( SCREEN_NONE );
    else                                   li->RunScreen ( a.screencode );
}

void MouseIn ( Button *button, bool highlighted, int &mx, int &my )
{
    // Only react to the mouse while Eclipse says it is over this button (nothing in front).
    mx = -10000; my = -10000;
    if ( highlighted && button ) { mx = get_mouseX (); my = get_mouseY (); }
}

void Remove ( const char *name )
{
    char bname [64];
    UplinkStrncpy ( bname, name, sizeof ( bname ) );
    if ( EclGetButton ( bname ) ) EclRemoveButton ( bname );
}

// ---- dock ---------------------------------------------------------------------------------

int DockBottom () { return ScreenH () - ZOS_DOCK_LIFT; }

void DockDraw ( Button *button, bool highlighted, bool clicked )
{
    if ( !InGame () ) return;
    std::vector<const ZApp *> apps = VisibleApps ();
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    ZDockCompute ( g_dock, ScreenW (), DockBottom (), (int) apps.size (), mx, my, 1.0f );
    g_hover = g_dock.hover;

    ZDrawDockShelf ( g_dock.shelf );
    int baseline = g_dock.shelf.y + g_dock.shelf.h;
    for ( int i = 0; i < g_dock.count; ++i ) {
        const ZApp &a = *apps [i];
        ZDrawDockTile ( g_dock.tiles [i], a.accent, a.icon, i == g_hover, clicked && i == g_hover );
        if ( AppRunning ( a ) ) ZDrawRunningDot ( g_dock.tiles [i], baseline );
        if ( a.badge ) ZDrawBadge ( g_dock.tiles [i], a.badge () );
    }

    // the hovered app's name, above its tile (owner request: names on hover)
    if ( g_hover >= 0 && g_hover < g_dock.count ) {
        const char *name = UT ( apps [g_hover]->nameKey, apps [g_hover]->name );
        int tw = ZTextWidth ( name, HELVETICA_10 );
        ZDrawLabel ( ZDockLabelRect ( g_dock.tiles [g_hover], tw, 10, ScreenW () ), name );
    }
}

void DockClick ( Button *button )
{
    if ( !InGame () ) return;
    std::vector<const ZApp *> apps = VisibleApps ();
    ZDockLayout l;
    ZDockCompute ( l, ScreenW (), DockBottom (), (int) apps.size (), get_mouseX (), get_mouseY (), 1.0f );
    if ( l.hover >= 0 && l.hover < (int) apps.size () ) OpenApp ( *apps [l.hover] );
}

void DockUpdate ()
{
    std::vector<const ZApp *> apps = VisibleApps ();
    ZDockLayout l;
    ZDockCompute ( l, ScreenW (), DockBottom (), (int) apps.size (), get_mouseX (), get_mouseY (), 1.0f );

    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_DOCK, sizeof ( bname ) );
    Button *b = EclGetButton ( bname );
    if ( !b ) {
        EclRegisterButton ( l.zone.x, l.zone.y, l.zone.w, l.zone.h, "", "", bname );
        EclRegisterButtonCallbacks ( bname, DockDraw, DockClick, button_click, button_highlight );
        b = EclGetButton ( bname );
    }
    if ( b && ( b->x != l.zone.x || b->y != l.zone.y || b->width != l.zone.w || b->height != l.zone.h ) ) {
        // the zone grows while tiles are magnified; keep the button covering it
        b->x = l.zone.x; b->y = l.zone.y; b->width = l.zone.w; b->height = l.zone.h;
        EclDirtyButton ( bname );
    }
}

// ---- menu bar -----------------------------------------------------------------------------
//
// Phase 1 preview: the bar sits in front of the classic date / speed / log-off controls and
// takes over their jobs (game speed in the status area, Log off in the ZephyrOS menu). It stops
// where the classic mini map begins; phase 1b moves the mini map into a widget.

enum StatusKind { ZOS_STATUS_TEXT, ZOS_STATUS_PILL, ZOS_STATUS_SPEED };

struct StatusItem
{
    int         kind;
    std::string text;
    int         font;
    RiRGB       colour;
    RiRGB       pillColour;
    bool        dot;                // a status dot before the text
    RiRGB       dotColour;
    int         width;
};

const int kPillPad = 8;
const int kDotW = 10;

int MenuBarWidth ()
{
    Button *map = EclGetButton ( (char *) "worldmap_smallmap" );
    int sw = ScreenW ();
    if ( map && map->x > 200 && map->x < sw ) return map->x - 4;
    return sw;
}

StatusItem TextItem ( const std::string &text, int font, RiRGB colour )
{
    StatusItem it;
    it.kind = ZOS_STATUS_TEXT; it.text = text; it.font = font; it.colour = colour;
    it.pillColour = colour; it.dot = false; it.dotColour = colour;
    it.width = ZTextWidth ( text.c_str (), font );
    return it;
}

std::vector<StatusItem> StatusItems ()
{
    std::vector<StatusItem> items;
    Player *player = game->GetWorld ()->GetPlayer ();

    // game speed (replaces the classic speed buttons while the shell is on)
    {
        StatusItem it = TextItem ( "", HELVETICA_10, RiPal ( RI_PAL_TEXT ) );
        it.kind = ZOS_STATUS_SPEED;
        it.width = ZSpeedControlWidth ();
        items.push_back ( it );
    }

    // connection
    if ( player->IsConnected () && player->GetRemoteHost () ) {
        StatusItem it = TextItem ( player->GetRemoteHost ()->ip, GCI_FONT_MONO, RiPal ( RI_PAL_TEXT ) );
        it.dot = true; it.dotColour = ZHex ( 0x2EE6A8 ); it.width += kDotW;
        items.push_back ( it );
    }
    else {
        StatusItem it = TextItem ( UT ( "reimagined.zephyr.menubar.offline", "Offline" ), HELVETICA_10, RiPal ( RI_PAL_DIM ) );
        it.dot = true; it.width += kDotW;
        items.push_back ( it );
    }

    // trace, only while one runs
    Connection *conn = player->GetConnection ();
    if ( conn && conn->TraceInProgress () ) {
        int size = conn->GetSize ();
        int pct = size > 1 ? conn->traceprogress * 100 / ( size - 1 ) : 0;
        if ( pct < 0 ) pct = 0;
        if ( pct > 100 ) pct = 100;
        char num [16];
        snprintf ( num, sizeof ( num ), "%d", pct );
        char text [64];
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.zephyr.menubar.trace", "TRACE {1}%" ), num );
        StatusItem it = TextItem ( text, HELVETICA_10, ZHex ( 0xFFFFFF ) );
        it.kind = ZOS_STATUS_PILL; it.pillColour = ZHex ( 0xE5484D );
        it.width += 2 * kPillPad;
        items.push_back ( it );
    }

    // balance
    char money [32];
    ZFormatMoney ( player->GetBalance (), money, sizeof ( money ) );
    items.push_back ( TextItem ( money, GCI_FONT_MONO, RiPal ( RI_PAL_TEXT ) ) );

    // clock (game time)
    Date &d = game->GetWorld ()->date;
    char clock [16];
    ZFormatClock ( d.GetHour (), d.GetMinute (), clock, sizeof ( clock ) );
    items.push_back ( TextItem ( clock, HELVETICA_10, RiPal ( RI_PAL_TEXT ) ) );

    return items;
}

// Lays the status items out from the right end of the bar; returns their left edges.
std::vector<int> StatusLayout ( const std::vector<StatusItem> &items, int barW )
{
    int n = (int) items.size ();
    std::vector<int> widths ( n ), xs ( n );
    for ( int i = 0; i < n; ++i ) widths [i] = items [i].width;
    if ( n ) ZMenuBarPackRight ( barW, &widths [0], n, &xs [0] );
    return xs;
}

ZRect SpeedRect ( int x ) { return ZRectMake ( x, 3, ZSpeedControlWidth (), ZOS_MENUBAR_H - 6 ); }

const char *FocusedAppName ()
{
    int screen = LI ()->InScreen ();
    for ( int i = 0; i < ZAppCount (); ++i ) {
        const ZApp *a = ZGetApp ( i );
        if ( a && ( ( a->screencode != 0 && a->screencode == screen ) || ( a->running && a->running () ) ) )
            return UT ( a->nameKey, a->name );
    }
    return UT ( "reimagined.zephyr.menubar.desktop", "Desktop" );
}

ZRect LogoRect () { return ZRectMake ( ZOS_MENU_LEFT - 4, 0, 22 + ZTextWidth ( "ZephyrOS", HELVETICA_10 ) + 12, ZOS_MENUBAR_H ); }

void MenuBarDraw ( Button *button, bool highlighted, bool clicked )
{
    if ( !InGame () ) return;
    int barW = button->width;
    int mx, my;
    MouseIn ( button, highlighted, mx, my );

    ZDrawMenuBar ( barW );

    // left: the mark, the name, the focused app
    ZRect logo = LogoRect ();
    bool logoHover = ZRectContains ( logo, mx, my ) || ZosMenuIsOpen ();
    if ( logoHover ) ZFillRound ( ZRectMake ( logo.x, 2, logo.w, ZOS_MENUBAR_H - 4 ), 5, ZHex ( 0xFFFFFF ), 0.10f, ZHex ( 0xFFFFFF ), 0.08f );
    ZDrawLogo ( ZOS_MENU_LEFT, 3, 16, logoHover );
    ZText ( ZOS_MENU_LEFT + 22, 15, "ZephyrOS", HELVETICA_10, RiPal ( RI_PAL_TEXT ), 1.0f );
    int leftEnd = logo.x + logo.w + 8;

    // right: status items packed from the end of the bar
    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, barW );
    int rightStart = items.empty () ? barW : xs [0];

    const char *focused = FocusedAppName ();
    if ( leftEnd + ZTextWidth ( focused, HELVETICA_10 ) + 16 < rightStart )
        ZText ( leftEnd, 15, focused, HELVETICA_10, RiPal ( RI_PAL_DIM ), 1.0f );

    for ( size_t i = 0; i < items.size (); ++i ) {
        const StatusItem &it = items [i];
        int x = xs [i];
        if ( x < leftEnd ) continue;                    // narrow screens: drop what does not fit
        if ( it.kind == ZOS_STATUS_SPEED ) {
            ZRect r = SpeedRect ( x );
            ZDrawSpeedControl ( r, game->GameSpeed (), ZSpeedSegmentAt ( r, mx, my ) );
            continue;
        }
        if ( it.kind == ZOS_STATUS_PILL ) {
            ZDrawPill ( ZRectMake ( x, 3, it.width, ZOS_MENUBAR_H - 6 ), it.pillColour, 0.95f );
            x += kPillPad;
        }
        if ( it.dot ) {
            ZDisc ( x + 3.0f, ZOS_MENUBAR_H * 0.5f, 3.0f, it.dotColour, 1.0f );
            x += kDotW;
        }
        ZText ( x, 15, it.text.c_str (), it.font, it.colour, 1.0f );
    }
}

void MenuBarClick ( Button *button )
{
    int mx = get_mouseX (), my = get_mouseY ();
    if ( ZRectContains ( LogoRect (), mx, my ) ) { ZosMenuToggle (); return; }

    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, button->width );
    for ( size_t i = 0; i < items.size (); ++i ) {
        if ( items [i].kind != ZOS_STATUS_SPEED ) continue;
        int seg = ZSpeedSegmentAt ( SpeedRect ( xs [i] ), mx, my );
        if ( seg >= 0 ) {
            game->SetGameSpeed ( seg );
            for ( int k = 0; k < 4; ++k ) {
                char bname [32];
                UplinkSnprintf ( bname, sizeof ( bname ), "hud_speed %d", k );
                EclDirtyButton ( bname );
            }
        }
    }
}

void MenuBarUpdate ()
{
    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_MENUBAR, sizeof ( bname ) );
    Button *b = EclGetButton ( bname );
    int w = MenuBarWidth ();
    if ( !b ) {
        EclRegisterButton ( 0, 0, w, ZOS_MENUBAR_H, "", "", bname );
        EclRegisterButtonCallbacks ( bname, MenuBarDraw, MenuBarClick, button_click, button_highlight );
        // in front of the classic top-left controls it replaces; screens opened later still draw over it
        EclButtonBringToFront ( bname );
    }
    else if ( b->width != w ) {
        b->width = w;
        EclDirtyButton ( bname );
    }
}

// ---- the ZephyrOS menu (under the mark) ---------------------------------------------------

const int kMenuW = 170;
const int kMenuRows = 2;

const char *MenuRow ( int i )
{
    return i == 0 ? UT ( "reimagined.zephyr.menu.about", "About ZephyrOS" )
                  : UT ( "reimagined.zephyr.menu.logoff", "Log off" );
}

ZRect MenuRect () { return ZMenuRect ( ZOS_MENU_LEFT - 4, kMenuW, kMenuRows ); }

void MenuDraw ( Button *button, bool highlighted, bool clicked )
{
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    const char *rows [kMenuRows] = { MenuRow ( 0 ), MenuRow ( 1 ) };
    ZRect r = MenuRect ();
    ZDrawMenu ( r, rows, kMenuRows, ZMenuRowAt ( r, kMenuRows, mx, my ) );
}

void MenuClick ( Button * )
{
    int row = ZMenuRowAt ( MenuRect (), kMenuRows, get_mouseX (), get_mouseY () );
    if ( row < 0 ) return;
    Remove ( ZOS_BUTTON_MENU );
    if ( row == 0 ) ZosAboutToggle ();
    else {
        // the classic log-off button still exists under the bar: run its own action
        Button *logoff = EclGetButton ( (char *) "hud_mainmenu" );
        if ( logoff ) logoff->MouseUp ();
    }
}

// The menu closes when the mouse wanders well away from it and the mark.
void MenuAutoClose ()
{
    if ( !ZosMenuIsOpen () ) return;
    ZRect r = MenuRect (), logo = LogoRect ();
    int x0 = ( r.x < logo.x ? r.x : logo.x ) - 40, y0 = -1;
    int x1 = ( r.x + r.w > logo.x + logo.w ? r.x + r.w : logo.x + logo.w ) + 40, y1 = r.y + r.h + 40;
    int mx = get_mouseX (), my = get_mouseY ();
    if ( mx < x0 || mx > x1 || my < y0 || my > y1 ) Remove ( ZOS_BUTTON_MENU );
}

// ---- About window (first user of the window chrome) ---------------------------------------

const int kAboutW = 400, kAboutH = 214;

void AboutDraw ( Button *button, bool highlighted, bool clicked )
{
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    ZDrawWindowChrome ( c, UT ( "reimagined.zephyr.about.title", "About ZephyrOS" ), ZOS_ACCENT, true, ZChromeHit ( c, mx, my ) );

    int x = c.body.x + 20, y = c.body.y + 18;
    ZDrawLogo ( x, y, 52, false );
    int tx = x + 70;
    ZText ( tx, y + 22, "ZephyrOS", GCI_FONT_DISPLAY, RiPal ( RI_PAL_TEXT ), 1.0f );
    ZText ( tx, y + 42, UT ( "reimagined.zephyr.about.version", "Phase 1 preview" ), HELVETICA_10, ZHex ( ZOS_ACCENT ), 1.0f );

    const char *lines [] = {
        UT ( "reimagined.zephyr.about.line1", "Hover a dock tile to see its name; click to open it." ),
        UT ( "reimagined.zephyr.about.line2", "Each app keeps its own accent colour." ),
        UT ( "reimagined.zephyr.about.line3", "Rebuilt apps arrive in this order: Monitor, Network," ),
        UT ( "reimagined.zephyr.about.line4", "Connection, Tools, then Mail, Missions and the rest." ),
    };
    for ( int i = 0; i < 4; ++i )
        ZText ( x, y + 80 + 16 * i, lines [i], HELVETICA_10, RiPal ( RI_PAL_DIM ), 1.0f );
}

void AboutClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = ZChromeHit ( c, get_mouseX (), get_mouseY () );
    if ( hit == ZOS_HIT_CLOSE ) Remove ( ZOS_BUTTON_ABOUT );
}

void RemoveAll ()
{
    Remove ( ZOS_BUTTON_MENUBAR );
    Remove ( ZOS_BUTTON_DOCK );
    Remove ( ZOS_BUTTON_ABOUT );
    Remove ( ZOS_BUTTON_MENU );
    g_hover = -1;
}

// Runs every frame while the HUD is visible (reimagined/core/hooks.h).
void ZosHudUpdate ()
{
    if ( !InGame () ) return;
    if ( !ZosEnabled () ) {
        RemoveAll ();
        return;
    }
    MenuBarUpdate ();
    MenuAutoClose ();
    DockUpdate ();
}

RI_REGISTER_HUD_UPDATE ( ZosHudUpdate );

// Ops menu entry: turn the preview on or off.
void ToggleClick ( Button * )
{
    bool on = !ZosEnabled ();
    ZosSetEnabled ( on );
    create_msgbox ( (char *) "ZephyrOS",
                    (char *) ( on ? UT ( "reimagined.zephyr.toggle.on", "ZephyrOS preview is on: a dock at the bottom and a menu bar at the top. Hover a tile to see its name." )
                                  : UT ( "reimagined.zephyr.toggle.off", "ZephyrOS preview is off." ) ) );
}

const RiHudButton kToggle = {
    "ri_zos_toggle", "ZephyrOS", "Turn the ZephyrOS desktop preview (dock and menu bar) on or off",
    NULL, NULL, NULL,
    0, ToggleClick, NULL, 86
};
RI_REGISTER_HUD_BUTTON ( kToggle );

} // namespace

bool ZosEnabled ()
{
    if ( !app || !app->GetOptions () ) return false;
    Option *o = app->GetOptions ()->GetOption ( (char *) ZOS_OPTION );
    return o && o->value != 0;
}

void ZosSetEnabled ( bool on )
{
    if ( !app || !app->GetOptions () ) return;
    app->GetOptions ()->SetOptionValue ( (char *) ZOS_OPTION, on ? 1 : 0,
        (char *) "ZephyrOS desktop shell preview: dock and menu bar (work in progress)", true, false );
}

int ZosDockHover () { return g_hover; }

bool ZosOpenApp ( const char *id )
{
    const ZApp *a = ZFindApp ( id );
    if ( !a || ( a->visible && !a->visible () ) || !InGame () ) return false;
    OpenApp ( *a );
    return true;
}

void ZosComingSoon ( const char *appName )
{
    char msg [256];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.zephyr.comingsoon", "{1} arrives in a later ZephyrOS update." ), appName );
    create_msgbox ( (char *) "ZephyrOS", msg );
}

ZRect ZosSpeedControlRect ()
{
    if ( !InGame () ) return ZRectMake ( 0, 0, 0, 0 );
    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, MenuBarWidth () );
    for ( size_t i = 0; i < items.size (); ++i )
        if ( items [i].kind == ZOS_STATUS_SPEED ) return SpeedRect ( xs [i] );
    return ZRectMake ( 0, 0, 0, 0 );
}

bool ZosMenuIsOpen ()
{
    return EclGetButton ( (char *) ZOS_BUTTON_MENU ) != NULL;
}

void ZosMenuToggle ()
{
    if ( ZosMenuIsOpen () ) { Remove ( ZOS_BUTTON_MENU ); return; }
    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_MENU, sizeof ( bname ) );
    ZRect r = MenuRect ();
    EclRegisterButton ( r.x, r.y, r.w, r.h, "", "", bname );
    EclRegisterButtonCallbacks ( bname, MenuDraw, MenuClick, button_click, button_highlight );
    EclButtonBringToFront ( bname );
}

bool ZosAboutIsOpen ()
{
    return EclGetButton ( (char *) ZOS_BUTTON_ABOUT ) != NULL;
}

void ZosAboutToggle ()
{
    if ( ZosAboutIsOpen () ) { Remove ( ZOS_BUTTON_ABOUT ); return; }
    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_ABOUT, sizeof ( bname ) );
    int x = ( ScreenW () - kAboutW ) / 2, y = ( ScreenH () - kAboutH ) / 2 - 40;
    EclRegisterButton ( x, y, kAboutW, kAboutH, "", "", bname );
    EclRegisterButtonCallbacks ( bname, AboutDraw, AboutClick, button_click, button_highlight );
    EclButtonBringToFront ( bname );
}
