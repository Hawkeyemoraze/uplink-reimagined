// ReImagined: A4 game glue. See routes_game.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/opengl_interface.h"
#include "app/globals.h"
#include "app/miscutils.h"

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/connection.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/localinterface/phonedialler.h"
#include "interface/localinterface/worldmap/worldmap_interface.h"
#include "options/options.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/localization/localization.h"
#include "reimagined/routes/routes.h"
#include "reimagined/routes/routes_game.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/achievements/achievements_game.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels

// ---- hooks -------------------------------------------------------------------

static void CurrentIps ( std::vector<std::string> &out )
{
    out.clear ();
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    for ( int i = 0; i < c->vlocations.Size (); ++i )
        if ( c->vlocations.ValidIndex ( i ) ) out.push_back ( c->vlocations.GetData ( i ) );
}

void RiRoutesOnPlayerConnect ( Connection *connection )
{
    std::vector<std::string> ips;
    for ( int i = 0; i < connection->vlocations.Size (); ++i )
        if ( connection->vlocations.ValidIndex ( i ) ) ips.push_back ( connection->vlocations.GetData ( i ) );
    if ( ips.size () < 2 ) return;
    RiAchievementsOnConnect ( ips.back ().c_str () );       // ReImagined (A10): place counters
    RiRouteNoteConnected ( ips );
    RiStatAdd ( "a4.connections", 1 );
    RiStatMax ( "a4.longest_route", (long long) ips.size () - 1 );
}

void RiCredsOnLoginSuccess ( const char *ip, const char *user, const char *pass )
{
    const std::vector<RiCred> *known = RiCredGet ( ip );
    bool isnew = true;
    if ( known )
        for ( size_t i = 0; i < known->size (); ++i )
            if ( (*known) [i].user == ( user ? user : "" ) && (*known) [i].pass == pass ) isnew = false;
    RiCredRemember ( ip, user, pass );
    RiBounceOnLogin ( ip );                                  // bounce routing: a patched server counts again
    RiAchievementsOnLogin ( ip, user );                      // ReImagined (A10): place counters
    if ( isnew ) RiStatAdd ( "a4.credentials_remembered", 1 );
}

// ---- remembered-login buttons ----------------------------------------------------

#define CRED_BUTTONS RI_CREDS_PER_IP
static std::string g_credIp;

static void CredClick ( Button *button )
{
    int idx = atoi ( button->name + strlen ( "ri_a4_cred " ) );
    const std::vector<RiCred> *list = RiCredGet ( g_credIp.c_str () );
    if ( !list || idx < 0 || idx >= (int) list->size () ) return;
    const RiCred c = (*list) [idx];
    Button *uname = EclGetButton ( "useridscreen_name" );
    Button *ucode = EclGetButton ( "useridscreen_code" );
    Button *pword = EclGetButton ( "passwordscreen_password" );
    if ( uname && ucode ) {
        uname->SetCaption ( (char *) c.user.c_str () );        // instant, so Return sees them
        ucode->SetCaption ( (char *) c.pass.c_str () );
        game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ()->ReturnKeyPressed ();
    }
    else if ( pword )
        pword->SetCaption ( (char *) c.pass.c_str () );        // the screen's Update sees the match and proceeds
}

void RiCredsCreateButtons ( const char *ip, int x, int y, int w, bool userid )
{
    RiCredsRemoveButtons ();
    const std::vector<RiCred> *list = RiCredGet ( ip );
    if ( !list ) return;
    g_credIp = ip;
    EclRegisterButton ( x, y, w, 15, UT ( "reimagined.a4.remembered", "Remembered logins" ), "", "ri_a4_cred_title" );
    EclRegisterButtonCallbacks ( "ri_a4_cred_title", textbutton_draw, NULL, NULL, NULL );
    for ( size_t i = 0; i < list->size () && (int) i < CRED_BUTTONS; ++i ) {
        char name [32], cap [160];
        UplinkSnprintf ( name, sizeof ( name ), "ri_a4_cred %d", (int) i );
        if ( userid ) { UplinkSnprintf ( cap, sizeof ( cap ), "%s / %s", (*list) [i].user.c_str (), (*list) [i].pass.c_str () ); }
        else          { UplinkSnprintf ( cap, sizeof ( cap ), "%s", (*list) [i].pass.c_str () ); }
        EclRegisterButton ( x, y + 20 + (int) i * 15, w, 15, cap, UT ( "reimagined.a4.use_login", "Use this login" ), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, CredClick, button_click, button_highlight );
    }
}

void RiCredsRemoveButtons ()
{
    EclRemoveButton ( "ri_a4_cred_title" );
    for ( int i = 0; i < CRED_BUTTONS; ++i ) {
        char name [32];
        UplinkSnprintf ( name, sizeof ( name ), "ri_a4_cred %d", i );
        EclRemoveButton ( name );
    }
}

// ---- applying a route ----------------------------------------------------------

static bool ApplyRoute ( const std::vector<std::string> &ips, std::string &err )
{
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( player->IsConnected () ) {
        err = UT ( "reimagined.a4.err_connected", "You cannot modify an existing connection. Disconnect first." );
        return false;
    }
    if ( ips.size () < 2 ) {
        err = UT ( "reimagined.a4.err_short", "That route has no destination." );
        return false;
    }
    for ( size_t i = 0; i < ips.size (); ++i ) {
        if ( ips [i].size () >= SIZE_VLOCATION_IP || !game->GetWorld ()->GetVLocation ( (char *) ips [i].c_str () ) ) {
            err = std::string ( UT ( "reimagined.a4.err_missing", "A server on this route no longer exists:" ) ) + " " + ips [i];
            return false;
        }
    }
    if ( !RiBounceCheckRoute ( ips, err ) ) return false;      // bounce knowledge and outages (design/BOUNCE_ROUTING.md)
    Connection *c = player->GetConnection ();
    c->Reset ();                                     // starts with localhost
    for ( size_t i = 0; i < ips.size (); ++i ) {
        VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ips [i].c_str () );
        vl->SetDisplayed ( true );                   // it was known when the route was saved
        c->AddVLocation ( (char *) ips [i].c_str () );
    }
    return true;
}

static void Dial ()
{
    if ( WorldMapInterface::IsVisibleWorldMapInterface () == WORLDMAP_LARGE )
        WorldMapInterface::CreateWorldMapInterface ( WORLDMAP_SMALL );
    PhoneDialler *pd = new PhoneDialler ();
    pd->DialNumber ( 100, 100, game->GetWorld ()->GetPlayer ()->GetConnection ()->GetTarget (), 3 );
}

bool RiRouteReconnectLast ()
{
    std::string err;
    if ( RiRouteLast ().empty () ) {
        create_msgbox ( UT ( "reimagined.a4.title", "Routes" ), UT ( "reimagined.a4.no_last", "You have not connected anywhere yet." ) );
        return false;
    }
    if ( !ApplyRoute ( RiRouteLast (), err ) ) {
        create_msgbox ( UT ( "reimagined.a4.title", "Routes" ), (char *) err.c_str () );
        return false;
    }
    RiStatAdd ( "a4.reconnects", 1 );
    Dial ();
    return true;
}

bool RiRouteReconnectLastQuiet ( std::string &err )
{
    if ( RiRouteLast ().empty () ) {
        err = UT ( "reimagined.a4.no_last", "You have not connected anywhere yet." );
        return false;
    }
    if ( !ApplyRoute ( RiRouteLast (), err ) ) return false;
    RiStatAdd ( "a4.reconnects", 1 );
    Dial ();
    return true;
}

bool RiRouteConnectNamed ( const char *name, std::string &err )
{
    const RiRoute *r = RiRouteFind ( name );
    if ( !r ) {
        err.clear ();           // the caller words "no such route" itself
        return false;
    }
    std::vector<std::string> ips = r->ips;
    if ( !ApplyRoute ( ips, err ) ) return false;
    RiStatAdd ( "a4.routes_connected", 1 );
    RiRoutesPanelClose ();
    Dial ();
    return true;
}

// ---- HUD button ----------------------------------------------------------------

static void ReconnectHudClick ( Button * ) { RiRouteReconnectLast (); }

static bool ReconnectHudVisible ()
{
    return !game->GetWorld ()->GetPlayer ()->IsConnected () && !RiRouteLast ().empty ();
}

static const RiHudButton kReconnect = {
    "ri_a4_reconnect", "Redial", "Reconnect through your last bounce route",
    NULL, NULL, NULL, 0, ReconnectHudClick, ReconnectHudVisible, 20
};
RI_REGISTER_HUD_BUTTON ( kReconnect );

// ---- routes panel ----------------------------------------------------------------

#define PANEL_W 480
#define PANEL_H 360
#define ROWS    8

static bool g_open = false;
static int  g_selected = -1;
static int  g_top = 0;
static std::string g_pending;

static int PX () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ) / 2 - PANEL_W / 2; }
static int PY () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) / 2 - PANEL_H / 2; }

static void Refresh ();

static void PanelDraw ( Button *button, bool, bool )
{
    // ReImagined: same dark panel gradient as message boxes (the cyan login-box colour made the white text hard to read)
    bool glassPanel = RiGlassPanelBox ( button->x, button->y, button->width, button->height );   // ReImagined (GW-7)
    if ( !glassPanel ) {

    glBegin ( GL_QUADS );
        SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x, button->y + button->height );
        SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x, button->y );
        SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x + button->width, button->y );
        SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x + button->width, button->y + button->height );
    glEnd ();

    }
    SetColour ( "PanelBorder" );
    if ( !glassPanel ) border_draw ( button );   // ReImagined (GW-7)
}

static void SetStatus ( const char *text )
{
    if ( EclGetButton ( "ri_a4_status" ) ) EclRegisterCaptionChange ( "ri_a4_status", (char *) text );
}

static const RiRoute *Selected () { return RiRouteAt ( g_selected ); }

static void CloseClick ( Button * ) { RiRoutesPanelClose (); }

static void RowClick ( Button *button )
{
    g_selected = g_top + atoi ( button->name + strlen ( "ri_a4_row " ) );
    Refresh ();
    if ( Selected () && EclGetButton ( "ri_a4_name" ) )
        EclRegisterCaptionChange ( "ri_a4_name", (char *) Selected ()->name.c_str () );
}

static void ScrollClick ( Button *button )
{
    int top = g_top + ( strcmp ( button->name, "ri_a4_up" ) == 0 ? -ROWS : ROWS );
    if ( top < 0 || top >= RiRouteCount () ) return;
    g_top = top;
    Refresh ();
}

static void DoSave ( const std::string &name )
{
    std::vector<std::string> ips;
    CurrentIps ( ips );
    if ( RiRouteSave ( name.c_str (), ips ) ) {
        RiStatAdd ( "a4.routes_saved", 1 );
        g_selected = -1;
        Refresh ();
        SetStatus ( UT ( "reimagined.a4.saved", "Route saved." ) );
    }
    else
        SetStatus ( UT ( "reimagined.a4.save_failed", "Could not save: build a route on the map first (and the list may be full)." ) );
}

static void OverwriteYes ( Button * ) { remove_msgbox (); DoSave ( g_pending ); }

static void SaveClick ( Button * )
{
    Button *field = EclGetButton ( "ri_a4_name" );
    std::string name;
    if ( !field || !RiRouteSanitizeName ( field->caption, name ) ) { SetStatus ( UT ( "reimagined.a4.need_name", "Type a name for the route first." ) ); return; }
    std::vector<std::string> ips;
    CurrentIps ( ips );
    if ( ips.size () < 2 ) { SetStatus ( UT ( "reimagined.a4.nothing_to_save", "Your current connection is empty. Click servers on the map first." ) ); return; }
    if ( RiRouteFind ( name.c_str () ) ) {
        g_pending = name;
        char msg [200];
        UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a4.overwrite", "A route named '{1}' already exists.\nReplace it? The old route is lost." ), name.c_str () );
        create_yesnomsgbox ( UT ( "reimagined.a4.title", "Routes" ), msg, OverwriteYes );
        return;
    }
    DoSave ( name );
}

static void LoadOrConnect ( bool connect )
{
    const RiRoute *r = Selected ();
    if ( !r ) { SetStatus ( UT ( "reimagined.a4.pick", "Select a route first." ) ); return; }
    std::string err;
    std::vector<std::string> ips = r->ips;
    if ( !ApplyRoute ( ips, err ) ) { SetStatus ( err.c_str () ); return; }
    if ( connect ) { RiStatAdd ( "a4.routes_connected", 1 ); RiRoutesPanelClose (); Dial (); }
    else { SetStatus ( UT ( "reimagined.a4.loaded", "Route loaded. Press Connect on the map." ) ); }
}

static void LoadClick ( Button * )    { LoadOrConnect ( false ); }
static void ConnectClick ( Button * ) { LoadOrConnect ( true ); }

static void LastClick ( Button * )
{
    std::string err;
    if ( !ApplyRoute ( RiRouteLast (), err ) ) { SetStatus ( err.c_str () ); return; }
    RiStatAdd ( "a4.reconnects", 1 );
    RiRoutesPanelClose ();
    Dial ();
}

static void RemoveYes ( Button * )
{
    remove_msgbox ();
    if ( RiRouteRemove ( g_pending.c_str () ) ) { g_selected = -1; Refresh (); SetStatus ( UT ( "reimagined.a4.removed", "Route removed." ) ); }
}

static void RemoveClick ( Button * )
{
    if ( !Selected () ) { SetStatus ( UT ( "reimagined.a4.pick", "Select a route first." ) ); return; }
    g_pending = Selected ()->name;
    char msg [200];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a4.remove_confirm", "Remove the saved route '{1}'?\nThis cannot be undone." ), g_pending.c_str () );
    create_yesnomsgbox ( UT ( "reimagined.a4.title", "Routes" ), msg, RemoveYes );
}

static void RemoveRows ()
{
    for ( int i = 0; i < ROWS; ++i ) {
        char n [48];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a4_row %d", i );  EclRemoveButton ( n );
    }
}

static void Refresh ()
{
    if ( !g_open ) return;
    if ( g_selected >= RiRouteCount () ) g_selected = -1;
    RemoveRows ();
    const int x = PX (), y = PY ();
    for ( int i = 0; i < ROWS; ++i ) {
        int idx = g_top + i;
        const RiRoute *r = RiRouteAt ( idx );
        if ( !r ) break;
        char n [48], cap [160];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a4_row %d", i );
        UplinkSnprintf ( cap, sizeof ( cap ), "%s%s   (%d hops, to %s)", idx == g_selected ? "> " : "  ", r->name.c_str (),
                         (int) r->ips.size () - 1, r->ips.back ().c_str () );
        EclRegisterButton ( x + 15, y + 80 + i * 20, PANEL_W - 30, 16, cap, UT ( "reimagined.a4.row_tip", "Select this route" ), n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, RowClick, button_click, button_highlight );
    }
    if ( RiRouteCount () == 0 ) {
        EclRegisterButton ( x + 15, y + 80, PANEL_W - 30, 16, UT ( "reimagined.a4.empty", "(no saved routes yet: click servers on the map, then save)" ), "", "ri_a4_row 0" );
        EclRegisterButtonCallbacks ( "ri_a4_row 0", textbutton_draw, NULL, NULL, NULL );
    }
}

void RiRoutesPanelClose ()
{
    if ( !g_open ) return;
    g_open = false;
    RemoveRows ();
    const char *names [] = { "ri_a4_bg", "ri_a4_title", "ri_a4_close", "ri_a4_up", "ri_a4_down", "ri_a4_last",
                             "ri_a4_load", "ri_a4_connect", "ri_a4_remove", "ri_a4_name_label", "ri_a4_name",
                             "ri_a4_save", "ri_a4_status", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
}

static void Btn ( int x, int y, int w, int h, const char *cap, const char *tip, const char *name, void (*click) ( Button * ) )
{
    EclRegisterButton ( x, y, w, h, (char *) cap, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, click, click ? button_click : NULL, click ? button_highlight : NULL );
}

void RiRoutesPanelOpen ()
{
    if ( g_open ) { RiRoutesPanelClose (); return; }
    g_open = true;
    g_selected = -1;
    g_top = 0;
    const int x = PX (), y = PY ();
    EclRegisterButton ( x, y, PANEL_W, PANEL_H, "", "", "ri_a4_bg" );
    EclRegisterButtonCallbacks ( "ri_a4_bg", PanelDraw, NULL, NULL, NULL );
    Btn ( x + 8, y + 6, PANEL_W - 50, 20, UT ( "reimagined.a4.panel_title", "Saved bounce routes" ), "", "ri_a4_title", NULL );
    Btn ( x + PANEL_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.a4.close", "Close" ), "ri_a4_close", CloseClick );
    Btn ( x + 15, y + 38, 290, 18, UT ( "reimagined.a4.last", "Reconnect last route" ), UT ( "reimagined.a4.last_tip", "Rebuild the route of your most recent connection and dial it" ), "ri_a4_last", LastClick );
    Btn ( x + PANEL_W - 70, y + 38, 25, 18, "^", UT ( "reimagined.a3.up", "Previous page" ), "ri_a4_up", ScrollClick );
    Btn ( x + PANEL_W - 40, y + 38, 25, 18, "v", UT ( "reimagined.a3.down", "Next page" ), "ri_a4_down", ScrollClick );
    Btn ( x + 15, y + 262, 140, 18, UT ( "reimagined.a4.load", "Load" ), UT ( "reimagined.a4.load_tip", "Put the selected route into your connection" ), "ri_a4_load", LoadClick );
    Btn ( x + 165, y + 262, 140, 18, UT ( "reimagined.a4.connect", "Connect" ), UT ( "reimagined.a4.connect_tip", "Load the selected route and dial it" ), "ri_a4_connect", ConnectClick );
    Btn ( x + 315, y + 262, 150, 18, UT ( "reimagined.a4.remove", "Remove" ), UT ( "reimagined.a4.remove_tip", "Remove the selected route from the list" ), "ri_a4_remove", RemoveClick );
    Btn ( x + 15, y + 292, 50, 18, UT ( "reimagined.a3.name", "Name" ), "", "ri_a4_name_label", NULL );
    Btn ( x + 70, y + 292, 250, 18, "", UT ( "reimagined.a4.name_tip", "Type a name for the route" ), "ri_a4_name", NULL );
    EclRegisterButtonCallbacks ( "ri_a4_name", textbutton_draw, NULL, button_click, button_highlight );
    EclMakeButtonEditable ( "ri_a4_name" );
    Btn ( x + 330, y + 292, 135, 18, UT ( "reimagined.a4.save_current", "Save current" ), UT ( "reimagined.a4.save_tip", "Save the route you have built on the map" ), "ri_a4_save", SaveClick );
    Btn ( x + 15, y + 322, PANEL_W - 30, 28, "", "", "ri_a4_status", NULL );
    Refresh ();
}

// ---- world map buttons -------------------------------------------------------------

static void MapRoutesClick ( Button * ) { RiRoutesPanelOpen (); }
static void MapRedialClick ( Button * ) { RiRouteReconnectLast (); }

void RiRoutesWorldMapCreate ( int x1, int y1 )
{
    EclRegisterButton ( x1 + 10, y1 + 10, 60, 15, UT ( "reimagined.a4.map_routes", "Routes" ), UT ( "reimagined.a4.map_routes_tip", "Named, saved bounce routes" ), "ri_a4_map_routes" );
    EclRegisterButtonCallbacks ( "ri_a4_map_routes", textbutton_draw, MapRoutesClick, button_click, button_highlight );
    EclRegisterButton ( x1 + 76, y1 + 10, 60, 15, UT ( "reimagined.a4.map_redial", "Redial" ), UT ( "reimagined.a4.last_tip", "Rebuild the route of your most recent connection and dial it" ), "ri_a4_map_redial" );
    EclRegisterButtonCallbacks ( "ri_a4_map_redial", textbutton_draw, MapRedialClick, button_click, button_highlight );
}

void RiRoutesWorldMapRemove ()
{
    RiRoutesPanelClose ();
    EclRemoveButton ( "ri_a4_map_routes" );
    EclRemoveButton ( "ri_a4_map_redial" );
}
