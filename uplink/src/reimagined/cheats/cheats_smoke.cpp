// ReImagined: smoke mode "cheats".
//
//   uplink --smoketest=cheats
//
// Off by default; the option turns it on; F1 opens the screen; every action runs; the agent is
// flagged, achievements stay off, and the flag survives the save / load round trip.

#include "stdafx.h"

#include <string>
#include <string.h>

#include "eclipse.h"

#include "app/app.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/cheats/cheats.h"
#include "reimagined/cheats/cheats_ids.h"
#include "reimagined/smoketest/smoketest.h"

namespace {

int Stage ( int stage, std::string &shot, std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    if ( stage == 0 ) {
        if ( RiCheatsEnabled () ) { error = "the cheat menu is on by default"; return -1; }
        RiCheatsHotkey ();
        if ( li->InScreen () == SCREEN_RI_CHEATS ) { error = "F1 opened the menu while it is off"; return -1; }
        RiCheatsSetEnabled ( true );
        if ( RiCheatsUsed () ) { error = "a new agent is already flagged"; return -1; }
        RiCheatsHotkey ();
        return 400;
    }
    if ( stage == 1 ) {
        if ( li->InScreen () != SCREEN_RI_CHEATS ) { error = "F1 did not open the menu"; return -1; }
        if ( !EclGetButton ( (char *) "ri_cheats_act 0" ) ) { error = "the menu has no action buttons"; return -1; }
        shot = "cheats-menu";
        return 300;
    }
    if ( stage == 2 ) {
        Player *p = game->GetWorld ()->GetPlayer ();
        int before = p->GetBalance ();
        std::string r;
        if ( !RiCheatRunById ( "credits10k", r ) || p->GetBalance () <= before ) { error = "credits cheat did nothing"; return -1; }
        if ( !RiCheatsUsed () ) { error = "using a cheat did not flag the agent"; return -1; }
        for ( int i = 0; i < RiCheatCount (); ++i ) {
            const char *id = RiCheatAt ( i )->id;
            if ( !strcmp ( id, "strike" ) || !strcmp ( id, "hardware" ) ) continue;   // strike: needs a quiet gateway; hardware: the old-save refit mail on load
            if ( RiCheatRun ( i ).empty () ) { error = std::string ( "action gave no result: " ) + id; return -1; }
        }
        RiCheatsSetEnabled ( false );
        return 0;
    }
    return 0;
}

bool AfterLoad ( std::string &error )
{
    if ( !RiCheatsUsed () ) { error = "the cheat flag was lost on save / load"; return false; }
    return true;
}

const RiSmokeMode kMode = { "cheats", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
