// ReImagined (C6-b): the in-game manual. See manual_interface.h.

#include "stdafx.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/polish/polish.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/tutorial/manual_interface.h"
#include "reimagined/tutorial/tutorial_ids.h"

#include "mmgr.h"

#define ROW_H 17

namespace {

RiManualData g_data;
bool         g_loaded = false;

void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiManualMergeFile ( root, source, g_data, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

int g_x0 = 0, g_y0 = 0, g_w = 0, g_h = 0, g_rows = 8;
int g_top = 0;                              // first row shown (list or text)
std::string g_category = "software";
std::string g_topic;                        // "" = the list
std::string g_pendingTopic;                 // set before the screen opens
std::string g_filter;                       // P7: words typed in the search box ("" = no search)

// P7: the topics on show: one category, or (while searching) every topic whose title or text matches.
std::vector<int> VisibleTopics ( const RiManualData &d )
{
    if ( g_filter.empty () ) return RiManualTopicsIn ( d, g_category );
    return RiManualSearch ( d, g_filter );
}

void Rebuild ();

// P7: list rows are taller than text rows and the search box sits under them.
int ListRows ()
{
    int n = ( g_h - 40 - 50 ) / ROW_H;
    return n < 3 ? 3 : ( n > g_rows ? g_rows : n );
}

std::string Localized ( const RiManualTopic &t, size_t line )
{
    std::string key = "reimagined.manual." + t.id + "." + std::to_string ( line );
    return UT ( key.c_str (), t.lines [line].c_str () );
}

void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

void CategoryClick ( Button * )
{
    std::vector<std::string> cats = RiManualCategories ( RiManualGet () );
    if ( cats.empty () ) return;
    size_t at = 0;
    while ( at < cats.size () && cats [at] != g_category ) ++at;
    g_category = cats [( at + 1 ) % cats.size ()];
    g_filter.clear ();
    if ( EclGetButton ( (char *) "ri_p7_man_search" ) ) EclRegisterCaptionChange ( (char *) "ri_p7_man_search", (char *) "" );     // ReImagined: P7
    g_top = 0;
    g_topic.clear ();
    Rebuild ();
}

void BackClick ( Button * ) { g_topic.clear (); g_top = 0; Rebuild (); }

void ScrollClick ( Button *button )
{
    int page = ( g_topic.empty () ? ListRows () : g_rows ) - 1;
    g_top += strcmp ( button->name, "ri_c6_man_down" ) == 0 ? page : -page;
    if ( g_top < 0 ) g_top = 0;
    Rebuild ();
}

void TopicClick ( Button *button )
{
    int row = 0;
    if ( sscanf ( button->name, "ri_c6_man_row %d", &row ) != 1 ) return;
    std::vector<int> list = VisibleTopics ( RiManualGet () );
    int i = g_top + row;
    if ( i < 0 || i >= (int) list.size () ) return;
    g_topic = RiManualGet ().topics [list [i]].id;
    g_top = 0;
    RiStatAdd ( "c6.manual_opened", 1 );
    Rebuild ();
}

void RemoveRows ()
{
    for ( int i = 0; i < 40; ++i ) {
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_c6_man_row %d", i );
        EclRemoveButton ( n );
    }
}

std::string CategoryLabel ( const std::string &c )
{
    if ( c == "software" ) return UT ( "reimagined.c6.manual_cat_software", "Software" );
    if ( c == "hardware" ) return UT ( "reimagined.c6.manual_cat_hardware", "Hardware" );
    if ( c == "screen" )   return UT ( "reimagined.c6.manual_cat_screen", "Screens" );
    if ( c == "system" )   return UT ( "reimagined.c6.manual_cat_system", "Systems" );
    return c;
}

void Rebuild ()
{
    if ( !EclGetButton ( (char *) "ri_c6_man_title" ) ) return;
    RemoveRows ();
    const RiManualData &d = RiManualGet ();
    const int bodyY = g_y0 + 40;

    if ( g_topic.empty () ) {
        EclRegisterCaptionChange ( (char *) "ri_c6_man_cat", (char *) ( g_filter.empty () ? CategoryLabel ( g_category ) : std::string ( UT ( "reimagined.p7.search_results", "Search results" ) ) ).c_str () );
        EclRemoveButton ( (char *) "ri_c6_man_back" );
        std::vector<int> list = VisibleTopics ( d );
        if ( g_top >= (int) list.size () ) g_top = 0;
        for ( int r = 0; r < ListRows () && g_top + r < (int) list.size (); ++r ) {
            char n [48];
            snprintf ( n, sizeof ( n ), "ri_c6_man_row %d", r );
            const RiManualTopic &t = d.topics [list [g_top + r]];
            std::string title = UT ( ( "reimagined.manual." + t.id + ".title" ).c_str (), t.title.c_str () );
            EclRegisterButton ( g_x0, bodyY + r * ROW_H, g_w, 15, (char *) title.c_str (), UT ( "reimagined.c6.manual_read", "Read this entry" ), n );
            EclRegisterButtonCallbacks ( n, textbutton_draw, TopicClick, button_click, button_highlight );
        }
        return;
    }

    const RiManualTopic *t = d.Find ( g_topic );
    if ( !t ) { g_topic.clear (); Rebuild (); return; }
    std::string title = UT ( ( "reimagined.manual." + t->id + ".title" ).c_str (), t->title.c_str () );
    EclRegisterCaptionChange ( (char *) "ri_c6_man_cat", (char *) title.c_str () );
    if ( !EclGetButton ( (char *) "ri_c6_man_back" ) ) {
        EclRegisterButton ( g_x0, g_y0 + g_h - 40, g_w - 56, 15, UT ( "reimagined.c6.manual_back", "Back to the list" ), "", (char *) "ri_c6_man_back" );
        EclRegisterButtonCallbacks ( (char *) "ri_c6_man_back", textbutton_draw, BackClick, button_click, button_highlight );
    }
    std::vector<std::string> lines, wrapped;
    for ( size_t i = 0; i < t->lines.size (); ++i ) { lines.push_back ( Localized ( *t, i ) ); lines.push_back ( "" ); }
    RiManualWrap ( lines, (size_t) ( g_w / 6.3 ), wrapped );
    if ( g_top >= (int) wrapped.size () ) g_top = 0;
    for ( int r = 0; r < g_rows && g_top + r < (int) wrapped.size (); ++r ) {
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_c6_man_row %d", r );
        EclRegisterButton ( g_x0, bodyY + r * 13, g_w, 12, (char *) wrapped [g_top + r].c_str (), "", n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, NULL, NULL, NULL );
    }
}

} // namespace


const RiManualData &RiManualGet ()
{
    if ( !g_loaded ) {
        g_loaded = true;
        RiForEachDataFile ( "data/software/", DataFileFn, NULL );
        RiForEachDataFile ( "data/hardware/", DataFileFn, NULL );
        RiForEachDataFile ( "data/manual/", DataFileFn, NULL );
    }
    return g_data;
}

bool RiManualHasTopic ( const char *id ) { return id && RiManualGet ().Find ( id ) != NULL; }

bool RiManualOpenTopic ( const char *id )
{
    bool found = RiManualHasTopic ( id );
    g_pendingTopic = found ? id : "";
    if ( found ) { g_topic = id; g_category = RiManualGet ().Find ( id )->category; g_top = 0; RiStatAdd ( "c6.manual_opened", 1 ); }
    else g_topic.clear ();
    if ( game && game->GetInterface () && game->GetInterface ()->GetLocalInterface () ) {
        if ( EclGetButton ( (char *) "ri_c6_man_title" ) ) Rebuild ();
        else game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_RI_C6_MANUAL );
    }
    return found;
}


ManualInterface::ManualInterface () {}
ManualInterface::~ManualInterface () {}

void ManualInterface::Create ()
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
    g_rows = ( g_h - 40 - 50 ) / 13;		// ReImagined: P7, room for the search box
    if ( g_rows < 4 ) g_rows = 4;
    if ( g_rows > 38 ) g_rows = 38;

    LocalInterfaceScreen::CreateHeight ( g_h );

    // List rows are taller than text rows: use fewer of them.
    EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "reimagined.c6.manual_title", "MANUAL" ), UT ( "reimagined.c6.manual_title_tip", "Close the manual" ), (char *) "ri_c6_man_title" );
    EclRegisterButtonCallback ( (char *) "ri_c6_man_title", TitleClick );
    EclRegisterButton ( g_x0, g_y0 + 20, g_w - 56, 15, "", UT ( "reimagined.c6.manual_cat_tip", "Switch between software, hardware, screens and systems" ), (char *) "ri_c6_man_cat" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_man_cat", textbutton_draw, CategoryClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 52, g_y0 + 20, 24, 15, "^", UT ( "reimagined.c6.manual_up", "Earlier" ), (char *) "ri_c6_man_up" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_man_up", textbutton_draw, ScrollClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 26, g_y0 + 20, 24, 15, "v", UT ( "reimagined.c6.manual_down", "Later" ), (char *) "ri_c6_man_down" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_man_down", textbutton_draw, ScrollClick, button_click, button_highlight );

    std::vector<std::string> cats = RiManualCategories ( RiManualGet () );
    bool ok = false;
    for ( size_t i = 0; i < cats.size (); ++i ) if ( cats [i] == g_category ) ok = true;
    if ( !ok && !cats.empty () ) g_category = cats [0];
    if ( !g_pendingTopic.empty () ) { g_topic = g_pendingTopic; g_pendingTopic.clear (); }
    else g_topic.clear ();
    g_top = 0;
    g_filter.clear ();
    // ReImagined: P7, live search over titles and text
    EclRegisterButton ( g_x0, g_y0 + g_h - 20, 40, 15, UT ( "reimagined.p7.find", "Find" ), "", (char *) "ri_p7_man_find" );
    EclRegisterButtonCallbacks ( (char *) "ri_p7_man_find", textbutton_draw, NULL, NULL, NULL );
    EclRegisterButton ( g_x0 + 44, g_y0 + g_h - 20, g_w - 44, 15, "", UT ( "reimagined.p7.search_tip", "Type to search every entry by title and text" ), (char *) "ri_p7_man_search" );
    EclRegisterButtonCallbacks ( (char *) "ri_p7_man_search", textbutton_draw, NULL, button_click, button_highlight );
    EclMakeButtonEditable ( (char *) "ri_p7_man_search" );
    Rebuild ();
}

void ManualInterface::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveRows ();
    const char *names [] = { "ri_c6_man_title", "ri_c6_man_cat", "ri_c6_man_up", "ri_c6_man_down", "ri_c6_man_back", "ri_p7_man_search", "ri_p7_man_find", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    LocalInterfaceScreen::Remove ();
}

void ManualInterface::Update ()
{
    Button *s = EclGetButton ( (char *) "ri_p7_man_search" );
    if ( !s ) return;
    std::string now = s->caption ? s->caption : "";
    if ( now == g_filter ) return;
    g_filter = now;
    g_topic.clear ();           // a search always starts from the list
    g_top = 0;
    Rebuild ();
}

bool ManualInterface::IsVisible () { return EclGetButton ( (char *) "ri_c6_man_title" ) != NULL; }

int ManualInterface::ScreenID () { return SCREEN_RI_C6_MANUAL; }

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_C6_MANUAL, ManualInterface );

static const RiHudButton kManualButton = {
    "ri_c6_manual", "Manual", "Every tool, screen and system explained",
    NULL, NULL, NULL, SCREEN_RI_C6_MANUAL, NULL, NULL, 65
};
RI_REGISTER_HUD_BUTTON ( kManualButton );
