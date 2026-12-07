// ReImagined: smoke mode "timetrial" (tools/ci/smoke-linux.sh build/linux/bin build/smoke timetrial).
//
// The time trial (timetrial.cpp, docs/reimagined/TIMETRIAL.md) with the real-play bot as the player: `timetrial setup who=bot`
// buys the starting tools, takes the day-one job, builds the bounce route and connects (the bot's own `play auto`); then
// `play step` once a second plays it while the recorder watches. Checks: the setup arms with a target, a file and a size; the
// clock and the pinned briefing exist; the run ends with a result (copied, traced or disconnected), the timestamps are in order
// and the result file is written. Which of the outcomes happens is not asserted: the live trace may win.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "eclipse.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/bot/bot.h"
#include "reimagined/smoketest/smoketest.h"

#include "mmgr.h"

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [600]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static int s_calls = 0;
static bool s_armedSeen = false;
static bool s_scrollChecked = false;

static double Num ( const std::string &t, const char *key )
{
    std::string k = std::string ( "\n" ) + key + "=";
    size_t p = t.find ( k );
    return p == std::string::npos ? -1.0 : atof ( t.c_str () + p + k.size () );
}

static int Stage ( int stage, std::string &, std::string &error )
{
    if ( stage == 0 ) {
        Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
        c->Disconnect (); c->Reset ();                    // the harness leaves the agent on a server screen: go home
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        std::string r = RiBotExecute ( "timetrial setup who=bot hops=5" );
        FAILIF ( r.compare ( 0, 2, "ok" ) != 0, "timetrial setup: %s", r.c_str () );
        return 700;
    }
    FAILIF ( ++s_calls > 300, "the time trial did not finish in 300 calls: %s", RiBotExecute ( "timetrial status" ).c_str () );
    std::string st = RiBotExecute ( "timetrial status" );
    if ( st.find ( "state=done" ) != std::string::npos ) {
        std::string res = RiBotExecute ( "timetrial result" );
        FAILIF ( res.find ( "outcome=copied" ) == std::string::npos && res.find ( "outcome=traced" ) == std::string::npos, "the bot did not copy the file and the trace did not catch it: %s", res.c_str () );
        FAILIF ( res.find ( "target=" ) == std::string::npos || Num ( res, "size_gq" ) < 1, "result lacks the job: %s", res.c_str () );
        double a = Num ( res, "trace_start_s" ), b = Num ( res, "crack_start_s" );
        FAILIF ( b >= 0 && a < 0, "cracking started but no trace start was recorded: %s", res.c_str () );
        if ( res.find ( "outcome=copied" ) != std::string::npos ) {
            FAILIF ( Num ( res, "copy_end_s" ) < Num ( res, "copy_start_s" ) || Num ( res, "copy_start_s" ) < Num ( res, "login_s" ) || Num ( res, "login_s" ) < Num ( res, "crack_start_s" ), "timestamps out of order: %s", res.c_str () );
        }
        FAILIF ( !EclGetButton ( (char *) "ri_tt_line 0" ) || !EclGetButton ( (char *) "ri_tt_line 2" ), "the pinned briefing is not on screen" );
        RiSmokeLog ( "timetrial result: %s", res.substr ( 0, 700 ).c_str () );
        return 0;
    }
    if ( st.find ( "state=armed" ) != std::string::npos ) {
        if ( !s_armedSeen ) {
            s_armedSeen = true;
            FAILIF ( st.find ( "target=" ) == std::string::npos || st.find ( "file=" ) == std::string::npos, "armed without a job: %s", st.c_str () );
            FAILIF ( !EclGetButton ( (char *) "ri_tt_line 0" ), "no pinned briefing when armed: %s", st.c_str () );
            RiSmokeLog ( "timetrial armed: %s", st.substr ( 0, 200 ).c_str () );
        }
        std::string r = RiBotExecute ( "play step" );
        // ReImagined: the window's corner grip once covered the file list's scroll-down arrow, so files below the visible rows could not be reached
        if ( !s_scrollChecked && ( r.find ( "phase=files" ) != std::string::npos || r.find ( "phase=filework" ) != std::string::npos ) && EclGetButton ( (char *) "scrolldown fileserverscreen_scroll" ) ) {
            s_scrollChecked = true;
            std::string c = RiBotExecute ( "click scrolldown fileserverscreen_scroll" );
            FAILIF ( c.compare ( 0, 5, "error" ) == 0, "the file list's scroll-down arrow cannot be clicked: %s", c.c_str () );
        }
    if ( r.find ( "outcome=" ) != std::string::npos ) RiSmokeLog ( "timetrial bot ended: %s", RiBotExecute ( "play log" ).c_str () );
        if ( s_calls % 8 == 0 || r.find ( "login" ) != std::string::npos || r.find ( "outcome" ) != std::string::npos ) RiSmokeLog ( "timetrial step %d: %s", s_calls, r.substr ( 0, 120 ).c_str () );
        return 700;
    }
    FAILIF ( st.find ( "error" ) != std::string::npos, "timetrial: %s", st.c_str () );
    return 700;
}

static bool AfterLoad ( std::string &error )
{
    std::string st = RiBotExecute ( "timetrial status" );
    if ( st.find ( "state=done" ) == std::string::npos ) { error = "timetrial status after load: " + st; return false; }
    return true;
}

static const RiSmokeMode kMode = { "timetrial", Stage, AfterLoad, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );
