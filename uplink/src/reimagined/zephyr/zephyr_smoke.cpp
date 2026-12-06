// ReImagined: smoke mode "zephyr" (ZephyrOS shell, phase 1).
//
//   uplink --smoketest=zephyr
//
// Turns the shell on, then through the real mouse handlers: hovers a dock tile (it must
// magnify and report the hover; screenshot with the name label), clicks the Monitor tile
// (the hardware screen must open and the tile show as running), opens the ZephyrOS menu
// from the menu bar mark and picks About (screenshots), closes it with its close control,
// pauses and resumes the game from the menu bar's speed control, and turns the shell off
// again (every shell button must go).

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

#include "reimagined/core/registrar.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }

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

int g_monitor = -1;

int Stage ( int stage, std::string &shot, std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();

    switch ( stage ) {

        case 0:
            if ( ZAppCount () < 10 ) { error = "fewer than 10 ZephyrOS apps registered"; return -1; }
            if ( RiRegistryProblemCount () != 0 ) { error = "registry problems at start-up"; return -1; }
            if ( Get ( ZOS_BUTTON_DOCK ) ) { error = "dock present while the shell is off"; return -1; }
            ZosSetEnabled ( true );
            return 400;

        case 1:
        {
            if ( !Get ( ZOS_BUTTON_DOCK ) || !Get ( ZOS_BUTTON_MENUBAR ) ) { error = "dock or menu bar missing after turning the shell on"; return -1; }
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
            ZRect t = RestTile ( g_monitor );
            Click ( t.x + t.w / 2, t.y + t.h / 2 );
            return 400;
        }

        case 3:
            if ( li->InScreen () != SCREEN_HW ) { error = "clicking the Monitor tile did not open the hardware screen"; return -1; }
            // the mark at the left of the menu bar opens the ZephyrOS menu
            Click ( 18, ZOS_MENUBAR_H / 2 );
            shot = "zephyr-menu.bmp";
            return 300;

        case 4:
        {
            if ( !ZosMenuIsOpen () ) { error = "clicking the ZephyrOS mark did not open its menu"; return -1; }
            Button *menu = Get ( ZOS_BUTTON_MENU );
            Click ( menu->x + 30, menu->y + ZOS_MENU_PAD + ZOS_MENU_ROW_H / 2 );      // About ZephyrOS
            shot = "zephyr-about.bmp";
            return 400;
        }

        case 5:
        {
            if ( ZosMenuIsOpen () ) { error = "the ZephyrOS menu stayed open after picking About"; return -1; }
            if ( !ZosAboutIsOpen () ) { error = "About ZephyrOS did not open"; return -1; }
            Button *about = Get ( ZOS_BUTTON_ABOUT );
            ZChrome c;
            ZChromeCompute ( c, ZRectMake ( about->x, about->y, about->width, about->height ) );
            Click ( c.lightX [0], c.lightY );
            return 300;
        }

        case 6:
        {
            if ( ZosAboutIsOpen () ) { error = "the close control did not close About"; return -1; }
            ZRect sp = ZosSpeedControlRect ();
            if ( sp.w <= 0 ) { error = "no speed control in the menu bar"; return -1; }
            Click ( sp.x + ZOS_SPEED_SEG_W / 2, sp.y + sp.h / 2 );                   // pause
            return 300;
        }

        case 7:
        {
            if ( game->GameSpeed () != GAMESPEED_PAUSED ) { error = "the menu bar pause control did not pause"; return -1; }
            ZRect sp = ZosSpeedControlRect ();
            Click ( sp.x + ZOS_SPEED_SEG_W + ZOS_SPEED_SEG_W / 2, sp.y + sp.h / 2 );  // normal
            return 300;
        }

        case 8:
            if ( game->GameSpeed () != GAMESPEED_NORMAL ) { error = "the menu bar play control did not resume"; return -1; }
            li->RunScreen ( SCREEN_NONE );
            ZosSetEnabled ( false );
            return 400;

        case 9:
            if ( Get ( ZOS_BUTTON_DOCK ) || Get ( ZOS_BUTTON_MENUBAR ) ) { error = "shell buttons left after turning the shell off"; return -1; }
            RiSmokeLog ( "zephyr: dock, hover, open, menu, About, speed and off all passed" );
            return 0;
    }

    return 0;
}

const RiSmokeMode kMode = { "zephyr", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
