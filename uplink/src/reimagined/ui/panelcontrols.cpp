// ReImagined (ZephyrOS): close / minimise / zoom controls on the Gateway (sidebar) windows and
// the server (remote) windows, drawn in the top-left corner of the glass like every other
// ZephyrOS window. One small button per window follows its frame every frame.
//
//   Red disconnects, yellow goes back to the server's main menu (the Gateway links window: the same),
//   green does nothing yet.
#include "stdafx.h"

#include <string.h>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/core/hooks.h"
#include "reimagined/ui/linkswindow.h"
#include "reimagined/ui/remoteglass.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zshell.h"

#include "mmgr.h"

namespace {

const char *kRemoteCtl = "ri_panelctl_remote";

bool RemoteFrame ( ZRect &f, std::vector<std::string> &members )
{
    int l, t, r, b;
    if ( !WindowLayoutPanelMembers ( 1, members ) ) return false;
    int lx, ly, lw, lh;
    if ( RiLinksWindowRect ( lx, ly, lw, lh ) ) { l = lx; t = ly; r = lx + lw; b = ly + lh; }      // the Gateway links window
    else if ( !RiRemoteGlassRect ( l, t, r, b ) ) return false;
    if ( l < 4 ) l = 4;
    if ( t < WindowLayoutReservedTop () + 4 ) t = WindowLayoutReservedTop () + 4;
    f = ZRectMake ( l, t, r - l, b - t );
    return true;
}

// The chrome the lights belong to: its lights are centred on the button
void ChromeOf ( Button *button, ZChrome &c )
{
    ZChromeCompute ( c, ZRectMake ( button->x - ( ZOS_LIGHT_X0 - 8 ), button->y + button->height / 2 - ZOS_TITLE_H / 2, 200, ZOS_TITLE_H ) );
}

void CtlDraw ( Button *button, bool highlighted, bool )
{
    ZChrome c;
    ChromeOf ( button, c );
    int hit = highlighted ? ZChromeHit ( c, get_mouseX (), get_mouseY () ) : ZOS_HIT_NONE;
    ZDrawWindowLights ( c, true, hit );
}

int Part ( Button *button )
{
    ZChrome c;
    ChromeOf ( button, c );
    return ZChromeHit ( c, get_mouseX (), get_mouseY () );
}

void RemoteClick ( Button *button )
{
    int hit = Part ( button );
    if ( hit == ZOS_HIT_CLOSE ) ZosDisconnect ();
    else if ( hit == ZOS_HIT_MINIMISE && game && game->GetInterface () ) {
        RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
        ri->RunScreen ( 1 );
    }
}

// Keep one control button on the frame's top-left corner, in front of the window's own buttons.
// A window in front of this one (another screen, a dialog) hides the control: it is not on show.
void Sync ( const char *name, bool show, const ZRect &f, const std::vector<std::string> &members,
            void ( *click ) ( Button * ), int stripH )
{
    Button *b = EclGetButton ( (char *) name );
    // the lights sit at the corner of the title strip; the button covers just the three of them
    int bx = f.x + 8, by = f.y + 1, bw = 3 * ZOS_LIGHT_STEP - 4, bh = stripH - 2;
    int frontIndex = -1, myIndex = -1;
    bool foreign = false;
    if ( show ) {
        int n = EclGetNumButtons ();
        for ( int i = 0; i < n; ++i ) {
            Button *o = EclGetButtonAtIndex ( i );
            if ( !o || !o->name ) continue;
            if ( strcmp ( o->name, name ) == 0 ) { myIndex = i; continue; }
            if ( o->width <= 0 || o->height <= 0 || frontIndex >= 0 ) continue;
            if ( o->x < bx + bw && o->x + o->width > bx && o->y < by + bh && o->y + o->height > by ) {
                if ( strncmp ( o->name, "ri_panelctl_", 12 ) == 0 ) continue;
                frontIndex = i;
                bool mine = false;
                for ( size_t m = 0; m < members.size () && !mine; ++m ) mine = members [m] == o->name;
                foreign = !mine;
            }
        }
    }
    if ( !show || foreign ) {
        if ( b ) EclRemoveButton ( (char *) name );
        return;
    }
    if ( !b ) {
        EclRegisterButton ( bx, by, bw, bh, (char *) "", (char *) "", (char *) name );
        EclRegisterButtonCallbacks ( (char *) name, CtlDraw, click, NULL, NULL );
        EclButtonBringToFront ( (char *) name );
        return;
    }
    if ( b->x != bx || b->y != by || b->width != bw || b->height != bh ) {
        b->x = bx; b->y = by; b->width = bw; b->height = bh;
        EclDirtyButton ( (char *) name );
    }
    // one of the window's own buttons is in front of it: come to the front
    if ( frontIndex >= 0 && myIndex > frontIndex ) EclButtonBringToFront ( (char *) name );
}

void PanelControlsUpdate ()
{
    bool on = ZosEnabled () && RiThemeGlassButtons () && game && game->GetInterface () && game->GetInterface ()->GetLocalInterface ();
    ZRect f; std::vector<std::string> members;
    bool remote = on && RemoteFrame ( f, members );
    Sync ( kRemoteCtl, remote, f, members, RemoteClick, 18 );
}

}

RI_REGISTER_HUD_UPDATE ( PanelControlsUpdate );
