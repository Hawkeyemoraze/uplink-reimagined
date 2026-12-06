// ReImagined (layout system, phase 1): demo script for resized sidebar panels (see smoketest/demo.h).
//
//   RI_DEMO=layout tools/ci/smoke-linux.sh build/linux/bin build/smoke demo
//
// Each step opens a panel, drags its bottom-left grip out to make it wider and taller through the
// real drag handlers, and takes a screenshot. The last step forgets the layout again.

#include <string.h>
#include <stdio.h>

#include "eclipse.h"

#include "app/serialise.h"
#include "game/game.h"
#include "game/data/data.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "interface/taskmanager/taskmanager.h"
#include "vanbakel.h"

#include "reimagined/ui/windowdrag.h"
#include "reimagined/smoketest/demo.h"
#include "reimagined/core/hudbuttons.h"

namespace {

const RiDemoStep kSteps [] = {
    { SCREEN_STATUS,  "grow",  1, "status" },
    { SCREEN_HW,      "grow",  1, "hardware" },
    { SCREEN_MEMORY,  "grow",  1, "memory" },
    { SCREEN_FINANCE, "grow",  1, "finance" },
    { SCREEN_STATUS,  "shrink", 1, "status-small" },
    { SCREEN_STATUS,  "edit",  1, "edit" },
    { SCREEN_NONE,    "reset", 0, "reset" },
};

bool Show ( int screen, const char *page, std::string &error )
{
    if ( page && strcmp ( page, "reset" ) == 0 ) {
        if ( WindowLayoutEditMode () ) RiHudActivate ( "ri_ui_editlayout" );
        WindowLayoutReset ();
        return true;
    }
    if ( page && strcmp ( page, "edit" ) == 0 ) {               // the layout bar, with the status panel selected
        Button *bg = EclGetButton ( (char *) "localint_background" );
        if ( !bg || !RiHudActivate ( "ri_ui_editlayout" ) ) { error = "Edit layout is not available"; return false; }
        WindowDragMouseDown ( bg->name, bg->x + bg->width / 2, bg->y + bg->height / 2 );
        WindowDragMouseUp ();
        return true;
    }
    Button *grip = EclGetButton ( (char *) "riwin_grip_l" );
    if ( !grip ) { error = "the panel has no resize grip"; return false; }
    int x = grip->x + grip->width / 2, y = grip->y + grip->height / 2;
    bool grow = page && strcmp ( page, "grow" ) == 0;
    int tx = grow ? x - 160 : x + 300, ty = grow ? y + 60 : y - 300;
    WindowDragMouseDown ( grip->name, x, y );
    WindowDragMouseMove ( ( x + tx ) / 2, ( y + ty ) / 2 );
    WindowDragMouseMove ( tx, ty );
    WindowDragMouseUp ();
    return true;
}

const RiDemoScript kScript = { "layout", "sidebar panels resized by their corner grip, then the layout edit bar", NULL, Show, kSteps, 7 };
RI_REGISTER_DEMO ( kScript );

// Remote screens: connect, open a screen of a kind, then drag its bottom-right grip.
// page: "<ip-key>:<kind>[:grow]", kind = object id, or 1000 + generic screen type
const RiDemoStep kRemoteSteps [] = {
    { SCREEN_NONE, "internic:40",          1, "links" },
    { SCREEN_NONE, "internic:40:grow",     1, "links-grow" },
    { SCREEN_NONE, "uis:39:grow",          1, "bbs-grow" },
    { SCREEN_NONE, "uis:1006:grow",        1, "files-grow" },
    { SCREEN_NONE, "uis:38:grow",          1, "logs-grow" },
    { SCREEN_NONE, "reset",                0, "reset" },
};

bool ShowRemote ( int, const char *page, std::string &error )
{
    if ( !page || strcmp ( page, "reset" ) == 0 ) { WindowLayoutReset (); return true; }
    char ipkey [32]; int kind = 0; char grow [16] = "";
    if ( sscanf ( page, "%31[^:]:%d:%15s", ipkey, &kind, grow ) < 2 ) { error = "bad page"; return false; }
    const char *ip = strcmp ( ipkey, "internic" ) == 0 ? IP_INTERNIC : IP_UPLINKINTERNALSERVICES;
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( !comp ) { error = "no such computer"; return false; }
    int index = -1;
    for ( int i = 0; i < comp->screens.Size () && index < 0; ++i ) {
        if ( !comp->screens.ValidIndex ( i ) ) continue;
        ComputerScreen *cs = comp->screens.GetData ( i );
        int k = cs->GetOBJECTID () == OID_GENERICSCREEN ? 1000 + ((GenericScreen *) cs)->SCREEN_TYPE : cs->GetOBJECTID ();
        if ( k == kind ) index = i;
    }
    if ( index < 0 ) { error = std::string ( "no screen of that kind on " ) + comp->name; return false; }
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    if ( !c->GetTarget () || strcmp ( c->GetTarget (), comp->ip ) != 0 ) {
        c->Disconnect (); c->Reset (); c->AddVLocation ( comp->ip ); c->Connect ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    }
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( index, comp );
    if ( strcmp ( grow, "grow" ) != 0 ) return true;
    Button *grip = EclGetButton ( (char *) "riwin_rgrip_r" );
    if ( !grip ) { error = "the remote screen has no resize grip"; return false; }
    int x = grip->x + grip->width / 2, y = grip->y + grip->height / 2;
    WindowDragMouseDown ( grip->name, x, y );
    WindowDragMouseMove ( x - 20, y + 40 );
    WindowDragMouseMove ( x - 40, y + 90 );
    WindowDragMouseUp ();
    return true;
}

const RiDemoScript kRemote = { "layout-remote", "remote screens resized by their corner grip", NULL, ShowRemote, kRemoteSteps, 6 };
RI_REGISTER_DEMO ( kRemote );

// Tool windows: start two tools and make one of them wider and taller by its corner grip
const RiDemoStep kToolSteps [] = {
    { SCREEN_NONE, "tools", 2, "tools" },
    { SCREEN_NONE, "reset", 0, "reset" },
};

bool ShowTools ( int, const char *page, std::string &error )
{
    if ( !page || strcmp ( page, "reset" ) == 0 ) {
        while ( SvbNumTasks () > 0 ) SvbRemoveTask ( SvbGetTaskWrapperAtIndex ( SvbNumTasks () - 1 )->pid );
        WindowLayoutReset ();
        return true;
    }
    TaskManager *tm = game->GetInterface ()->GetTaskManager ();
    const char *tools [2] = { "File_Copier", "File_Deleter" };
    for ( int i = 0; i < 2; ++i ) {
        int before = SvbNumTasks ();
        tm->RunSoftware ( (char *) tools [i], 1.0f );
        tm->SetTargetProgram ( -1 );
        if ( SvbNumTasks () != before + 1 ) { error = std::string ( tools [i] ) + " did not start"; return false; }
    }
    WindowLayoutToolsTick ();
    int pid = SvbGetTaskWrapperAtIndex ( 0 )->pid;
    char grip [64];
    snprintf ( grip, sizeof ( grip ), "riwin_tgrip %d", pid );
    Button *g = EclGetButton ( grip );
    if ( !g ) { error = "the tool window has no resize grip"; return false; }
    int x = g->x + g->width / 2, y = g->y + g->height / 2;
    WindowDragMouseDown ( g->name, x, y );
    WindowDragMouseMove ( x + 40, y + 6 );
    WindowDragMouseMove ( x + 120, y + 14 );
    WindowDragMouseUp ();
    return true;
}

const RiDemoScript kTools = { "layout-tools", "a tool window made wider by its corner grip, next to one at its own size", NULL, ShowTools, kToolSteps, 2 };
RI_REGISTER_DEMO ( kTools );

} // namespace
