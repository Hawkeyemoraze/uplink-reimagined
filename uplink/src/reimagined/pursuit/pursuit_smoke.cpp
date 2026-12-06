// ReImagined (trace pursuit): smoke mode "pursuit".   uplink --smoketest=pursuit
//
// Real engine paths: a 3 hop route, the trace begun and walked hop by hop with a scripted heat tier,
// a compromised hop passed faster, each target response forced (tip-off raises feds heat, reroute
// knocks a hop offline, lockout drops the connection), and the bot "trace" report.

#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/pursuit/pursuitrules.h"
#include "reimagined/pursuit/pursuit_game.h"

namespace {

std::string s_markedHop;

Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

bool Dial ( std::string &error )
{
    Connection *c = ThePlayer ()->GetConnection ();
    c->Disconnect (); c->Reset ();
    const char *target = IP_UPLINKINTERNALSERVICES;
    std::vector<std::string> ips;
    RiBouncePlanResult r;
    std::string err;
    if ( !RiBouncePlanRoute ( target, RI_BOUNCE_PLAN_TRACE, 3, ips, r, err ) || ips.size () < 4 ) { error = "could not plan a 3 hop route"; return false; }
    for ( size_t i = 1; i < ips.size (); ++i ) c->AddVLocation ( (char *) ips [i].c_str () );
    c->Connect ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    return ThePlayer ()->IsConnected ();
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    Connection *c = ThePlayer ()->GetConnection ();
    std::string err;
    switch ( stage ) {
    case 0: {
        if ( !Dial ( error ) ) { if ( error.empty () ) error = "not connected"; return -1; }
        RiHeatClear ();
        // calm: never faster than vanilla
        if ( RiPursuitHopFactor ( c->GetTarget (), c->vlocations.GetData ( 1 ) ) < 1.0f ) { error = "a cold trace was sped up"; return -1; }
        // hot: tier 4
        RiHeatRaiseToTier ( "feds", 4, "pursuit smoke" );
        float hot = RiPursuitHopFactor ( c->GetTarget (), c->vlocations.GetData ( 1 ) );
        RiPursuitCompromise ( c->vlocations.GetData ( 1 ) );
        float comp = RiPursuitHopFactor ( c->GetTarget (), c->vlocations.GetData ( 1 ) );
        RiSmokeLog ( "pursuit: hot factor %.2f, compromised %.2f", hot, comp );
        if ( !( hot < 1.0f ) || !( comp < hot ) ) { error = "heat or compromise did not speed the trace"; return -1; }
        c->BeginTrace ();
        if ( !c->TraceInProgress () ) { error = "the trace did not begin"; return -1; }
        std::string rep = RiPursuitReport ();
        if ( rep.find ( "hop1=" ) == std::string::npos || rep.find ( "|compromised|" ) == std::string::npos ) { error = "report lacks hops"; return -1; }
        return 500;
    }
    case 1: {
        int feds = RiHeatGet ( "feds" );
        if ( !RiPursuitForceResponse ( RI_PURSUIT_RESP_TIPOFF, err ) ) { error = err; return -1; }
        if ( RiHeatGet ( "feds" ) <= feds ) { error = "tip-off did not raise feds heat"; return -1; }
        if ( !RiPursuitForceResponse ( RI_PURSUIT_RESP_REROUTE, err ) ) { error = err; return -1; }
        if ( !RiBounceReroute ( err ) ) { error = "reroute failed: " + err; return -1; }
        if ( !RiPursuitForceResponse ( RI_PURSUIT_RESP_LOCKOUT, err ) ) { error = err; return -1; }
        RiPursuitUpdate ();
        if ( !ThePlayer ()->IsConnected () ) { error = "lockout fired too early"; return -1; }
        RiPursuitExpireLockout ();
        RiPursuitUpdate ();
        if ( ThePlayer ()->IsConnected () ) { error = "the lockout did not drop the line"; return -1; }
        shot = "pursuit.bmp";
        return 500;
    }
    case 2: {
        // leave a trace over halfway running: the harness saves, logs out and loads next
        RiHeatClear ();
        if ( !Dial ( error ) ) { if ( error.empty () ) error = "not connected"; return -1; }
        c->BeginTrace ();
        c->traceprogress = c->GetSize () / 2;
        s_markedHop = c->vlocations.GetData ( 1 );
        RiPursuitCompromise ( s_markedHop.c_str () );
        return 200;
    }
    default:
        return 0;
    }
}

bool AfterLoad ( std::string &error )
{
    if ( !RiPursuitPenaltyPending () ) { error = "the interrupted trace was not remembered"; return false; }
    if ( !RiPursuitIsCompromised ( s_markedHop.c_str () ) ) { error = "the compromised hop was lost"; return false; }
    RiPursuitUpdate ();
    if ( RiPursuitPenaltyPending () || RiHeatGet ( "feds" ) <= 0 ) { error = "no penalty was applied for the interrupted trace"; return false; }
    RiSmokeLog ( "pursuit after load: penalty applied (feds heat %d)", RiHeatGet ( "feds" ) );
    return true;
}

const RiSmokeMode kMode = { "pursuit", Stage, AfterLoad, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
