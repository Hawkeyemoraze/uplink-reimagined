// ReImagined: bounce routing on the world map - info line, unusable marks, planner panel.
// See bounce_game.h and docs/reimagined/design/BOUNCE_ROUTING.md sections 2 and 7.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <map>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"
#include "options/options.h"

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/connection.h"
#include "world/computer/computer.h"

#include "reimagined/localization/localization.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette

// ---- helpers ---------------------------------------------------------------------------------

static Computer *CompAt ( const char *ip )
{
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    return vl ? vl->GetComputer () : NULL;
}

static std::string TierText ( int tier )
{
    switch ( tier ) {
        case RI_BOUNCE_TIER_OPEN:  return UT ( "reimagined.bounce.tier_open", "Open" );
        case RI_BOUNCE_TIER_LOGIN: return UT ( "reimagined.bounce.tier_login", "Login" );
        default:                   return UT ( "reimagined.bounce.tier_admin", "Admin" );
    }
}

static std::string LogsText ( int logs )
{
    switch ( logs ) {
        case RI_BOUNCE_LOGS_NONE:     return UT ( "reimagined.bounce.logs_none", "Logs: none" );
        case RI_BOUNCE_LOGS_WIPEABLE: return UT ( "reimagined.bounce.logs_wipe", "Logs: kept (you can wipe)" );
        default:                      return UT ( "reimagined.bounce.logs_kept", "Logs: kept" );
    }
}

static std::string GuardText ( int band )
{
    switch ( band ) {
        case 0:  return UT ( "reimagined.bounce.guard_none", "Guard: none" );
        case 1:  return UT ( "reimagined.bounce.guard_light", "Guard: light" );
        case 2:  return UT ( "reimagined.bounce.guard_medium", "Guard: medium" );
        default: return UT ( "reimagined.bounce.guard_heavy", "Guard: heavy" );
    }
}

static std::string Num ( double v, int decimals )
{
    char b [32];
    snprintf ( b, sizeof ( b ), "%.*f", decimals, v );
    return b;
}

static const char *RouteTarget ( const std::vector<std::string> &ips )
{
    return ips.size () >= 2 ? ips.back ().c_str () : NULL;
}

// One line about a server as a bounce.
static std::string ServerLine ( const char *ip )
{
    Computer *comp = CompAt ( ip );
    if ( !comp ) return "";
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( strcmp ( ip, player->localhost ) == 0 ) return UT ( "reimagined.bounce.info_gateway", "Your gateway: every route starts here." );

    std::vector<std::string> route;
    RiBouncePlayerRouteIps ( route );
    const char *target = RouteTarget ( route );
    if ( target && strcmp ( target, ip ) == 0 ) target = NULL;

    const RiBounceConfig &c = RiBounceConf ();
    RiBounceFacts f = RiBounceFactsFor ( ip, target );
    int check = RiBounceCheck ( c, f, RiBounceEnforced () );

    std::string s = std::string ( comp->name ) + "   ";
    s += TierText ( RiBounceTier ( c, f ) ) + ": ";
    if ( check == RI_BOUNCE_OK )               s += UT ( "reimagined.bounce.usable", "usable" );
    else if ( check == RI_BOUNCE_NEEDLOGIN )   s += UT ( "reimagined.bounce.need_login", "needs a login" );
    else if ( check == RI_BOUNCE_NEEDADMIN )   s += UT ( "reimagined.bounce.need_admin", "needs admin or your node" );
    else if ( check == RI_BOUNCE_OFFLINE )     s += UT ( "reimagined.bounce.offline", "OFFLINE" );
    else                                       s += UT ( "reimagined.bounce.unknown", "not discovered" );
    if ( f.owned == RI_BOUNCE_OWN_BOTNET )   s += std::string ( " (" ) + UT ( "reimagined.bounce.own_botnet", "botnet node" ) + ")";
    if ( f.owned == RI_BOUNCE_OWN_BACKDOOR ) s += std::string ( " (" ) + UT ( "reimagined.bounce.own_backdoor", "backdoor" ) + ")";
    if ( f.patched ) s += std::string ( " (" ) + UT ( "reimagined.bounce.patched", "patched" ) + ")";

    s += "   ";
    if ( f.traceSeconds > 0 ) s += std::string ( UT ( "reimagined.bounce.trace", "Trace" ) ) + " +" + RiBounceFormatSeconds ( f.traceSeconds );
    else {
        double m = f.access == 1 ? 1.0 : f.access != -1 ? 0.7 : 0.1;
        if ( f.owned != RI_BOUNCE_OWN_NONE ) m = RiBounceOwnedTraceMult ( c, f.owned );
        s += std::string ( UT ( "reimagined.bounce.trace", "Trace" ) ) + " x" + Num ( m, 2 );
    }
    s += "   " + LogsText ( RiBounceLogs ( f ) );
    s += "   " + GuardText ( RiBounceGuardBand ( c, f.guard ) );

    // latency if it were added after the route's last bounce (or after the gateway)
    VLocation *from = NULL;
    if ( route.size () >= 2 ) from = game->GetWorld ()->GetVLocation ( (char *) route [route.size () - 2].c_str () );
    if ( !from ) from = game->GetWorld ()->GetVLocation ( player->localhost );
    if ( from ) s += "   +" + Num ( RiBounceHopLatency ( c, from->x, from->y, f.x, f.y ), 0 ) + " ms";
    return s;
}

static std::string RouteLine ()
{
    std::vector<std::string> route;
    RiBouncePlayerRouteIps ( route );
    if ( route.size () < 2 ) return UT ( "reimagined.bounce.info_empty", "Click servers to build a route; the last one is the target. Plan builds one for you." );
    RiBounceRouteInfo info = RiBounceRouteInfoFor ( route );
    char buf [256];
    UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.info_route", "Route: {1} bounces   trace about {2}   {3}   {4} ms   bandwidth {5}%" ),
               UtArg ( info.hops ), RiBounceFormatSeconds ( info.traceSeconds ).c_str (),
               info.logsBack == 0 ? UT ( "reimagined.bounce.trail_ends", "log trail ends before you" )
                                  : ( std::string ( UtArg ( info.logsBack ) ) + " " + UT ( "reimagined.bounce.logs_lead", "logs lead back to you" ) ).c_str (),
               UtArg ( (int) ( info.latencyMs + 0.5 ) ), UtArg ( (int) ( info.bandwidth * 100 + 0.5 ) ) );
    std::string err;
    if ( !RiBounceCheckPlayerRoute ( err ) ) return std::string ( buf ) + "   ! " + err;
    return buf;
}

// ---- info line and marks --------------------------------------------------------------------------

static std::map<std::string, bool> g_unusable;     // ip -> can't be a bounce (cache for the marks)
static int   g_lastScan = 0;
static int   g_lastInfo = 0;
static std::string g_hoverIp;
static bool  g_mapUp = false;

static void InfoDraw ( Button *button, bool, bool )
{
    glBegin ( GL_QUADS );
        RiPalColour ( RI_PAL_TRACK, 0.85f, 0.0f, 0.03f, 0.08f ); glVertex2i ( button->x, button->y + button->height );
        glVertex2i ( button->x, button->y );
        glVertex2i ( button->x + button->width, button->y );
        glVertex2i ( button->x + button->width, button->y + button->height );
    glEnd ();
    glColor3f ( 1.0f, 1.0f, 1.0f );
    GciDrawText ( button->x + 4, button->y + 11, button->caption );
}

static void PlanClick ( Button * ) { RiBouncePlannerOpen (); }

void RiBounceWorldMapCreate ( int x1, int y1, int w, int h )
{
    g_mapUp = true;
    g_lastScan = g_lastInfo = 0;
    g_hoverIp = "?";
    EclRegisterButton ( x1 + 218, y1 + 10, 60, 15, UT ( "reimagined.bounce.plan", "Plan" ), UT ( "reimagined.bounce.plan_tip", "Build a bounce route to your target automatically" ), "ri_a4_bnc_plan" );
    EclRegisterButtonCallbacks ( "ri_a4_bnc_plan", textbutton_draw, PlanClick, button_click, button_highlight );
    EclRegisterButton ( x1 + 4, y1 + h - 19, w - 8, 15, "", "", "ri_a4_bnc_info" );
    EclRegisterButtonCallbacks ( "ri_a4_bnc_info", InfoDraw, NULL, NULL, NULL );
}

void RiBounceWorldMapRemove ()
{
    g_mapUp = false;
    RiBouncePlannerClose ();
    EclRemoveButton ( "ri_a4_bnc_plan" );
    EclRemoveButton ( "ri_a4_bnc_info" );
}

static std::string IpOfButton ( const char *name )
{
    if ( !name ) return "";
    Button *b = EclGetButton ( (char *) name );
    if ( !b ) return "";
    if ( strncmp ( name, "worldmaptempcon", 15 ) == 0 ) return b->caption;
    if ( strncmp ( name, "worldmap ", 9 ) == 0 ) {
        std::string ip = name + 9;
        if ( ip == "127.0.0.1" ) ip = game->GetWorld ()->GetPlayer ()->localhost;
        return ip;
    }
    return "";
}

void RiBounceWorldMapUpdate ()
{
    if ( !g_mapUp || !EclGetButton ( "ri_a4_bnc_info" ) ) return;
    int now = (int) EclGetAccurateTime ();

    if ( now - g_lastScan > 2000 ) {
        g_lastScan = now;
        g_unusable.clear ();
        Player *player = game->GetWorld ()->GetPlayer ();
        const RiBounceConfig &c = RiBounceConf ();
        bool enforce = RiBounceEnforced ();
        for ( int i = 0; i < player->links.Size (); ++i ) {
            if ( !player->links.ValidIndex ( i ) ) continue;
            const char *ip = player->links.GetData ( i );
            if ( !ip || !CompAt ( ip ) ) continue;
            g_unusable [ip] = RiBounceCheck ( c, RiBounceFactsFor ( ip, NULL ), enforce ) != RI_BOUNCE_OK;
        }
        g_hoverIp = "?";                // refresh the line too
    }

    std::string hover = IpOfButton ( EclGetHighlightedButton () );
    if ( hover != g_hoverIp || now - g_lastInfo > 1000 ) {
        g_hoverIp = hover;
        g_lastInfo = now;
        std::string line = hover.empty () ? RouteLine () : ServerLine ( hover.c_str () );
        Button *b = EclGetButton ( "ri_a4_bnc_info" );
        if ( b && line != b->caption ) { b->SetCaption ( (char *) line.c_str () ); EclDirtyButton ( "ri_a4_bnc_info" ); }
    }
}

void RiBounceDrawMark ( const char *ip, int x, int y, int w, int h )
{
    if ( !g_mapUp || !ip ) return;
    std::map<std::string, bool>::const_iterator i = g_unusable.find ( ip );
    if ( i == g_unusable.end () || !i->second ) return;
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    if ( c->GetSize () >= 2 && strcmp ( c->GetTarget (), ip ) == 0 ) return;      // targets are never checked
    glColor3f ( 0.85f, 0.2f, 0.2f );
    glBegin ( GL_LINES );
        glVertex2i ( x - 1, y - 1 );     glVertex2i ( x + w + 1, y + h + 1 );
        glVertex2i ( x + w + 1, y - 1 ); glVertex2i ( x - 1, y + h + 1 );
    glEnd ();
}

// ---- planner panel ----------------------------------------------------------------------------------

#define PANEL_W 480
#define PANEL_H 330
#define PROWS   9

static bool g_popen = false;
static int  g_mode = RI_BOUNCE_PLAN_TRACE;
static int  g_hops = -1;
static std::vector<std::string> g_plan;

static int PX () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ) / 2 - PANEL_W / 2; }
static int PY () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) / 2 - PANEL_H / 2; }

static void PanelDraw ( Button *button, bool, bool )
{
    glBegin ( GL_QUADS );
        SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x, button->y + button->height );
        SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x, button->y );
        SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x + button->width, button->y );
        SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x + button->width, button->y + button->height );
    glEnd ();
    SetColour ( "PanelBorder" );
    border_draw ( button );
}

static void Btn ( int x, int y, int w, int h, const char *cap, const char *tip, const char *name, void (*click) ( Button * ) )
{
    EclRegisterButton ( x, y, w, h, (char *) cap, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, click, click ? button_click : NULL, click ? button_highlight : NULL );
}

static void Caption ( const char *name, const std::string &text )
{
    Button *b = EclGetButton ( (char *) name );
    if ( b ) { b->SetCaption ( (char *) text.c_str () ); EclDirtyButton ( (char *) name ); }
}

static void RemoveRows ()
{
    for ( int i = 0; i < PROWS; ++i ) {
        char n [32];
        snprintf ( n, sizeof ( n ), "ri_a4_bnc_row %d", i );
        EclRemoveButton ( n );
    }
}

static void Replan ()
{
    if ( !g_popen ) return;
    std::vector<std::string> route;
    RiBouncePlayerRouteIps ( route );
    const char *target = RouteTarget ( route );
    RiBouncePlanResult r;
    std::string err;

    const char *modes [3] = { "ri_a4_bnc_mtrace", "ri_a4_bnc_mlogs", "ri_a4_bnc_mcheap" };
    const char *labels [3] = { UT ( "reimagined.bounce.mode_trace", "Slowest trace" ), UT ( "reimagined.bounce.mode_logs", "Fewest logs" ), UT ( "reimagined.bounce.mode_cheap", "Cheapest" ) };
    for ( int i = 0; i < 3; ++i ) Caption ( modes [i], std::string ( i == g_mode ? "> " : "  " ) + labels [i] );
    char hb [16]; snprintf ( hb, sizeof ( hb ), "%d", g_hops );
    Caption ( "ri_a4_bnc_hops", hb );

    RemoveRows ();
    g_plan.clear ();
    Computer *tc = target ? CompAt ( target ) : NULL;
    Caption ( "ri_a4_bnc_target", std::string ( UT ( "reimagined.bounce.target", "Target:" ) ) + " " + ( tc ? tc->name : UT ( "reimagined.bounce.no_target", "(none yet)" ) ) );
    if ( game->GetWorld ()->GetPlayer ()->IsConnected () ) { Caption ( "ri_a4_bnc_status", UT ( "reimagined.a4.err_connected", "You cannot modify an existing connection. Disconnect first." ) ); return; }
    // estimates as the route would really go: Cheapest leaves the anonymizer out
    bool skipBefore = RiBounceSkippingAnonymizer ();
    RiBounceSkipAnonymizerOnce ( g_mode == RI_BOUNCE_PLAN_CHEAP );
    const RiAnonymizer *anon = RiBounceConf ().FindAnonymizer ( RiBounceGetState ().anonymizer );
    bool planned = RiBouncePlanRoute ( target, g_mode, g_hops, g_plan, r, err );
    RiBounceRouteInfo info = RiBounceRouteInfoFor ( g_plan );
    RiBounceSkipAnonymizerOnce ( skipBefore );
    if ( !planned ) { Caption ( "ri_a4_bnc_status", err ); return; }

    const int x = PX (), y = PY ();
    for ( int i = 0; i < (int) r.hops.size () && i < PROWS; ++i ) {
        const std::string &ip = g_plan [i + 1];
        Computer *comp = CompAt ( ip.c_str () );
        std::string line = std::string ( UtArg ( i + 1 ) ) + ".  " + ( comp ? comp->name : ip.c_str () );
        char n [32];
        snprintf ( n, sizeof ( n ), "ri_a4_bnc_row %d", i );
        Btn ( x + 15, y + 92 + i * 16, PANEL_W - 30, 15, line.c_str (), "", n, NULL );
    }
    if ( (int) r.hops.size () > PROWS ) {
        char n [32]; snprintf ( n, sizeof ( n ), "ri_a4_bnc_row %d", PROWS - 1 );
        char more [64]; UtFormat ( more, sizeof ( more ), UT ( "reimagined.bounce.more", "... and {1} more" ), UtArg ( (int) r.hops.size () - PROWS + 1 ) );
        Caption ( n, more );
    }
    char buf [256];
    if ( r.hops.empty () )
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.plan_none", "No usable bounces: this would be a direct connection (trace about {1})." ), RiBounceFormatSeconds ( info.traceSeconds ).c_str () );
    else
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.bounce.plan_summary", "{1} bounces, trace about {2}, {3} ms, bandwidth {4}%. {5}" ),
                   UtArg ( info.hops ), RiBounceFormatSeconds ( info.traceSeconds ).c_str (), UtArg ( (int) ( info.latencyMs + 0.5 ) ),
                   UtArg ( (int) ( info.bandwidth * 100 + 0.5 ) ),
                   info.logsBack == 0 ? UT ( "reimagined.bounce.trail_ends", "log trail ends before you" ) : UT ( "reimagined.bounce.trail_reaches", "every log leads back to you" ) );
    std::string status = buf;
    if ( anon ) {
        char ab [160];
        if ( g_mode == RI_BOUNCE_PLAN_CHEAP ) UtFormat ( ab, sizeof ( ab ), UT ( "reimagined.bounce.plan_anon_off", "This route goes out without your {1}." ), anon->name.c_str () );
        else UtFormat ( ab, sizeof ( ab ), UT ( "reimagined.bounce.plan_anon_on", "Through your {1} ({2} hidden hops)." ), anon->name.c_str (), UtArg ( anon->hops ) );
        status += "\n" + std::string ( ab );
    }
    Caption ( "ri_a4_bnc_status", status );
}

static void ModeClick ( Button *button )
{
    if ( strcmp ( button->name, "ri_a4_bnc_mlogs" ) == 0 )       g_mode = RI_BOUNCE_PLAN_LOGS;
    else if ( strcmp ( button->name, "ri_a4_bnc_mcheap" ) == 0 ) g_mode = RI_BOUNCE_PLAN_CHEAP;
    else                                                          g_mode = RI_BOUNCE_PLAN_TRACE;
    Replan ();
}

static void HopsClick ( Button *button )
{
    g_hops += strcmp ( button->name, "ri_a4_bnc_less" ) == 0 ? -1 : 1;
    if ( g_hops < 1 ) g_hops = 1;
    if ( g_hops > RI_BOUNCE_MAX_HOPS ) g_hops = RI_BOUNCE_MAX_HOPS;
    Replan ();
}

static void UseClick ( Button * )
{
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( player->IsConnected () || g_plan.size () < 2 ) return;
    Connection *c = player->GetConnection ();
    c->Reset ();
    for ( size_t i = 1; i < g_plan.size (); ++i ) c->AddVLocation ( (char *) g_plan [i].c_str () );
    RiBounceSkipAnonymizerOnce ( g_mode == RI_BOUNCE_PLAN_CHEAP );
    RiBouncePlannerClose ();
    EclRegisterCaptionChange ( "worldmap_texthelp", UT ( "reimagined.bounce.plan_used", "Planned route loaded. Press Connect to dial it." ) );
}

static void CloseClick ( Button * ) { RiBouncePlannerClose (); }
static void ReplanClick ( Button * ) { Replan (); }

void RiBouncePlannerOpen ()
{
    if ( g_popen ) { RiBouncePlannerClose (); return; }
    g_popen = true;
    if ( g_hops < 0 ) g_hops = RiBounceConf ().planHopsDefault;
    const int x = PX (), y = PY ();
    EclRegisterButton ( x, y, PANEL_W, PANEL_H, "", "", "ri_a4_bnc_bg" );
    EclRegisterButtonCallbacks ( "ri_a4_bnc_bg", PanelDraw, NULL, NULL, NULL );
    Btn ( x + 8, y + 6, PANEL_W - 50, 20, UT ( "reimagined.bounce.plan_title", "Plan a bounce route" ), "", "ri_a4_bnc_title", NULL );
    Btn ( x + PANEL_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.a4.close", "Close" ), "ri_a4_bnc_close", CloseClick );
    Btn ( x + 15, y + 32, PANEL_W - 30, 16, "", "", "ri_a4_bnc_target", NULL );
    Btn ( x + 15, y + 56, 120, 18, "", UT ( "reimagined.bounce.mode_trace_tip", "The bounces that slow a trace the most" ), "ri_a4_bnc_mtrace", ModeClick );
    Btn ( x + 140, y + 56, 110, 18, "", UT ( "reimagined.bounce.mode_logs_tip", "Your own nodes and servers you can wipe first, so the log trail ends before you" ), "ri_a4_bnc_mlogs", ModeClick );
    Btn ( x + 255, y + 56, 90, 18, "", UT ( "reimagined.bounce.mode_cheap_tip", "Like slowest trace, but never pays for an anonymizer" ), "ri_a4_bnc_mcheap", ModeClick );
    Btn ( x + 355, y + 56, 40, 18, UT ( "reimagined.bounce.hops", "Hops" ), "", "ri_a4_bnc_hopslabel", NULL );
    Btn ( x + 398, y + 56, 18, 18, "-", UT ( "reimagined.bounce.fewer", "Fewer bounces" ), "ri_a4_bnc_less", HopsClick );
    Btn ( x + 419, y + 56, 24, 18, "", "", "ri_a4_bnc_hops", NULL );
    Btn ( x + 446, y + 56, 18, 18, "+", UT ( "reimagined.bounce.more_tip", "More bounces" ), "ri_a4_bnc_more", HopsClick );
    Btn ( x + 15, y + 250, PANEL_W - 30, 40, "", "", "ri_a4_bnc_status", NULL );
    Btn ( x + 15, y + 298, 140, 18, UT ( "reimagined.bounce.use", "Use this route" ), UT ( "reimagined.bounce.use_tip", "Put the planned route into your connection" ), "ri_a4_bnc_use", UseClick );
    Btn ( x + 165, y + 298, 140, 18, UT ( "reimagined.bounce.replan", "Plan again" ), UT ( "reimagined.bounce.replan_tip", "Plan again for the current target" ), "ri_a4_bnc_replan", ReplanClick );
    Replan ();
}

void RiBouncePlannerClose ()
{
    if ( !g_popen ) return;
    g_popen = false;
    RemoveRows ();
    const char *names [] = { "ri_a4_bnc_bg", "ri_a4_bnc_title", "ri_a4_bnc_close", "ri_a4_bnc_target", "ri_a4_bnc_mtrace",
                             "ri_a4_bnc_mlogs", "ri_a4_bnc_mcheap", "ri_a4_bnc_hopslabel", "ri_a4_bnc_less", "ri_a4_bnc_hops",
                             "ri_a4_bnc_more", "ri_a4_bnc_status", "ri_a4_bnc_use", "ri_a4_bnc_replan", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
}
