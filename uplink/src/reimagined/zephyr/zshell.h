// ReImagined (ZephyrOS, phase 1b): the ZephyrOS desktop shell at runtime.
//
// On by default. "Use the classic HUD" in the ZephyrOS menu turns it off (the
// hidden option zephyr_shell 0); the classic toolbar's Ops menu ("ZephyrOS")
// turns it back on. While on, the shell replaces the classic HUD:
//
//   - a dock fixed at the bottom centre: one tile per registered app (zapps.h)
//     with its hi-res art, magnifying under the mouse, the app's name in a label
//     while hovered, a running dot while its window is open and a badge. Apps
//     with a dock menu (Mail, Missions, ...) open it above the tile;
//   - a menu bar across the top: the ZephyrOS menu (About, Save, Use the classic
//     HUD, Log off), the Utilities menu (every feature that had a toolbar or Ops
//     button) and the focused app on the left; connection, trace, balance, game
//     speed and the date and time on the right;
//   - an About window drawn with the ZephyrOS window chrome.
//
// The classic toolbar, top-left date / location bar and mini map are hidden, not
// removed (zshell.cpp explains why), and come back when the shell is turned off.

#ifndef RI_ZEPHYR_ZSHELL_H
#define RI_ZEPHYR_ZSHELL_H

#include <string>

#include "reimagined/zephyr/zlayout.h"

#define ZOS_BUTTON_MENUBAR  "ri_zos_menubar"
#define ZOS_BUTTON_DOCK     "ri_zos_dock"
#define ZOS_BUTTON_ABOUT    "ri_zos_about"
#define ZOS_BUTTON_CONNECTION "ri_zos_connection"
#define ZOS_BUTTON_MENU     "ri_zos_menu"       // the open pop-up menu (menu bar title or dock tile)

bool ZosEnabled    ();
void ZosSetEnabled ( bool on );         // stores the option; buttons follow on the next HUD update

// The dock tile under the mouse (-1 for none) and the app it opens, as of the last frame.
int  ZosDockHover  ();

// Opens a registered app as if its dock tile was clicked (ignoring its dock menu). False if
// there is no such app or it is hidden.
bool ZosOpenApp    ( const char *id );
// Opens an app's dock menu above its tile. False if it has none or the shell is off.
bool ZosOpenAppMenu ( const char *id );

// Shows a short "arrives in a later ZephyrOS update" note for an app that has no window yet.
void ZosComingSoon ( const char *appName );

// Menu bar titles: 0 is the ZephyrOS mark, 1 is Utilities.
ZRect ZosMenuTitleRect ( int index );

// The open pop-up menu, if any (one at a time).
bool        ZosMenuIsOpen   ();
void        ZosMenuToggle   ();         // the ZephyrOS menu under the mark
void        ZosMenuClose    ();
int         ZosMenuRowCount ();
std::string ZosMenuRowLabel ( int row );
ZRect       ZosMenuRect     ();
std::string ZosMenuOwner    ();         // "title:<index>" or "app:<id>"

// Where the game-speed control is drawn in the menu bar (for tests and the bot).
ZRect ZosSpeedControlRect ();

// Drops the live connection exactly as the world map's Connect button does when connected (access log,
// trace and pursuit end through Connection::Disconnect, then the "disconnected" screen). False if offline.
bool  ZosDisconnect ();
// Where the menu bar's Disconnect button is drawn (empty while offline), for tests and the bot.
ZRect ZosDisconnectRect ();

// True while the classic HUD is hidden behind the shell.
bool ZosClassicHudHidden ();

bool ZosAboutIsOpen ();
void ZosAboutToggle ();
bool ZosConnectionIsOpen ();
void ZosConnectionToggle ();

#endif
