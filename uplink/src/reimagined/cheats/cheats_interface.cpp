// ReImagined (cheats): the cheat / debug menu screen. A local screen in the right-hand panel,
// four pages of buttons plus a status line. Uses the standard text buttons, so it follows the
// Classic and Glasswire themes. See cheats.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/localinterfacescreen.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/cheats/cheats.h"
#include "reimagined/cheats/cheats_ids.h"
#include "reimagined/localization/localization.h"

#define ROW_H 22

static int g_x0, g_y0, g_w, g_h, g_page = 0;
static std::string g_status;

class RiCheatsScreen : public LocalInterfaceScreen
{
public:
    void Create ();
    void Remove ();
    void Update () {}
    bool IsVisible () { return EclGetButton ( (char *) "ri_cheats_title" ) != NULL; }
    int  ScreenID () { return SCREEN_RI_CHEATS; }
};

static void Build ();

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

static void PageClick ( Button *b )
{
    g_page = atoi ( strrchr ( b->name, ' ' ) + 1 );
    Build ();
}

static void ActionClick ( Button *b )
{
    int index = atoi ( strrchr ( b->name, ' ' ) + 1 );
    g_status = RiCheatRun ( index );
    Button *s = EclGetButton ( (char *) "ri_cheats_status" );
    if ( s ) s->SetCaption ( (char *) g_status.c_str () );
}

static void ClearButtons ()
{
    char n [40];
    for ( int i = 0; i < RiCheatCount (); ++i ) { snprintf ( n, sizeof ( n ), "ri_cheats_act %d", i ); EclRemoveButton ( n ); }
    for ( int i = 0; i < RI_CHEAT_PAGES; ++i )  { snprintf ( n, sizeof ( n ), "ri_cheats_page %d", i ); EclRemoveButton ( n ); }
    EclRemoveButton ( (char *) "ri_cheats_status" );
    EclRemoveButton ( (char *) "ri_cheats_flag" );
}

static void Build ()
{
    ClearButtons ();
    char n [40];
    int tabw = g_w / RI_CHEAT_PAGES;
    for ( int p = 0; p < RI_CHEAT_PAGES; ++p ) {
        snprintf ( n, sizeof ( n ), "ri_cheats_page %d", p );
        EclRegisterButton ( g_x0 + p * tabw, g_y0 + 20, tabw - 2, 15, (char *) RiCheatPageName ( p ), (char *) UT ( "reimagined.cheats.page_tip", "Show this group of cheats" ), n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, PageClick, button_click, button_highlight );
        if ( p == g_page ) EclHighlightButton ( n );
    }
    int row = 0;
    for ( int i = 0; i < RiCheatCount (); ++i ) {
        const RiCheatAction *a = RiCheatAt ( i );
        if ( a->page != g_page ) continue;
        snprintf ( n, sizeof ( n ), "ri_cheats_act %d", i );
        EclRegisterButton ( g_x0, g_y0 + 44 + row * ROW_H, g_w, ROW_H - 3, (char *) UT ( ( std::string ( "reimagined.cheats.a_" ) + a->id ).c_str (), a->label ), (char *) a->tip, n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, ActionClick, button_click, button_highlight );
        ++row;
    }
    EclRegisterButton ( g_x0, g_y0 + g_h - 38, g_w, 15, (char *) g_status.c_str (), (char *) UT ( "reimagined.cheats.status_tip", "Result of the last cheat" ), (char *) "ri_cheats_status" );
    EclRegisterButtonCallbacks ( (char *) "ri_cheats_status", textbutton_draw, NULL, NULL, NULL );
    EclRegisterButton ( g_x0, g_y0 + g_h - 20, g_w, 15,
        (char *) ( RiCheatsUsed () ? UT ( "reimagined.cheats.flagged", "This agent is flagged: no achievements" ) : UT ( "reimagined.cheats.unflagged", "First use flags this agent: no achievements" ) ),
        (char *) "", (char *) "ri_cheats_flag" );
    EclRegisterButtonCallbacks ( (char *) "ri_cheats_flag", textbutton_draw, NULL, NULL, NULL );
}

void RiCheatsScreen::Create ()
{
    if ( IsVisible () ) return;
    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int paneltop = (int) ( 100.0 * ( ( screenw * PANELSIZE ) / 188.0 ) + 30 );
    int panelwidth = (int) ( screenw * PANELSIZE );
    g_h = screenh - paneltop - 70;
    g_x0 = screenw - panelwidth;
    g_y0 = paneltop + 3;
    g_w = panelwidth - 7;
    LocalInterfaceScreen::CreateHeight ( g_h );
    EclRegisterButton ( g_x0, g_y0, g_w, 15, (char *) UT ( "reimagined.cheats.title", "CHEAT / DEBUG MENU" ), (char *) UT ( "reimagined.cheats.title_tip", "Close the cheat menu" ), (char *) "ri_cheats_title" );
    EclRegisterButtonCallback ( (char *) "ri_cheats_title", TitleClick );
    Build ();
}

void RiCheatsScreen::Remove ()
{
    if ( !IsVisible () ) return;
    ClearButtons ();
    EclRemoveButton ( (char *) "ri_cheats_title" );
    LocalInterfaceScreen::Remove ();
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_CHEATS, RiCheatsScreen );
