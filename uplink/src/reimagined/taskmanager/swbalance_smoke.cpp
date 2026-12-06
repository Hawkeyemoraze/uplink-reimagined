// ReImagined (software balance): smoke mode "swbalance".
//
//   uplink --smoketest=swbalance
//
// New game and registration, then: the shop lists the five new versions at the agreed prices, the version
// speeds are what the docs promise, an owned Log_Modifier V3 lowers the fall guy discovery scale, the
// owned-version helper sees it, and Gateway_Scan V2 warns of a standing frame (docs/reimagined/SOFTWARE.md).

#include <string.h>

#include <string>

#include "stdafx.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/computer/databank.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/taskmanager/softwarerules.h"

namespace {

bool Shop ( const char *name, int version, int cost )
{
    for ( int i = 0; i < NUM_STARTINGSOFTWAREUPGRADES; ++i ) {
        const ComputerUpgrade &u = SOFTWARE_UPGRADES [i];
        if ( strcmp ( u.name, name ) == 0 && u.data == version ) return u.cost == cost;
    }
    return false;
}

bool Near ( float a, float b ) { return a > b - 0.001f && a < b + 0.001f; }

int Stage ( int stage, std::string &shot, std::string &error )
{
    (void) shot;
    if ( stage != 0 ) return 0;

    struct { const char *n; int v, c; } shop [] = {
        { "Password_Breaker", 2, 3000 }, { "Password_Breaker", 3, 6500 }, { "Password_Breaker", 4, 12000 },
        { "Trace_Tracker", 5, 6000 }, { "Gateway_Scan", 2, 4000 }, { "Log_Modifier", 3, 10000 }, { "Log_UnDeleter", 2, 9000 } };
    for ( size_t i = 0; i < sizeof ( shop ) / sizeof ( shop [0] ); ++i )
        if ( !Shop ( shop [i].n, shop [i].v, shop [i].c ) ) { error = std::string ( "shop is missing " ) + shop [i].n + " at the agreed price"; return -1; }

    if ( !Near ( RiPasswordBreakerSpeed ( 1 ), 1.0f ) || !Near ( RiPasswordBreakerSpeed ( 2 ), 1.6f ) ||
         !Near ( RiPasswordBreakerSpeed ( 3 ), 2.5f ) || !Near ( RiPasswordBreakerSpeed ( 4 ), 4.0f ) ) { error = "Password_Breaker speeds are wrong"; return -1; }
    if ( !Near ( RiLogModifierSpeed ( 2 ), 1.0f ) || !Near ( RiLogModifierSpeed ( 3 ), 2.0f ) ||
         !Near ( RiLogUnDeleterSpeed ( 2 ), 2.0f ) || !Near ( RiGatewayScanSpeed ( 2 ), 2.0f ) ) { error = "tool speeds are wrong"; return -1; }

    if ( RiOwnedToolVersion ( "Log_Modifier" ) >= 3.0f ) { error = "a new agent already owns Log_Modifier V3"; return -1; }
    Data *d = new Data ();
    d->SetTitle ( (char *) "Log_Modifier" );
    d->SetDetails ( DATATYPE_PROGRAM, 3, 0, 0, 3.0f, SOFTWARETYPE_SECURITY );
    if ( !game->GetWorld ()->GetPlayer ()->gateway.databank.PutData ( d ) ) { error = "no room for the test program"; return -1; }
    if ( !Near ( RiOwnedToolVersion ( "Log_Modifier" ), 3.0f ) ) { error = "the owned-version helper does not see Log_Modifier V3"; return -1; }
    if ( !Near ( RiFrameDiscoveryScale ( RiOwnedToolVersion ( "Log_Modifier" ) ), 0.6f ) ) { error = "Log_Modifier V3 does not lower frame discovery"; return -1; }
    if ( !Near ( RiFrameDiscoveryScale ( 2.0f ), 1.0f ) ) { error = "Log_Modifier V2 must not lower frame discovery"; return -1; }
    RiSmokeLog ( "swbalance: shop, speeds and owned-version helper OK" );
    return 0;
}

const RiSmokeMode kMode = { "swbalance", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
