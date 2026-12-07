// ReImagined (ZephyrOS, phase 1b): the ZephyrOS desktop shell at runtime. See zshell.h.

#include "stdafx.h"
#include <chrono>
#include <math.h>

#include <GL/gl.h>

#include <stdio.h>
#include <string.h>

#include <map>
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
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/core/hooks.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/localization/localization.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"

#include "mmgr.h"

#define ZOS_OPTION          "zephyr_shell"
#define ZOS_MENU_LEFT       10          // the ZephyrOS mark, at the left end of the menu bar
#define ZOS_TITLE_PAD       9           // space either side of a menu bar title
#define ZOS_ACCENT          0x2EE6A8    // ZephyrOS's own accent (About window, mark)
#define ZOS_MENU_CHARS      52          // longest menu row (bytes) before it is shortened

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

Button *Find ( const char *name )
{
    char bname [64];
    UplinkStrncpy ( bname, name, sizeof ( bname ) );
    return EclGetButton ( bname );
}

// ---- the classic HUD, hidden while the shell is on --------------------------------------
//
// The classic toolbar, the top-left date / location bar, the mini map and the toolbar's
// feature buttons are hidden, not removed: HUDInterface::Update and the tutorial still look
// them up every frame, and Log off still runs the classic button's own action. A hidden
// button draws nothing and has no size, so the mouse never finds it. Turning the shell off
// gives every hidden button its drawing and size back.

typedef void (*DrawFn) ( Button *, bool, bool );

// Button::draw is protected and Eclipse has no getter; a pointer to member formed in a derived
// class reads it without touching the hot lib/eclipse files.
struct ButtonPeek : public Button
{
    static DrawFn GetDraw ( Button *b ) { return b->*( &ButtonPeek::draw ); }
};

struct HiddenButton
{
    DrawFn draw;
    int    width, height;
};

std::map<std::string, HiddenButton> g_hidden;

void NoDraw ( Button *, bool, bool ) {}

bool StartsWith ( const char *s, const char *prefix ) { return strncmp ( s, prefix, strlen ( prefix ) ) == 0; }

bool IsClassicHudButton ( const char *name, bool smallMap )
{
    static const char *const kExact [] = {
        "hud_software", "hud_hardware", "hud_memory", "hud_status", "hud_finance", "hud_sendmail",
        "hud_mainmenu", "hud_topleftclick", "hud_date", "hud_location", "hud_mailmore",
        "hud_analyser", "hud_ircclient", "hud_lanview", NULL
    };
    for ( int i = 0; kExact [i]; ++i ) if ( strcmp ( name, kExact [i] ) == 0 ) return true;
    // the mini map; "worldmap_connect" is also the large map's Connect button, so only while small
    if ( smallMap && ( strcmp ( name, "worldmap_smallmap" ) == 0 || strcmp ( name, "worldmap_connect" ) == 0
                       || strcmp ( name, "worldmap_toprightclick" ) == 0 ) ) return true;
    if ( StartsWith ( name, "hud_message " ) || StartsWith ( name, "hud_mission " ) || StartsWith ( name, "hud_speed " ) )
        return true;
    if ( StartsWith ( name, "ri_ops_" ) ) return true;              // the Ops menu and its rows
    return RiFindHudButton ( name ) != NULL;                        // the toolbar's feature buttons (now under Utilities)
}

void HideClassicHud ()
{
    bool smallMap = Find ( "worldmap_smallmap" ) != NULL;
    int n = EclGetNumButtons ();
    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name || !IsClassicHudButton ( b->name, smallMap ) ) continue;
        if ( ButtonPeek::GetDraw ( b ) == NoDraw && b->width == 0 && b->height == 0 ) continue;
        std::map<std::string, HiddenButton>::iterator it = g_hidden.find ( b->name );
        if ( it == g_hidden.end () ) {
            HiddenButton h = { NULL, 0, 0 };
            it = g_hidden.insert ( std::make_pair ( std::string ( b->name ), h ) ).first;
        }
        EclDirtyButton ( b->name );
        DrawFn draw = ButtonPeek::GetDraw ( b );
        if ( draw != NoDraw ) { it->second.draw = draw; b->RegisterDrawFunction ( NoDraw ); }
        if ( b->width != 0 || b->height != 0 ) {
            it->second.width = b->width; it->second.height = b->height;
            b->width = 0; b->height = 0;
        }
    }
}

void RestoreClassicHud ()
{
    int n = EclGetNumButtons ();
    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        std::map<std::string, HiddenButton>::iterator it = g_hidden.find ( b->name );
        if ( it == g_hidden.end () ) continue;
        if ( ButtonPeek::GetDraw ( b ) == NoDraw ) b->RegisterDrawFunction ( it->second.draw );
        if ( b->width == 0 && b->height == 0 ) { b->width = it->second.width; b->height = it->second.height; }
        EclDirtyButton ( b->name );
    }
    g_hidden.clear ();
}

void BringToFront ( const char *name )
{
    char bname [64];
    UplinkStrncpy ( bname, name, sizeof ( bname ) );
    if ( EclGetButton ( bname ) ) EclButtonBringToFront ( bname );
}

bool IsShellOrMeter ( const char *name )
{
    return StartsWith ( name, "ri_zos_" ) || StartsWith ( name, "svb_" );
}

// A CPU meter button in the menu bar's strip (never the click mask, which must stay behind).
bool IsMeterTopRow ( Button *b )
{
    return StartsWith ( b->name, "svb_" ) && strcmp ( b->name, "svb_mask" ) != 0 && b->y < ZOS_MENUBAR_H;
}

// True when a button other than the shell's own (and the CPU meter) is in front of `name` and
// overlaps r.
bool Covered ( const char *name, const ZRect &r )
{
    int n = EclGetNumButtons ();
    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        if ( strcmp ( b->name, name ) == 0 ) return false;
        if ( IsShellOrMeter ( b->name ) || b->width <= 0 || b->height <= 0 ) continue;
        if ( b->x < r.x + r.w && b->x + b->width > r.x && b->y < r.y + r.h && b->y + b->height > r.y ) return true;
    }
    return false;
}

// The menu bar and the dock are the desktop's own chrome: they stay in front of screens that
// open later and reach into them (remote screen titles and text), so they always answer the
// mouse. The classic CPU meter (top centre) stays in front of the bar, which keeps its status
// items clear of it; the open menu and About stay in front of everything. Only reorders when
// something else covers the bar or the dock.
void KeepChromeInFront ()
{
    bool moved = false;
    Button *dock = Find ( ZOS_BUTTON_DOCK );
    if ( dock ) {
        // the zone grows upwards while the dock magnifies: keep that space clear too
        int lift = ZOS_DOCK_TILE_MAX - ZOS_DOCK_TILE;
        ZRect r = ZRectMake ( dock->x, dock->y - lift, dock->width, dock->height + lift );
        if ( Covered ( ZOS_BUTTON_DOCK, r ) ) { BringToFront ( ZOS_BUTTON_DOCK ); moved = true; }
    }
    bool barMoved = Covered ( ZOS_BUTTON_MENUBAR, ZRectMake ( 0, 0, ScreenW (), ZOS_MENUBAR_H ) );
    if ( barMoved ) BringToFront ( ZOS_BUTTON_MENUBAR );
    // the CPU meter's top rows stay in front of the bar (the bar comes to the front when it is
    // created, and again whenever something covered it)
    bool meterBehind = false, seenBar = false;
    int n = EclGetNumButtons ();
    for ( int i = 0; i < n && !meterBehind; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        if ( strcmp ( b->name, ZOS_BUTTON_MENUBAR ) == 0 ) seenBar = true;
        else if ( seenBar && IsMeterTopRow ( b ) ) meterBehind = true;
    }
    if ( meterBehind ) {
        for ( int i = 0; i < n; ++i ) {
            Button *b = EclGetButtonAtIndex ( i );
            if ( b && b->name && IsMeterTopRow ( b ) ) EclButtonBringToFront ( b->name );
        }
    }
    if ( barMoved || meterBehind ) moved = true;
    if ( moved ) {
        BringToFront ( ZOS_BUTTON_CONNECTION );
        BringToFront ( ZOS_BUTTON_ABOUT );
        BringToFront ( ZOS_BUTTON_MENU );
    }
}

bool CpuMeterSpan ( int &left, int &right )
{
    Button *t = Find ( "svb_titlebar" );
    if ( !t ) return false;
    left = t->x - 14;                   // the < > priority arrows and the pin sit either side
    right = t->x + t->width + 26;
    return true;
}

// ---- pop-up menus (menu bar titles and dock tiles) ----------------------------------------

struct Popup
{
    std::vector<ZMenuEntry> rows;
    ZRect                   rect;
    ZRect                   anchor;     // the title or tile it belongs to
    std::string             owner;      // "title:<i>" or "app:<id>"
};

Popup g_popup;

void PopupClose ()
{
    Remove ( ZOS_BUTTON_MENU );
    g_popup.rows.clear ();
    g_popup.owner.clear ();
}

void PopupDraw ( Button *button, bool highlighted, bool clicked )
{
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    int n = (int) g_popup.rows.size ();
    if ( n == 0 ) return;
    const char *labels [ZOS_MENU_MAX_ROWS];
    bool enabled [ZOS_MENU_MAX_ROWS];
    for ( int i = 0; i < n && i < ZOS_MENU_MAX_ROWS; ++i ) {
        labels [i] = g_popup.rows [i].label.c_str ();
        enabled [i] = g_popup.rows [i].run != NULL;
    }
    ZDrawMenu ( g_popup.rect, labels, enabled, n, ZMenuRowAt ( g_popup.rect, n, mx, my ) );
}

void PopupClick ( Button * )
{
    int n = (int) g_popup.rows.size ();
    int row = ZMenuRowAt ( g_popup.rect, n, get_mouseX (), get_mouseY () );
    if ( row < 0 || row >= n || !g_popup.rows [row].run ) return;
    ZMenuEntry e = g_popup.rows [row];
    PopupClose ();
    e.run ( e.arg );
}

// above: a dock menu, opening upwards from the tile (aboveY: the top of the shelf).
void PopupOpen ( const std::string &owner, std::vector<ZMenuEntry> rows, const ZRect &anchor, bool above, int aboveY )
{
    PopupClose ();
    if ( rows.empty () ) return;

    if ( (int) rows.size () > ZOS_MENU_MAX_ROWS ) {
        int extra = (int) rows.size () - ( ZOS_MENU_MAX_ROWS - 1 );
        rows.resize ( ZOS_MENU_MAX_ROWS - 1 );
        char num [16], text [64];
        snprintf ( num, sizeof ( num ), "%d", extra );
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.zephyr.menu.more", "{1} more..." ), num );
        rows.push_back ( ZMenuItem ( text, NULL ) );
    }

    int widest = 0;
    for ( size_t i = 0; i < rows.size (); ++i ) {
        char shortText [128];
        ZEllipsize ( rows [i].label.c_str (), ZOS_MENU_CHARS, shortText, sizeof ( shortText ) );
        rows [i].label = shortText;
        int w = ZTextWidth ( shortText, HELVETICA_10 );
        if ( w > widest ) widest = w;
    }

    int n = (int) rows.size (), w = ZMenuWidth ( widest ), sw = ScreenW ();
    ZRect r;
    if ( above ) r = ZPopupAbove ( anchor, aboveY, w, n, sw );
    else {
        r = ZMenuRect ( anchor.x, w, n );
        if ( r.x + r.w > sw - 4 ) r.x = sw - 4 - r.w;
        if ( r.x < 4 ) r.x = 4;
    }

    g_popup.rows = rows;
    g_popup.rect = r;
    g_popup.anchor = anchor;
    g_popup.owner = owner;

    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_MENU, sizeof ( bname ) );
    EclRegisterButton ( r.x, r.y, r.w, r.h, "", "", bname );
    EclRegisterButtonCallbacks ( bname, PopupDraw, PopupClick, button_click, button_highlight );
    EclButtonBringToFront ( bname );
}

void PopupToggle ( const std::string &owner, const std::vector<ZMenuEntry> &rows, const ZRect &anchor, bool above, int aboveY )
{
    if ( ZosMenuIsOpen () && g_popup.owner == owner ) { PopupClose (); return; }
    PopupOpen ( owner, rows, anchor, above, aboveY );
}

// A menu closes when the mouse wanders well away from it and what opened it.
void PopupAutoClose ()
{
    if ( !ZosMenuIsOpen () ) return;
    const ZRect &a = g_popup.rect, &b = g_popup.anchor;
    int x0 = ( a.x < b.x ? a.x : b.x ) - 40, y0 = ( a.y < b.y ? a.y : b.y ) - 40;
    int x1 = ( a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w ) + 40;
    int y1 = ( a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h ) + 40;
    int mx = get_mouseX (), my = get_mouseY ();
    if ( mx < x0 || mx > x1 || my < y0 || my > y1 ) PopupClose ();
}

// ---- dock ---------------------------------------------------------------------------------

int DockBottom () { return ScreenH (); }        // phase 1b: the classic toolbar is gone; the dock sits at the bottom

void DockDraw ( Button *button, bool highlighted, bool clicked )
{
    if ( !InGame () ) return;
    std::vector<const ZApp *> apps = VisibleApps ();
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    ZDockCompute ( g_dock, ScreenW (), DockBottom (), (int) apps.size (), mx, my, 1.0f );
    g_hover = g_dock.hover;
    // ReImagined: ease the magnification in and out (owner: icons must shrink back smoothly)
    {
        static std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now ();
        static float mag = 0.0f;
        static int lastMx = 0, lastMy = 0;
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now ();
        float dt = std::chrono::duration<float> ( now - last ).count ();
        last = now;
        if ( dt > 0.1f ) dt = 0.1f;
        bool active = g_dock.zone.w > 0 && ZRectContains ( g_dock.zone, mx, my ) && g_dock.hover >= 0;
        if ( active ) { lastMx = mx; lastMy = my; }
        float target = active ? 1.0f : 0.0f;
        float tau = active ? 0.04f : 0.07f;
        mag += ( target - mag ) * ( 1.0f - expf ( -dt / tau ) );
        if ( mag < 0.01f ) mag = 0.0f;
        if ( !active && mag > 0.0f )
            ZDockCompute ( g_dock, ScreenW (), DockBottom (), (int) apps.size (), lastMx, lastMy, mag );
        else if ( active && mag < 1.0f )
            ZDockCompute ( g_dock, ScreenW (), DockBottom (), (int) apps.size (), mx, my, mag );
        g_hover = active ? g_dock.hover : -1;
    }

    ZDrawDockShelf ( g_dock.shelf );
    int baseline = g_dock.shelf.y + g_dock.shelf.h;
    for ( int i = 0; i < g_dock.count; ++i ) {
        const ZApp &a = *apps [i];
        ZDrawDockTile ( g_dock.tiles [i], a.id, a.accent, a.icon, i == g_hover, clicked && i == g_hover );
        if ( AppRunning ( a ) ) ZDrawRunningDot ( g_dock.tiles [i], baseline );
        if ( a.badge ) ZDrawBadge ( g_dock.tiles [i], a.badge () );
    }

    // the hovered app's name, above its tile (owner request: names on hover); a menu replaces it
    if ( g_hover >= 0 && g_hover < g_dock.count && !ZosMenuIsOpen () ) {
        const char *name = UT ( apps [g_hover]->nameKey, apps [g_hover]->name );
        int tw = ZTextWidth ( name, HELVETICA_10 );
        ZDrawLabel ( ZDockLabelRect ( g_dock.tiles [g_hover], tw, 10, ScreenW () ), name );
    }
}

void DockClick ( Button * )
{
    if ( !InGame () ) return;
    std::vector<const ZApp *> apps = VisibleApps ();
    ZDockLayout l;
    ZDockCompute ( l, ScreenW (), DockBottom (), (int) apps.size (), get_mouseX (), get_mouseY (), 1.0f );
    if ( l.hover < 0 || l.hover >= (int) apps.size () ) return;
    const ZApp &a = *apps [l.hover];

    if ( a.menu ) {
        std::vector<ZMenuEntry> rows;
        a.menu ( rows );
        if ( !rows.empty () ) {
            const ZRect &tile = l.tiles [l.hover];
            int aboveY = l.shelf.y < tile.y ? l.shelf.y : tile.y;
            PopupToggle ( std::string ( "app:" ) + a.id, rows, tile, true, aboveY );
            return;
        }
    }
    PopupClose ();
    OpenApp ( a );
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

// ---- menus --------------------------------------------------------------------------------

void RunAbout   ( int ) { ZosAboutToggle (); }
void RunHud     ( int index ) { const RiHudButton *b = RiGetHudButton ( index ); if ( b ) RiHudActivate ( b->name ); }
void RunSave    ( int ) { RiHudActivate ( "ri_a3_save_hud" ); }
void RunLogOff  ( int )
{
    // the classic log-off button still exists, hidden: run its own action
    Button *logoff = Find ( "hud_mainmenu" );
    if ( logoff ) logoff->MouseUp ();
}
void RunClassic ( int )
{
    ZosSetEnabled ( false );
    create_msgbox ( (char *) "ZephyrOS", (char *) UT ( "reimagined.zephyr.classic.on",
                    "The classic HUD is back. Turn ZephyrOS on again from the toolbar's Ops menu." ) );
}

bool HudButtonVisible ( const RiHudButton &b ) { return !b.visible || b.visible (); }

void MarkMenu ( std::vector<ZMenuEntry> &rows )
{
    rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.menu.about", "About ZephyrOS" ), RunAbout ) );
    const RiHudButton *save = RiFindHudButton ( "ri_a3_save_hud" );
    if ( save && HudButtonVisible ( *save ) )
        rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.menu.save", "Save game..." ), RunSave ) );
    rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.menu.classic", "Use the classic HUD" ), RunClassic ) );
    rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.menu.logoff", "Log off" ), RunLogOff ) );
}

// Every feature that used to have a toolbar or Ops menu button.
void UtilitiesMenu ( std::vector<ZMenuEntry> &rows )
{
    for ( int i = 0; i < RiHudButtonCount (); ++i ) {
        const RiHudButton *b = RiGetHudButton ( i );
        if ( !b || !HudButtonVisible ( *b ) ) continue;
        if ( strcmp ( b->name, "ri_a3_save_hud" ) == 0 || strcmp ( b->name, "ri_zos_toggle" ) == 0 ) continue;
        const char *caption = b->caption ? b->caption : "";
        const char *tooltip = b->tooltip ? b->tooltip : "";
        std::string label = caption;
        if ( strlen ( caption ) <= 3 && *tooltip ) {
            // short captions ("Def", "CPU", "1x") say little in a menu: use the tooltip's title
            // ("Gateway Monitor: threats, ..."), keeping a caption that shows a state ("1x")
            const char *colon = strchr ( tooltip, ':' );
            label = colon ? std::string ( tooltip, colon - tooltip ) : std::string ( tooltip );
            if ( *caption >= '0' && *caption <= '9' ) label += std::string ( "  (" ) + caption + ")";
        }
        if ( label.empty () ) continue;
        rows.push_back ( ZMenuItem ( label, RunHud, i ) );
    }
    if ( rows.empty () )
        rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.menu.noutilities", "No utilities yet" ), NULL ) );
}

// ---- menu bar -----------------------------------------------------------------------------
//
// Left: the ZephyrOS mark and its menu, the Utilities menu, the focused app. Right: connection,
// trace, balance, game speed and the date and time. The bar replaces the classic top-left
// date / location bar and the mini map (the Network app opens the full map).

struct MenuTitle
{
    bool  mark;                     // drawn with the ZephyrOS mark before the text
    void (*rows) ( std::vector<ZMenuEntry> &rows );
};

const MenuTitle kTitles [] = { { true, MarkMenu }, { false, UtilitiesMenu } };
const int kTitleCount = (int) ( sizeof ( kTitles ) / sizeof ( kTitles [0] ) );
const int kMarkW = 22;              // the mark and the space after it

const char *TitleText ( int i )
{
    return i == 0 ? "ZephyrOS" : UT ( "reimagined.zephyr.menubar.utilities", "Utilities" );
}

// Hit areas of the titles; returns the x after the last one.
int TitleRects ( ZRect *out )
{
    int widths [8], xs [8];
    for ( int i = 0; i < kTitleCount; ++i )
        widths [i] = ZTextWidth ( TitleText ( i ), HELVETICA_10 ) + ( kTitles [i].mark ? kMarkW : 0 );
    int end = ZMenuBarPackLeft ( ZOS_MENU_LEFT - 4, widths, kTitleCount, ZOS_TITLE_PAD, xs );
    for ( int i = 0; i < kTitleCount; ++i )
        out [i] = ZRectMake ( xs [i], 0, widths [i] + 2 * ZOS_TITLE_PAD, ZOS_MENUBAR_H );
    return end;
}

std::string TitleOwner ( int i )
{
    char owner [16];
    snprintf ( owner, sizeof ( owner ), "title:%d", i );
    return owner;
}

void OpenTitle ( int i )
{
    if ( i < 0 || i >= kTitleCount ) return;
    ZRect rects [8];
    TitleRects ( rects );
    std::vector<ZMenuEntry> rows;
    kTitles [i].rows ( rows );
    PopupToggle ( TitleOwner ( i ), rows, rects [i], false, 0 );
}

enum StatusKind { ZOS_STATUS_TEXT, ZOS_STATUS_PILL, ZOS_STATUS_SPEED, ZOS_STATUS_BUTTON };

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

int MenuBarWidth () { return ScreenW (); }

StatusItem TextItem ( const std::string &text, int font, RiRGB colour )
{
    StatusItem it;
    it.kind = ZOS_STATUS_TEXT; it.text = text; it.font = font; it.colour = colour;
    it.pillColour = colour; it.dot = false; it.dotColour = colour;
    it.width = ZTextWidth ( text.c_str (), font );
    return it;
}

// Left to right; when the bar is short the leftmost items give way first.
std::vector<StatusItem> StatusItems ()
{
    std::vector<StatusItem> items;
    Player *player = game->GetWorld ()->GetPlayer ();

    // connection (replaces the classic location line)
    if ( player->IsConnected () && player->GetRemoteHost () ) {
        StatusItem it = TextItem ( player->GetRemoteHost ()->ip, GCI_FONT_MONO, RiPal ( RI_PAL_TEXT ) );
        it.dot = true; it.dotColour = ZHex ( 0x2EE6A8 ); it.width += kDotW;
        items.push_back ( it );

        // ReImagined: one-click Disconnect while connected (Ctrl+D does the same)
        StatusItem btn = TextItem ( UT ( "reimagined.zephyr.menubar.disconnect", "Disconnect" ), HELVETICA_10, ZHex ( 0xFFFFFF ) );
        btn.kind = ZOS_STATUS_BUTTON; btn.pillColour = ZHex ( 0xE5484D );
        btn.width += 2 * kPillPad;
        items.push_back ( btn );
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

    // game speed (replaces the classic speed buttons)
    {
        StatusItem it = TextItem ( "", HELVETICA_10, RiPal ( RI_PAL_TEXT ) );
        it.kind = ZOS_STATUS_SPEED;
        it.width = ZSpeedControlWidth ();
        items.push_back ( it );
    }

    // date and game time (replaces the classic date line): "24 Mar  14:05"
    Date &d = game->GetWorld ()->date;
    char clock [16], day [8], month [8], when [48];
    ZFormatClock ( d.GetHour (), d.GetMinute (), clock, sizeof ( clock ) );
    snprintf ( day, sizeof ( day ), "%d", d.GetDay () );
    const char *monthName = Date::GetMonthName ( d.GetMonth () );
    snprintf ( month, sizeof ( month ), "%.3s", monthName ? monthName : "" );
    UtFormat ( when, sizeof ( when ), UT ( "reimagined.zephyr.menubar.datetime", "{1} {2}  {3}" ), day, month, clock );
    items.push_back ( TextItem ( when, HELVETICA_10, RiPal ( RI_PAL_TEXT ) ) );

    return items;
}

// Lays the status items out from the right end of the bar, clear of the CPU meter and the
// titles; returns their left edges (-1: not shown).
std::vector<int> StatusLayout ( const std::vector<StatusItem> &items, int barW )
{
    int n = (int) items.size ();
    std::vector<int> widths ( n ), xs ( n, -1 );
    for ( int i = 0; i < n; ++i ) widths [i] = items [i].width;
    ZRect rects [8];
    int leftLimit = TitleRects ( rects ) + 8;
    int avoidL = 0, avoidR = 0;
    CpuMeterSpan ( avoidL, avoidR );
    if ( n ) ZMenuBarPackRightAvoid ( barW, &widths [0], n, avoidL, avoidR, leftLimit, &xs [0] );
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

void MenuBarDraw ( Button *button, bool highlighted, bool clicked )
{
    if ( !InGame () ) return;
    int barW = button->width;
    int mx, my;
    MouseIn ( button, highlighted, mx, my );

    ZDrawMenuBar ( barW );

    // left: the titles
    ZRect rects [8];
    int leftEnd = TitleRects ( rects );
    for ( int i = 0; i < kTitleCount; ++i ) {
        bool lit = ZRectContains ( rects [i], mx, my ) || ( ZosMenuIsOpen () && g_popup.owner == TitleOwner ( i ) );
        if ( kTitles [i].mark ) {
            const ZRect &r = rects [i];
            if ( lit ) ZFillRound ( ZRectMake ( r.x, 2, r.w, ZOS_MENUBAR_H - 4 ), 5, ZHex ( 0xFFFFFF ), 0.12f, ZHex ( 0xFFFFFF ), 0.08f );
            ZDrawLogo ( r.x + ZOS_TITLE_PAD - 2, 3, 16, false );
            ZRect textRect = ZRectMake ( r.x + kMarkW, 0, r.w - kMarkW, ZOS_MENUBAR_H );
            ZDrawMenuTitle ( textRect, TitleText ( i ), true, false );
        }
        else ZDrawMenuTitle ( rects [i], TitleText ( i ), false, lit );
    }

    // right: status items packed from the end of the bar
    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, barW );
    int rightStart = barW;
    for ( size_t i = 0; i < xs.size (); ++i ) if ( xs [i] >= 0 && xs [i] < rightStart ) rightStart = xs [i];
    int cpuL, cpuR;
    if ( CpuMeterSpan ( cpuL, cpuR ) && cpuL > leftEnd && cpuL < rightStart ) rightStart = cpuL;

    // the focused app, dimmed, after the titles when there is room
    const char *focused = FocusedAppName ();
    if ( leftEnd + 8 + ZTextWidth ( focused, HELVETICA_10 ) + 16 < rightStart )
        ZText ( leftEnd + 8, 15, focused, HELVETICA_10, RiPal ( RI_PAL_DIM ), 1.0f );

    for ( size_t i = 0; i < items.size (); ++i ) {
        const StatusItem &it = items [i];
        int x = xs [i];
        if ( x < 0 ) continue;                          // narrow screens: what does not fit is dropped
        if ( it.kind == ZOS_STATUS_SPEED ) {
            ZRect r = SpeedRect ( x );
            ZDrawSpeedControl ( r, game->GameSpeed (), ZSpeedSegmentAt ( r, mx, my ) );
            continue;
        }
        if ( it.kind == ZOS_STATUS_BUTTON ) {
            ZRect br = ZRectMake ( x, 3, it.width, ZOS_MENUBAR_H - 6 );
            ZDrawPill ( br, it.pillColour, ZRectContains ( br, mx, my ) ? 1.0f : 0.78f );
            x += kPillPad;
        }
        else if ( it.kind == ZOS_STATUS_PILL ) {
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

void SetSpeed ( int seg )
{
    game->SetGameSpeed ( seg );
    for ( int k = 0; k < 4; ++k ) {
        char bname [32];
        UplinkSnprintf ( bname, sizeof ( bname ), "hud_speed %d", k );
        EclDirtyButton ( bname );
    }
}

void MenuBarClick ( Button *button )
{
    int mx = get_mouseX (), my = get_mouseY ();

    ZRect rects [8];
    TitleRects ( rects );
    for ( int i = 0; i < kTitleCount; ++i )
        if ( ZRectContains ( rects [i], mx, my ) ) { OpenTitle ( i ); return; }

    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, button->width );
    for ( size_t i = 0; i < items.size (); ++i ) {
        if ( items [i].kind == ZOS_STATUS_BUTTON && xs [i] >= 0 && ZRectContains ( ZRectMake ( xs [i], 3, items [i].width, ZOS_MENUBAR_H - 6 ), mx, my ) ) { ZosDisconnect (); return; }
        if ( items [i].kind != ZOS_STATUS_SPEED || xs [i] < 0 ) continue;
        int seg = ZSpeedSegmentAt ( SpeedRect ( xs [i] ), mx, my );
        if ( seg >= 0 ) SetSpeed ( seg );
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
        // in front of the HUD; screens opened later still draw over it
        EclButtonBringToFront ( bname );
    }
    else if ( b->width != w ) {
        b->width = w;
        EclDirtyButton ( bname );
    }
}

// ---- About window (first user of the window chrome) ---------------------------------------

const int kAboutW = 420, kAboutH = 230;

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
    ZText ( tx, y + 42, UT ( "reimagined.zephyr.about.version", "Phase 1b preview" ), HELVETICA_10, ZHex ( ZOS_ACCENT ), 1.0f );

    const char *lines [] = {
        UT ( "reimagined.zephyr.about.line1", "Hover a dock tile to see its name; click it to open the app" ),
        UT ( "reimagined.zephyr.about.line2", "or its menu. Every toolbar feature lives under Utilities." ),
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

// ---- Connection window (dock tile without the analyser upgrade) ----------------------------
// ReImagined: status, the bounce route, trace progress and a Disconnect button.

const int kConnW = 250, kConnH = 300;

ZRect ConnDisconnectRect ( const ZRect &body )
{
    return ZRectMake ( body.x + 20, body.y + body.h - 44, 130, 28 );
}

void ConnectionDraw ( Button *button, bool highlighted, bool clicked )
{
    int mx, my;
    MouseIn ( button, highlighted, mx, my );
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    ZDrawWindowChrome ( c, UT ( "reimagined.zephyr.conn.title", "Connection" ), 0x14B8A6, true, ZChromeHit ( c, mx, my ) );

    int x = c.body.x + 20, y = c.body.y + 16;
    Player *player = game->GetWorld ()->GetPlayer ();
    bool on = player->IsConnected () && player->GetRemoteHost ();
    ZDisc ( (float) x + 5, (float) y + 6, 4.5f, ZHex ( on ? 0x2EE6A8 : 0x888888 ), 1.0f );
    std::string status = on ? std::string ( UT ( "reimagined.zephyr.conn.connected", "Connected to " ) ) + player->GetRemoteHost ()->ip
                            : std::string ( UT ( "reimagined.zephyr.conn.offline", "Offline" ) );
    ZText ( x + 16, y + 10, status.c_str (), HELVETICA_12, RiPal ( RI_PAL_TEXT ), 1.0f );

    Connection *conn = player->GetConnection ();
    ZText ( x, y + 36, UT ( "reimagined.zephyr.conn.route", "Bounce route" ), HELVETICA_10, ZHex ( 0x14B8A6 ), 1.0f );
    int n = conn ? conn->vlocations.Size () : 0;
    if ( !on || n == 0 ) {
        ZText ( x, y + 54, UT ( "reimagined.zephyr.conn.noroute", "No active route" ), HELVETICA_10, RiPal ( RI_PAL_DIM ), 1.0f );
    }
    else {
        for ( int i = 0; i < n && i < 6; ++i ) {
            char line [96];
            const char *ip = conn->vlocations.GetData ( i );
            snprintf ( line, sizeof ( line ), "%d.  %s", i + 1, ip ? ip : "?" );
            ZText ( x, y + 54 + 15 * i, line, GCI_FONT_MONO, RiPal ( RI_PAL_TEXT ), 1.0f );
        }
        if ( n > 6 ) {
            char more [32];
            snprintf ( more, sizeof ( more ), "+%d more", n - 6 );
            ZText ( x, y + 54 + 15 * 6, more, HELVETICA_10, RiPal ( RI_PAL_DIM ), 1.0f );
        }
    }

    // trace bar
    int by = c.body.y + c.body.h - 70;
    int pct = 0;
    bool tracing = conn && conn->TraceInProgress ();
    if ( tracing ) {
        int size = conn->GetSize ();
        pct = size > 1 ? conn->traceprogress * 100 / ( size - 1 ) : 0;
        if ( pct < 0 ) pct = 0;
        if ( pct > 100 ) pct = 100;
    }
    char tl [48];
    if ( tracing ) snprintf ( tl, sizeof ( tl ), "%s %d%%", UT ( "reimagined.zephyr.conn.trace", "Trace" ), pct );
    else snprintf ( tl, sizeof ( tl ), "%s", UT ( "reimagined.zephyr.conn.notrace", "No trace running" ) );
    ZText ( x, by, tl, HELVETICA_10, tracing ? ZHex ( 0xE5484D ) : RiPal ( RI_PAL_DIM ), 1.0f );
    int bw = c.body.w - 40;
    ZFillRound ( ZRectMake ( x, by + 6, bw, 6 ), 3, ZHex ( 0x000000 ), 0.35f, ZHex ( 0x000000 ), 0.35f );
    if ( pct > 0 ) ZFillRound ( ZRectMake ( x, by + 6, bw * pct / 100 < 6 ? 6 : bw * pct / 100, 6 ), 3, ZHex ( 0xFF6B6B ), 1.0f, ZHex ( 0xE5484D ), 1.0f );

    ZRect d = ConnDisconnectRect ( c.body );
    bool hot = ZRectContains ( d, mx, my );
    unsigned col = on ? 0xE5484D : 0x666666;
    ZFillRound ( d, 14, ZHex ( col ), on && hot ? 1.0f : 0.85f, ZHex ( col ), on && hot ? 0.9f : 0.7f );
    const char *dl = UT ( "reimagined.zephyr.menubar.disconnect", "Disconnect" );
    ZText ( d.x + ( d.w - ZTextWidth ( dl, HELVETICA_10 ) ) / 2, d.y + 18, dl, HELVETICA_10, ZHex ( 0xFFFFFF ), 1.0f );
}

void ConnectionClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int mx = get_mouseX (), my = get_mouseY ();
    int hit = ZChromeHit ( c, mx, my );
    if ( hit == ZOS_HIT_CLOSE ) { Remove ( ZOS_BUTTON_CONNECTION ); return; }
    if ( ZRectContains ( ConnDisconnectRect ( c.body ), mx, my ) ) ZosDisconnect ();
}

void RemoveAll ()
{
    Remove ( ZOS_BUTTON_MENUBAR );
    Remove ( ZOS_BUTTON_DOCK );
    Remove ( ZOS_BUTTON_ABOUT );
    Remove ( ZOS_BUTTON_CONNECTION );
    PopupClose ();
    g_hover = -1;
}

// Runs every frame while the HUD is visible (reimagined/core/hooks.h), after the toolbar update.
void ZosHudUpdate ()
{
    if ( !InGame () ) return;
    if ( !ZosEnabled () ) {
        if ( Find ( ZOS_BUTTON_DOCK ) || Find ( ZOS_BUTTON_MENUBAR ) || !g_hidden.empty () ) {
            RemoveAll ();
            RestoreClassicHud ();
        }
        if ( WindowLayoutReservedTop () == ZOS_MENUBAR_H ) WindowLayoutSetReservedTop ( 0 );
        if ( WindowLayoutReservedBottom () == ZOS_DOCK_RESERVED ) WindowLayoutSetReservedBottom ( 0 );
        return;
    }
    // panels, remote screens and tool windows lay out below the menu bar and above the resting dock
    // (not saved: set each run)
    if ( WindowLayoutReservedTop () != ZOS_MENUBAR_H ) WindowLayoutSetReservedTop ( ZOS_MENUBAR_H );
    if ( WindowLayoutReservedBottom () != ZOS_DOCK_RESERVED ) WindowLayoutSetReservedBottom ( ZOS_DOCK_RESERVED );
    HideClassicHud ();
    MenuBarUpdate ();
    PopupAutoClose ();
    DockUpdate ();
    KeepChromeInFront ();
}

RI_REGISTER_HUD_UPDATE ( ZosHudUpdate );

// Ops menu entry (on the classic toolbar): turn the shell back on.
void ToggleClick ( Button * )
{
    bool on = !ZosEnabled ();
    ZosSetEnabled ( on );
    if ( on ) RiHudOpsClose ();
}

const RiHudButton kToggle = {
    "ri_zos_toggle", "ZephyrOS", "Switch to the ZephyrOS desktop: a dock at the bottom and a menu bar at the top",
    NULL, NULL, NULL,
    0, ToggleClick, NULL, 86
};
RI_REGISTER_HUD_BUTTON ( kToggle );

} // namespace

bool ZosEnabled ()
{
    if ( !app || !app->GetOptions () ) return false;
    Option *o = app->GetOptions ()->GetOption ( (char *) ZOS_OPTION );
    if ( o ) return o->value != 0;
    // On by default, in smoke modes too (ReImagined: tests run the HUD players see).
    // A mode that needs the classic HUD calls ZosSetEnabled ( false ) itself.
    return true;
}

void ZosSetEnabled ( bool on )
{
    if ( !app || !app->GetOptions () ) return;
    app->GetOptions ()->SetOptionValue ( (char *) ZOS_OPTION, on ? 1 : 0,
        (char *) "ZephyrOS desktop shell: dock and menu bar instead of the classic HUD", true, false );
}

int ZosDockHover () { return g_hover; }

bool ZosOpenApp ( const char *id )
{
    const ZApp *a = ZFindApp ( id );
    if ( !a || ( a->visible && !a->visible () ) || !InGame () ) return false;
    OpenApp ( *a );
    return true;
}

bool ZosOpenAppMenu ( const char *id )
{
    if ( !InGame () || !ZosEnabled () ) return false;
    std::vector<const ZApp *> apps = VisibleApps ();
    ZDockLayout l;
    ZDockCompute ( l, ScreenW (), DockBottom (), (int) apps.size (), -1, -1, 0.0f );
    for ( int i = 0; i < l.count; ++i ) {
        if ( strcmp ( apps [i]->id, id ) != 0 || !apps [i]->menu ) continue;
        std::vector<ZMenuEntry> rows;
        apps [i]->menu ( rows );
        if ( rows.empty () ) return false;
        PopupOpen ( std::string ( "app:" ) + id, rows, l.tiles [i], true, l.shelf.y );
        return ZosMenuIsOpen ();
    }
    return false;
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
        if ( items [i].kind == ZOS_STATUS_SPEED && xs [i] >= 0 ) return SpeedRect ( xs [i] );
    return ZRectMake ( 0, 0, 0, 0 );
}

ZRect ZosDisconnectRect ()
{
    if ( !InGame () ) return ZRectMake ( 0, 0, 0, 0 );
    std::vector<StatusItem> items = StatusItems ();
    std::vector<int> xs = StatusLayout ( items, MenuBarWidth () );
    for ( size_t i = 0; i < items.size (); ++i )
        if ( items [i].kind == ZOS_STATUS_BUTTON && xs [i] >= 0 ) return ZRectMake ( xs [i], 3, items [i].width, ZOS_MENUBAR_H - 6 );
    return ZRectMake ( 0, 0, 0, 0 );
}

bool ZosDisconnect ()
{
    if ( !game || !game->IsRunning () ) return false;
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( !player->IsConnected () ) return false;
    // the same four calls as WorldMapInterface::ConnectClick (Disconnect branch)
    player->GetConnection ()->Disconnect ();
    player->GetConnection ()->Reset ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 1 );
    return true;
}

ZRect ZosMenuTitleRect ( int index )
{
    if ( index < 0 || index >= kTitleCount ) return ZRectMake ( 0, 0, 0, 0 );
    ZRect rects [8];
    TitleRects ( rects );
    return rects [index];
}

bool ZosMenuIsOpen ()
{
    return Find ( ZOS_BUTTON_MENU ) != NULL;
}

void ZosMenuToggle () { OpenTitle ( 0 ); }

void ZosMenuClose () { PopupClose (); }

int ZosMenuRowCount () { return ZosMenuIsOpen () ? (int) g_popup.rows.size () : 0; }

std::string ZosMenuRowLabel ( int row )
{
    if ( !ZosMenuIsOpen () || row < 0 || row >= (int) g_popup.rows.size () ) return "";
    return g_popup.rows [row].label;
}

ZRect ZosMenuRect () { return ZosMenuIsOpen () ? g_popup.rect : ZRectMake ( 0, 0, 0, 0 ); }

std::string ZosMenuOwner () { return ZosMenuIsOpen () ? g_popup.owner : std::string (); }

bool ZosClassicHudHidden ()
{
    Button *b = Find ( "hud_software" );
    return b && b->width == 0 && b->height == 0 && ButtonPeek::GetDraw ( b ) == NoDraw;
}

bool ZosAboutIsOpen ()
{
    return Find ( ZOS_BUTTON_ABOUT ) != NULL;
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

bool ZosConnectionIsOpen ()
{
    return Find ( ZOS_BUTTON_CONNECTION ) != NULL;
}

void ZosConnectionToggle ()
{
    if ( ZosConnectionIsOpen () ) { Remove ( ZOS_BUTTON_CONNECTION ); return; }
    char bname [64];
    UplinkStrncpy ( bname, ZOS_BUTTON_CONNECTION, sizeof ( bname ) );
    int x = ScreenW () - kConnW - 12, y = ZOS_MENUBAR_H + 24;      // top right: clear of the Gateway window on the left
    EclRegisterButton ( x, y, kConnW, kConnH, "", "", bname );
    EclRegisterButtonCallbacks ( bname, ConnectionDraw, ConnectionClick, button_click, button_highlight );
    EclButtonBringToFront ( bname );
}
