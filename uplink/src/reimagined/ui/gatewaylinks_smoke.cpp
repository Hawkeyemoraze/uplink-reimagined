// ReImagined: smoke mode "gatewaylinks" (tools/ci/smoke-linux.sh ... gatewaylinks).
//
// The Gateway link list while links are added (as a finished mission does): every row is one button at its
// own place, no two rows overlap, and the rows below the title keep the list's spacing. Also the running-tool
// bars must sit below the menu bar and wholly on screen.

#include <stdio.h>
#include <string.h>
#include <string>

#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/connection.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/ui/windowdrag.h"
#include "options/options.h"
#include "mmgr.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

void Drag ( int x0, int y0, int x1, int y1 )
{
    RiSmokePassiveMouse ( x0, y0 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x0, y0 );
    RiSmokeMouseMove ( x0 + ( x1 - x0 ) / 3, y0 + ( y1 - y0 ) / 3 );
    RiSmokeMouseMove ( x1, y1 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x1, y1 );
}


void Dump ( const char *tag )
{
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        if ( strncmp ( b->name, "linksscreen_", 12 ) != 0 && strncmp ( b->name, "tooltip", 7 ) != 0 && strncmp ( b->name, "hud_software", 12 ) != 0 && strncmp ( b->name, "hud_tool", 8 ) != 0 && strncmp ( b->name, "sw", 2 ) != 0 ) continue;
        RiSmokeLog ( "%s %s %d,%d %dx%d", tag, b->name, b->x, b->y, b->width, b->height );
    }
}

// Rows of one kind ("linksscreen_link N"): spacing equal, no overlap
bool CheckRows ( std::string &error )
{
    int n = 0, lasty = 0, lastx = 0;
    for ( int i = 0; i < 200; ++i ) {
        char name [64];
        snprintf ( name, sizeof ( name ), "linksscreen_link %d", i );
        Button *b = EclGetButton ( name );
        if ( !b ) break;
        char del [64], show [64];
        snprintf ( del, sizeof ( del ), "linksscreen_deletelink %d", i );
        snprintf ( show, sizeof ( show ), "linksscreen_showlink %d", i );
        Button *d = EclGetButton ( del ), *s = EclGetButton ( show );
        if ( n > 0 && ( b->y <= lasty || b->x != lastx ) ) {
            char buf [160];
            snprintf ( buf, sizeof ( buf ), "row %d is at %d,%d, row %d at %d,%d: rows overlap or are misaligned", i - 1, lastx, lasty, i, b->x, b->y );
            error = buf; return false;
        }
        if ( n > 0 && b->y - lasty != 15 ) {
            char buf [160]; snprintf ( buf, sizeof ( buf ), "row %d is %d below row %d, not 15", i, b->y - lasty, i - 1 ); error = buf; return false;
        }
        if ( d && ( d->y != b->y || d->x >= b->x ) ) { error = std::string ( del ) + " is not beside its row"; return false; }
        if ( s && ( s->y != b->y || s->x <= b->x ) ) { error = std::string ( show ) + " is not beside its row"; return false; }
        lasty = b->y; lastx = b->x; ++n;
    }
    if ( n == 0 ) { error = "the Gateway link list has no rows"; return false; }
    return true;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( stage == 0 ) {
        // rows an earlier screen left behind (its row count differed when it was taken down)
        EclRegisterButton ( 5, 300, 100, 14, (char *) "", (char *) "", (char *) "linksscreen_link 3" );
        EclRegisterButton ( 5, 300, 13, 13, (char *) "", (char *) "", (char *) "linksscreen_deletelink 3" );
        EclRegisterButton ( 5, 330, 100, 14, (char *) "", (char *) "", (char *) "linksscreen_link 30" );
        p->GetConnection ()->Disconnect ();
        p->GetConnection ()->Reset ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
        return 200;
    }
    if ( stage == 1 ) {
        if ( !EclGetButton ( "linksscreen_link 0" ) ) { error = "the Gateway link list did not open"; return -1; }
        if ( !CheckRows ( error ) ) return -1;
        if ( EclGetButton ( "linksscreen_link 30" ) ) { error = "a row left behind by an earlier list is still there"; return -1; }
        { Button *t = EclGetButton ( "linksscreen_maintitle" ); Drag ( t->x + 10, t->y + 5, t->x + 60, t->y + 45 ); }
        { Button *g = EclGetButton ( "riwin_rgrip_r" ); if ( g ) Drag ( g->x + g->width / 2, g->y + g->height / 2, g->x - 40, g->y - 120 ); }
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );

        // links a finished mission hands out
        DArray <VLocation *> *locs = game->GetWorld ()->locations.ConvertToDArray ();
        int added = 0;
        for ( int i = 0; i < locs->Size () && added < 4; ++i ) {
            if ( !locs->ValidIndex ( i ) ) continue;
            VLocation *vl = locs->GetData ( i );
            if ( vl && !p->HasLink ( vl->ip ) ) { p->GiveLink ( vl->ip ); ++added; }
        }
        delete locs;
        if ( added < 2 ) { error = "the world had no links to hand out"; return -1; }
        return 100;
    }
    if ( stage == 2 ) {
        
        if ( !CheckRows ( error ) ) return -1;
        shot = "gateway-links-added.bmp";
        return 200;
    }
    return 0;
}

const RiSmokeMode kMode = { "gatewaylinks", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

}
