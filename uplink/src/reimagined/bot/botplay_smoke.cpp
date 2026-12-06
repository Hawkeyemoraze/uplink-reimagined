// ReImagined: smoke mode "botplay" (tools/ci/smoke-linux.sh build/linux/bin build/smoke botplay; tools\playtest.bat -Modes botplay).
//
// The player-bot (bot_play.cpp, bot_job.cpp, bot_shop.cpp, bot_ledger.cpp), on a new agent:
//   0 shop lists Password_Breaker and buys it, the ledger shows the spend (exact, by description)
//   1 the shortcut `job auto 1` finishes a contract: paid, a company hacked, the ledger shows the earning and the employer
//   2 real play: `play start`, then `play step` once a second: the bot must get through the login with the real
//     Password_Breaker (not just connect), and the attempt must end in some outcome (paid, traced, bailed or failed)
//     within the step budget. The outcome itself is not asserted: it depends on the world, and the point of real play is
//     that the trace can win.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/bot/bot.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/vlocation.h"
#include "reimagined/security/securityv2.h"
#include "reimagined/smoketest/smoketest.h"

#include "mmgr.h"

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [500]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static bool s_started = false, s_done = false;
static int s_calls = 0;
static std::string s_trail;

static int Stage ( int stage, std::string &, std::string &error )
{
    if ( stage == 0 ) {
        std::string shop = RiBotExecute ( "shop" );
        FAILIF ( shop.find ( "Password_Breaker|" ) == std::string::npos, "shop: %s", shop.substr ( 0, 200 ).c_str () );
        RiBotExecute ( "ledger reset" );
        std::string buy = RiBotExecute ( "buy Password_Breaker 1" );
        FAILIF ( buy.find ( "bought=1" ) == std::string::npos, "buy: %s", buy.c_str () );
        std::string lg = RiBotExecute ( "ledger" );
        FAILIF ( lg.find ( "spent|Uplink Corporation Software sales|1500|1" ) == std::string::npos, "ledger after the purchase: %s", lg.c_str () );
        {   // ReImagined: starter-safe targets never get a Security v2 puzzle
            CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
            int checked = 0, seen = 0, low = 0;
            for ( int i = 0; cu && i < cu->missions.Size (); ++i ) {
                Mission *m = cu->missions.GetData ( i );
                if ( !m ) continue; ++seen; if ( m->minuplinkrating > 2 ) continue; ++low;
                VLocation *vl = game->GetWorld ()->GetVLocation ( m->completionA ); Computer *t = vl ? vl->GetComputer () : NULL;
                if ( !t ) continue;
                FAILIF ( RiSecurityV2Install ( t, false ) != 0, "a starter job's target %s got a Security v2 puzzle", t->ip );
                ++checked;
            }
            RiSmokeLog ( "botplay: %d starter job targets are puzzle-free (board has %d jobs, %d at rating 2 or less)", checked, seen, low );
        }
        RiSmokeLog ( "botplay: shop and ledger agree on the purchase" );
        return 200;
    }
    if ( stage == 1 ) {
        std::string r = RiBotExecute ( "job auto 1" );
        FAILIF ( r.find ( "job=done" ) == std::string::npos, "shortcut job: %s", r.c_str () );
        std::string lg = RiBotExecute ( "ledger" );
        FAILIF ( lg.find ( "\njob|" ) == std::string::npos || lg.find ( "\nhacked|" ) == std::string::npos || lg.find ( "earned|" ) == std::string::npos, "ledger after the job: %s", lg.c_str () );
        RiSmokeLog ( "botplay: shortcut job paid and is in the ledger" );
        return 200;
    }
    // real play: start when the home screen has been up a few seconds, then one decision per call
    FAILIF ( ++s_calls > 240, "real play did not finish an attempt in 240 calls; last: %s", s_trail.c_str () );
    if ( !s_started ) {
        if ( s_calls == 1 ) {                     // the smoke harness leaves the agent on a server screen: go home like Disconnect does
            Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
            c->Disconnect (); c->Reset ();
            game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        }
        std::string r = RiBotExecute ( getenv ( "RI_BOTPLAY_HOPS" ) ? ( std::string ( "play start " ) + getenv ( "RI_BOTPLAY_HOPS" ) ).c_str () : "play start 5" );
        if ( r.compare ( 0, 7, "started" ) == 0 ) { s_started = true; RiSmokeLog ( "botplay: %s", r.c_str () ); }
        else FAILIF ( s_calls > 30, "play start still not possible after 30 calls: %s", r.c_str () );
        return 1000;
    }
    std::string r = RiBotExecute ( "play step" );
    s_trail = r.substr ( 0, 160 );
    if ( s_calls % 8 == 0 ) RiSmokeLog ( "botplay step %d: %s", s_calls, s_trail.c_str () );
    if ( r.find ( "outcome=" ) != std::string::npos ) {
        std::string st = RiBotExecute ( "play stats" );
        RiSmokeLog ( "botplay: %s | %s | %s", r.substr ( 0, 120 ).c_str (), st.substr ( 0, 160 ).c_str (), RiBotExecute ( "play log" ).substr ( 0, 300 ).c_str () );
        FAILIF ( st.find ( "attempts=1" ) == std::string::npos, "play stats: %s", st.c_str () );
        s_done = true;
        return 0;
    }
    return getenv ( "RI_BOTPLAY_MS" ) ? atoi ( getenv ( "RI_BOTPLAY_MS" ) ) : 1000;
}

static bool AfterLoad ( std::string &error )
{
    // the real play attempt ended before the save: the driver is idle and the ledger survived in memory
    std::string st = RiBotExecute ( "play stats" );
    if ( st.find ( "attempts=1" ) == std::string::npos ) { error = "play stats after load: " + st; return false; }
    return true;
}

static const RiSmokeMode kMode = { "botplay", Stage, AfterLoad, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );
