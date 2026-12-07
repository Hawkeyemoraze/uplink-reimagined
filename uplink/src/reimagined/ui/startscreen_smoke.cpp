// ReImagined (ZephyrOS): smoke mode "startscreen" (tools/ci/smoke-linux.sh ... startscreen).
//
// The connecting animation under the glass theme: the nodes (your PC, key, lock, public access server) are
// built at their final places, must be drawn by the glass callbacks (no bitmaps, so no black boxes), and a
// screenshot (start-connecting) is taken for the baseline. They are removed again before the save / load trip.

#include <string>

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
#include "reimagined/zephyr/zshell.h"
#include "mmgr.h"

void RiSmokePassiveMouse ( int x, int y );

namespace {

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
        // the Network app (large map) opens over the Gateway links
        if ( !ZosOpenApp ( "network" ) ) { error = "the Network app did not open"; return -1; }
        return 400;
    }
    if ( stage == 5 ) {
        shot = "network-over-links.bmp";
        return 300;
    }
    return 0;
}

const RiSmokeMode kMode = { "startscreen", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

}
