// ReImagined: bounce routing, game side. See bounce_game.h.

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include <string>
#include <vector>

#include "app/globals.h"
#include "app/serialise.h"
#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/logbank.h"
#include "world/generator/numbergenerator.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "app/opengl_interface.h"
#include "eclipse.h"
#include "reimagined/core/hudbuttons.h"
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "world/computer/computerscreen/menuscreen.h"

#include "reimagined/core/saveext.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/localization/localization.h"
#include "reimagined/routes/routes.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/pentest/pentest.h"
#include "reimagined/core/hooks.h"
#include "reimagined/missions/hubs.h"
#include "reimagined/bounce/bounce_ids.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/economy/econ_game.h"      // ReImagined (Batch 4): line plans and uplinks

// ---- config and state ----------------------------------------------------------------------

static RiBounceConfig g_conf;
static bool           g_confLoaded = false;
static RiBounceState  g_state;

static void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    g_conf.Apply ( root, source, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

const RiBounceConfig &RiBounceConf ()
{
    if ( !g_confLoaded ) {
        g_confLoaded = true;
        g_conf.Reset ();
        RiForEachDataFile ( "data/bounce/", DataFileFn, NULL );
    }
    return g_conf;
}

RiBounceState &RiBounceGetState () { return g_state; }

bool RiBounceEnforced () { return RiDiff ( "bounce_knowledge" ) >= 0.5f; }

static void Bounce_Save  ( FILE *file )               { g_state.Save ( file ); }
static bool Bounce_Load  ( FILE *file, int version )  { return g_state.Load ( file, version ); }
static void Bounce_Reset ()                           { g_state.Reset (); }

RI_REGISTER_SAVE_EXTENSION ( "A4.bounce", RI_BOUNCE_STATE_VERSION, Bounce_Save, Bounce_Load, Bounce_Reset );

// ---- facts ------------------------------------------------------------------------------------

static Computer *ComputerAt ( const char *ip )
{
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    return vl ? vl->GetComputer () : NULL;
}

int RiBounceOwned ( const char *ip )
{
    if ( !ip || !*ip ) return RI_BOUNCE_OWN_NONE;
    if ( RiBotFindNode ( ip ) >= 0 ) return RI_BOUNCE_OWN_BOTNET;

    const RiPentestState &pt = RiPentestGetState ();
    for ( size_t a = 0; a < pt.audits.size (); ++a ) {
        if ( pt.audits [a].ip != ip ) continue;
        for ( size_t f = 0; f < pt.audits [a].findings.size (); ++f ) {
            int s = pt.audits [a].findings [f].state;
            if ( s == RI_PT_FS_WITHHELD || s == RI_PT_FS_SOLD ) return RI_BOUNCE_OWN_BACKDOOR;
        }
    }

    std::string prefix = std::string ( ip ) + "|";
    const RiC7State &c7 = RiC7Get ();
    for ( size_t i = 0; i < c7.implants.size (); ++i )
        for ( size_t d = 0; d < c7.implants [i].doors.size (); ++d )
            if ( c7.implants [i].doors [d].compare ( 0, prefix.size (), prefix ) == 0 ) return RI_BOUNCE_OWN_BACKDOOR;

    return RI_BOUNCE_OWN_NONE;
}

static bool FrontScreenNeedsLogin ( Computer *comp )
{
    ComputerScreen *cs = comp->GetComputerScreen ( 0 );
    if ( !cs ) return false;
    switch ( cs->GetOBJECTID () ) {
        case OID_GENERICSCREEN:
        case OID_MESSAGESCREEN:
        case OID_MENUSCREEN:
        case OID_LINKSSCREEN:
        case OID_BBSSCREEN:
            return false;
        default:
            return true;
    }
}

RiBounceFacts RiBounceFactsFor ( const char *ip, const char *targetIp )
{
    RiBounceFacts f;
    f.ip = ip ? ip : "";
    Player *player = game->GetWorld ()->GetPlayer ();
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) f.ip.c_str () );
    Computer *comp = vl ? vl->GetComputer () : NULL;

    f.known = vl && player->HasLink ( (char *) f.ip.c_str () );
    if ( vl ) { f.x = vl->x; f.y = vl->y; }
    if ( comp ) {
        f.type = comp->TYPE;
        f.frontLogin = FrontScreenNeedsLogin ( comp );
        for ( int i = 0; i < comp->security.NumSystems (); ++i ) {
            SecuritySystem *ss = comp->security.GetSystem ( i );
            if ( ss ) f.guard += ss->level;
        }
        Company *co = game->GetWorld ()->GetCompany ( comp->companyname );
        f.government = ( co && co->TYPE == COMPANYTYPE_GOVERNMENT ) || strcmp ( comp->companyname, "Government" ) == 0;
    }
    f.access = player->HasAccount ( (char *) f.ip.c_str () );
    f.remembered = RiCredGet ( f.ip.c_str () ) != NULL;
    f.owned = RiBounceOwned ( f.ip.c_str () );
    f.patched = g_state.IsPatched ( f.ip );
    f.offline = g_state.IsOffline ( f.ip, RiC7MinuteNow () );
    if ( targetIp && *targetIp && vl && ComputerAt ( targetIp ) && f.ip != targetIp )
        f.traceSeconds = Player::TimeToTrace ( (char *) targetIp, (char *) f.ip.c_str () );
    return f;
}

// ---- route checks ---------------------------------------------------------------------------------

std::string RiBounceReasonText ( int reason, const char *ip )
{
    Computer *comp = ComputerAt ( ip );
    std::string who = comp ? comp->name : ( ip ? ip : "" );
    const char *why;
    switch ( reason ) {
        case RI_BOUNCE_OK:        return "";
        case RI_BOUNCE_UNKNOWN:   why = UT ( "reimagined.bounce.why_unknown", "you have not discovered this server, so you cannot bounce through it." ); break;
        case RI_BOUNCE_NEEDLOGIN: why = UT ( "reimagined.bounce.why_login", "you need a login here to bounce through it: an account, a code, or your own node." ); break;
        case RI_BOUNCE_NEEDADMIN: why = UT ( "reimagined.bounce.why_admin", "only admin access or your own node here lets you bounce through it." ); break;
        case RI_BOUNCE_OFFLINE:   why = UT ( "reimagined.bounce.why_offline", "this server is offline." ); break;
        default:                  why = "?"; break;
    }
    return who + ": " + why;
}

bool RiBounceCheckRoute ( const std::vector<std::string> &ips, std::string &err )
{
    err.clear ();
    const RiAnonymizer *anon = RiBounceActiveAnonymizer ();
    if ( anon && !game->GetWorld ()->GetPlayer ()->IsConnected () && g_state.IsOffline ( "anon:" + anon->id, RiC7MinuteNow () ) ) {
        char buf [200];
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.anon_down", "Your {1} is down for now. Stop renting it, or wait." ), anon->name.c_str () );
        err = buf;
        return false;
    }
    const RiBounceConfig &c = RiBounceConf ();
    bool enforce = RiBounceEnforced ();
    for ( size_t i = 1; i + 1 < ips.size (); ++i ) {
        RiBounceFacts f = RiBounceFactsFor ( ips [i].c_str (), NULL );
        int r = RiBounceCheck ( c, f, enforce );
        if ( r != RI_BOUNCE_OK ) {
            err = RiBounceReasonText ( r, ips [i].c_str () );
            return false;
        }
    }
    return true;
}

void RiBouncePlayerRouteIps ( std::vector<std::string> &ips )
{
    ips.clear ();
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    for ( int i = 0; i < c->vlocations.Size (); ++i )
        if ( c->vlocations.ValidIndex ( i ) ) ips.push_back ( c->vlocations.GetData ( i ) );
}

bool RiBounceCheckPlayerRoute ( std::string &err )
{
    std::vector<std::string> ips;
    RiBouncePlayerRouteIps ( ips );
    return RiBounceCheckRoute ( ips, err );
}

// ---- planner and route facts ------------------------------------------------------------------------

std::string RiBounceFormatSeconds ( double seconds )
{
    int s = (int) ( seconds + 0.5 );
    char buf [32];
    if ( s >= 60 ) snprintf ( buf, sizeof ( buf ), "%dm %02ds", s / 60, s % 60 );
    else snprintf ( buf, sizeof ( buf ), "%ds", s );
    return buf;
}

bool RiBouncePlanRoute ( const char *targetIp, int mode, int maxHops,
                         std::vector<std::string> &ips, RiBouncePlanResult &result, std::string &err )
{
    ips.clear ();
    result = RiBouncePlanResult ();
    Player *player = game->GetWorld ()->GetPlayer ();
    VLocation *tvl = targetIp ? game->GetWorld ()->GetVLocation ( (char *) targetIp ) : NULL;
    VLocation *gvl = game->GetWorld ()->GetVLocation ( player->localhost );
    if ( !tvl || !gvl || strcmp ( targetIp, player->localhost ) == 0 ) {
        err = UT ( "reimagined.bounce.plan_no_target", "Pick a target first: click it on the map so it is the last server of your route." );
        return false;
    }
    std::vector<RiBounceFacts> cands;
    for ( int i = 0; i < player->links.Size (); ++i ) {
        if ( !player->links.ValidIndex ( i ) ) continue;
        const char *ip = player->links.GetData ( i );
        if ( !ip || strcmp ( ip, targetIp ) == 0 || strcmp ( ip, player->localhost ) == 0 ) continue;
        if ( !ComputerAt ( ip ) ) continue;
        cands.push_back ( RiBounceFactsFor ( ip, targetIp ) );
    }
    result = RiBouncePlan ( RiBounceConf (), cands, gvl->x, gvl->y, tvl->x, tvl->y, mode, maxHops, RiBounceEnforced () );
    ips.push_back ( player->localhost );
    for ( size_t i = 0; i < result.hops.size (); ++i ) ips.push_back ( cands [result.hops [i]].ip );
    ips.push_back ( targetIp );
    return true;
}

RiBounceRouteInfo RiBounceRouteInfoFor ( const std::vector<std::string> &ips )
{
    RiBounceRouteInfo info;
    if ( ips.size () < 2 ) return info;
    const char *target = ips.back ().c_str ();
    const RiBounceConfig &c = RiBounceConf ();
    std::vector< std::pair<int,int> > pts;
    std::vector<int> logs;
    for ( size_t i = 0; i < ips.size (); ++i ) {
        VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ips [i].c_str () );
        if ( vl ) pts.push_back ( std::make_pair ( vl->x, vl->y ) );
        if ( i + 1 == ips.size () ) continue;
        if ( vl && ComputerAt ( ips [i].c_str () ) && ComputerAt ( target ) )
            info.traceSeconds += Player::TimeToTrace ( (char *) target, (char *) ips [i].c_str () );
        if ( i > 0 ) logs.push_back ( RiBounceLogs ( RiBounceFactsFor ( ips [i].c_str (), NULL ) ) );
    }
    info.hops = (int) ips.size () - 2;
    info.logsBack = RiBounceLogsBack ( logs );
    const RiAnonymizer *anon = RiBounceActiveAnonymizer ();
    info.latencyMs = RiBounceRouteLatency ( c, pts, anon ? anon->latencyMs : 0 );
    // bandwidth only pays for what bouncing adds over dialling the target directly
    double direct = 0;
    if ( pts.size () >= 2 ) {
        std::vector< std::pair<int,int> > d;
        d.push_back ( pts.front () ); d.push_back ( pts.back () );
        direct = RiBounceRouteLatency ( c, d, 0 );
    }
    info.bandwidth = RiBounceBandwidthFactor ( c, ( info.latencyMs - direct ) * RiEconLatencyFactorNow () );    // ReImagined (Batch 4): line plan
    return info;
}

// ---- owned nodes and anonymizers ---------------------------------------------------------------------

static bool g_skipAnonOnce = false;

void RiBounceSkipAnonymizerOnce ( bool skip ) { g_skipAnonOnce = skip; }
bool RiBounceSkippingAnonymizer () { return g_skipAnonOnce; }

const RiAnonymizer *RiBounceActiveAnonymizer ()
{
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( !player->IsConnected () && g_skipAnonOnce ) return NULL;
    const std::string &id = player->IsConnected () ? g_state.liveAnon : g_state.anonymizer;
    if ( id.empty () ) return NULL;
    return RiBounceConf ().FindAnonymizer ( id );
}

float RiBounceTraceFactor ( const char *routerIP, float applied )
{
    if ( !routerIP ) return 1.0f;
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( strcmp ( routerIP, player->localhost ) == 0 ) {
        // the trace must first get through the service's hidden hops, each like an admin bounce
        const RiAnonymizer *a = RiBounceActiveAnonymizer ();
        if ( !a || applied <= 0.0f ) return 1.0f;
        return (float) ( ( applied + a->hops * a->hopTrace * TRACESPEED_MODIFIER_ADMINACCESS ) / applied );
    }
    int owned = RiBounceOwned ( routerIP );
    if ( owned == RI_BOUNCE_OWN_NONE || applied <= 0.0f ) return 1.0f;
    return (float) ( RiBounceOwnedTraceMult ( RiBounceConf (), owned ) / applied );
}

void RiBounceOnPlayerConnect ( Connection *connection )
{
    g_state.liveAnon.clear ();
    if ( !g_skipAnonOnce && !g_state.anonymizer.empty () && !g_state.IsOffline ( "anon:" + g_state.anonymizer, RiC7MinuteNow () ) )
        g_state.liveAnon = g_state.anonymizer;
    g_skipAnonOnce = false;
    g_state.droppedIp.clear ();
    g_state.rerouteDeadline = 0;

    Computer *bm = RiBlackMarket ();
    if ( bm && connection && strcmp ( connection->GetTarget (), bm->ip ) == 0 ) RiBounceInstallAnonymizerService ();
}

bool RiBounceLogHop ( Connection *connection, int index, char *fromip, int fromsize )
{
    if ( !connection || index <= 0 ) return true;
    bool target = index == connection->GetSize () - 1;
    if ( !target && RiBounceOwned ( connection->vlocations.GetData ( index ) ) != RI_BOUNCE_OWN_NONE ) return false;
    if ( index == 1 && !g_state.liveAnon.empty () && fromip && fromsize > 1 ) {
        // the first hop sees the anonymizer, not your gateway: a log trace ends here
        const RiAnonymizer *a = RiBounceConf ().FindAnonymizer ( g_state.liveAnon );
        std::string name = a ? a->name : g_state.liveAnon;
        for ( size_t i = 0; i < name.size (); ++i ) if ( name [i] == ' ' ) name [i] = '-';
        strncpy ( fromip, name.c_str (), (size_t) fromsize - 1 );
        fromip [fromsize - 1] = '\0';
    }
    return true;
}

std::string RiBounceRent ( const char *id, bool *ok )
{
    if ( ok ) *ok = false;
    Player *player = game->GetWorld ()->GetPlayer ();
    char buf [256];
    if ( !id || !*id ) {
        if ( g_state.anonymizer.empty () ) return UT ( "reimagined.bounce.anon_none_active", "You are not renting an anonymizer." );
        g_state.anonymizer.clear ();
        if ( ok ) *ok = true;
        return UT ( "reimagined.bounce.anon_stopped", "Rental ended. Your next connection goes out without an anonymizer." );
    }
    const RiAnonymizer *a = RiBounceConf ().FindAnonymizer ( id );
    if ( !a ) return "?";
    if ( g_state.anonymizer == a->id ) return UT ( "reimagined.bounce.anon_already", "You already rent this service." );
    if ( player->rating.uplinkrating < a->rating ) {
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.anon_rating", "They only deal with agents of Uplink rating {1} or more." ), UtArg ( a->rating ) );
        return buf;
    }
    if ( player->GetBalance () < a->dailyCost ) return UT ( "reimagined.bounce.anon_money", "You cannot afford the first day." );
    player->ChangeBalance ( -a->dailyCost, (char *) UT ( "reimagined.bounce.anon_fee", "Anonymizer rental" ) );
    g_state.anonymizer = a->id;
    g_state.anonPaidDay = RiC7DayNow ();
    if ( ok ) *ok = true;
    UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.anon_rented", "{1} rented: {2}c a day, from your next connection." ), a->name.c_str (), UtArg ( a->dailyCost ) );
    return buf;
}

int RiBounceInstallAnonymizerService ()
{
    Computer *bm = RiBlackMarket ();
    if ( !bm ) return -1;
    ComputerScreen *cs = bm->GetComputerScreen ( RI_BOUNCE_BM_SCREEN );
    if ( !cs ) {
        GenericScreen *gs = new GenericScreen ();
        gs->SetMainTitle ( (char *) RI_BLACKMARKET_NAME );
        gs->SetSubTitle ( (char *) UT ( "reimagined.bounce.anon_title", "Anonymizers" ) );
        gs->SetScreenType ( SCREEN_RI_A4_ANONYMIZERS );
        gs->SetNextPage ( RI_HUB_SCREEN_MENU );
        bm->AddComputerScreen ( gs, RI_BOUNCE_BM_SCREEN );
    }
    else if ( cs->GetOBJECTID () != OID_GENERICSCREEN || ((GenericScreen *) cs)->SCREEN_TYPE != SCREEN_RI_A4_ANONYMIZERS ) {
        printf ( "Bounce: black market screen %d is taken by something else\n", RI_BOUNCE_BM_SCREEN );
        return -1;
    }
    RiBlackMarketAddService ( UT ( "reimagined.bounce.anon_menu", "Anonymizers" ),
                              UT ( "reimagined.bounce.anon_menu_tip", "Rent a VPN or proxy chain by the day" ), RI_BOUNCE_BM_SCREEN );
    return RI_BOUNCE_BM_SCREEN;
}

static void InstallOnNewBlackMarket ( Computer * ) { RiBounceInstallAnonymizerService (); }
static struct BounceBmReg { BounceBmReg () { RiBlackMarketRegisterExtension ( InstallOnNewBlackMarket ); } } g_bounceBmReg;

// ---- routes that change -----------------------------------------------------------------------------

long long RiBounceSecondNow () { return RiC7MinuteNow () * 60 + game->GetWorld ()->date.GetSecond (); }

double RiBounceBandwidthNow ()
{
    Player *player = game ? ( game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL ) : NULL;
    if ( !player || !player->IsConnected () ) return 1.0;
    static std::string lastKey;
    static double lastFactor = 1.0;
    std::vector<std::string> ips;
    RiBouncePlayerRouteIps ( ips );
    std::string key = g_state.liveAnon;
    char plan [24]; snprintf ( plan, sizeof ( plan ), "|%.3f", RiEconLatencyFactorNow () ); key += plan;      // ReImagined (Batch 4): line plan
    for ( size_t i = 0; i < ips.size (); ++i ) key += "|" + ips [i];
    if ( key != lastKey ) { lastKey = key; lastFactor = RiBounceRouteInfoFor ( ips ).bandwidth; }
    return lastFactor;
}

void RiBounceOnLogin ( const char *ip )
{
    if ( ip ) g_state.SetPatched ( ip, false );
}

static double Knob () { return RiDiff ( "bounce_outages" ); }
static bool   Roll ( double p ) { return p > 0 && NumberGenerator::RandomUniformNumber () < p; }

void RiBounceDropHop ( const char *ip )
{
    if ( !ip || !g_state.droppedIp.empty () ) return;
    g_state.droppedIp = ip;
    int window = (int) ( RiBounceConf ().rerouteSeconds * RiEconRerouteFactorNow () + 0.5 );     // ReImagined (Batch 4): redundant uplinks
    g_state.rerouteDeadline = RiBounceSecondNow () + window;
    Computer *comp = ComputerAt ( ip );
    char msg [300];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.bounce.dropped", "{1} went offline. Reroute within {2} seconds (Reroute button) or you lose the connection." ),
               comp ? comp->name : ip, UtArg ( window ) );
    create_msgbox ( UT ( "reimagined.bounce.title", "Bounce route" ), msg );
}

void RiBounceHourly ( bool live )
{
    const RiBounceConfig &c = RiBounceConf ();
    Player *player = game->GetWorld ()->GetPlayer ();
    long long now = RiC7MinuteNow ();
    g_state.Expire ( now );
    double knob = Knob ();
    if ( knob <= 0 ) return;

    std::vector<std::string> route;
    RiBouncePlayerRouteIps ( route );
    bool connected = player->IsConnected ();

    for ( int i = 0; i < player->links.Size (); ++i ) {
        if ( !player->links.ValidIndex ( i ) ) continue;
        const char *ip = player->links.GetData ( i );
        if ( !ip || !ComputerAt ( ip ) || strcmp ( ip, player->localhost ) == 0 ) continue;
        if ( g_state.IsOffline ( ip, now ) ) continue;
        bool onRoute = false, isTarget = false;
        for ( size_t k = 1; k < route.size (); ++k )
            if ( route [k] == ip ) { onRoute = k + 1 < route.size (); isTarget = k + 1 == route.size (); }
        if ( isTarget && connected ) continue;                 // the target never drops this way
        RiBounceFacts f = RiBounceFactsFor ( ip, NULL );
        double p = RiBounceOutageChance ( c, RiBounceTier ( c, f ), f.owned, live && connected && onRoute, knob );
        if ( !Roll ( p ) ) continue;
        int hours = RiBounceOutageHours ( c, NumberGenerator::RandomNumber ( 1000 ) );
        g_state.offlineUntil [ip] = now + hours * 60;
        if ( connected && onRoute ) RiBounceDropHop ( ip );
    }
    if ( !g_state.anonymizer.empty () && !( connected && !g_state.liveAnon.empty () ) ) {
        std::string key = "anon:" + g_state.anonymizer;
        if ( !g_state.IsOffline ( key, now ) && Roll ( c.outageAnon * knob ) )
            g_state.offlineUntil [key] = now + RiBounceOutageHours ( c, NumberGenerator::RandomNumber ( 1000 ) ) * 60;
    }
}

void RiBounceDailyPatch ()
{
    const RiBounceConfig &c = RiBounceConf ();
    double p = c.patchDaily * Knob ();
    if ( p <= 0 ) return;
    Player *player = game->GetWorld ()->GetPlayer ();
    std::vector<std::string> route;
    RiBouncePlayerRouteIps ( route );
    for ( int i = 0; i < player->links.Size (); ++i ) {
        if ( !player->links.ValidIndex ( i ) ) continue;
        const char *ip = player->links.GetData ( i );
        Computer *comp = ip ? ComputerAt ( ip ) : NULL;
        if ( !comp || strcmp ( ip, player->localhost ) == 0 || g_state.IsPatched ( ip ) ) continue;
        if ( player->IsConnected () && std::find ( route.begin (), route.end (), std::string ( ip ) ) != route.end () ) continue;
        RiBounceFacts f = RiBounceFactsFor ( ip, NULL );
        if ( f.owned != RI_BOUNCE_OWN_NONE || RiBounceTier ( c, f ) == RI_BOUNCE_TIER_OPEN || !RiBounceHasLogin ( f ) ) continue;
        if ( !Roll ( p ) ) continue;
        comp->ChangeSecurityCodes ();
        while ( RiCredGet ( ip ) && RiCredForget ( ip, 0 ) ) {}
        g_state.SetPatched ( ip, true );
    }
}

static void DropConnection ()
{
    Player *player = game->GetWorld ()->GetPlayer ();
    Computer *comp = ComputerAt ( g_state.droppedIp.c_str () );
    char msg [300];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.bounce.lost", "Your bounce through {1} went down and the connection dropped." ),
               comp ? comp->name : g_state.droppedIp.c_str () );
    g_state.droppedIp.clear ();
    g_state.rerouteDeadline = 0;
    player->GetConnection ()->Disconnect ();
    player->GetConnection ()->Reset ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 1 );
    create_msgbox ( UT ( "reimagined.bounce.title", "Bounce route" ), msg );
}

bool RiBounceReroute ( std::string &err )
{
    Player *player = game->GetWorld ()->GetPlayer ();
    Connection *conn = player->GetConnection ();
    if ( g_state.droppedIp.empty () || !player->IsConnected () ) { err = UT ( "reimagined.bounce.nothing_to_reroute", "Nothing to reroute." ); return false; }
    int at = -1;
    for ( int i = 1; i + 1 < conn->vlocations.Size (); ++i )
        if ( conn->vlocations.ValidIndex ( i ) && g_state.droppedIp == conn->vlocations.GetData ( i ) ) at = i;
    if ( at < 0 ) { g_state.droppedIp.clear (); return true; }

    // best usable substitute that is not on the route yet
    const RiBounceConfig &c = RiBounceConf ();
    const char *target = conn->GetTarget ();
    std::string best;
    double bestTrace = -1;
    for ( int i = 0; i < player->links.Size (); ++i ) {
        if ( !player->links.ValidIndex ( i ) ) continue;
        const char *ip = player->links.GetData ( i );
        if ( !ip || !ComputerAt ( ip ) || conn->LocationIncluded ( (char *) ip ) ) continue;
        RiBounceFacts f = RiBounceFactsFor ( ip, target );
        if ( RiBounceCheck ( c, f, RiBounceEnforced () ) != RI_BOUNCE_OK ) continue;
        if ( f.traceSeconds > bestTrace ) { bestTrace = f.traceSeconds; best = ip; }
    }
    if ( best.empty () ) { err = UT ( "reimagined.bounce.no_substitute", "No server you can use is left to reroute through." ); return false; }

    char *slot = conn->vlocations.GetData ( at );
    UplinkStrncpy ( slot, best.c_str (), SIZE_VLOCATION_IP );
    Computer *nc = ComputerAt ( best.c_str () );
    if ( nc && RiBounceOwned ( best.c_str () ) == RI_BOUNCE_OWN_NONE ) {
        AccessLog *log = new AccessLog ();
        log->SetProperties ( &(game->GetWorld ()->date), conn->vlocations.GetData ( at - 1 ), (char *) "PLAYER", LOG_NOTSUSPICIOUS, LOG_TYPE_BOUNCE );
        log->SetData1 ( conn->vlocations.GetData ( at + 1 ) );
        nc->logbank.AddLog ( log );
    }
    g_state.droppedIp.clear ();
    g_state.rerouteDeadline = 0;
    return true;
}

// HUD: Reroute with a countdown while a hop is down.
static void RerouteClick ( Button * )
{
    std::string err;
    if ( !RiBounceReroute ( err ) ) create_msgbox ( UT ( "reimagined.bounce.title", "Bounce route" ), (char *) err.c_str () );
}
static bool RerouteVisible () { return !g_state.droppedIp.empty (); }
static const RiHudButton kReroute = {
    "ri_a4_bnc_reroute", "Reroute", "A bounce went down: replace it before the connection drops",
    NULL, NULL, NULL, 0, RerouteClick, RerouteVisible, 21
};
RI_REGISTER_HUD_BUTTON ( kReroute );

// Daily rent, hourly outages, daily patches, the reroute countdown.
static void Bounce_Tick ()
{
    if ( !game || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return;
    Player *player = game->GetWorld ()->GetPlayer ();

    static long long lastHour = -1;
    static int lastDay = -1;
    long long hour = RiC7MinuteNow () / 60;
    int today = RiC7DayNow ();
    if ( lastHour < 0 || hour < lastHour || hour - lastHour > 48 ) lastHour = hour;       // new game / load / big jump
    if ( lastDay < 0 || today < lastDay ) lastDay = today;
    while ( lastHour < hour ) { ++lastHour; RiBounceHourly ( lastHour == hour ); }
    if ( lastDay < today ) { lastDay = today; RiBounceDailyPatch (); }

    if ( !g_state.droppedIp.empty () ) {
        if ( !player->IsConnected () ) { g_state.droppedIp.clear (); g_state.rerouteDeadline = 0; }
        else {
            long long left = g_state.rerouteDeadline - RiBounceSecondNow ();
            if ( left <= 0 ) DropConnection ();
            else {
                Button *b = EclGetButton ( (char *) "ri_a4_bnc_reroute" );
                char cap [32];
                snprintf ( cap, sizeof ( cap ), "%s %d", UT ( "reimagined.bounce.reroute", "Reroute" ), (int) left );
                if ( b && strcmp ( b->caption, cap ) != 0 ) b->SetCaption ( cap );
            }
        }
    }

    if ( g_state.anonymizer.empty () ) return;
    if ( g_state.anonPaidDay >= today ) return;
    const RiAnonymizer *a = RiBounceConf ().FindAnonymizer ( g_state.anonymizer );
    if ( a && player->GetBalance () >= a->dailyCost ) {
        player->ChangeBalance ( -a->dailyCost, (char *) UT ( "reimagined.bounce.anon_fee", "Anonymizer rental" ) );
        g_state.anonPaidDay = today;
        return;
    }
    std::string name = a ? a->name : g_state.anonymizer;
    g_state.anonymizer.clear ();
    char body [400];
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.bounce.anon_lapsed_body",
               "Your account could not cover today's fee, so your {1} rental has ended. "
               "Connections already open keep it until you disconnect.\n\nRent again on the Underground Exchange." ), name.c_str () );
    RiC7Mail ( "billing@darknet", UT ( "reimagined.bounce.anon_lapsed", "Anonymizer rental ended" ), body );
}
RI_REGISTER_TICK ( Bounce_Tick );
