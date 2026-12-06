// ReImagined (ZephyrOS, phase 1): the ZephyrOS desktop shell at runtime.
//
// Off by default while it is being built. Turn it on from the HUD's Ops menu
// ("ZephyrOS") or with the hidden option zephyr_shell 1. While on, the shell
// adds to the in-game HUD:
//
//   - a floating dock at the bottom centre: one tile per registered app
//     (zapps.h), magnifying under the mouse, with the app's name in a label
//     while hovered, a running dot while its window is open and a badge;
//   - a menu bar across the top: the ZephyrOS mark (menu: About, Log off) and
//     the focused app on the left; game speed, connection, trace, balance and
//     clock on the right. It covers the classic date / speed / log-off controls
//     and takes over their jobs;
//   - an About window drawn with the ZephyrOS window chrome.
//
// In phase 1 the dock floats above the classic bottom toolbar and the menu bar
// stops at the classic mini map. Phase 1b retires both; see ZEPHYR.md.

#ifndef RI_ZEPHYR_ZSHELL_H
#define RI_ZEPHYR_ZSHELL_H

#include "reimagined/zephyr/zlayout.h"

#define ZOS_BUTTON_MENUBAR  "ri_zos_menubar"
#define ZOS_BUTTON_DOCK     "ri_zos_dock"
#define ZOS_BUTTON_ABOUT    "ri_zos_about"
#define ZOS_BUTTON_MENU     "ri_zos_menu"

bool ZosEnabled    ();
void ZosSetEnabled ( bool on );         // stores the option; buttons follow on the next HUD update

// The dock tile under the mouse (-1 for none) and the app it opens, as of the last frame.
int  ZosDockHover  ();

// Opens a registered app as if its dock tile was clicked. False if there is no such app
// or it is hidden.
bool ZosOpenApp    ( const char *id );

// Shows a short "arrives in a later ZephyrOS update" note for an app that has no window yet.
void ZosComingSoon ( const char *appName );

// The ZephyrOS menu under the mark at the left of the menu bar: About ZephyrOS, Log off.
bool ZosMenuIsOpen ();
void ZosMenuToggle ();

// Where the game-speed control is drawn in the menu bar (for tests and the bot).
ZRect ZosSpeedControlRect ();

bool ZosAboutIsOpen ();
void ZosAboutToggle ();

#endif
