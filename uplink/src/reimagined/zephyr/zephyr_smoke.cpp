// ReImagined: smoke mode "zephyr" (ZephyrOS shell, phases 1 to 1c).
//
//   uplink --smoketest=zephyr
//
// The shell is on (it is the default; other smoke modes keep the classic HUD). Through the
// real mouse handlers: checks the classic toolbar and mini map are hidden, the dock sits at
// the bottom and windows keep clear of the menu bar (reserved top strip), hovers a dock tile
// (it must magnify and report the hover; screenshot with the name label), clicks the Monitor
// tile (the hardware screen must open), opens the ZephyrOS and Utilities menus from the menu
// bar and the Mail dock menu (screenshots), picks "New message..." from it, picks About from
// the ZephyrOS menu and closes it, pauses and resumes the game from the menu bar's speed
// control, and turns the shell off again (every shell button must go, the classic HUD come
// back and the top strip be released).

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/taskmanager/taskmanager.h"

#include "reimagined/core/registrar.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"
#include "reimagined/zephyr/ztools.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int ScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

Button *Get ( const char *name ) { return EclGetButton ( (char *) name ); }

int IndexOf ( const char *id )
{
    int visible = 0;
    for ( int i = 0; i < ZAppCount (); ++i ) {
        const ZApp *a = ZGetApp ( i );
        if ( a->visible && !a->visible () ) continue;
        if ( strcmp ( a->id, id ) == 0 ) return visible;
        ++visible;
    }
    return -1;
}

// Where the dock (as laid out at rest) puts tile `index`; the button's bottom edge is the
// dock baseline the shell uses.
ZRect RestTile ( int index )
{
    Button *dock = Get ( ZOS_BUTTON_DOCK );
    int visible = 0;
    for ( int i = 0; i < ZAppCount (); ++i ) if ( !ZGetApp ( i )->visible || ZGetApp ( i )->visible () ) ++visible;
    ZDockLayout l;
    ZDockCompute ( l, ScreenW (), dock->y + dock->height + ZOS_DOCK_MARGIN, visible, -1, -1, 1.0f );
    return l.tiles [index];
}

void Click ( int x, int y )
{
    RiSmokePassiveMouse ( x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x, y );
}

void ClickCentre ( const ZRect &r ) { Click ( r.x + r.w / 2, r.y + r.h / 2 ); }

// Clicks row `row` of the open pop-up menu.
void ClickMenuRow ( int row )
{
    ZRect m = ZosMenuRect ();
    Click ( m.x + 30, m.y + ZOS_MENU_PAD + row * ZOS_MENU_ROW_H + ZOS_MENU_ROW_H / 2 );
}

bool Hidden ( const char *name )
{
    Button *b = Get ( name );
    return !b || ( b->width == 0 && b->height == 0 );
}

bool Shown ( const char *name )
{
    Button *b = Get ( name );
    return b && b->width > 0 && b->height > 0;
}

int g_monitor = -1;

int Stage ( int stage, std::string &shot, std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();

    switch ( stage ) {

        case 0:
            if ( ZAppCount () < 10 ) { error = "fewer than 10 ZephyrOS apps registered"; return -1; }
            if ( RiRegistryProblemCount () != 0 ) { error = "registry problems at start-up"; return -1; }
            ZosSetEnabled ( true );
            return 400;

        case 1:
        {
            if ( !Get ( ZOS_BUTTON_DOCK ) || !Get ( ZOS_BUTTON_MENUBAR ) ) { error = "dock or menu bar missing with the shell on"; return -1; }
            if ( !ZosClassicHudHidden () ) { error = "the classic toolbar is still showing under the shell"; return -1; }
            if ( !Hidden ( "hud_date" ) || !Hidden ( "worldmap_smallmap" ) ) { error = "the classic date bar or mini map is still showing"; return -1; }
            Button *dock = Get ( ZOS_BUTTON_DOCK );
            if ( dock->y + dock->height + ZOS_DOCK_MARGIN != ScreenH () ) { error = "the dock is not at the bottom of the screen"; return -1; }
            if ( WindowLayoutReservedTop () != ZOS_MENUBAR_H ) { error = "windows do not keep clear of the menu bar (reserved top strip not set)"; return -1; }
            if ( WindowLayoutReservedBottom () != ZOS_DOCK_RESERVED ) { error = "windows do not keep clear of the dock (reserved bottom strip not set)"; return -1; }
            g_monitor = IndexOf ( "monitor" );
            if ( g_monitor < 0 ) { error = "no Monitor app on the dock"; return -1; }
            ZRect t = RestTile ( g_monitor );
            RiSmokePassiveMouse ( t.x + t.w / 2, t.y + t.h / 2 );
            shot = "zephyr-dock.bmp";
            return 400;
        }

        case 2:
        {
            if ( ZosDockHover () != g_monitor ) {
                char buf [96];
                snprintf ( buf, sizeof ( buf ), "dock hover is %d, expected %d (Monitor)", ZosDockHover (), g_monitor );
                error = buf;
                return -1;
            }
            ClickCentre ( RestTile ( g_monitor ) );
            return 400;
        }

        case 3:
            if ( li->InScreen () != SCREEN_HW ) { error = "clicking the Monitor tile did not open the hardware screen"; return -1; }
            li->RunScreen ( SCREEN_NONE );
            ClickCentre ( ZosMenuTitleRect ( 0 ) );         // the ZephyrOS mark
            shot = "zephyr-menu.bmp";
            return 300;

        case 4:
            if ( !ZosMenuIsOpen () || ZosMenuOwner () != "title:0" ) { error = "clicking the ZephyrOS mark did not open its menu"; return -1; }
            if ( ZosMenuRowCount () < 3 || ZosMenuRowLabel ( 0 ) != "About ZephyrOS" ) { error = "the ZephyrOS menu rows are wrong"; return -1; }
            ClickCentre ( ZosMenuTitleRect ( 1 ) );         // Utilities
            shot = "zephyr-utilities.bmp";
            return 300;

        case 5:
        {
            if ( !ZosMenuIsOpen () || ZosMenuOwner () != "title:1" ) { error = "clicking Utilities did not open its menu"; return -1; }
            if ( ZosMenuRowCount () < 3 ) { error = "the Utilities menu has fewer than 3 features"; return -1; }
            int mail = IndexOf ( "mail" );
            if ( mail < 0 ) { error = "no Mail app on the dock"; return -1; }
            ClickCentre ( RestTile ( mail ) );
            shot = "zephyr-dockmenu.bmp";
            return 400;
        }

        case 6:
        {
            if ( !ZosMenuIsOpen () || ZosMenuOwner () != "app:mail" ) { error = "clicking the Mail tile did not open its dock menu"; return -1; }
            if ( ZosMenuRowLabel ( 0 ) != "New message..." ) { error = "the Mail dock menu does not start with New message"; return -1; }
            ZRect m = ZosMenuRect ();
            if ( m.y + m.h > Get ( ZOS_BUTTON_DOCK )->y + Get ( ZOS_BUTTON_DOCK )->height ) { error = "the Mail dock menu is not above the dock"; return -1; }
            // ReImagined: hover the first row; the lit row must be crisp light text (menu hover screenshot)
            {
                ZRect hm = ZosMenuRect ();
                RiSmokePassiveMouse ( hm.x + 30, hm.y + ZOS_MENU_PAD + ZOS_MENU_ROW_H / 2 );
            }
            shot = "zephyr-menu-hover.bmp";
            return 300;
        }

        case 7:
        {
            ClickMenuRow ( 0 );
            return 400;
        }

        case 8:
            if ( ZosMenuIsOpen () ) { error = "the dock menu stayed open after picking a row"; return -1; }
            if ( li->InScreen () != SCREEN_SENDMAIL ) { error = "New message... did not open the send mail screen"; return -1; }
            li->RunScreen ( SCREEN_NONE );
            ClickCentre ( ZosMenuTitleRect ( 0 ) );
            if ( !ZosMenuIsOpen () ) { error = "the ZephyrOS menu did not open the second time"; return -1; }
            ClickMenuRow ( 0 );                              // About ZephyrOS
            shot = "zephyr-about.bmp";
            return 400;

        case 9:
        {
            if ( ZosMenuIsOpen () ) { error = "the ZephyrOS menu stayed open after picking About"; return -1; }
            if ( !ZosAboutIsOpen () ) { error = "About ZephyrOS did not open"; return -1; }
            Button *about = Get ( ZOS_BUTTON_ABOUT );
            ZChrome c;
            ZChromeCompute ( c, ZRectMake ( about->x, about->y, about->width, about->height ) );
            Click ( c.lightX [0], c.lightY );
            return 300;
        }

        case 10:
        {
            if ( ZosAboutIsOpen () ) { error = "the close control did not close About"; return -1; }
            ZRect sp = ZosSpeedControlRect ();
            if ( sp.w <= 0 ) { error = "no speed control in the menu bar"; return -1; }
            Click ( sp.x + ZOS_SPEED_SEG_W / 2, sp.y + sp.h / 2 );                   // pause
            return 300;
        }

        case 11:
        {
            if ( game->GameSpeed () != GAMESPEED_PAUSED ) { error = "the menu bar pause control did not pause"; return -1; }
            ZRect sp = ZosSpeedControlRect ();
            Click ( sp.x + ZOS_SPEED_SEG_W + ZOS_SPEED_SEG_W / 2, sp.y + sp.h / 2 );  // normal
            return 300;
        }

        case 12:
        {
            if ( game->GameSpeed () != GAMESPEED_NORMAL ) { error = "the menu bar play control did not resume"; return -1; }
            // ReImagined: the Tools dock app opens a window that stays open while programs are started
            int tools = IndexOf ( "tools" );
            if ( tools < 0 ) { error = "no Tools app on the dock"; return -1; }
            ClickCentre ( RestTile ( tools ) );
            return 400;
        }

        case 13:
        {
            if ( li->InScreen () != SCREEN_RI_TOOLS || !Get ( "ri_tools_bg" ) ) { error = "the Tools tile did not open the Tools window"; return -1; }
            std::string text = RiToolsScreenText ();
            if ( text.find ( "prog|" ) == std::string::npos ) { error = "the Tools window lists no programs (a new agent owns some)"; return -1; }
            Button *pill = Get ( "ri_tools_run 1 0" );
            if ( !pill ) pill = Get ( "ri_tools_run 2 0" );
            if ( !pill ) { error = "the Tools window has no run button"; return -1; }
            ClickCentre ( ZRectMake ( pill->x, pill->y, pill->width, pill->height ) );
            shot = "zephyr-tools.bmp";
            return 400;
        }

        case 14:
        {
            Button *bg = Get ( "ri_tools_bg" );
            if ( li->InScreen () != SCREEN_RI_TOOLS || !bg ) { error = "the Tools window closed when a program was picked"; return -1; }
            if ( RiToolsScreenText ().find ( "status=Started" ) == std::string::npos ) { error = "picking a program in the Tools window did not start it"; return -1; }
            ZChrome c;
            ZChromeCompute ( c, ZRectMake ( bg->x, bg->y, bg->width, bg->height ) );
            Click ( c.lightX [0], c.lightY );
            // ReImagined: the program just started rides on the pointer (it waits for a target). Carry it to an
            // empty spot on the left, as a player would, so it is not left over the windows opened next.
            RiSmokePassiveMouse ( 60, ScreenH () / 2 );
            return 300;
        }

        case 15:
            if ( li->InScreen () == SCREEN_RI_TOOLS || Get ( "ri_tools_bg" ) ) { error = "the Tools window's close control did not close it"; return -1; }
            RiSmokeMouse ( GCI_RIGHT_BUTTON, GCI_DOWN, 60, ScreenH () / 2 );     // and put it down there
            RiSmokeMouse ( GCI_RIGHT_BUTTON, GCI_UP, 60, ScreenH () / 2 );
            if ( game->GetInterface ()->GetTaskManager ()->GetTargetProgram () ) { error = "a right click did not put the running program down"; return -1; }
            ZosSetEnabled ( false );
            return 400;

        case 16:
            if ( Get ( ZOS_BUTTON_DOCK ) || Get ( ZOS_BUTTON_MENUBAR ) ) { error = "shell buttons left after turning the shell off"; return -1; }
            if ( ZosClassicHudHidden () || !Shown ( "hud_software" ) || !Shown ( "hud_date" ) || !Shown ( "worldmap_smallmap" ) ) {
                error = "the classic HUD did not come back after turning the shell off";
                return -1;
            }
            if ( WindowLayoutReservedTop () != 0 ) { error = "the reserved top strip stayed after turning the shell off"; return -1; }
            if ( WindowLayoutReservedBottom () != 0 ) { error = "the reserved bottom strip stayed after turning the shell off"; return -1; }
            shot = "zephyr-classic.bmp";
            return 300;

        case 17:
            // ReImagined: the Connection window (status, route, trace, Disconnect)
            ZosConnectionToggle ();
            shot = "zephyr-connection.bmp";
            return 300;

        case 18:
            if ( !ZosConnectionIsOpen () ) { error = "the Connection window did not open"; return -1; }
            ZosConnectionToggle ();
            if ( ZosConnectionIsOpen () ) { error = "the Connection window did not close"; return -1; }
            RiSmokeLog ( "zephyr: classic HUD hidden, dock, hover, open, menus, dock menu, About, speed, Tools window, Connection window and off all passed" );
            return 0;
    }

    return 0;
}

const RiSmokeMode kMode = { "zephyr", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
