// ReImagined (ZephyrOS, phases 1 and 1b): the app registry behind the ZephyrOS dock.
//
// Every app the dock shows registers itself from its own .cpp, like the other
// ReImagined registries (docs/reimagined/EXTENDING.md):
//
//     static const ZApp kMonitor = {
//         "monitor",                                  // id, unique
//         "reimagined.zephyr.app.monitor", "Monitor", // UT key and English name (hover label)
//         0xE0558F,                                   // fixed accent colour (0xRRGGBB)
//         ZOS_ICON_MONITOR,                           // icon drawn on the tile
//         SCREEN_HW,                                  // local screen it toggles (0: none)
//         NULL, NULL, NULL, NULL,                     // open, running, badge, visible (all optional)
//         80,                                         // order, left to right
//         NULL                                        // dock menu (optional)
//     };
//     RI_REGISTER_ZOS_APP ( kMonitor );
//
// The dock draws the hi-res art "zephyr/<id>.tif" from the theme folder when it exists
// (tools/art/zephyr_icons.py), else the vector icon.
//
// Phase 1 apps open the closest existing screen; later phases replace `screencode`
// / `open` with their rebuilt ZephyrOS window without touching the dock.

#ifndef RI_ZEPHYR_ZAPPS_H
#define RI_ZEPHYR_ZAPPS_H

#include <string>
#include <vector>

#include "reimagined/core/registrar.h"

enum ZIcon {
    ZOS_ICON_GATEWAY, ZOS_ICON_TERMINAL, ZOS_ICON_BROWSER, ZOS_ICON_MAIL, ZOS_ICON_NETWORK,
    ZOS_ICON_MISSIONS, ZOS_ICON_TOOLS, ZOS_ICON_MONITOR, ZOS_ICON_MARKET, ZOS_ICON_CONNECTION,
    ZOS_ICON_COUNT
};

// One row of a ZephyrOS menu (dock menus, menu bar menus).
struct ZMenuEntry
{
    std::string label;
    void      (*run) ( int arg );   // NULL: a disabled row
    int         arg;
};

ZMenuEntry ZMenuItem ( const std::string &label, void (*run) ( int ), int arg = 0 );

struct ZApp
{
    const char *id;
    const char *nameKey;
    const char *name;
    unsigned    accent;             // 0xRRGGBB; fixed per app (owner decision)
    int         icon;               // ZIcon
    int         screencode;         // local screen toggled on click, 0 for none
    void      (*open)    ();        // custom open (overrides the screen toggle)
    bool      (*running) ();        // shows the running dot; NULL: "its screen is open"
    int       (*badge)   ();        // number in the red badge (0 hides it); NULL: none
    bool      (*visible) ();        // NULL: always on the dock
    int         order;
    // Phase 1b: a dock menu. When set and it adds rows, clicking the tile opens the menu above
    // it instead of calling open / toggling the screen. NULL: no menu.
    void      (*menu)    ( std::vector<ZMenuEntry> &rows );
};

bool        ZRegisterApp ( const ZApp &app );
int         ZAppCount    ();
const ZApp *ZGetApp      ( int index );             // sorted by order, then id
const ZApp *ZFindApp     ( const char *id );

struct ZAppRegistrar { ZAppRegistrar ( const ZApp &app ) { ZRegisterApp ( app ); } };

#define RI_REGISTER_ZOS_APP(app) \
    static ZAppRegistrar RI_UNIQUE_NAME(ri_zos_app_) ( app )

#endif
