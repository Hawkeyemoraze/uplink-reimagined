// ReImagined: smoke mode "uitour" (docs/reimagined/UIQA.md).
//
//   uplink --smoketest=uitour
//
// The screen tour: the login menu and its option screens, the registration screen (every background choice), the
// tutorial question, a message box, every ZephyrOS dock app, every registered local screen, and one server screen
// of every kind (each distinct computer type + screen class found in the world). After each view the geometry
// rules (uiqa.h) run and a screenshot "tour-<view>.bmp" is saved, so a person can look at every one. Run it at
// 1080p and at a small size: SMOKE_SCREEN=1920x1080 tools/ci/smoke-linux.sh ... uitour
//
// Output: uiqa-findings.txt / .json in the output folder, tour-index.txt (view -> screenshot). Findings of severity 1
// or 2 that are not in tests/reimagined/uiqa/known.txt fail the mode.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <set>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "app/serialise.h"
#include "game/game.h"
#include "mainmenu/mainmenu.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "world/computer/computerscreen/genericscreen.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/tutorial/tutorial_game.h"
#include "reimagined/uiqa/uiqa.h"
#include "reimagined/uiqa/uiqa_views.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zshell.h"

namespace {

std::vector<RiUiQaView> g_views;
size_t            g_next = 0;
std::string       g_current;           // the view whose screenshot was just taken
std::string       g_index;             // tour-index.txt body

std::string Clean ( const std::string &s )
{
    std::string o;
    for ( size_t i = 0; i < s.size (); ++i ) {
        char c = s [i];
        o += ( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '-' ) ? c : ( c >= 'A' && c <= 'Z' ) ? (char) ( c + 32 ) : '-';
    }
    return o;
}

void WriteIndex ()
{
    std::string path = std::string ( RiSmokeOutDir () ) + "/tour-index.txt";
    FILE *fp = fopen ( path.c_str (), "wt" );
    if ( fp ) { fputs ( g_index.c_str (), fp ); fclose ( fp ); }
}

bool Finish ( std::string &error )
{
    RiUiQaWriteReport ( std::string ( RiSmokeOutDir () ) + "/uiqa-findings.txt", "uitour" );
    WriteIndex ();
    std::string list;
    int n = RiUiQaUnknownErrors ( list );
    RiSmokeLog ( "uitour: %d view(s), %d finding(s), %d severe and not in the known list", (int) g_views.size (), (int) RiUiQaFindings ().size (), n );
    if ( n && getenv ( "RI_UIQA_ADVISORY" ) ) { RiSmokeLog ( "uitour: advisory run, %d unknown severe finding(s) reported but not failing", n ); return true; }
    if ( n ) { error = "UI findings of severity 1-2 that are not known:" + list; return false; }
    return true;
}

// ---- the login menu --------------------------------------------------------

struct MenuView { const char *name; int screen; };
const MenuView kMenus [] = {
    { "menu-login", MAINMENU_LOGIN }, { "menu-options", MAINMENU_OPTIONS }, { "menu-generic", MAINMENU_GENERICOPTIONS },
    { "menu-network", MAINMENU_NETWORKOPTIONS }, { "menu-theme", MAINMENU_THEME }, { "menu-graphics", MAINMENU_GRAPHICOPTIONS },
    { "menu-music", MAINMENU_MUSICOPTIONS }, { "menu-theteam", MAINMENU_THETEAM },
};
const int kMenuCount = sizeof ( kMenus ) / sizeof ( kMenus [0] );

int MenuStage ( int stage, std::string &shot, std::string &error )
{
    if ( stage > 0 && stage <= kMenuCount ) {   // ReImagined: the stage after the last menu has nothing to check (was a read past kMenus)
        std::string v = std::string ( "tour:" ) + kMenus [stage - 1].name;
        RiUiQaCheck ( v.c_str () );
    }
    if ( stage >= kMenuCount ) {
        app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );
        if ( stage == kMenuCount ) return 400;
        return 0;
    }
    app->GetMainMenu ()->RunScreen ( kMenus [stage].screen );
    shot = std::string ( "tour-" ) + kMenus [stage].name + ".bmp";
    g_index += std::string ( kMenus [stage].name ) + " -> " + shot + "\n";
    return 600;
}

// ---- registration: every background choice -----------------------------------

bool AtRegistration ( std::string & )
{
    RiUiQaCheck ( "tour:registration" );
    Button *bg = EclGetButton ( (char *) "ri_c6_background" );
    if ( bg ) {
        // the choice cycles on a click; go round once, checking every state
        for ( int i = 0; i < 8; ++i ) {
            bg = EclGetButton ( (char *) "ri_c6_background" );
            if ( !bg ) break;
            int x = bg->x + bg->width / 2, y = bg->y + bg->height / 2;
            RiSmokeLog ( "uitour: registration background click %d: topmost at its centre is '%s'", i, RiUiQaTopmostAt ( x, y ).c_str () );
            if ( RiUiQaTopmostAt ( x, y ) != "ri_c6_background" )
                RiUiQaNote ( "tour:registration", "hit", "ri_c6_background", ( "the topmost button at its centre is " + RiUiQaTopmostAt ( x, y ) ).c_str (), 1 );
            bg->MouseUp ();
            char v [64];
            snprintf ( v, sizeof ( v ), "tour:registration-bg%d", i );
            RiUiQaCheck ( v );
        }
    }
    return true;
}

int GameStage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) {
        ZosSetEnabled ( true );
        RiUiQaBuildViews ( g_views );
        RiSmokeLog ( "uitour: %d views", (int) g_views.size () );
        return 600;
    }
    // the view opened last time has been drawn and photographed: check it
    if ( !g_current.empty () ) RiUiQaCheck ( ( "tour:" + g_current ).c_str () );
    if ( g_next >= g_views.size () ) return Finish ( error ) ? 0 : -1;
    RiUiQaCloseAll ();
    const RiUiQaView &v = g_views [g_next++];
    g_current = v.name;
    RiUiQaOpenView ( v );
    shot = "tour-" + Clean ( v.name ) + ".bmp";
    g_index += v.name + ( v.comp.empty () ? std::string () : " (" + v.comp + " screen " + std::to_string ( v.a ) + ")" ) + " -> " + shot + "\n";
    return 700;
}

const RiSmokeMode kMode = { "uitour", GameStage, NULL, NULL, 0, AtRegistration, MenuStage };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
