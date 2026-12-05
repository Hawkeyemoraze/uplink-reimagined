// ReImagined (P7, polish bundle): see polish_ui.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"
#include "options/options.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/polish/polish_ui.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/tutorial/manualdata.h"
#include "reimagined/ui/themedraw.h"

#include "mmgr.h"

// ---- changelog data -------------------------------------------------------------

static RiChangelog g_log;
static bool        g_logLoaded = false;

static void LogFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiChangelogMergeFile ( root, source, g_log, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

const RiChangelog &RiChangelogGet ()
{
    if ( !g_logLoaded ) {
        g_logLoaded = true;
        RiForEachDataFile ( "data/changelog/", LogFileFn, NULL );
    }
    return g_log;
}

int  RiChangelogSeenId () { return (int) RiStatGet ( "p7.changelog_seen" ); }
bool RiChangelogHasNews () { return RiChangelogGet ().NewestId () > RiChangelogSeenId (); }

void RiChangelogMarkSeen ()
{
    int newest = RiChangelogGet ().NewestId ();
    if ( newest > RiChangelogSeenId () ) RiStatMax ( "p7.changelog_seen", newest );
}

// ---- panel ----------------------------------------------------------------------

#define PANEL_W 520
#define PANEL_H 380
#define TEXT_ROWS 20

static bool g_open = false;
static int  g_top = 0;
static std::vector<std::string> g_text;                 // wrapped lines of what is on show

static int PX () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ) / 2 - PANEL_W / 2; }
static int PY () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) / 2 - PANEL_H / 2; }

static void PanelDraw ( Button *button, bool, bool )
{
    bool glassPanel = RiGlassPanelBox ( button->x, button->y, button->width, button->height );
    if ( !glassPanel ) {
        glBegin ( GL_QUADS );
            SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x, button->y + button->height );
            SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x, button->y );
            SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x + button->width, button->y );
            SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x + button->width, button->y + button->height );
        glEnd ();
    }
    SetColour ( "PanelBorder" );
    if ( !glassPanel ) border_draw ( button );
}

static void RemoveRows ()
{
    for ( int i = 0; i < TEXT_ROWS; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_p7_row %d", i );
        EclRemoveButton ( n );
    }
}

static void ShowRows ()
{
    RemoveRows ();
    int x = PX (), y = PY ();
    for ( int r = 0; r < TEXT_ROWS && g_top + r < (int) g_text.size (); ++r ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_p7_row %d", r );
        EclRegisterButton ( x + 15, y + 40 + r * 15, PANEL_W - 30, 14, (char *) g_text [g_top + r].c_str (), "", n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, NULL, NULL, NULL );
    }
}

static void CloseClick ( Button * ) { RiChangelogPanelClose (); }

static void ScrollClick ( Button *button )
{
    int step = strcmp ( button->name, "ri_p7_up" ) == 0 ? -( TEXT_ROWS - 1 ) : ( TEXT_ROWS - 1 );
    int top = g_top + step;
    if ( top < 0 ) top = 0;
    if ( top >= (int) g_text.size () ) return;
    g_top = top;
    ShowRows ();
}

bool RiChangelogPanelIsOpen () { return g_open; }

void RiChangelogPanelOpen ()
{
    RiChangelogPanelClose ();
    g_open = true;
    int x = PX (), y = PY ();

    // what to show: entries newer than the last one seen; if none, the latest few
    const RiChangelog &log = RiChangelogGet ();
    int seen = RiChangelogSeenId ();
    std::vector<const RiChangelogEntry *> list = RiChangelogSince ( log, seen, 8 );
    if ( list.empty () ) list = RiChangelogSince ( log, 0, 3 );
    std::vector<std::string> raw;
    for ( size_t i = 0; i < list.size (); ++i ) {
        std::string head = list [i]->version;
        if ( !list [i]->date.empty () ) head += "  (" + list [i]->date + ")";
        raw.push_back ( head );
        for ( size_t k = 0; k < list [i]->lines.size (); ++k ) {
            std::string key = "reimagined.changelog." + std::to_string ( list [i]->id ) + "." + std::to_string ( k );
            raw.push_back ( "- " + std::string ( UT ( key.c_str (), list [i]->lines [k].c_str () ) ) );
        }
        raw.push_back ( "" );
    }
    g_text.clear ();
    RiManualWrap ( raw, (size_t) ( ( PANEL_W - 30 ) / 6.3 ), g_text );
    g_top = 0;

    EclRegisterButton ( x, y, PANEL_W, PANEL_H, "", "", "ri_p7_bg" );
    EclRegisterButtonCallbacks ( "ri_p7_bg", PanelDraw, NULL, NULL, NULL );
    EclRegisterButton ( x + 8, y + 6, PANEL_W - 50, 20, UT ( "reimagined.p7.news_title", "What's new" ), "", "ri_p7_title" );
    EclRegisterButtonCallbacks ( "ri_p7_title", textbutton_draw, NULL, NULL, NULL );
    EclRegisterButton ( x + PANEL_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.p7.close", "Close" ), "ri_p7_close" );
    EclRegisterButtonCallbacks ( "ri_p7_close", textbutton_draw, CloseClick, button_click, button_highlight );
    EclRegisterButton ( x + 15, y + PANEL_H - 28, 60, 18, "^", UT ( "reimagined.p7.up", "Earlier" ), "ri_p7_up" );
    EclRegisterButtonCallbacks ( "ri_p7_up", textbutton_draw, ScrollClick, button_click, button_highlight );
    EclRegisterButton ( x + 80, y + PANEL_H - 28, 60, 18, "v", UT ( "reimagined.p7.down", "Later" ), "ri_p7_down" );
    EclRegisterButtonCallbacks ( "ri_p7_down", textbutton_draw, ScrollClick, button_click, button_highlight );
    ShowRows ();

    RiChangelogMarkSeen ();                         // opening it is reading it
    RiStatAdd ( "p7.changelog_opened", 1 );
    EclRemoveButton ( (char *) "ri_p7_news" );      // nothing new any more
}

void RiChangelogPanelClose ()
{
    if ( !g_open ) return;
    g_open = false;
    RemoveRows ();
    const char *names [] = { "ri_p7_bg", "ri_p7_title", "ri_p7_close", "ri_p7_up", "ri_p7_down", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
}

static void NewsClick ( Button * ) { RiChangelogPanelOpen (); }

void RiChangelogMenuCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) )
{
    RiChangelogMenuRemove ();
    if ( !RiChangelogHasNews () ) return;
    EclRegisterButton ( x, y, 130, 20, UT ( "reimagined.p7.news", "What's new" ),
                        UT ( "reimagined.p7.news_tip", "See what changed since you last played" ), "ri_p7_news" );
    EclRegisterButtonCallbacks ( "ri_p7_news", draw ? draw : textbutton_draw, NewsClick, button_click, button_highlight );
}

void RiChangelogMenuRemove ()
{
    RiChangelogPanelClose ();
    EclRemoveButton ( (char *) "ri_p7_news" );
}

// ---- world speed ----------------------------------------------------------------

int RiWorldSpeedFactor () { return RiStatGet ( "p7.speed2x" ) ? 2 : 1; }

void RiWorldSpeedSet ( int factor )
{
    long long want = factor >= 2 ? 1 : 0;
    long long now = RiStatGet ( "p7.speed2x" ) ? 1 : 0;
    if ( now == want ) return;
    RiStatAdd ( "p7.speed2x", want - now );
    RiStatAdd ( "p7.speed_toggles", 1 );
}

void RiWorldSpeedToggle () { RiWorldSpeedSet ( RiWorldSpeedFactor () == 1 ? 2 : 1 ); }

static void SpeedClick ( Button * ) { RiWorldSpeedToggle (); }

// Called every frame by the HUD while the button is wanted: keeps the caption and tooltip in step.
static bool SpeedVisible ()
{
    Button *b = EclGetButton ( (char *) "ri_p7_speed" );
    if ( b ) {
        const char *want = RiWorldSpeedFactor () == 2 ? "2x" : "1x";
        if ( !b->caption || strcmp ( b->caption, want ) != 0 ) EclRegisterCaptionChange ( (char *) "ri_p7_speed", (char *) want );
    }
    return true;
}

static const RiHudButton kSpeedButton = {
    "ri_p7_speed", "1x", "World speed: click to switch between 1x and 2x game time (traces and timed missions follow)",
    NULL, NULL, NULL, 0, SpeedClick, SpeedVisible, 90
};
RI_REGISTER_HUD_BUTTON ( kSpeedButton );
