// ReImagined (ZephyrOS): smoke mode "startscreen" (tools/ci/smoke-linux.sh ... startscreen).
//
// The connecting animation under the glass theme: the nodes (your PC, key, lock, public access server) are
// built at their final places, must be drawn by the glass callbacks (no bitmaps, so no black boxes), and a
// screenshot (start-connecting) is taken for the baseline. They are removed again before the save / load trip.
// Then the Gateway link list (a glass window) is dragged by its frame and past both corners: it moves as one
// and stays wholly on screen.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "world/connection.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/ui/startdraw.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zshell.h"
#include "options/options.h"
#include "mmgr.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

struct Pos { std::string name; int x, y; };

// The Gateway window's buttons on screen (markers with no size are not part of it)
std::vector<Pos> LinkButtons ()
{
    std::vector<Pos> out;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name || b->width <= 0 || b->height <= 0 ) continue;
        if ( strncmp ( b->name, "linksscreen_", 12 ) != 0 && strncmp ( b->name, "riwin_rgrip", 11 ) != 0 ) continue;
        Pos p; p.name = b->name; p.x = b->x; p.y = b->y;
        out.push_back ( p );
    }
    return out;
}

void Drag ( int x0, int y0, int x1, int y1 )
{
    RiSmokePassiveMouse ( x0, y0 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x0, y0 );
    RiSmokeMouseMove ( x0 + ( x1 - x0 ) / 3, y0 + ( y1 - y0 ) / 3 );
    RiSmokeMouseMove ( x1, y1 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x1, y1 );
}

// Every button moved by the same amount (the whole window moved as one): that amount in dx, dy
bool MovedTogether ( const std::vector<Pos> &before, int &dx, int &dy, std::string &error )
{
    for ( size_t i = 0; i < before.size (); ++i ) {
        Button *b = EclGetButton ( (char *) before [i].name.c_str () );
        if ( !b ) { error = "a button of the Gateway window went away in a drag: " + before [i].name; return false; }
        int mx = b->x - before [i].x, my = b->y - before [i].y;
        if ( i == 0 ) { dx = mx; dy = my; }
        else if ( mx != dx || my != dy ) {
            char buf [200];
            snprintf ( buf, sizeof ( buf ), "%s moved by %d,%d but %s by %d,%d", before [i].name.c_str (), mx, my, before [0].name.c_str (), dx, dy );
            error = buf;
            return false;
        }
    }
    return true;
}

// The window's box (with its glass frame) is wholly on screen and below the menu bar
bool OnScreen ( const char *what, std::string &error )
{
    std::string key;
    int x, y, w, h;
    bool native;
    if ( !WindowLayoutPanelInfo ( 1, key, x, y, w, h, native ) ) { error = std::string ( "the Gateway window went away after " ) + what; return false; }
    int sw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), sh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    if ( x < 0 || y < WindowLayoutReservedTop () || x + w > sw || y + h > sh - WindowLayoutReservedBottom () ) {
        char buf [160];
        snprintf ( buf, sizeof ( buf ), "after %s the Gateway window is at %d,%d %dx%d, partly off the %dx%d screen", what, x, y, w, h, sw, sh );
        error = buf;
        return false;
    }
    std::vector<Pos> now = LinkButtons ();
    for ( size_t i = 0; i < now.size (); ++i )
        if ( now [i].x < 0 || now [i].y < 0 ) { error = std::string ( "after " ) + what + ", " + now [i].name + " is off screen (not drawn)"; return false; }
    return true;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) {
        // the city bonus box on the gateway map: pointing at a city must show its bonus and perk on screen
        Button *city = EclGetButton ( (char *) "nearestgateway_location 0" );
        if ( !city ) { error = "the gateway map is not showing"; return -1; }
        if ( !EclGetButton ( (char *) "nearestgateway_perks" ) ) { error = "no city bonus box on the gateway map"; return -1; }
        RiSmokePassiveMouse ( city->x + 3, city->y + 3 );
        shot = "gateway-perks.bmp";
        return 300;
    }
    stage -= 1;
    if ( stage == 0 ) {
        game->GetInterface ()->GetRemoteInterface ()->Remove ();       // an empty desktop, like the real start
        if ( !RiThemeGlassButtons () ) { RiSmokeLog ( "startscreen: no glass theme, nothing to check" ); return 0; }
        if ( !RiStartDemoBuild () ) { error = "start nodes were already there"; return -1; }
        return 400;
    }
    if ( stage == 1 ) {
        static const char *names [] = { "start_localhost", "start_key", "start_keylink", "start_lock", "start_locklink", "start_target", NULL };
        for ( int i = 0; names [i]; ++i )
            if ( !EclGetButton ( (char *) names [i] ) ) { error = std::string ( "missing button " ) + names [i]; return -1; }
        shot = "start-connecting.bmp";
        return 300;
    }
    if ( stage == 2 ) {
        RiStartDemoClear ();
        if ( EclGetButton ( "start_localhost" ) ) { error = "start nodes were not removed"; return -1; }
        // the Gateway link list (the home screen of the gateway) gets its glass window
        Player *p = game->GetWorld ()->GetPlayer ();
        p->GetConnection ()->Disconnect ();
        p->GetConnection ()->Reset ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
        return 400;
    }
    if ( stage == 3 ) {
        if ( !EclGetButton ( "linksscreen_link 0" ) ) { error = "the Gateway link list did not open"; return -1; }
        if ( !EclGetButton ( "linksscreen_panel" ) ) { error = "the link list has no glass panel"; return -1; }
        shot = "gateway-links.bmp";
        return 300;
    }
    if ( stage == 4 ) {
        // A fresh agent picks the Gateway window up by its glass frame (no edit mode) and drags it: the
        // whole window moves as one. Then into each corner and past it: it stops wholly on screen.
        std::string key;
        int x, y, w, h;
        bool native;
        if ( !WindowLayoutPanelInfo ( 1, key, x, y, w, h, native ) ) { error = "the Gateway link list is not a window"; return -1; }
        int fx = x + 10, fy = y + h / 2;                // in the frame left of the rows, clear of the edge that resizes
        char *top = EclGetButtonAtCoord ( fx, fy );
        if ( top && strncmp ( top, "linksscreen_", 12 ) == 0 ) { error = std::string ( "the glass frame is covered by " ) + top; return -1; }
        if ( WindowDragCursorAt ( fx, fy ) == GCI_CURSOR_HAND ) { error = "the glass frame shows a hand, as if it were a button"; return -1; }
        std::vector<Pos> before = LinkButtons ();
        if ( before.size () < 3 ) { error = "the Gateway window has fewer than 3 buttons"; return -1; }
        Drag ( fx, fy, fx + 40, fy + 20 );
        int dx = 0, dy = 0;
        if ( !MovedTogether ( before, dx, dy, error ) ) return -1;
        if ( dx != 40 || dy != 20 ) {
            char buf [96];
            snprintf ( buf, sizeof ( buf ), "dragging the Gateway window by its frame moved it by %d,%d, not 40,20", dx, dy );
            error = buf;
            return -1;
        }

        Button *title = EclGetButton ( (char *) "linksscreen_maintitle" );
        if ( !title ) { error = "the Gateway window has no title"; return -1; }
        if ( WindowDragCursorAt ( title->x + 10, title->y + title->height / 2 ) != GCI_CURSOR_MOVE ) { error = "the Gateway window's title does not show the move pointer"; return -1; }
        const int corners [2][2] = { { -3000, -3000 }, { 3000, 3000 } };
        const char *what [2] = { "a drag past the top-left corner", "a drag past the bottom-right corner" };
        for ( int c = 0; c < 2; ++c ) {
            title = EclGetButton ( (char *) "linksscreen_maintitle" );
            int tx = title->x + 10, ty = title->y + title->height / 2;
            before = LinkButtons ();
            Drag ( tx, ty, tx + corners [c][0], ty + corners [c][1] );
            if ( !MovedTogether ( before, dx, dy, error ) ) return -1;
            if ( !OnScreen ( what [c], error ) ) return -1;
            if ( dx == 0 && dy == 0 ) { error = std::string ( what [c] ) + " did not move the Gateway window"; return -1; }
        }
        WindowLayoutReset ();
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
        return 100;
    }
    if ( stage == 5 ) {
        // the Network app (large map) opens over the Gateway links
        if ( !ZosOpenApp ( "network" ) ) { error = "the Network app did not open"; return -1; }
        return 400;
    }
    if ( stage == 6 ) {
        shot = "network-over-links.bmp";
        return 300;
    }
    return 0;
}

const RiSmokeMode kMode = { "startscreen", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

}
