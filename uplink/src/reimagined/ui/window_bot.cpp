// ReImagined: bot command "window" (docs/reimagined/BOT.md): the windows on show, the pointer shape
// over a point, a drag through the real mouse handlers, opening a sidebar screen, forgetting the layout.

#include "stdafx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"
#include "eclipse.h"
#include <vector>
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/bot/bot.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/notes/notes_ids.h"
#include "reimagined/tutorial/tutorial_ids.h"
#include "reimagined/cheats/cheats_ids.h"
#include "reimagined/daemon/daemon_ids.h"
#include "reimagined/economy/econ_ids.h"
#include "reimagined/defense/defense_ids.h"
#include "reimagined/pentest/pentest_ids.h"
#include "reimagined/legibility/legibility_ids.h"
#include "reimagined/achievements/achievements_ids.h"
#include "reimagined/corresp/corresp_ids.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/ui/windowdrag.h"

#include "mmgr.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

const char *CursorName ( int c )
{
    switch ( c ) {
        case GCI_CURSOR_MOVE:        return "move";
        case GCI_CURSOR_RESIZE_EW:   return "resize-ew";
        case GCI_CURSOR_RESIZE_NS:   return "resize-ns";
        case GCI_CURSOR_RESIZE_NWSE: return "resize-nwse";
        case GCI_CURSOR_RESIZE_NESW: return "resize-nesw";
        case GCI_CURSOR_HAND:        return "hand";
        case GCI_CURSOR_IBEAM:       return "ibeam";
    }
    return "arrow";
}

struct ScreenAlias { const char *name; int code; };
const ScreenAlias kScreens [] = {
    { "status", SCREEN_STATUS }, { "memory", SCREEN_MEMORY }, { "hardware", SCREEN_HW },
    { "finance", SCREEN_FINANCE }, { "sendmail", SCREEN_SENDMAIL }, { "market", SCREEN_RI_MARKET },
    { "notepad", SCREEN_RI_NOTEPAD }, { "manual", SCREEN_RI_C6_MANUAL }, { "cheats", SCREEN_RI_CHEATS },
    { "daemon", SCREEN_RI_DAEMON }, { "accounts", SCREEN_RI_ECON }, { "monitor", SCREEN_RI_C1_MONITOR },
    { "audit", SCREEN_RI_PENTEST_REPORT }, { "radar", SCREEN_RI_RADAR }, { "stats", SCREEN_RI_STATS },
    { "phone", SCREEN_RI_CORRESP_PHONE }, { "rivals", SCREEN_RI_RIVALS },
    { NULL, 0 }
};

std::string List ()
{
    std::string out;
    for ( int which = 0; which < 2; ++which ) {
        std::string key;
        int x, y, w, h;
        bool native;
        if ( !WindowLayoutPanelInfo ( which, key, x, y, w, h, native ) ) continue;
        char line [160];
        snprintf ( line, sizeof ( line ), "%s %s box=%d,%d,%d,%d native=%d\n", which == 0 ? "sidebar" : "remote", key.c_str (), x, y, w, h, native ? 1 : 0 );
        out += line;
    }
    return out.empty () ? "none\n" : out;
}

// The real mouse path: hover, press, two moves, release (like a hand on the mouse)
void Drag ( int x0, int y0, int x1, int y1 )
{
    RiSmokePassiveMouse ( x0, y0 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x0, y0 );
    RiSmokeMouseMove ( x0 + ( x1 - x0 ) / 3, y0 + ( y1 - y0 ) / 3 );
    RiSmokeMouseMove ( x1, y1 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x1, y1 );
}

std::string BotWindow ( const std::string &args )
{
    char verb [32] = "";
    int a = 0, b = 0, c = 0, d = 0;
    char name [32] = "";
    int n = sscanf ( args.c_str (), "%31s %d %d %d %d", verb, &a, &b, &c, &d );
    std::string v = n >= 1 ? verb : "list";

    if ( v == "list" ) return List ();
    if ( v == "cursor" ) {
        if ( n < 3 ) return "usage: window cursor <x> <y>\n";
        return std::string ( "cursor=" ) + CursorName ( WindowDragCursorAt ( a, b ) ) + "\n";
    }
    if ( v == "drag" ) {
        if ( n < 5 ) return "usage: window drag <x0> <y0> <x1> <y1>\n";
        if ( !game || !game->IsRunning () ) return "error: no game running\n";
        Drag ( a, b, c, d );
        return List ();
    }
    if ( v == "open" ) {
        if ( !game || !game->IsRunning () ) return "error: no game running\n";
        int code = -1;
        if ( sscanf ( args.c_str (), "%*s %31s", name ) == 1 ) {
            for ( int i = 0; kScreens [i].name; ++i ) if ( strcmp ( name, kScreens [i].name ) == 0 ) code = kScreens [i].code;
            if ( code == -1 && name [0] >= '0' && name [0] <= '9' ) code = atoi ( name );
        }
        if ( code <= 0 ) return "usage: window open <status|memory|hardware|finance|sendmail|market|notepad|manual|cheats|daemon|accounts|monitor|audit|radar|stats|phone|rivals|screen code>\n";
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( code );
        return List ();
    }
    if ( v == "inside" ) {                  // parts of the sidebar screen outside its background, or the screen
        std::vector<std::string> names;
        if ( !WindowLayoutPanelMembers ( 0, names ) ) return "error: no sidebar screen on show\n";
        Button *bg = EclGetButton ( (char *) "localint_background" );
        int sw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), sh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
        int l = bg ? bg->x : 0, t = bg ? bg->y : 0, r = bg ? bg->x + bg->width : sw, btm = bg ? bg->y + bg->height : sh;
        std::string out;
        int count = 0;
        for ( size_t i = 0; i < names.size (); ++i ) {
            Button *m = EclGetButton ( (char *) names [i].c_str () );
            if ( !m || m->width <= 0 || m->height <= 0 ) continue;
            ++count;
            if ( m->x >= l - 2 && m->y >= t - 2 && m->x + m->width <= r + 2 && m->y + m->height <= btm + 2 ) continue;
            char line [200];
            snprintf ( line, sizeof ( line ), "outside %s %d,%d %dx%d\n", m->name, m->x, m->y, m->width, m->height );
            out += line;
        }
        char head [96];
        snprintf ( head, sizeof ( head ), "background %d,%d %dx%d, %d parts\n", l, t, r - l, btm - t, count );
        return head + ( out.empty () ? std::string ( "all inside\n" ) : out );
    }
    if ( v == "reset" ) {
        WindowLayoutReset ();
        return "ok (layout forgotten; screens take their default place when next opened)\n";
    }
    return "usage: window [list | cursor <x> <y> | drag <x0> <y0> <x1> <y1> | open <screen> | inside | reset]\n";
}

struct WindowBotRegistrar { WindowBotRegistrar () { RiBotRegisterCommand ( "window", BotWindow ); } };
WindowBotRegistrar g_windowBot;

} // namespace
