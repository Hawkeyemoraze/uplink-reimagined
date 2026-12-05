// ReImagined: HUD button registry (task F0-3). See hudbuttons.h.

#include <stddef.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "eclipse.h"

#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/core/hudbuttons.h"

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

static void RiHudButtonClick ( Button *button )
{

    const RiHudButton *entry = button ? RiFindHudButton ( button->name ) : NULL;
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

static int g_buttonsRight = 600;      // until the first update

int RiHudButtonsRight () { return g_buttonsRight; }

void RiHudUpdateButtons ( int firstX, int y )
{

    std::vector<RiHudButton> &list = Buttons ();
    int slot = 0;

    for ( size_t i = 0; i < list.size (); ++i ) {

        const RiHudButton &entry = list[i];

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

    g_buttonsRight = firstX + RI_HUD_BUTTON_SPACING * slot;

}
