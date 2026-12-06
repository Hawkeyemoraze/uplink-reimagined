// ReImagined: real-time trace pursuit, game side. See docs/reimagined/PURSUIT.md.

#include <stdio.h>
#include <string.h>
#include <set>
#include <string>

#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/generator/numbergenerator.h"
#include "world/computer/computer.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "app/opengl_interface.h"
#include "eclipse.h"

#include "reimagined/bot/bot.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/pursuit/pursuitrules.h"
#include "reimagined/pursuit/pursuit_game.h"

namespace {

std::set<std::string> s_compromised;
bool       s_responded = false;
int        s_lastResponse = RI_PURSUIT_RESP_NONE;
long long  s_lockoutAt = 0;                 // absolute game second, 0 = none
double     s_lastFactor = 1.0;

Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

Computer *ComputerAt ( const char *ip )
{
    VLocation *vl = ip ? game->GetWorld ()->GetVLocation ( (char *) ip ) : NULL;
    return vl ? vl->GetComputer () : NULL;
}

int SecuritySystems ( Computer *comp )
{
    int n = 0;
    if ( !comp ) return 0;
    for ( int i = 0; i < comp->security.NumSystems (); ++i ) {
        SecuritySystem *s = comp->security.GetSystem ( i );
        if ( s && s->enabled && !s->bypassed ) ++n;
    }
    return n;
}

void Note ( const char *text )
{
    if ( *RiSmokeModeName () ) return;      // keep pop-ups out of scripted runs
    create_msgbox ( (char *) UT ( "reimagined.pursuit.title", "Trace" ), (char *) text );
}

} // namespace

float RiPursuitHopFactor ( const char *tracerIP, const char *routerIP )
{
    RiPursuitInputs in;
    in.securitySystems = SecuritySystems ( ComputerAt ( tracerIP ) );
    in.gatewayCpu = ThePlayer ()->gateway.GetCPUSpeed ();
    in.heatTier = RiHeatTier ( "feds" );
    in.compromised = routerIP && RiPursuitIsCompromised ( routerIP );
    s_lastFactor = RiPursuitFactor ( in );
    return (float) s_lastFactor;
}

bool RiPursuitIsCompromised ( const char *ip ) { return ip && s_compromised.count ( ip ) > 0; }
void RiPursuitCompromise ( const char *ip ) { if ( ip ) s_compromised.insert ( ip ); }
int  RiPursuitLastResponse () { return s_lastResponse; }

void RiPursuitOnConnect ()
{
    s_compromised.clear ();
    s_responded = false;
    s_lastResponse = RI_PURSUIT_RESP_NONE;
    s_lockoutAt = 0;
}

bool RiPursuitForceResponse ( int response, std::string &err )
{
    Player *player = ThePlayer ();
    if ( !player->IsConnected () ) { err = "not connected"; return false; }
    Connection *c = player->GetConnection ();
    switch ( response ) {
        case RI_PURSUIT_RESP_TIPOFF:
            RiHeatAdd ( "feds", 5 + RiHeatTier ( "feds" ), "trace tip-off" );
            Note ( UT ( "reimagined.pursuit.tipoff", "The target tipped off the authorities." ) );
            break;
        case RI_PURSUIT_RESP_REROUTE:
            if ( c->GetSize () < 3 ) { err = "no bounce hop to knock offline"; return false; }
            RiBounceDropHop ( c->vlocations.GetData ( 1 + NumberGenerator::RandomNumber ( c->GetSize () - 2 ) ) );
            break;
        case RI_PURSUIT_RESP_LOCKOUT:
            s_lockoutAt = RiBounceSecondNow () + 20;
            Note ( UT ( "reimagined.pursuit.lockout", "The target locked your account. You will be dropped in 20 seconds." ) );
            break;
        default:
            err = "unknown response";
            return false;
    }
    s_lastResponse = response;
    return true;
}

void RiPursuitOnHop ( Connection *connection, const char *hopIp )
{
    if ( !connection || !hopIp ) return;
    int tier = RiHeatTier ( "feds" );
    // a hop may be compromised as the trace reaches the next one; never your own nodes, never the gateway
    int idx = connection->GetSize () - connection->traceprogress - 1;        // the hop traced next
    if ( idx > 0 && idx < connection->GetSize () - 1 ) {
        const char *next = connection->vlocations.GetData ( idx );
        if ( next && RiBounceOwned ( next ) == RI_BOUNCE_OWN_NONE &&
             NumberGenerator::RandomUniformNumber () < RiPursuitCompromiseChance ( tier ) )
            RiPursuitCompromise ( next );
    }
    // half way: the target answers back, once
    if ( !s_responded && connection->traceprogress * 2 >= connection->GetSize () - 1 ) {
        s_responded = true;
        int resp = RiPursuitPickResponse ( NumberGenerator::RandomUniformNumber (), tier,
                                           SecuritySystems ( ComputerAt ( connection->GetTarget () ) ) );
        std::string err;
        if ( resp != RI_PURSUIT_RESP_NONE ) RiPursuitForceResponse ( resp, err );
    }
}

void RiPursuitUpdate ()
{
    if ( !s_lockoutAt ) return;
    Player *player = ThePlayer ();
    if ( !player->IsConnected () ) { s_lockoutAt = 0; return; }
    if ( RiBounceSecondNow () >= s_lockoutAt ) {
        s_lockoutAt = 0;
        player->GetConnection ()->Disconnect ();
        player->GetConnection ()->Reset ();
    }
}

std::string RiPursuitReport ()
{
    Player *player = ThePlayer ();
    if ( !player->IsConnected () ) return "connected=0\n";
    Connection *c = player->GetConnection ();
    char buf [256];
    snprintf ( buf, sizeof buf, "hops=%d\ntrace=%d\nprogress=%d\nfeds_tier=%d\ncpu=%d\nfactor=%.3f\nresponse=%s\nlockout_in=%lld\n",
               c->GetSize (), c->TraceInProgress () ? 1 : 0, c->traceprogress, RiHeatTier ( "feds" ),
               player->gateway.GetCPUSpeed (), s_lastFactor, RiPursuitResponseName ( s_lastResponse ),
               s_lockoutAt ? s_lockoutAt - RiBounceSecondNow () : 0LL );
    std::string out = buf;
    if ( c->TraceInProgress () && c->traceprogress < c->GetSize () - 1 ) {
        snprintf ( buf, sizeof buf, "remaining_seconds=%d\n", player->TimeRemaining () );
        out += buf;
    }
    for ( int i = 0; i < c->GetSize (); ++i ) {
        const char *ip = c->vlocations.GetData ( i );
        snprintf ( buf, sizeof buf, "hop%d=%s|%s|%s\n", i, ip, RiPursuitIsCompromised ( ip ) ? "compromised" : "ok",
                   i >= c->GetSize () - c->traceprogress - 1 ? "traced" : "clear" );
        out += buf;
    }
    return out;
}

// ---- bot commands ------------------------------------------------------------------------------------
// trace                      the pursuit state
// trace compromise <ip>      compromise a hop
// trace respond <name>       force a target response (tipoff, reroute, lockout)
// trace begin                start the trace now
static std::string CmdTrace ( const std::string &args )
{
    if ( !ThePlayer () ) return "error: no game running\n";
    if ( args.empty () ) return RiPursuitReport ();
    if ( args.compare ( 0, 11, "compromise " ) == 0 ) { RiPursuitCompromise ( args.c_str () + 11 ); return "ok\n"; }
    if ( args.compare ( 0, 8, "respond " ) == 0 ) {
        int r = RiPursuitResponseFromName ( args.c_str () + 8 );
        std::string err;
        if ( r == RI_PURSUIT_RESP_NONE ) return "error: use tipoff, reroute or lockout\n";
        return RiPursuitForceResponse ( r, err ) ? "ok\n" : "error: " + err + "\n";
    }
    if ( args == "begin" ) {
        if ( !ThePlayer ()->IsConnected () ) return "error: not connected\n";
        ThePlayer ()->GetConnection ()->BeginTrace ();
        return "ok\n";
    }
    return "error: trace [compromise <ip> | respond <name> | begin]\n";
}

void RiPursuit_RegisterBot () { RiBotRegisterCommand ( "trace", CmdTrace ); }
