// ReImagined: save slot / backup panel (task A3). See slotpanel.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <ctime>
#include <string>
#include <vector>

#include "eclipse.h"
#include "soundgarden.h"

#include "app/app.h"
#include "app/opengl_interface.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/miscutils.h"

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "options/options.h"

#include "reimagined/localization/localization.h"
#include "reimagined/saveslots/slotpanel.h"
#include "reimagined/saveslots/slotfiles.h"
#include "reimagined/saveslots/profile.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels

#define PANEL_W     480
#define PANEL_H     350
#define ROWS        8

static bool  g_open = false;
static bool  g_ingame = false;
static char  g_handle [128];
static void (*g_onLoad) ( const char * ) = NULL;
static RiSlotKind g_kind = RI_SLOTS_NAMED;
static std::vector<RiSlotInfo> g_list;
static int   g_selected = -1;
static int   g_top = 0;
static std::string g_pendingName;       // name awaiting a confirmation

static int PX () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ) / 2 - PANEL_W / 2; }
static int PY () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) / 2 - PANEL_H / 2; }

static void Refresh ();

static void PanelDraw ( Button *button, bool highlighted, bool clicked )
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
    if ( EclGetButton ( "ri_a3_status" ) ) EclRegisterCaptionChange ( "ri_a3_status", (char *) text );
}

static const char *SelectedName ()
{
    if ( g_selected < 0 || g_selected >= (int) g_list.size () ) return NULL;
    return g_list [g_selected].name.c_str ();
}

// ---- actions -----------------------------------------------------------------

static void CloseClick ( Button * ) { RiSlotPanelClose (); }

static void TabClick ( Button *button )
{
    g_kind = ( strcmp ( button->name, "ri_a3_tab_backups" ) == 0 ) ? RI_SLOTS_BACKUPS : RI_SLOTS_NAMED;
    g_selected = -1;
    g_top = 0;
    Refresh ();
}

static void RowClick ( Button *button )
{
    int row = atoi ( button->name + strlen ( "ri_a3_row " ) );
    g_selected = g_top + row;
    Refresh ();
    if ( g_ingame && g_kind == RI_SLOTS_NAMED && SelectedName () && EclGetButton ( "ri_a3_name" ) )
        EclRegisterCaptionChange ( "ri_a3_name", (char *) SelectedName () );
}

static void ScrollClick ( Button *button )
{
    int step = ( strcmp ( button->name, "ri_a3_up" ) == 0 ) ? -ROWS : ROWS;
    int top = g_top + step;
    if ( top < 0 ) top = 0;
    if ( top >= (int) g_list.size () ) return;
    g_top = top;
    Refresh ();
}

static void DoSave ( const std::string &name )
{
    char *handle = g_handle;
    app->SaveGame ( handle );                          // writes the live save first
    bool replacing = RiSlotExists ( app->userpath, handle, RI_SLOTS_NAMED, name.c_str () );
    if ( RiSlotSave ( app->userpath, handle, name.c_str () ) ) {
        RiStatAdd ( "a3.slot_saves", 1 );
        std::string st = std::string ( UT ( "reimagined.a3.saved", "Saved slot" ) ) + ": " + name;
        if ( replacing ) st += " " + std::string ( UT ( "reimagined.p7.old_in_trash", "(old copy kept in the trash folder)" ) );
        g_selected = -1;
        Refresh ();
        SetStatus ( st.c_str () );
    }
    else
        SetStatus ( UT ( "reimagined.a3.save_failed", "Could not save the slot" ) );
}

static void SaveClick ( Button * )
{
    if ( !g_ingame ) return;
    Button *field = EclGetButton ( "ri_a3_name" );
    std::string name;
    if ( !field || !RiSlotSanitizeName ( field->caption, name ) ) {
        SetStatus ( UT ( "reimagined.a3.need_name", "Type a name for the slot first" ) );
        return;
    }
    // ReImagined: P7. Re-using a slot name is routine (quick-saving) and the old copy goes to the trash folder,
    // so it no longer asks; the status line says where the old copy went.
    DoSave ( name );
}

static void LoadYes ( Button * )
{
    remove_msgbox ();
    if ( RiSlotRestore ( app->userpath, g_handle, g_kind, g_pendingName.c_str () ) ) {
        RiStatAdd ( "a3.slot_loads", 1 );
        std::string handle = g_handle;
        void (*cb) ( const char * ) = g_onLoad;
        RiSlotPanelClose ();
        if ( cb ) cb ( handle.c_str () );
    }
    else
        SetStatus ( UT ( "reimagined.a3.load_failed", "Could not load that save" ) );
}

static void LoadClick ( Button * )
{
    const char *sel = SelectedName ();
    if ( g_ingame || !sel ) { SetStatus ( UT ( "reimagined.a3.pick_one", "Select an entry first" ) ); return; }
    g_pendingName = sel;
    char msg [256];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a3.load_confirm",
               "Load '{1}' for agent {2}?\nProgress since that save is lost. Your current save is kept as a backup first, so you can come back to it." ), sel, g_handle );
    create_yesnomsgbox ( UT ( "reimagined.a3.load_title", "Load save" ), msg, LoadYes );
}

static void DeleteYes ( Button * )
{
    remove_msgbox ();
    if ( RiSlotTrash ( app->userpath, g_handle, g_pendingName.c_str () ) ) {
        g_selected = -1;
        Refresh ();
        SetStatus ( UT ( "reimagined.a3.deleted", "Moved to the trash folder" ) );
    }
}

static void DeleteClick ( Button * )
{
    const char *sel = SelectedName ();
    if ( !sel || g_kind != RI_SLOTS_NAMED ) { SetStatus ( UT ( "reimagined.a3.pick_slot", "Select a save slot first" ) ); return; }
    g_pendingName = sel;
    char msg [256];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a3.delete_confirm",
               "Delete slot '{1}'?\nIt is moved to the trash folder, not erased." ), sel );
    create_yesnomsgbox ( UT ( "reimagined.a3.delete_title", "Delete slot" ), msg, DeleteYes );
}

// ---- layout ------------------------------------------------------------------

static void RemoveRows ()
{
    for ( int i = 0; i < ROWS; ++i ) {
        char n [48];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a3_row %d", i );   EclRemoveButton ( n );
        UplinkSnprintf ( n, sizeof ( n ), "ri_a3_date %d", i );  EclRemoveButton ( n );
    }
}

static void Refresh ()
{
    if ( !g_open ) return;
    g_list = RiSlotList ( app->userpath, g_handle, g_kind );
    if ( g_selected >= (int) g_list.size () ) g_selected = -1;
    RemoveRows ();
    const int x = PX (), y = PY ();
    for ( int i = 0; i < ROWS; ++i ) {
        int idx = g_top + i;
        if ( idx >= (int) g_list.size () ) break;
        const RiSlotInfo &s = g_list [idx];
        char n [48], dn [48], when [64], cap [64];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a3_row %d", i );
        UplinkSnprintf ( dn, sizeof ( dn ), "ri_a3_date %d", i );
        std::tm *t = std::localtime ( &s.mtime );
        if ( t ) strftime ( when, sizeof ( when ), "%Y-%m-%d %H:%M", t ); else when [0] = '\0';
        UplinkSnprintf ( cap, sizeof ( cap ), "%s%s", idx == g_selected ? "> " : "  ", s.name.c_str () );
        EclRegisterButton ( x + 15, y + 80 + i * 20, 300, 16, cap, UT ( "reimagined.a3.row_tip", "Select this entry" ), n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, RowClick, button_click, button_highlight );
        EclRegisterButton ( x + 325, y + 80 + i * 20, 140, 16, when, "", dn );
        EclRegisterButtonCallbacks ( dn, textbutton_draw, NULL, NULL, NULL );
    }
    if ( g_list.empty () ) {
        EclRegisterButton ( x + 15, y + 80, 300, 16, UT ( "reimagined.a3.empty", "(nothing saved yet)" ), "", "ri_a3_row 0" );
        EclRegisterButtonCallbacks ( "ri_a3_row 0", textbutton_draw, NULL, NULL, NULL );
    }
    EclDirtyButton ( "ri_a3_bg" );
}

void RiSlotPanelClose ()
{
    if ( !g_open ) return;
    g_open = false;
    RemoveRows ();
    const char *names [] = { "ri_a3_bg", "ri_a3_title", "ri_a3_close", "ri_a3_tab_slots", "ri_a3_tab_backups",
                             "ri_a3_up", "ri_a3_down", "ri_a3_name", "ri_a3_save", "ri_a3_load", "ri_a3_delete",
                             "ri_a3_status", "ri_a3_name_label", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
}

bool RiSlotPanelIsOpen () { return g_open; }

void RiSlotPanelOpen ( bool ingame, const char *handle, void (*onLoad) ( const char * ) )
{
    if ( g_open ) RiSlotPanelClose ();
    if ( !handle || !RiSlotHandleOk ( handle ) ) {
        create_msgbox ( UT ( "reimagined.a3.title", "Save slots" ),
                        UT ( "reimagined.a3.no_agent", "Enter or pick an agent name first." ) );
        return;
    }
    if ( !ingame && RiHardcoreMarkRead ( app->userpath, handle ) ) {
        create_msgbox ( UT ( "reimagined.a3.title", "Save slots" ),
                        UT ( "reimagined.a3.hardcore_no_slots",
                             "This agent is in Hardcore mode.\nHardcore agents have no save slots or backups." ) );
        return;
    }

    UplinkStrncpy ( g_handle, handle, sizeof ( g_handle ) );
    g_ingame = ingame;
    g_onLoad = onLoad;
    g_kind = RI_SLOTS_NAMED;
    g_selected = -1;
    g_top = 0;
    g_open = true;

    const int x = PX (), y = PY ();
    EclRegisterButton ( x, y, PANEL_W, PANEL_H, "", "", "ri_a3_bg" );
    EclRegisterButtonCallbacks ( "ri_a3_bg", PanelDraw, NULL, NULL, NULL );

    char title [160];
    UtFormat ( title, sizeof ( title ), ingame ? UT ( "reimagined.a3.title_save", "Save game - agent {1}" )
                                                : UT ( "reimagined.a3.title_load", "Saves and backups - agent {1}" ), g_handle );
    EclRegisterButton ( x + 8, y + 6, PANEL_W - 50, 20, title, "", "ri_a3_title" );
    EclRegisterButtonCallbacks ( "ri_a3_title", textbutton_draw, NULL, NULL, NULL );
    EclRegisterButton ( x + PANEL_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.a3.close", "Close" ), "ri_a3_close" );
    EclRegisterButtonCallbacks ( "ri_a3_close", textbutton_draw, CloseClick, button_click, button_highlight );

    EclRegisterButton ( x + 15, y + 40, 150, 18, UT ( "reimagined.a3.tab_slots", "Save slots" ), "", "ri_a3_tab_slots" );
    EclRegisterButtonCallbacks ( "ri_a3_tab_slots", textbutton_draw, TabClick, button_click, button_highlight );
    if ( !ingame ) {
        EclRegisterButton ( x + 175, y + 40, 200, 18, UT ( "reimagined.a3.tab_backups", "Automatic backups" ), "", "ri_a3_tab_backups" );
        EclRegisterButtonCallbacks ( "ri_a3_tab_backups", textbutton_draw, TabClick, button_click, button_highlight );
    }

    EclRegisterButton ( x + PANEL_W - 70, y + 40, 25, 18, "^", UT ( "reimagined.a3.up", "Previous page" ), "ri_a3_up" );
    EclRegisterButtonCallbacks ( "ri_a3_up", textbutton_draw, ScrollClick, button_click, button_highlight );
    EclRegisterButton ( x + PANEL_W - 40, y + 40, 25, 18, "v", UT ( "reimagined.a3.down", "Next page" ), "ri_a3_down" );
    EclRegisterButtonCallbacks ( "ri_a3_down", textbutton_draw, ScrollClick, button_click, button_highlight );

    if ( ingame ) {
        EclRegisterButton ( x + 15, y + 262, 50, 18, UT ( "reimagined.a3.name", "Name" ), "", "ri_a3_name_label" );
        EclRegisterButtonCallbacks ( "ri_a3_name_label", textbutton_draw, NULL, NULL, NULL );
        EclRegisterButton ( x + 70, y + 262, 250, 18, "", UT ( "reimagined.a3.name_tip", "Type a name for the slot" ), "ri_a3_name" );
        EclRegisterButtonCallbacks ( "ri_a3_name", textbutton_draw, NULL, button_click, button_highlight );
        EclMakeButtonEditable ( "ri_a3_name" );
        EclRegisterButton ( x + 335, y + 262, 130, 18, UT ( "reimagined.a3.save", "Save" ), UT ( "reimagined.a3.save_tip", "Save the game to this slot" ), "ri_a3_save" );
        EclRegisterButtonCallbacks ( "ri_a3_save", textbutton_draw, SaveClick, button_click, button_highlight );
    }
    else {
        EclRegisterButton ( x + 15, y + 262, 200, 18, UT ( "reimagined.a3.load", "Load selected" ), UT ( "reimagined.a3.load_tip", "Replace the agent's live save with the selected entry" ), "ri_a3_load" );
        EclRegisterButtonCallbacks ( "ri_a3_load", textbutton_draw, LoadClick, button_click, button_highlight );
        EclRegisterButton ( x + 265, y + 262, 200, 18, UT ( "reimagined.a3.delete", "Delete slot" ), UT ( "reimagined.a3.delete_tip", "Move the selected slot to the trash folder" ), "ri_a3_delete" );
        EclRegisterButtonCallbacks ( "ri_a3_delete", textbutton_draw, DeleteClick, button_click, button_highlight );
    }

    EclRegisterButton ( x + 15, y + 300, PANEL_W - 30, 36, "", "", "ri_a3_status" );
    EclRegisterButtonCallbacks ( "ri_a3_status", textbutton_draw, NULL, NULL, NULL );

    Refresh ();
}
