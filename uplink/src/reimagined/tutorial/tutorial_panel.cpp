// ReImagined (C6-b): the tutorial's screens: the floating instruction panel, the entry question, the
// chapter list (a local screen) and the highlight border. Logic: tutorial_game.cpp.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/story/story.h"                 // opening-day opt-in flag
#include "reimagined/tutorial/manualdata.h"
#include "reimagined/tutorial/tutorial_game.h"
#include "reimagined/tutorial/tutorial_ids.h"
#include "reimagined/tutorial/tutorial_interface.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zlayout.h"

#include "mmgr.h"

#define PANEL_W 440
#define PANEL_H 118

namespace {

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }

// ReImagined (GlassWire): the dialogs are ZephyrOS windows: glass frame, title bar with the round controls,
// glass pill buttons, plain text on the glass. Their buttons keep their names (bots and smoke modes use them).
const unsigned kAccent = 0x14B8A6;

void ChromeBgDraw ( Button *button, bool highlighted, bool )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = highlighted ? ZChromeHit ( c, get_mouseX (), get_mouseY () ) : ZOS_HIT_NONE;
    ZFillRound ( c.frame, 10, RiPal ( RI_PAL_BASE ), 0.96f, RiPal ( RI_PAL_BASE ), 0.96f );      // solid: the screen behind never shows through the text
    ZDrawWindowChrome ( c, "", kAccent, true, hit );
}

void PlainTextDraw ( Button *button, bool, bool )
{
    if ( !button->caption ) return;
    ZText ( button->x, button->y + button->height - 3, button->caption, HELVETICA_10, RiPal ( RI_PAL_TEXT ), 1.0f );
}

void TitleTextDraw ( Button *button, bool, bool )
{
    if ( !button->caption ) return;
    int tw = ZTextWidth ( button->caption, HELVETICA_10 );
    ZText ( button->x + ( button->width - tw ) / 2, button->y + button->height - 3, button->caption, HELVETICA_10, RiPal ( RI_PAL_TEXT ), 1.0f );
}

void PillButtonDraw ( Button *b, bool highlighted, bool clicked )
{
    ZRect r = ZRectMake ( b->x, b->y, b->width, b->height );
    RiRGB a = ZHex ( kAccent );
    float k = clicked ? 0.75f : highlighted ? 0.55f : 0.28f;
    ZFillRound ( r, r.h / 2, a, k, RiMix ( a, RiRGB { 0, 0, 0 }, 0.35f ), k );
    ZOutlineRound ( r, r.h / 2, RiMix ( a, RiRGB { 1, 1, 1 }, 0.35f ), highlighted ? 0.95f : 0.55f );
    const char *t = b->caption ? b->caption : "";
    int tw = ZTextWidth ( t, HELVETICA_10 );
    ZText ( r.x + ( r.w - tw ) / 2, r.y + r.h / 2 + 4, t, HELVETICA_10, RiRGB { 1, 1, 1 }, 1.0f );
}

void PanelDraw ( Button *button, bool, bool )
{
    // ReImagined: the dialog is solid underneath, so screens behind it never show through its text
    if ( RiThemeGlassButtons () ) RiDrawVGradient ( button->x, button->y, button->width, button->height, RiPal ( RI_PAL_GLASSBOTTOM ), 0.97f, RiPal ( RI_PAL_BASE ), 0.97f );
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

void Text ( int x, int y, int w, int h, const char *caption, const char *name )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) "", (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, RiThemeGlassButtons () ? PlainTextDraw : textbutton_draw, NULL, NULL, NULL );
}

void Title ( int x, int y, int w, int h, const char *caption, const char *name )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) "", (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, RiThemeGlassButtons () ? TitleTextDraw : textbutton_draw, NULL, NULL, NULL );
}

void Push ( int x, int y, int w, int h, const char *caption, const char *tip, const char *name, void (*click) ( Button * ) )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, RiThemeGlassButtons () ? PillButtonDraw : textbutton_draw, click, button_click, button_highlight );
}

// ---- the instruction panel --------------------------------------------------------------------------------

void RemovePanel ()
{
    static const char *names [] = { "ri_c6_tut_bg", "ri_c6_tut_title", "ri_c6_tut_skip", "ri_c6_tut_show", "ri_c6_tut_chapters",
                                    "ri_c6_tut_stop", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    for ( int i = 0; i < 4; ++i ) { char n [48]; snprintf ( n, sizeof ( n ), "ri_c6_tut_line %d", i ); EclRemoveButton ( n ); }
}

void SkipClick ( Button * ) { RiTutSkipStep (); }
void TutBgClick ( Button * );
void AskBgClick ( Button * );
void ShowClick ( Button * ) { RiTutShowMe (); }
void StopClick ( Button * ) { RiTutStopChapter (); }
void ChaptersClick ( Button * )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( li->InScreen () == SCREEN_RI_C6_TUTORIAL ? SCREEN_NONE : SCREEN_RI_C6_TUTORIAL );
}

std::string StepText ( const RiTutChapter &c, const RiTutStep &s )
{
    return UT ( ( "tutorial." + c.id + "." + s.id ).c_str (), s.text.c_str () );
}

void BuildPanel ()
{
    RemovePanel ();
    const RiTutStep *s = RiTutCurrentStep ();
    if ( !s ) return;
    const RiTutData &d = RiTutGetData ();
    const RiTutProgress &p = RiTutGetProgress ();
    const RiTutChapter *c = d.Find ( p.chapter );
    if ( !c ) return;
    const int x = ScreenW () / 2 - PANEL_W / 2 - 60, y = 36;

    EclRegisterButton ( x, y, PANEL_W, PANEL_H, (char *) "", (char *) "", (char *) "ri_c6_tut_bg" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_tut_bg", RiThemeGlassButtons () ? ChromeBgDraw : PanelDraw, TutBgClick, NULL, NULL );
    char title [200];
    std::string ctitle = UT ( ( "tutorial." + c->id + ".title" ).c_str (), c->title.c_str () );
    char a [16], b [16];
    snprintf ( a, sizeof ( a ), "%d", p.step + 1 ); snprintf ( b, sizeof ( b ), "%d", (int) c->steps.size () );
    UtFormat ( title, sizeof ( title ), UT ( "reimagined.c6.tut_title", "TUTORIAL: {1} ({2}/{3})" ), ctitle.c_str (), a, b );
    if ( RiThemeGlassButtons () ) Title ( x + 70, y + 6, PANEL_W - 140, 16, title, "ri_c6_tut_title" );    // in the title bar
    else Text ( x + 8, y + 5, PANEL_W - 16, 16, title, "ri_c6_tut_title" );
    const int top = RiThemeGlassButtons () ? 22 : 0;       // the title bar takes the room above the text

    std::vector<std::string> in, lines;
    in.push_back ( StepText ( *c, *s ) );
    RiManualWrap ( in, 66, lines );
    for ( int i = 0; i < 4 && i < (int) lines.size (); ++i ) {
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_c6_tut_line %d", i );
        Text ( x + 12, y + 24 + top + i * 13, PANEL_W - 24, 12, lines [i].c_str (), n );
    }
    int bx = x + 8;
    Push ( bx, y + PANEL_H - 24, 90, 18, UT ( "reimagined.c6.tut_skip", "Skip step" ), UT ( "reimagined.c6.tut_skip_tip", "Move on without doing this step" ), "ri_c6_tut_skip", SkipClick ); bx += 96;
    if ( !s->showScreen.empty () ) { Push ( bx, y + PANEL_H - 24, 90, 18, UT ( "reimagined.c6.tut_showme", "Show me" ), UT ( "reimagined.c6.tut_showme_tip", "Open the screen this step needs" ), "ri_c6_tut_show", ShowClick ); bx += 96; }
    Push ( bx, y + PANEL_H - 24, 90, 18, UT ( "reimagined.c6.tut_chapters", "Chapters" ), UT ( "reimagined.c6.tut_chapters_tip", "Pick another chapter" ), "ri_c6_tut_chapters", ChaptersClick );
    Push ( x + PANEL_W - 98, y + PANEL_H - 24, 90, 18, UT ( "reimagined.c6.tut_stop", "Stop" ), UT ( "reimagined.c6.tut_stop_tip", "Leave this chapter; your progress is kept" ), "ri_c6_tut_stop", StopClick );
}

// ---- the question for a new agent --------------------------------------------------------------------------

void YesClick ( Button * )
{
    RiTutAskRemove ();
    RiStorySetFlag ( "c6.opening_opted_in", 1 );       // opening day is offered only to tutorial players
    std::vector<int> order = RiTutOrder ( RiTutGetData () );
    if ( !order.empty () ) RiTutStartChapter ( RiTutGetData ().chapters [order [0]].id.c_str () );
}
void LaterClick ( Button * ) { RiTutAskLater (); }
void ClassicClick ( Button * ) { RiTutClassic (); }

// the red and yellow window controls: leave the chapter / not now
void TutBgClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = ZChromeHit ( c, get_mouseX (), get_mouseY () );
    if ( hit == ZOS_HIT_CLOSE || hit == ZOS_HIT_MINIMISE ) StopClick ( button );
}
void AskBgClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = ZChromeHit ( c, get_mouseX (), get_mouseY () );
    if ( hit == ZOS_HIT_CLOSE || hit == ZOS_HIT_MINIMISE ) LaterClick ( button );
}

} // namespace


void RiTutPanelRefresh ()
{
    if ( RiTutRunning () ) BuildPanel (); else RemovePanel ();
    TutorialInterface::Refresh ();
}

void RiTutAskCreate ()
{
    RiTutAskRemove ();
    const int top = RiThemeGlassButtons () ? 24 : 0;        // the title bar takes the room above the text
    const int w = 400, h = 118 + top, x = ScreenW () / 2 - w / 2 - 60, y = 120;
    EclRegisterButton ( x, y, w, h, (char *) "", (char *) "", (char *) "ri_c6_ask_bg" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_ask_bg", RiThemeGlassButtons () ? ChromeBgDraw : PanelDraw, AskBgClick, NULL, NULL );
    if ( RiThemeGlassButtons () ) Title ( x + 70, y + 6, w - 140, 16, UT ( "reimagined.c6.tut_ask_title", "WELCOME, AGENT" ), "ri_c6_ask_title" );
    else Text ( x + 8, y + 6, w - 16, 16, UT ( "reimagined.c6.tut_ask_title", "WELCOME, AGENT" ), "ri_c6_ask_title" );
    Text ( x + 12, y + 28 + top, w - 24, 14, UT ( "reimagined.c6.tut_ask", "Run the tutorial?" ), "ri_c6_ask_text" );
    Text ( x + 12, y + 44 + top, w - 24, 14, UT ( "reimagined.c6.tut_ask_2", "You learn by doing, step by step, and can stop any time." ), "ri_c6_ask_text2" );
    Push ( x + 8, y + h - 30, 110, 20, UT ( "reimagined.c6.tut_ask_yes", "Yes" ), UT ( "reimagined.c6.tut_ask_yes_tip", "Start the interactive tutorial" ), "ri_c6_ask_yes", YesClick );
    Push ( x + 145, y + h - 30, 110, 20, UT ( "reimagined.c6.tut_ask_later", "Later" ), UT ( "reimagined.c6.tut_ask_later_tip", "Not now. The Tutorial button stays on your toolbar" ), "ri_c6_ask_later", LaterClick );
    Push ( x + 282, y + h - 30, 110, 20, UT ( "reimagined.c6.tut_ask_classic", "Classic tutorial" ), UT ( "reimagined.c6.tut_ask_classic_tip", "The original Uplink tutorial program" ), "ri_c6_ask_classic", ClassicClick );
}

// ReImagined: screens built after the dialog (the Gateway link list) register their buttons above it, hiding it
// and taking its clicks. Called every frame: while the dialog or the tutorial panel exists, its buttons go in front.
void RiTutKeepInFront ()
{
    static const char *ask [] = { "ri_c6_ask_bg", "ri_c6_ask_title", "ri_c6_ask_text", "ri_c6_ask_text2", "ri_c6_ask_yes", "ri_c6_ask_later", "ri_c6_ask_classic", NULL };
    if ( !EclGetButton ( (char *) "ri_c6_ask_bg" ) ) return;
    Button *top = EclGetNumButtons () > 0 ? EclGetButtonAtIndex ( 0 ) : NULL;
    if ( top && !strcmp ( top->name, "ri_c6_ask_classic" ) ) return;      // the last one built is in front: nothing above
    for ( int i = 0; ask [i]; ++i ) EclButtonBringToFront ( (char *) ask [i] );
}

void RiTutAskRemove ()
{
    static const char *names [] = { "ri_c6_ask_bg", "ri_c6_ask_title", "ri_c6_ask_text", "ri_c6_ask_text2", "ri_c6_ask_yes", "ri_c6_ask_later", "ri_c6_ask_classic", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
}

// ---- highlight ----------------------------------------------------------------------------------------------

void RiTutHighlightDraw ()
{
    const RiTutStep *s = RiTutCurrentStep ();
    if ( !s || s->highlight.empty () ) return;
    std::string pattern = RiTutExpandHighlight ( s->highlight );
    double pulse = 0.5 + 0.5 * sin ( EclGetAccurateTime () / 180.0 );
    glDisable ( GL_TEXTURE_2D );
    glLineWidth ( 2.0f );
    glColor4f ( 1.0f, (GLfloat) ( 0.7 + 0.3 * pulse ), (GLfloat) ( 0.1 + 0.4 * pulse ), 1.0f );
    int drawn = 0;
    for ( int i = 0; i < EclGetNumButtons () && drawn < 12; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !RiTutMatch ( pattern, b->name ) ) continue;
        int grow = 2 + (int) ( 2.0 * pulse );
        glBegin ( GL_LINE_LOOP );
            glVertex2i ( b->x - grow, b->y - grow );
            glVertex2i ( b->x + b->width + grow, b->y - grow );
            glVertex2i ( b->x + b->width + grow, b->y + b->height + grow );
            glVertex2i ( b->x - grow, b->y + b->height + grow );
        glEnd ();
        ++drawn;
    }
    glLineWidth ( 1.0f );
}

// ---- the chapter list (local screen) -------------------------------------------------------------------------

static int g_x0, g_y0, g_w, g_h;

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

static void ChapterClick ( Button *button )
{
    int row = -1;
    if ( sscanf ( button->name, "ri_c6_chap %d", &row ) != 1 ) return;
    std::vector<int> order = RiTutOrder ( RiTutGetData () );
    if ( row < 0 || row >= (int) order.size () ) return;
    game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
    RiTutStartChapter ( RiTutGetData ().chapters [order [row]].id.c_str () );
}

TutorialInterface::TutorialInterface () {}
TutorialInterface::~TutorialInterface () {}

void TutorialInterface::Create ()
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
    EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "reimagined.c6.tut_screen_title", "TUTORIAL" ), UT ( "reimagined.c6.tut_screen_tip", "Close the chapter list" ), (char *) "ri_c6_tut_screen_title" );
    EclRegisterButtonCallback ( (char *) "ri_c6_tut_screen_title", TitleClick );
    Refresh ();
}

void TutorialInterface::Refresh ()
{
    if ( !EclGetButton ( (char *) "ri_c6_tut_screen_title" ) ) return;
    for ( int i = 0; i < 40; ++i ) { char n [48]; snprintf ( n, sizeof ( n ), "ri_c6_chap %d", i ); EclRemoveButton ( n ); }
    const RiTutData &d = RiTutGetData ();
    std::vector<int> order = RiTutOrder ( d );
    for ( int i = 0; i < (int) order.size () && i < 40; ++i ) {
        const RiTutChapter &c = d.chapters [order [i]];
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_c6_chap %d", i );
        bool done = RiTutGetProgress ().done.count ( c.id ) != 0;
        std::string title = UT ( ( "tutorial." + c.id + ".title" ).c_str (), c.title.c_str () );
        std::string caption = std::string ( done ? "[x] " : "[  ] " ) + title;
        EclRegisterButton ( g_x0, g_y0 + 20 + i * 17, g_w, 15, (char *) caption.c_str (), UT ( "reimagined.c6.tut_chapter_tip", "Start this chapter" ), n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, ChapterClick, button_click, button_highlight );
    }
}

void TutorialInterface::Remove ()
{
    if ( !IsVisible () ) return;
    for ( int i = 0; i < 40; ++i ) { char n [48]; snprintf ( n, sizeof ( n ), "ri_c6_chap %d", i ); EclRemoveButton ( n ); }
    EclRemoveButton ( (char *) "ri_c6_tut_screen_title" );
    LocalInterfaceScreen::Remove ();
}

void TutorialInterface::Update () {}
bool TutorialInterface::IsVisible () { return EclGetButton ( (char *) "ri_c6_tut_screen_title" ) != NULL; }
int  TutorialInterface::ScreenID () { return SCREEN_RI_C6_TUTORIAL; }

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_C6_TUTORIAL, TutorialInterface );

static bool TutorialButtonVisible ()
{
    // Gone once every chapter is done (the manual and the Chapters list stay reachable).
    const RiTutData &d = RiTutGetData ();
    return d.chapters.empty () ? false : RiTutChaptersDone ( d, RiTutGetProgress () ) < (int) d.chapters.size () || RiTutRunning ();
}

static const RiHudButton kTutorialButton = {
    "ri_c6_tutorial", "Learn", "Learn the game by doing: interactive chapters",
    NULL, NULL, NULL, SCREEN_RI_C6_TUTORIAL, NULL, TutorialButtonVisible, 64
};
RI_REGISTER_HUD_BUTTON ( kTutorialButton );
