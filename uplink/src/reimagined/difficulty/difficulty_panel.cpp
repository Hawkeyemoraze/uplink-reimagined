// ReImagined (C6): the Difficulty choice on the login screen, the Custom knob list, and the in-game
// "lower difficulty" panel. Rules: difficultyrules.h, state: difficulty_game.cpp.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"
#include "network/network.h"
#include "game/game.h"
#include "options/options.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/endgame/endgame.h"        // ReImagined (E5): the one-time raise
#include "reimagined/localization/localization.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels

#include "mmgr.h"

namespace {

#define CUSTOM_W 460
#define CUSTOM_H 330
#define ROWS     10
#define GAME_W   420
#define GAME_H   170

void PanelDraw ( Button *button, bool, bool )
{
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

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int ScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

void Text ( int x, int y, int w, int h, const char *caption, const char *name )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) "", (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, NULL, NULL, NULL );
}

void Push ( int x, int y, int w, int h, const char *caption, const char *tip, const char *name, void (*click) ( Button * ) )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, click, button_click, button_highlight );
}

// ---- login screen ----------------------------------------------------------------------------------------

int  g_px = 0, g_py = 0;
void (*g_draw) ( Button *, bool, bool ) = NULL;

void Refresh ()
{
    Button *b = EclGetButton ( (char *) "ri_c6_diff" );
    if ( !b ) return;
    std::string id = RiDiffChoiceId ( RiDiffPendingIndex () );
    char caption [160];
    UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.c6.difficulty", "Difficulty: {1}" ), RiDiffChoiceLabel ( id ).c_str () );
    EclRegisterCaptionChange ( (char *) "ri_c6_diff", caption );
    b->SetTooltip ( (char *) RiDiffChoiceTip ( id ).c_str () );
}

// ---- Custom knob list --------------------------------------------------------------------------------------

bool g_customOpen = false;
int  g_top = 0;

std::string ValueText ( const RiDiffKnobDef &k, float v )
{
    char buf [32];
    if ( k.step >= 1.0f ) snprintf ( buf, sizeof ( buf ), "%+d", (int) ( v < 0 ? v - 0.5f : v + 0.5f ) );
    else snprintf ( buf, sizeof ( buf ), "%.2f", v );
    return buf;
}

void CustomRefresh ();

void NudgeClick ( Button *button )
{
    int row = 0;
    bool plus = strncmp ( button->name, "ri_c6_plus", 10 ) == 0;
    if ( sscanf ( button->name + ( plus ? 11 : 12 ), "%d", &row ) != 1 ) return;
    const RiDiffData &d = RiDiffGetData ();
    int i = g_top + row;
    if ( i < 0 || i >= (int) d.knobs.size () ) return;
    const RiDiffKnobDef &k = d.knobs [i];
    std::map<std::string, float> &c = RiDiffPendingCustom ();
    float v = c [k.id] + ( plus ? k.step : -k.step );
    v = RiDiffClampKnob ( d, k.id, v );
    c [k.id] = (float) ( (int) ( v / k.step + ( v < 0 ? -0.5f : 0.5f ) ) ) * k.step;    // stay on the grid
    c [k.id] = RiDiffClampKnob ( d, k.id, c [k.id] );
    CustomRefresh ();
}

void PageClick ( Button *button )
{
    int n = (int) RiDiffGetData ().knobs.size ();
    g_top += strcmp ( button->name, "ri_c6_down" ) == 0 ? ROWS : -ROWS;
    if ( g_top > n - 1 ) g_top = ( ( n - 1 ) / ROWS ) * ROWS;
    if ( g_top < 0 ) g_top = 0;
    CustomRefresh ();
}

void ResetClick ( Button * ) { RiDiffCustomReset (); CustomRefresh (); }

void CustomRemove ()
{
    static const char *fixed [] = { "ri_c6_bg", "ri_c6_title", "ri_c6_close", "ri_c6_up", "ri_c6_down", "ri_c6_reset", "ri_c6_done", NULL };
    for ( int i = 0; fixed [i]; ++i ) EclRemoveButton ( (char *) fixed [i] );
    for ( int i = 0; i < ROWS; ++i ) {
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_c6_label %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_c6_minus %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_c6_val %d", i );   EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_c6_plus %d", i );  EclRemoveButton ( n );
    }
}

void DoneClick ( Button * ) { RiDiffCustomPanelClose (); }

void CustomRefresh ()
{
    if ( !g_customOpen ) return;
    const RiDiffData &d = RiDiffGetData ();
    std::map<std::string, float> &c = RiDiffPendingCustom ();
    const int x = ScreenW () / 2 - CUSTOM_W / 2, y = ScreenH () / 2 - CUSTOM_H / 2;
    for ( int i = 0; i < ROWS; ++i ) {
        char label [48], minus [48], val [48], plus [48];
        snprintf ( label, sizeof ( label ), "ri_c6_label %d", i );
        snprintf ( minus, sizeof ( minus ), "ri_c6_minus %d", i );
        snprintf ( val, sizeof ( val ), "ri_c6_val %d", i );
        snprintf ( plus, sizeof ( plus ), "ri_c6_plus %d", i );
        EclRemoveButton ( label ); EclRemoveButton ( minus ); EclRemoveButton ( val ); EclRemoveButton ( plus );
        int k = g_top + i;
        if ( k >= (int) d.knobs.size () ) continue;
        const RiDiffKnobDef &def = d.knobs [k];
        Text ( x + 15, y + 40 + i * 22, 270, 18, RiDiffKnobLabel ( def ).c_str (), label );
        Push ( x + 300, y + 40 + i * 22, 24, 18, "-", UT ( "reimagined.c6.knob_less", "Less" ), minus, NudgeClick );
        Text ( x + 328, y + 40 + i * 22, 56, 18, ValueText ( def, c [def.id] ).c_str (), val );
        Push ( x + 388, y + 40 + i * 22, 24, 18, "+", UT ( "reimagined.c6.knob_more", "More" ), plus, NudgeClick );
    }
}

void CustomOpen ()
{
    if ( g_customOpen ) return;
    g_customOpen = true;
    g_top = 0;
    const int x = ScreenW () / 2 - CUSTOM_W / 2, y = ScreenH () / 2 - CUSTOM_H / 2;
    EclRegisterButton ( x, y, CUSTOM_W, CUSTOM_H, (char *) "", (char *) "", (char *) "ri_c6_bg" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_bg", PanelDraw, NULL, NULL, NULL );
    Text ( x + 8, y + 6, CUSTOM_W - 50, 20, UT ( "reimagined.c6.custom_title", "Custom difficulty" ), "ri_c6_title" );
    Push ( x + CUSTOM_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.c6.close", "Close" ), "ri_c6_close", DoneClick );
    Push ( x + CUSTOM_W - 70, y + 6, 25, 16, "^", UT ( "reimagined.c6.up", "Previous page" ), "ri_c6_up", PageClick );
    Push ( x + CUSTOM_W - 100, y + 6, 25, 16, "v", UT ( "reimagined.c6.down", "Next page" ), "ri_c6_down", PageClick );
    Push ( x + 15, y + CUSTOM_H - 34, 150, 22, UT ( "reimagined.c6.custom_reset", "Reset to Agent" ), UT ( "reimagined.c6.custom_reset_tip", "Every knob back to the original game" ), "ri_c6_reset", ResetClick );
    Push ( x + CUSTOM_W - 165, y + CUSTOM_H - 34, 150, 22, UT ( "reimagined.c6.custom_done", "Done" ), "", "ri_c6_done", DoneClick );
    CustomRefresh ();
}

// ---- login button -------------------------------------------------------------------------------------------

void DiffClick ( Button * )
{
    int n = RiDiffChoiceCount ();
    int next = ( RiDiffPendingIndex () + 1 ) % n;
    RiDiffSetPendingIndex ( next );
    if ( RiDiffChoiceId ( next ) == "custom" ) { RiDiffPendingCustom (); CustomOpen (); }
    else RiDiffCustomPanelClose ();
    Refresh ();
}

// ---- in game -----------------------------------------------------------------------------------------------

bool g_gameOpen = false;

void GameRefresh ();

void GameClose ()
{
    static const char *names [] = { "ri_c6g_bg", "ri_c6g_title", "ri_c6g_close", "ri_c6g_now", "ri_c6g_note", "ri_c6g_lower", "ri_c6g_raise", "ri_c6g_raisenote", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    g_gameOpen = false;
}

void GameCloseClick ( Button * ) { GameClose (); }

void LowerYes ( Button * )
{
    remove_msgbox ();
    RiDiffLower ();
    if ( g_gameOpen ) GameRefresh ();
}

void LowerClick ( Button * )
{
    std::string to = RiDiffLowerTargetId ();
    if ( to.empty () ) return;
    char msg [320];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.c6.lower_confirm",
               "Lower the difficulty to {1}?\nThis cannot be undone, and achievements that need you not to have lowered it will be out of reach for this agent." ),
               RiDiffChoiceLabel ( to ).c_str () );
    create_yesnomsgbox ( UT ( "reimagined.c6.lower", "Lower difficulty" ), msg, LowerYes );
}

// ReImagined (E5): raising, once per agent, after the top 10 or a rating (rules: endgame/).
void RaiseYes ( Button * )
{
    remove_msgbox ();
    RiEndgameRaise ();
    if ( g_gameOpen ) GameRefresh ();
}

void RaiseClick ( Button * )
{
    std::string to = RiEndgameRaiseTargetId ();
    if ( to.empty () || !RiEndgameRaiseAllowed () ) return;
    char msg [320];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.e5.raise_confirm",
               "Raise the difficulty to {1}?\nThis cannot be undone, and you can raise it only once for this agent." ),
               RiDiffChoiceLabel ( to ).c_str () );
    create_yesnomsgbox ( UT ( "reimagined.e5.raise", "Raise difficulty" ), msg, RaiseYes );
}

void RaiseRefresh ()
{
    EclRemoveButton ( (char *) "ri_c6g_raise" );
    std::string to = RiEndgameRaiseTargetId ();
    std::string note;
    if ( RiEndgameRaised () ) note = UT ( "reimagined.e5.raised_note", "Raised once already: this agent's difficulty can only be lowered now." );
    else if ( to.empty () ) note = UT ( "reimagined.e5.raise_none", "Nothing is harder than this." );
    else if ( RiEndgameRaiseAllowed () ) {
        char cap [160];
        UtFormat ( cap, sizeof ( cap ), UT ( "reimagined.e5.raise_to", "Raise to {1}" ), RiDiffChoiceLabel ( to ).c_str () );
        const int x = ScreenW () / 2 - GAME_W / 2, y = ScreenH () / 2 - GAME_H / 2;
        Push ( x + GAME_W - 195, y + 110, 180, 24, cap, UT ( "reimagined.e5.raise_tip", "Once per agent. This cannot be undone." ), "ri_c6g_raise", RaiseClick );
        note = UT ( "reimagined.e5.raise_ready", "You have earned one raise for this agent." );
    }
    else {
        char buf [200], top [16], score [16];
        snprintf ( top, sizeof ( top ), "%d", RiEndgameData ().raiseTop );
        snprintf ( score, sizeof ( score ), "%d", RiEndgameData ().raiseMinScore );
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.e5.raise_rule", "Reach the top {1} or rating {2} to raise it once." ), top, score );
        note = buf;
    }
    EclRegisterCaptionChange ( (char *) "ri_c6g_raisenote", (char *) note.c_str () );
}

void GameRefresh ()
{
    if ( !g_gameOpen ) return;
    RaiseRefresh ();                                       // ReImagined (E5)
    char now [160];
    UtFormat ( now, sizeof ( now ), UT ( "reimagined.c6.now", "This agent plays on {1}." ), RiDiffChoiceLabel ( RiDiffAgentPreset () ).c_str () );
    EclRegisterCaptionChange ( (char *) "ri_c6g_now", now );
    std::string to = RiDiffLowerTargetId ();
    if ( to.empty () ) {
        EclRegisterCaptionChange ( (char *) "ri_c6g_note", UT ( "reimagined.c6.lowest", "This is the easiest setting." ) );
        EclRemoveButton ( (char *) "ri_c6g_lower" );
        return;
    }
    EclRegisterCaptionChange ( (char *) "ri_c6g_note", UT ( "reimagined.e5.lower_note", "Difficulty can be lowered one step at a time, and raised once." ) );    // ReImagined (E5): was "never raised"
    char cap [160];
    UtFormat ( cap, sizeof ( cap ), UT ( "reimagined.c6.lower_to", "Lower to {1}" ), RiDiffChoiceLabel ( to ).c_str () );
    EclRegisterCaptionChange ( (char *) "ri_c6g_lower", cap );
}

void GameOpen ()
{
    if ( g_gameOpen ) { GameClose (); return; }
    g_gameOpen = true;
    const int x = ScreenW () / 2 - GAME_W / 2, y = ScreenH () / 2 - GAME_H / 2;
    EclRegisterButton ( x, y, GAME_W, GAME_H, (char *) "", (char *) "", (char *) "ri_c6g_bg" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6g_bg", PanelDraw, NULL, NULL, NULL );
    Text ( x + 8, y + 6, GAME_W - 50, 20, UT ( "reimagined.c6.game_title", "Difficulty" ), "ri_c6g_title" );
    Push ( x + GAME_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.c6.close", "Close" ), "ri_c6g_close", GameCloseClick );
    Text ( x + 15, y + 45, GAME_W - 30, 20, "", "ri_c6g_now" );
    Text ( x + 15, y + 70, GAME_W - 30, 20, "", "ri_c6g_note" );
    Push ( x + 15, y + 110, 200, 24, "", "", "ri_c6g_lower", LowerClick );
    Text ( x + 15, y + 140, GAME_W - 30, 20, "", "ri_c6g_raisenote" );     // ReImagined (E5)
    GameRefresh ();
}

void HudClick ( Button * ) { GameOpen (); }

const RiHudButton kDiffButton = {
    "ri_c6_hud", "Level", "Show this agent's difficulty, lower it, or raise it once",       // ReImagined (E5): was "and lower it"
    NULL, NULL, NULL,
    0, HudClick, NULL, 60
};
RI_REGISTER_HUD_BUTTON ( kDiffButton );

} // namespace


bool RiDiffCustomPanelOpen () { return g_customOpen; }

void RiDiffCustomPanelClose ()
{
    if ( !g_customOpen ) return;
    RiDiffCustomSave ();
    CustomRemove ();
    g_customOpen = false;
}

void RiDiffPanelCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) )
{
    RiDiffPanelRemove ();
    g_px = x; g_py = y; g_draw = draw;
    EclRegisterButton ( x, y, 130, 20, (char *) "", (char *) "", (char *) "ri_c6_diff" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_diff", draw ? draw : textbutton_draw, DiffClick, button_click, button_highlight );
    if ( app->GetNetwork ()->STATUS == NETWORK_CLIENT ) EclRegisterButtonCallbacks ( (char *) "ri_c6_diff", draw ? draw : textbutton_draw, NULL, NULL, NULL );
    Refresh ();
}

void RiDiffPanelRemove ()
{
    RiDiffCustomPanelClose ();
    EclRemoveButton ( (char *) "ri_c6_diff" );
}
