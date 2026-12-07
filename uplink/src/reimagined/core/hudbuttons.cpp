// ReImagined: HUD button registry (task F0-3). See hudbuttons.h.

#include <stddef.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <stdlib.h>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "options/options.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/sw_interface.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/hooks.h"          // RiRunHudUpdates (ZephyrOS shell)

#include "mmgr.h"


#define RI_HUD_BUTTON_SIZE      24
#define RI_HUD_BUTTON_SPACING   27


static std::vector<RiHudButton> &Buttons ()
{
    static std::vector<RiHudButton> list;
    return list;
}

static bool OrderLess ( const RiHudButton &a, const RiHudButton &b )
{
    if ( a.order != b.order ) return a.order < b.order;
    return strcmp ( a.name, b.name ) < 0;
}

bool RiRegisterHudButton ( const RiHudButton &button )
{

    if ( !button.name || !button.name[0] ) {
        RiRegistryReportProblem ( "hud", "button without a name" );
        return false;
    }
    if ( strncmp ( button.name, "hud_", 4 ) == 0 ) {
        RiRegistryReportProblem ( "hud", "button '%s' uses the vanilla 'hud_' prefix; use 'ri_<slot>_'", button.name );
        return false;
    }
    if ( RiFindHudButton ( button.name ) ) {
        RiRegistryReportProblem ( "hud", "button '%s' registered twice", button.name );
        return false;
    }
    if ( ( button.image || button.image_h || button.image_c ) && !( button.image && button.image_h && button.image_c ) ) {
        RiRegistryReportProblem ( "hud", "button '%s' needs all three images or none", button.name );
        return false;
    }
    if ( button.screencode != 0 && RiHudButtonForScreen ( button.screencode ) ) {
        RiRegistryReportProblem ( "hud", "button '%s': screen %d already has a button", button.name, button.screencode );
        return false;
    }

    std::vector<RiHudButton> &list = Buttons ();
    list.push_back ( button );
    std::stable_sort ( list.begin (), list.end (), OrderLess );
    return true;

}

int RiHudButtonCount ()
{
    return (int) Buttons ().size ();
}

const RiHudButton *RiGetHudButton ( int index )
{
    if ( index < 0 || index >= RiHudButtonCount () ) return NULL;
    return &Buttons ()[index];
}

const RiHudButton *RiFindHudButton ( const char *name )
{

    if ( !name ) return NULL;
    std::vector<RiHudButton> &list = Buttons ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( strcmp ( list[i].name, name ) == 0 ) return &list[i];
    return NULL;

}

const char *RiHudButtonForScreen ( int screencode )
{

    if ( screencode == 0 ) return NULL;
    std::vector<RiHudButton> &list = Buttons ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( list[i].screencode == screencode ) return list[i].name;
    return NULL;

}


// Default click: toggle the button's local screen, like the vanilla toolbar.

static void RiHudRun ( const RiHudButton *entry, Button *button )
{

    if ( !entry ) return;

    if ( entry->callback ) {
        entry->callback ( button );
        return;
    }

    if ( entry->screencode == 0 ) return;

    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    if ( li->InScreen () == entry->screencode )
        li->RunScreen ( SCREEN_NONE );
    else
        li->RunScreen ( entry->screencode );

}

static void RiHudButtonClick ( Button *button )
{
    RiHudRun ( button ? RiFindHudButton ( button->name ) : NULL, button );
}

bool RiHudActivate ( const char *name )
{
    const RiHudButton *entry = RiFindHudButton ( name );
    if ( !entry || ( entry->visible && !entry->visible () ) ) return false;
    RiHudOpsClose ();
    RiHudRun ( entry, NULL );
    return true;
}


// ---- the Ops menu ---------------------------------------------------------------------------
//
// Feature buttons with an order in [RI_HUD_OPS_FIRST, RI_HUD_OPS_END) are not placed on the toolbar;
// they share one "Ops" button that opens a vertical list above it. The pinned few (the daemon) stay.

#define RI_OPS_BUTTON       "ri_ops_menu"
#define RI_OPS_ITEM         "ri_ops_item_"
#define RI_OPS_ITEM_W       132
#define RI_OPS_ITEM_H       20
#define RI_OPS_ITEM_STEP    22

static bool g_opsOpen = false;
static int  g_opsX = 0, g_opsY = 0;                 // Ops button position (target)
static std::vector<std::string> g_opsItems;         // names currently shown in the menu

bool RiHudButtonInOps ( const RiHudButton &b )
{
    if ( b.order < RI_HUD_OPS_FIRST || b.order >= RI_HUD_OPS_END ) return false;
    if ( strcmp ( b.name, "ri_c3ai_hud" ) == 0 ) return false;       // Script Daemon stays on the bar
    return true;
}

bool RiHudOpsIsOpen () { return g_opsOpen; }

static void OpsRemoveItems ()
{
    char bname [64];
    for ( size_t i = 0; i < g_opsItems.size (); ++i ) {
        UplinkSnprintf ( bname, sizeof ( bname ), RI_OPS_ITEM "%d", (int) i );
        if ( EclGetButton ( bname ) ) EclRemoveButton ( bname );
    }
    g_opsItems.clear ();
}

void RiHudOpsOpen () { g_opsOpen = true; }

void RiHudOpsClose ()
{
    if ( !g_opsOpen ) return;
    g_opsOpen = false;
    OpsRemoveItems ();
}

// The Tools (software) menu closes on a press on anything else, like a start menu: it used to stay
// open over server screens and hide their buttons. A press on nothing already closes it on release
// (opengl.cpp); its own toolbar button and the dock (its Tools tile) toggle it themselves.
static void SoftwareMenuMouseDown ( const char *name )
{
    if ( !name || !game || !game->IsRunning () || !SWInterface::IsVisibleSoftwareMenu () ) return;
    static const char *own [] = { "hud_swmenu", "hud_software", "hud_version", "ri_zos_dock", "ri_zos_menu", "tooltip" };
    for ( size_t i = 0; i < sizeof ( own ) / sizeof ( own [0] ); ++i )
        if ( strncmp ( name, own [i], strlen ( own [i] ) ) == 0 ) return;
    SWInterface::ToggleSoftwareMenu ();
}

void RiHudOpsMouseDown ( const char *buttonName )
{
    SoftwareMenuMouseDown ( buttonName );
    if ( !g_opsOpen ) return;
    if ( buttonName && ( strncmp ( buttonName, RI_OPS_ITEM, strlen ( RI_OPS_ITEM ) ) == 0 ||
                         strcmp ( buttonName, RI_OPS_BUTTON ) == 0 ) ) return;
    RiHudOpsClose ();
}

static void OpsItemDraw ( Button *button, bool highlighted, bool clicked )
{
    // an item whose screen is open stays lit, like the vanilla toolbar buttons
    bool lit = false;
    int idx = atoi ( button->name + strlen ( RI_OPS_ITEM ) );
    if ( idx >= 0 && idx < (int) g_opsItems.size () ) {
        const RiHudButton *e = RiFindHudButton ( g_opsItems[idx].c_str () );
        if ( e && e->screencode && game && game->GetInterface () &&
             game->GetInterface ()->GetLocalInterface ()->InScreen () == e->screencode ) lit = true;
    }
    button_draw ( button, highlighted || lit, clicked );
}

static void OpsItemClick ( Button *button )
{
    int idx = atoi ( button->name + strlen ( RI_OPS_ITEM ) );
    if ( idx < 0 || idx >= (int) g_opsItems.size () ) return;
    std::string name = g_opsItems[idx];
    RiHudOpsClose ();                                   // removes this button; copy first
    RiHudRun ( RiFindHudButton ( name.c_str () ), NULL );
}

static void OpsToggleClick ( Button * )
{
    if ( g_opsOpen ) RiHudOpsClose ();
    else g_opsOpen = true;                              // items are built by the next update
}

// Builds or refreshes the open menu from the currently visible grouped buttons.
static void OpsSync ( const std::vector<const RiHudButton *> &members )
{

    if ( !g_opsOpen ) return;

    std::vector<std::string> want;
    for ( size_t i = 0; i < members.size (); ++i ) want.push_back ( members[i]->name );
    if ( want == g_opsItems && !want.empty () ) return;

    std::vector<std::string> wantCopy = want;
    OpsRemoveItems ();
    g_opsItems = wantCopy;

    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int n = (int) members.size ();
    int x = g_opsX;
    if ( x + RI_OPS_ITEM_W > screenw - 2 ) x = screenw - 2 - RI_OPS_ITEM_W;
    if ( x < 2 ) x = 2;

    for ( int i = 0; i < n; ++i ) {

        char bname [64], caption [128], tooltip [256];
        UplinkSnprintf ( bname, sizeof ( bname ), RI_OPS_ITEM "%d", i );
        UplinkStrncpy ( caption, members[i]->caption ? members[i]->caption : "", sizeof ( caption ) );
        UplinkStrncpy ( tooltip, members[i]->tooltip ? members[i]->tooltip : "", sizeof ( tooltip ) );

        int y = g_opsY - 4 - RI_OPS_ITEM_STEP * ( n - i );
        EclRegisterButton ( x, y, RI_OPS_ITEM_W, RI_OPS_ITEM_H, caption, tooltip, bname );
        EclRegisterButtonCallbacks ( bname, OpsItemDraw, OpsItemClick, button_click, button_highlight );

    }

}

static int g_buttonsRight = 600;      // until the first update

int RiHudButtonsRight () { return g_buttonsRight; }

static void OpsPlaceButton ( int targetX, int y )
{

    char bname [64];
    UplinkStrncpy ( bname, RI_OPS_BUTTON, sizeof ( bname ) );
    g_opsX = targetX;
    g_opsY = y;

    Button *existing = EclGetButton ( bname );
    if ( !existing ) {
        char caption [16], tooltip [160];
        UplinkStrncpy ( caption, "Ops", sizeof ( caption ) );
        UplinkStrncpy ( tooltip, "More tools: stock market, radar, accounts, CPU presets, standing, guide and the rest", sizeof ( tooltip ) );
        EclRegisterButton ( 60, y, RI_HUD_BUTTON_SIZE, RI_HUD_BUTTON_SIZE, caption, tooltip, bname );
        EclRegisterButtonCallbacks ( bname, button_draw, OpsToggleClick, button_click, button_highlight );
        EclRegisterMovement ( bname, targetX, y, 700 );
    }
    else if ( existing->x != targetX && EclIsAnimationActive ( bname ) == -1 )
        EclRegisterMovement ( bname, targetX, y, 300 );

}

void RiHudUpdateButtons ( int firstX, int y )
{

    std::vector<RiHudButton> &list = Buttons ();
    int slot = 0;

    // ReImagined: grouped buttons live in the Ops menu; its toolbar button takes the slot of the first one
    std::vector<const RiHudButton *> members;
    for ( size_t i = 0; i < list.size (); ++i )
        if ( RiHudButtonInOps ( list[i] ) && ( !list[i].visible || list[i].visible () ) ) members.push_back ( &list[i] );

    bool opsPlaced = false;

    for ( size_t i = 0; i < list.size (); ++i ) {

        const RiHudButton &entry = list[i];

        if ( RiHudButtonInOps ( entry ) ) {
            // a grouped button never sits on the bar (it may exist from before: remove it)
            char gname [128];
            UplinkStrncpy ( gname, entry.name, sizeof ( gname ) );
            if ( EclGetButton ( gname ) ) EclRemoveButton ( gname );
            if ( opsPlaced ) continue;
            opsPlaced = true;
            if ( members.empty () ) continue;
            OpsPlaceButton ( firstX + RI_HUD_BUTTON_SPACING * slot, y );
            ++slot;
            continue;
        }

        // Eclipse takes char *; keep a writable copy of the name
        char bname [128];
        UplinkStrncpy ( bname, entry.name, sizeof ( bname ) );

        bool want = !entry.visible || entry.visible ();
        Button *existing = EclGetButton ( bname );

        if ( !want ) {
            if ( existing ) EclRemoveButton ( bname );
            continue;
        }

        int targetX = firstX + RI_HUD_BUTTON_SPACING * slot;
        ++slot;

        if ( !existing ) {

            char caption [128], tooltip [256];
            UplinkStrncpy ( caption, entry.caption ? entry.caption : "", sizeof ( caption ) );
            UplinkStrncpy ( tooltip, entry.tooltip ? entry.tooltip : "", sizeof ( tooltip ) );

            // Start under the main toolbar and slide out, like the upgrade buttons
            EclRegisterButton ( 60, y, RI_HUD_BUTTON_SIZE, RI_HUD_BUTTON_SIZE, caption, tooltip, bname );

            if ( entry.image ) {
                char img [256], img_h [256], img_c [256];
                UplinkStrncpy ( img,   entry.image,   sizeof ( img ) );
                UplinkStrncpy ( img_h, entry.image_h, sizeof ( img_h ) );
                UplinkStrncpy ( img_c, entry.image_c, sizeof ( img_c ) );
                button_assignbitmaps ( bname, img, img_h, img_c );
                EclRegisterButtonCallbacks ( bname, imagebutton_draw, RiHudButtonClick, button_click, button_highlight );
            }
            else {
                EclRegisterButtonCallbacks ( bname, button_draw, RiHudButtonClick, button_click, button_highlight );
            }

            EclRegisterMovement ( bname, targetX, y, 700 );

        }
        else if ( existing->x != targetX && EclIsAnimationActive ( bname ) == -1 ) {

            EclRegisterMovement ( bname, targetX, y, 300 );

        }

    }

    // ... the Ops button may come last when every other button is hidden
    if ( members.empty () ) {
        if ( EclGetButton ( (char *) RI_OPS_BUTTON ) ) EclRemoveButton ( (char *) RI_OPS_BUTTON );
        RiHudOpsClose ();
    }
    OpsSync ( members );

    g_buttonsRight = firstX + RI_HUD_BUTTON_SPACING * slot;

    // features that draw their own HUD elements (the ZephyrOS shell) update after the toolbar
    RiRunHudUpdates ();

}
