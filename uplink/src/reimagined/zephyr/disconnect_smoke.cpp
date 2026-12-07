// ReImagined (ZephyrOS): bot command "disconnect" and smoke mode "disconnect" (tools/ci/smoke-linux.sh ... disconnect).
//
// The menu bar has a one-click Disconnect (and Ctrl+D) while connected. The smoke mode connects to the public access
// server, checks the button is there (screenshot disconnect-bar), clicks it through the real mouse handler, then
// connects again and uses Ctrl+D. Each must end the connection through Connection::Disconnect and show the
// "disconnected" screen; offline there is no button.
//
// Bot: `disconnect` (calls ZosDisconnect), `disconnect click` (the menu bar button), `disconnect key` (Ctrl+D),
// `disconnect status` (connected=0|1 button=x,y,w,h).

#include <stdio.h>
#include <string.h>
#include <string>

#include "gucci.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "game/data/data.h"
#include "world/vlocation.h"

#include "reimagined/bot/bot.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/zephyr/zshell.h"
#include "mmgr.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokePassiveMouse ( int x, int y );
void RiSmokeKey ( unsigned char key );

namespace {

bool Connected () { return game->GetWorld ()->GetPlayer ()->IsConnected (); }

bool ConnectToPublicServer ()
{
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    c->Reset ();
    c->AddVLocation ( (char *) IP_UPLINKPUBLICACCESSSERVER );
    c->Connect ();
    return Connected ();
}

bool ClickButton ()
{
    ZRect r = ZosDisconnectRect ();
    if ( r.w <= 0 ) return false;
    int x = r.x + r.w / 2, y = r.y + r.h / 2;
    RiSmokePassiveMouse ( x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x, y );
    return true;
}

std::string BotDisconnect ( const std::string &args )
{
    char buf [160];
    if ( args == "status" ) {
        ZRect r = ZosDisconnectRect ();
        snprintf ( buf, sizeof ( buf ), "connected=%d button=%d,%d,%d,%d\n", Connected () ? 1 : 0, r.x, r.y, r.w, r.h );
        return buf;
    }
    if ( !Connected () ) return "error: not connected\n";
    if ( args == "click" ) { if ( !ClickButton () ) return "error: no Disconnect button on the menu bar\n"; }
    else if ( args == "key" ) RiSmokeKey ( 4 );
    else ZosDisconnect ();
    return Connected () ? "error: still connected\n" : "disconnected\n";
}

struct Registrar { Registrar () { RiBotRegisterCommand ( "disconnect", BotDisconnect ); } };
Registrar g_reg;

int Stage ( int stage, std::string &shot, std::string &error )
{
    switch ( stage ) {
        case 0:
            // registration leaves the agent connected to the public access server
            if ( !Connected () && !ConnectToPublicServer () ) { error = "could not connect to the public access server"; return -1; }
            return 300;
        case 1:
            if ( !Connected () ) { error = "connection did not stay up"; return -1; }
            if ( ZosDisconnectRect ().w <= 0 ) { error = "no Disconnect button on the menu bar while connected"; return -1; }
            shot = "disconnect-bar.bmp";
            return 300;
        case 2:
            if ( !ClickButton () ) { error = "could not click the Disconnect button"; return -1; }
            if ( Connected () ) { error = "clicking Disconnect did not end the connection"; return -1; }
            if ( ZosDisconnectRect ().w > 0 ) { error = "the Disconnect button stayed after disconnecting"; return -1; }
            if ( ZosDisconnect () ) { error = "ZosDisconnect worked while offline"; return -1; }
            if ( !ConnectToPublicServer () ) { error = "could not reconnect"; return -1; }
            return 300;
        case 3:
            if ( !Connected () ) { error = "reconnect did not stay up"; return -1; }
            RiSmokeKey ( 4 );               // Ctrl+D
            if ( Connected () ) { error = "Ctrl+D did not end the connection"; return -1; }
            return 0;
    }
    return 0;
}

const RiSmokeMode kMode = { "disconnect", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

}
