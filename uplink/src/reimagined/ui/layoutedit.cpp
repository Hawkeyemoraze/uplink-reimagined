// ReImagined (layout system, phase 5): layout edit mode and presets.
//
// Ops > Edit layout puts a bar at the top of the screen. Click any window (sidebar panel, remote
// screen or tool) to select it: it gets an outline and the bar shows its exact position and size.
// The arrow keys nudge it one pixel (ten with Shift). The bar's buttons save the whole layout into
// one of three presets and load one back. Done (or Ops > Edit layout again) leaves the mode.
// The engine is in windowdrag.cpp; this file is only the bar.

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

#include <stdio.h>
#include <string.h>
#include <string>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/opengl_interface.h"
#include "options/options.h"
#include "game/game.h"

#include "reimagined/core/hooks.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ui/windowdrag.h"

#include "mmgr.h"

namespace {

const char *kBar = "ri_layoutedit_bar";
const int kSlots = 3;
const int kBarW = 560, kBarH = 40;

void ButtonName ( char *out, size_t size, const char *what, int slot )
{
    snprintf ( out, size, "ri_layoutedit_%s%d", what, slot );
}

void BarDraw ( Button *button, bool, bool )
{
    // the selected window's outline
    std::string label;
    int x, y, w, h;
    bool sel = WindowLayoutSelection ( label, x, y, w, h );
    if ( sel ) {
        glColor4f ( 1.0f, 0.8f, 0.2f, 1.0f );
        glLineWidth ( 2.0f );
        glBegin ( GL_LINE_LOOP );
        glVertex2i ( x - 1, y - 1 ); glVertex2i ( x + w + 1, y - 1 );
        glVertex2i ( x + w + 1, y + h + 1 ); glVertex2i ( x - 1, y + h + 1 );
        glEnd ();
        glLineWidth ( 1.0f );
    }

    // the bar
    glColor4f ( 0.05f, 0.08f, 0.12f, 0.92f );
    glBegin ( GL_QUADS );
    glVertex2i ( button->x, button->y ); glVertex2i ( button->x + button->width, button->y );
    glVertex2i ( button->x + button->width, button->y + button->height ); glVertex2i ( button->x, button->y + button->height );
    glEnd ();
    glColor4f ( 1.0f, 0.8f, 0.2f, 1.0f );
    glBegin ( GL_LINE_LOOP );
    glVertex2i ( button->x, button->y ); glVertex2i ( button->x + button->width, button->y );
    glVertex2i ( button->x + button->width, button->y + button->height ); glVertex2i ( button->x, button->y + button->height );
    glEnd ();

    glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
    GciDrawText ( button->x + 8, button->y + 14, UT ( "reimagined.ui.layoutedit.help", "Layout edit: click a window, then use the arrow keys to nudge it (Shift: 10 px)" ) );
    char line [256];
    if ( sel ) {
        std::string shown = label;
        if ( shown.compare ( 0, 6, "panel_" ) == 0 ) shown = UT ( "reimagined.ui.layoutedit.sidebar", "Sidebar panel" );
        else if ( shown.compare ( 0, 7, "remote_" ) == 0 ) shown = UT ( "reimagined.ui.layoutedit.remote", "Server screen" );
        else for ( size_t i = 0; i < shown.size (); ++i ) if ( shown [i] == '_' ) shown [i] = ' ';
        snprintf ( line, sizeof ( line ), "%s   x %d   y %d   w %d   h %d", shown.c_str (), x, y, w, h );
    }
    else snprintf ( line, sizeof ( line ), "%s", UT ( "reimagined.ui.layoutedit.none", "Nothing selected" ) );
    glColor4f ( 1.0f, 0.85f, 0.4f, 1.0f );
    GciDrawText ( button->x + 8, button->y + 30, line );
}

void SaveClick ( Button *button )
{
    int slot = button->name [strlen ( button->name ) - 1] - '0';
    char msg [128];
    UtFormat ( msg, sizeof ( msg ), WindowLayoutSavePreset ( slot ) ? UT ( "reimagined.ui.layoutedit.saved", "Layout saved as preset {1}." )
                                                                      : UT ( "reimagined.ui.layoutedit.savefail", "Could not save preset {1}." ), UtArg ( slot ) );
    create_msgbox ( UT ( "reimagined.ui.layout.title", "Windows" ), msg );
}

void LoadClick ( Button *button )
{
    int slot = button->name [strlen ( button->name ) - 1] - '0';
    if ( WindowLayoutLoadPreset ( slot ) ) return;
    char msg [128];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.ui.layoutedit.empty", "Preset {1} is empty. Save a layout into it first." ), UtArg ( slot ) );
    create_msgbox ( UT ( "reimagined.ui.layout.title", "Windows" ), msg );
}

void RemoveBar ()
{
    if ( EclGetButton ( (char *) kBar ) ) EclRemoveButton ( (char *) kBar );
    char name [64];
    for ( int s = 1; s <= kSlots; ++s ) {
        ButtonName ( name, sizeof ( name ), "save", s ); if ( EclGetButton ( name ) ) EclRemoveButton ( name );
        ButtonName ( name, sizeof ( name ), "load", s ); if ( EclGetButton ( name ) ) EclRemoveButton ( name );
    }
    if ( EclGetButton ( (char *) "ri_layoutedit_done" ) ) EclRemoveButton ( (char *) "ri_layoutedit_done" );
}

void DoneClick ( Button * )
{
    WindowLayoutSetEditMode ( false );
    RemoveBar ();
}

void CreateBar ()
{
    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int x = ( screenw - kBarW ) / 2, y = WindowLayoutReservedTop () + 4;
    EclRegisterButton ( x, y, kBarW, kBarH, (char *) "", (char *) "", (char *) kBar );
    EclRegisterButtonCallbacks ( (char *) kBar, BarDraw, NULL, NULL, NULL );
    char name [64], caption [32];
    int bx = x, by = y + kBarH + 2;
    for ( int s = 1; s <= kSlots; ++s ) {
        ButtonName ( name, sizeof ( name ), "save", s );
        UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.ui.layoutedit.save", "Save {1}" ), UtArg ( s ) );
        EclRegisterButton ( bx, by, 66, 15, caption, UT ( "reimagined.ui.layoutedit.save_tip", "Save the whole layout into this preset" ), name );
        EclRegisterButtonCallback ( name, SaveClick );
        bx += 70;
    }
    bx += 20;
    for ( int s = 1; s <= kSlots; ++s ) {
        ButtonName ( name, sizeof ( name ), "load", s );
        UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.ui.layoutedit.load", "Load {1}" ), UtArg ( s ) );
        EclRegisterButton ( bx, by, 66, 15, caption, UT ( "reimagined.ui.layoutedit.load_tip", "Put every window where this preset keeps it" ), name );
        EclRegisterButtonCallback ( name, LoadClick );
        bx += 70;
    }
    EclRegisterButton ( x + kBarW - 66, by, 66, 15, UT ( "reimagined.ui.layoutedit.done", "Done" ), UT ( "reimagined.ui.layoutedit.done_tip", "Leave layout edit mode" ), (char *) "ri_layoutedit_done" );
    EclRegisterButtonCallback ( (char *) "ri_layoutedit_done", DoneClick );
}

void EditLayoutClick ( Button * )
{
    bool on = !WindowLayoutEditMode ();
    WindowLayoutSetEditMode ( on );
    RemoveBar ();
    if ( on ) CreateBar ();
}

// Keeps the bar there while the mode is on (a loaded game clears every button), and on top
void EditTick ()
{
    WindowLayoutToolsTick ();                                   // resized tool windows follow their tools
    if ( !WindowLayoutEditMode () || !game || !game->IsRunning () ) return;
    if ( !EclGetButton ( (char *) kBar ) ) CreateBar ();
}

const RiHudButton kEditLayout = {
    "ri_ui_editlayout", "Edit layout", "Nudge windows by the pixel and save layout presets",
    NULL, NULL, NULL,
    0, EditLayoutClick, NULL, 86
};

} // namespace

RI_REGISTER_HUD_BUTTON ( kEditLayout );
RI_REGISTER_TICK ( EditTick );
