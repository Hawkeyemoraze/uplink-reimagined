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
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/bot/bot.h"
#include "reimagined/core/saveext.h"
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
bool       s_penaltyPending = false;        // a loaded save was over halfway through a trace
int        s_savedProgress = 0, s_savedHops = 0;   // what the save said (bot report)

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

void RiPursuitExpireLockout () { if ( s_lockoutAt ) s_lockoutAt = RiBounceSecondNow () - 1; }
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

// ---- save block "PURSUIT.state" v1 -------------------------------------------------------------------
// int inProgress, progress, hops, responded, lastResponse, lockoutSecondsLeft, n; n x { int len, bytes }
static void PutI ( FILE *f, int v ) { int32_t x = v; fwrite ( &x, 4, 1, f ); }
static bool GetI ( FILE *f, int &v ) { int32_t x; if ( fread ( &x, 4, 1, f ) != 1 ) return false; v = x; return true; }

static void Pursuit_Save ( FILE *file )
{
    Player *player = game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL;
    Connection *c = player && player->IsConnected () ? player->GetConnection () : NULL;
    PutI ( file, c && c->TraceInProgress () ? 1 : 0 );
    PutI ( file, c ? c->traceprogress : 0 );
    PutI ( file, c ? c->GetSize () : 0 );
    PutI ( file, s_responded ? 1 : 0 );
    PutI ( file, s_lastResponse );
    PutI ( file, s_lockoutAt ? (int) ( s_lockoutAt - RiBounceSecondNow () ) : 0 );
    PutI ( file, (int) s_compromised.size () );
    for ( std::set<std::string>::const_iterator i = s_compromised.begin (); i != s_compromised.end (); ++i ) {
        PutI ( file, (int) i->size () );
        fwrite ( i->data (), 1, i->size (), file );
    }
}

static bool Pursuit_Load ( FILE *file, int version )
{
    if ( version != 1 ) return false;
    int inProgress, progress, hops, responded, last, lockout, n;
    if ( !GetI ( file, inProgress ) || !GetI ( file, progress ) || !GetI ( file, hops ) || !GetI ( file, responded ) ||
         !GetI ( file, last ) || !GetI ( file, lockout ) || !GetI ( file, n ) || n < 0 || n > 64 ) return false;
    std::set<std::string> set;
    for ( int i = 0; i < n; ++i ) {
        int len;
        if ( !GetI ( file, len ) || len < 0 || len > 64 ) return false;
        std::string ip ( (size_t) len, '\0' );
        if ( len && fread ( &ip [0], 1, (size_t) len, file ) != (size_t) len ) return false;
        set.insert ( ip );
    }
    s_compromised = set;
    s_responded = responded != 0;
    s_lastResponse = last;
    s_lockoutAt = 0;                                    // login drops the connection; the countdown cannot continue
    s_savedProgress = progress;
    s_savedHops = hops;
    s_penaltyPending = inProgress != 0 && hops > 1 && progress * 2 >= hops - 1;
    return true;
}

static void Pursuit_Reset ()
{
    RiPursuitOnConnect ();
    s_penaltyPending = false;
    s_savedProgress = s_savedHops = 0;
}

RI_REGISTER_SAVE_EXTENSION ( "PURSUIT.state", 1, Pursuit_Save, Pursuit_Load, Pursuit_Reset );

bool RiPursuitPenaltyPending () { return s_penaltyPending; }
std::string RiPursuitSavedInfo ()
{
    char buf [96];
    snprintf ( buf, sizeof buf, "saved_progress=%d\nsaved_hops=%d\npenalty_pending=%d\n", s_savedProgress, s_savedHops, s_penaltyPending ? 1 : 0 );
    return buf;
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
    if ( s_penaltyPending ) {
        // the save was taken with the trace over halfway: cutting the line cost you
        s_penaltyPending = false;
        RiHeatAdd ( "feds", 5 + RiHeatTier ( "feds" ), "trace interrupted by a save" );
        Note ( UT ( "reimagined.pursuit.interrupted", "You dropped out mid-trace. The authorities noticed." ) );
    }
    if ( !s_lockoutAt ) return;
    Player *player = ThePlayer ();
    if ( !player->IsConnected () ) { s_lockoutAt = 0; return; }
    if ( RiBounceSecondNow () >= s_lockoutAt ) {
        s_lockoutAt = 0;
        player->GetConnection ()->Disconnect ();
        player->GetConnection ()->Reset ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();     // the screen must follow the dropped line, as in the bounce drop
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 1 );
    }
}

std::string RiPursuitReport ()
{
    Player *player = ThePlayer ();
    if ( !player->IsConnected () ) return "connected=0\n" + RiPursuitSavedInfo ();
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
