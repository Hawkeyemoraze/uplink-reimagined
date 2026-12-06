// ReImagined (ZephyrOS, phase 1): the ten dock apps from the approved spec, with their fixed
// accent colours. Until each app is rebuilt as a ZephyrOS window (phases 2 to 4) it opens the
// closest classic screen, or says it is coming.
//
//   Order agreed with the owner: Monitor, Network, Connection, Tools are rebuilt first,
//   then Mail, Missions, Browser, Gateway, Market. The dock order below is the everyday
//   left-to-right order, not the build order.

#include "stdafx.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/hud_interface.h"
#include "interface/localinterface/sw_interface.h"
#include "interface/localinterface/worldmap/worldmap_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zshell.h"

#include "mmgr.h"

namespace {

Player *P () { return game->GetWorld ()->GetPlayer (); }
LocalInterface *LI () { return game->GetInterface ()->GetLocalInterface (); }

void Toggle ( int screen, int index = -1 )
{
    if ( LI ()->InScreen () == screen ) LI ()->RunScreen ( SCREEN_NONE );
    else                                LI ()->RunScreen ( screen, index );
}

// ---- Mail: newest message, or a new one when the inbox is empty ----
int  MailBadge   () { return P ()->messages.Size (); }
bool MailRunning () { int s = LI ()->InScreen (); return s == SCREEN_EMAIL || s == SCREEN_SENDMAIL; }
void MailOpen ()
{
    if ( MailRunning () ) { LI ()->RunScreen ( SCREEN_NONE ); return; }
    int n = P ()->messages.Size ();
    if ( n > 0 ) LI ()->RunScreen ( SCREEN_EMAIL, n - 1 );
    else         LI ()->RunScreen ( SCREEN_SENDMAIL );
}

// ---- Network: the large world map for now ----
bool NetworkRunning () { return WorldMapInterface::IsVisibleWorldMapInterface () == WORLDMAP_LARGE; }
void NetworkOpen ()
{
    if ( NetworkRunning () ) WorldMapInterface::CloseWorldMapInterface_Large ();
    else                     WorldMapInterface::CreateWorldMapInterface_Large ();
}

// ---- Missions: the first accepted mission ----
int  MissionsBadge   () { return P ()->missions.Size (); }
bool MissionsRunning () { return LI ()->InScreen () == SCREEN_MISSION; }
void MissionsOpen ()
{
    if ( P ()->missions.Size () == 0 ) {
        create_msgbox ( (char *) "ZephyrOS", (char *) UT ( "reimagined.zephyr.missions.none",
                        "No missions yet. Find work on the Uplink bulletin board." ) );
        return;
    }
    Toggle ( SCREEN_MISSION, 0 );
}

// ---- Tools: the run-software menu ----
bool ToolsRunning () { return SWInterface::IsVisibleSoftwareMenu (); }
void ToolsOpen    () { SWInterface::ToggleSoftwareMenu (); }

// ---- Connection: the connection analyser when the gateway has it ----
bool ConnectionRunning () { return LI ()->InScreen () == SCREEN_ANALYSER; }
void ConnectionOpen ()
{
    if ( !P ()->gateway.HasHUDUpgrade ( HUDUPGRADE_CONNECTIONANALYSIS ) ) {
        ZosComingSoon ( UT ( "reimagined.zephyr.app.connection", "Connection" ) );
        return;
    }
    Toggle ( SCREEN_ANALYSER );
}

//                       id            UT key                                 English        accent    icon                 screen             open            running            badge          visible order
const ZApp kGateway    = { "gateway",    "reimagined.zephyr.app.gateway",    "Gateway",    0x3B82F6, ZOS_ICON_GATEWAY,    SCREEN_MEMORY,     NULL,           NULL,              NULL,          NULL,  10 };
const ZApp kTerminal   = { "terminal",   "reimagined.zephyr.app.terminal",   "Terminal",   0x64748B, ZOS_ICON_TERMINAL,   0,                 NULL,           NULL,              NULL,          NULL,  20 };
const ZApp kBrowser    = { "browser",    "reimagined.zephyr.app.browser",    "Browser",    0xF97316, ZOS_ICON_BROWSER,    0,                 NULL,           NULL,              NULL,          NULL,  30 };
const ZApp kMail       = { "mail",       "reimagined.zephyr.app.mail",       "Mail",       0x22D3EE, ZOS_ICON_MAIL,       0,                 MailOpen,       MailRunning,       MailBadge,     NULL,  40 };
const ZApp kNetwork    = { "network",    "reimagined.zephyr.app.network",    "Network",    0x22C55E, ZOS_ICON_NETWORK,    0,                 NetworkOpen,    NetworkRunning,    NULL,          NULL,  50 };
const ZApp kMissions   = { "missions",   "reimagined.zephyr.app.missions",   "Missions",   0xEF4444, ZOS_ICON_MISSIONS,   0,                 MissionsOpen,   MissionsRunning,   MissionsBadge, NULL,  60 };
const ZApp kTools      = { "tools",      "reimagined.zephyr.app.tools",      "Tools",      0xA855F7, ZOS_ICON_TOOLS,      0,                 ToolsOpen,      ToolsRunning,      NULL,          NULL,  70 };
const ZApp kMonitor    = { "monitor",    "reimagined.zephyr.app.monitor",    "Monitor",    0xEC4899, ZOS_ICON_MONITOR,    SCREEN_HW,         NULL,           NULL,              NULL,          NULL,  80 };
const ZApp kMarket     = { "market",     "reimagined.zephyr.app.market",     "Market",     0xEAB308, ZOS_ICON_MARKET,     SCREEN_RI_MARKET,  NULL,           NULL,              NULL,          NULL,  90 };
const ZApp kConnection = { "connection", "reimagined.zephyr.app.connection", "Connection", 0x14B8A6, ZOS_ICON_CONNECTION, 0,                 ConnectionOpen, ConnectionRunning, NULL,          NULL, 100 };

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
