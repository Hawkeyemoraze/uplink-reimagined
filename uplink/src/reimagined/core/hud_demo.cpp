// ReImagined: demo script for the HUD toolbar and its Ops menu (see smoketest/demo.h).
//
//   RI_DEMO=hud tools/ci/smoke-linux.sh build/linux/bin build/smoke demo

#include <stdlib.h>
#include <string.h>
#include <string>

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/computer/computer.h"
#include "world/connection.h"
#include "world/generator/worldgenerator.h"
#include "world/player.h"
#include "world/world.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/legibility/legibility_ids.h"
#include "reimagined/smoketest/demo.h"

namespace {

const RiDemoStep kSteps [] = {
    { SCREEN_STATUS,   NULL,   3, "toolbar" },        // the bar with the Ops button, menu closed
    { SCREEN_STATUS,   "ops",  3, "ops-menu" },       // the Ops menu open
    { SCREEN_RI_RADAR, "ops",  3, "ops-radar" },      // a grouped screen open, its menu entry lit
};

// Connect to a bank so the toolbar is not hidden behind the gateway-selection map.
bool Prepare ( std::string &error )
{
    if ( getenv ( "RI_HUD_DEMO_CLASSIC" ) ) app->GetOptions ()->SetThemeName ( (char *) "graphics" );      // capture the Classic theme
    Computer *bank = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_PUBLICBANKSERVER );
    if ( !bank ) { error = "no bank in the generated world"; return false; }
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    c->Disconnect (); c->Reset (); c->AddVLocation ( bank->ip ); c->Connect ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    return true;
}

bool Show ( int, const char *page, std::string & )
{
    if ( page && strcmp ( page, "ops" ) == 0 ) RiHudOpsOpen ();
    return true;
}

const RiDemoScript kScript = { "hud", "the toolbar and the Ops menu", Prepare, Show, kSteps, 3 };
RI_REGISTER_DEMO ( kScript );

} // namespace
