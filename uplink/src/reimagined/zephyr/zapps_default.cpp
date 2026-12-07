// ReImagined (ZephyrOS, phases 1 and 1b): the ten dock apps from the approved spec, with their
// fixed accent colours. Until each app is rebuilt as a ZephyrOS window (phases 2 to 4) it opens
// the closest classic screen, or says it is coming. Phase 1b adds dock menus: they reach
// everything the classic toolbar did (mail, missions, status, finances, the HUD upgrades).
//
//   Order agreed with the owner: Monitor, Network, Connection, Tools are rebuilt first,
//   then Mail, Missions, Browser, Gateway, Market. The dock order below is the everyday
//   left-to-right order, not the build order.

#include "stdafx.h"

#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/mission.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/hud_interface.h"
#include "interface/localinterface/sw_interface.h"
#include "interface/localinterface/worldmap/worldmap_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zshell.h"
#include "reimagined/zephyr/ztools.h"

#include "mmgr.h"

namespace {

Player *P () { return game->GetWorld ()->GetPlayer (); }
LocalInterface *LI () { return game->GetInterface ()->GetLocalInterface (); }

void Toggle ( int screen, int index = -1 )
{
    if ( LI ()->InScreen () == screen ) LI ()->RunScreen ( SCREEN_NONE );
    else                                LI ()->RunScreen ( screen, index );
}

void Run ( int screen ) { LI ()->RunScreen ( screen ); }

// A row that opens a screen, or a disabled one when the gateway lacks the upgrade.
ZMenuEntry ScreenRow ( const char *key, const char *english, int screen, bool enabled = true )
{
    return ZMenuItem ( UT ( key, english ), enabled ? Run : NULL, screen );
}

// ---- Gateway: memory banks and agent status ----
void GatewayMenu ( std::vector<ZMenuEntry> &rows )
{
    rows.push_back ( ScreenRow ( "reimagined.zephyr.gateway.memory", "Memory banks", SCREEN_MEMORY ) );
    rows.push_back ( ScreenRow ( "reimagined.zephyr.gateway.status", "Agent status", SCREEN_STATUS ) );
}

// ---- Mail: new message, then the inbox, newest first ----
int  MailBadge   () { return P ()->messages.Size (); }
bool MailRunning () { int s = LI ()->InScreen (); return s == SCREEN_EMAIL || s == SCREEN_SENDMAIL; }
void MailOpen ()
{
    if ( MailRunning () ) { LI ()->RunScreen ( SCREEN_NONE ); return; }
    int n = P ()->messages.Size ();
    if ( n > 0 ) LI ()->RunScreen ( SCREEN_EMAIL, n - 1 );
    else         LI ()->RunScreen ( SCREEN_SENDMAIL );
}
void ReadMail ( int index ) { LI ()->RunScreen ( SCREEN_EMAIL, index ); }
void MailMenu ( std::vector<ZMenuEntry> &rows )
{
    rows.push_back ( ScreenRow ( "reimagined.zephyr.mail.new", "New message...", SCREEN_SENDMAIL ) );
    LList <Message *> &inbox = P ()->messages;
    for ( int i = inbox.Size () - 1; i >= 0; --i ) {
        Message *m = inbox.GetData ( i );
        if ( !m ) continue;
        const char *subject = m->GetSubject ();
        char label [256];
        UtFormat ( label, sizeof ( label ), UT ( "reimagined.zephyr.mail.row", "{1}  ({2})" ),
                   subject && *subject ? subject : UT ( "reimagined.zephyr.mail.nosubject", "(no subject)" ), m->from );
        rows.push_back ( ZMenuItem ( label, ReadMail, i ) );
    }
}

// ---- Network: the large world map for now ----
bool NetworkRunning () { return WorldMapInterface::IsVisibleWorldMapInterface () == WORLDMAP_LARGE; }
void NetworkOpen ()
{
    if ( NetworkRunning () ) WorldMapInterface::CloseWorldMapInterface_Large ();
    else {
        // like clicking the mini map: close any screen, then swap the mini map for the full one
        LI ()->RunScreen ( SCREEN_NONE );
        WorldMapInterface::CreateWorldMapInterface ( WORLDMAP_LARGE );
    }
}

// ---- Missions: every accepted mission ----
int  MissionsBadge   () { return P ()->missions.Size (); }
bool MissionsRunning () { int s = LI ()->InScreen (); return s == SCREEN_MISSION || s == SCREEN_RI_RIVALS; }
void MissionsOpen ()
{
    if ( P ()->missions.Size () == 0 ) {
        create_msgbox ( (char *) "ZephyrOS", (char *) UT ( "reimagined.zephyr.missions.none",
                        "No missions yet. Find work on the Uplink bulletin board." ) );
        return;
    }
    Toggle ( SCREEN_MISSION, 0 );
}
void ReadMission ( int index ) { LI ()->RunScreen ( SCREEN_MISSION, index ); }
void MissionsMenu ( std::vector<ZMenuEntry> &rows )
{
    LList <Mission *> &missions = P ()->missions;
    for ( int i = 0; i < missions.Size (); ++i ) {
        Mission *m = missions.GetData ( i );
        if ( m ) rows.push_back ( ZMenuItem ( m->description, ReadMission, i ) );
    }
    if ( rows.empty () )
        rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.missions.empty", "No missions yet" ), NULL ) );
    rows.push_back ( ZMenuItem ( UT ( "reimagined.zephyr.missions.rivals", "Rival hackers..." ), Run, SCREEN_RI_RIVALS ) );
}

// ---- Tools: the run-software menu ----
bool ToolsRunning () { return LI ()->InScreen () == SCREEN_RI_TOOLS; }
void ToolsOpen    () { Toggle ( SCREEN_RI_TOOLS ); }

// ---- Market: the stock market and your accounts ----
void MarketMenu ( std::vector<ZMenuEntry> &rows )
{
    rows.push_back ( ScreenRow ( "reimagined.zephyr.market.stocks", "Stock market", SCREEN_RI_MARKET ) );
    rows.push_back ( ScreenRow ( "reimagined.zephyr.market.finances", "Finances", SCREEN_FINANCE ) );
}

// ---- Connection: the HUD upgrades (analyser, LAN viewer, IRC) ----
bool Has ( int upgrade ) { return P ()->gateway.HasHUDUpgrade ( upgrade ); }
bool ConnectionRunning () { if ( ZosConnectionIsOpen () ) return true; int s = LI ()->InScreen (); return s == SCREEN_ANALYSER || s == SCREEN_LAN || s == SCREEN_IRC; }
void ConnectionOpen ()
{
    if ( !Has ( HUDUPGRADE_CONNECTIONANALYSIS ) ) {
        ZosConnectionToggle ();   // ReImagined: own connection window instead of a stub
        return;
    }
    Toggle ( SCREEN_ANALYSER );
}
void ConnectionMenu ( std::vector<ZMenuEntry> &rows )
{
    rows.push_back ( ScreenRow ( "reimagined.zephyr.connection.analyser", "Connection analyser", SCREEN_ANALYSER, Has ( HUDUPGRADE_CONNECTIONANALYSIS ) ) );
    rows.push_back ( ScreenRow ( "reimagined.zephyr.connection.lan", "LAN viewer", SCREEN_LAN, Has ( HUDUPGRADE_LANVIEW ) ) );
    rows.push_back ( ScreenRow ( "reimagined.zephyr.connection.irc", "IRC client", SCREEN_IRC, Has ( HUDUPGRADE_IRCCLIENT ) ) );
}

//                       id            UT key                                 English        accent    icon                 screen             open            running            badge          visible order  dock menu
const ZApp kGateway    = { "gateway",    "reimagined.zephyr.app.gateway",    "Gateway",    0x3B82F6, ZOS_ICON_GATEWAY,    SCREEN_MEMORY,     NULL,           NULL,              NULL,          NULL,  10, GatewayMenu };
const ZApp kTerminal   = { "terminal",   "reimagined.zephyr.app.terminal",   "Terminal",   0x64748B, ZOS_ICON_TERMINAL,   0,                 NULL,           NULL,              NULL,          NULL,  20, NULL };
const ZApp kBrowser    = { "browser",    "reimagined.zephyr.app.browser",    "Browser",    0xF97316, ZOS_ICON_BROWSER,    0,                 NULL,           NULL,              NULL,          NULL,  30, NULL };
const ZApp kMail       = { "mail",       "reimagined.zephyr.app.mail",       "Mail",       0x22D3EE, ZOS_ICON_MAIL,       0,                 MailOpen,       MailRunning,       MailBadge,     NULL,  40, MailMenu };
const ZApp kNetwork    = { "network",    "reimagined.zephyr.app.network",    "Network",    0x22C55E, ZOS_ICON_NETWORK,    0,                 NetworkOpen,    NetworkRunning,    NULL,          NULL,  50, NULL };
const ZApp kMissions   = { "missions",   "reimagined.zephyr.app.missions",   "Missions",   0xEF4444, ZOS_ICON_MISSIONS,   0,                 MissionsOpen,   MissionsRunning,   MissionsBadge, NULL,  60, MissionsMenu };
const ZApp kTools      = { "tools",      "reimagined.zephyr.app.tools",      "Tools",      0xA855F7, ZOS_ICON_TOOLS,      0,                 ToolsOpen,      ToolsRunning,      NULL,          NULL,  70, NULL };
const ZApp kMonitor    = { "monitor",    "reimagined.zephyr.app.monitor",    "Monitor",    0xEC4899, ZOS_ICON_MONITOR,    SCREEN_HW,         NULL,           NULL,              NULL,          NULL,  80, NULL };
const ZApp kMarket     = { "market",     "reimagined.zephyr.app.market",     "Market",     0xEAB308, ZOS_ICON_MARKET,     SCREEN_RI_MARKET,  NULL,           NULL,              NULL,          NULL,  90, MarketMenu };
const ZApp kConnection = { "connection", "reimagined.zephyr.app.connection", "Connection", 0x14B8A6, ZOS_ICON_CONNECTION, 0,                 ConnectionOpen, ConnectionRunning, NULL,          NULL, 100, ConnectionMenu };

RI_REGISTER_ZOS_APP ( kGateway );
RI_REGISTER_ZOS_APP ( kTerminal );
RI_REGISTER_ZOS_APP ( kBrowser );
RI_REGISTER_ZOS_APP ( kMail );
RI_REGISTER_ZOS_APP ( kNetwork );
RI_REGISTER_ZOS_APP ( kMissions );
RI_REGISTER_ZOS_APP ( kTools );
RI_REGISTER_ZOS_APP ( kMonitor );
RI_REGISTER_ZOS_APP ( kMarket );
RI_REGISTER_ZOS_APP ( kConnection );

} // namespace
