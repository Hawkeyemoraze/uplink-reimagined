// ReImagined: Notes screen (task A5). See notepad_interface.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <string>
#include <vector>

#ifdef USE_SDL
#include <SDL.h>
#endif

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/company/mission.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/notes/notes.h"
#include "reimagined/notes/notes_ids.h"
#include "reimagined/notes/notepad_interface.h"
#include "reimagined/polish/polish.h"
#include "reimagined/stats/lifestats.h"

#define ROW_H 17

static std::string g_pageKey = RI_NOTES_GENERAL_KEY;
static int  g_top = 0;
static int  g_rows = 8;
static int  g_x0, g_y0, g_w, g_h;

struct PageRef { std::string key, title; };

// ReImagined: P7. While the search box has text, the list shows matching lines from every page.
static std::string g_filter;
struct Hit { std::string key; int index; };
static std::vector<Hit> g_hits;

static std::vector<PageRef> BuildPages ()
{
    std::vector<PageRef> pages;
    PageRef g; g.key = RI_NOTES_GENERAL_KEY; g.title = UT ( "reimagined.a5.general", "General" );
    pages.push_back ( g );
    LList<Mission *> &missions = game->GetWorld ()->GetPlayer ()->missions;
    for ( int i = 0; i < missions.Size (); ++i ) {
        if ( !missions.ValidIndex ( i ) ) continue;
        Mission *m = missions.GetData ( i );
        PageRef r;
        r.key = RiNotesMissionKey ( m->employer, m->contact, m->description );
        r.title = m->description;
        if ( r.title.size () > 36 ) r.title = r.title.substr ( 0, 36 );
        pages.push_back ( r );
    }
    for ( int i = 0; i < RiNotesPageCount (); ++i ) {          // pages of missions that are over
        const RiNotePage *p = RiNotesPageAt ( i );
        bool listed = false;
        for ( size_t k = 0; k < pages.size (); ++k ) if ( pages [k].key == p->key ) listed = true;
        if ( listed ) continue;
        PageRef r;
        r.key = p->key;
        r.title = p->title.substr ( 0, 30 ) + " " + UT ( "reimagined.a5.old", "(old)" );
        pages.push_back ( r );
    }
    return pages;
}

static std::string PageTitle ( const std::vector<PageRef> &pages, const std::string &key )
{
    for ( size_t i = 0; i < pages.size (); ++i ) if ( pages [i].key == key ) return pages [i].title;
    return UT ( "reimagined.a5.general", "General" );
}

static RiNotePage *CurrentPage ( bool create )
{
    RiNotePage *p = RiNotesFind ( g_pageKey.c_str () );
    if ( p || !create ) return p;
    std::vector<PageRef> pages = BuildPages ();
    return RiNotesGetPage ( g_pageKey.c_str (), PageTitle ( pages, g_pageKey ).c_str () );
}

static void Rebuild ();

static void SetStatus ( const char *text )
{
    if ( EclGetButton ( "ri_a5_status" ) ) EclGetButton ( "ri_a5_status" )->SetCaption ( (char *) text );
}

// Copies edited captions back into the page.
static void SyncRows ()
{
    RiNotePage *p = CurrentPage ( false );
    if ( !p ) return;
    for ( int i = 0; i < g_rows; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a5_text %d", i );
        Button *b = EclGetButton ( n );
        if ( !b ) break;
        int idx = g_top + i;
        if ( idx >= (int) p->items.size () ) break;
        std::string cap = b->caption ? b->caption : "";
        if ( cap.size () > RI_NOTES_TEXT_MAX ) cap.resize ( RI_NOTES_TEXT_MAX );
        p->items [idx].text = cap;
    }
}

static void RemoveRows ()
{
    for ( int i = 0; i < 64; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_a5_check %d", i );   EclRemoveButton ( n );
        UplinkSnprintf ( n, sizeof ( n ), "ri_a5_text %d", i );    EclRemoveButton ( n );
        UplinkSnprintf ( n, sizeof ( n ), "ri_a5_del %d", i );     EclRemoveButton ( n );
        UplinkSnprintf ( n, sizeof ( n ), "ri_p7_hit %d", i );     EclRemoveButton ( n );
    }
}

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

static void PageClick ( Button * )
{
    SyncRows ();
    std::vector<PageRef> pages = BuildPages ();
    size_t cur = 0;
    for ( size_t i = 0; i < pages.size (); ++i ) if ( pages [i].key == g_pageKey ) cur = i;
    g_pageKey = pages [ ( cur + 1 ) % pages.size () ].key;
    g_top = 0;
    Rebuild ();
}

static void ScrollClick ( Button *button )
{
    SyncRows ();
    RiNotePage *p = CurrentPage ( false );
    int total = !g_filter.empty () ? (int) g_hits.size () : p ? (int) p->items.size () : 0;     // ReImagined: P7
    int top = g_top + ( strcmp ( button->name, "ri_a5_up" ) == 0 ? -g_rows : g_rows );
    if ( top < 0 ) top = 0;
    if ( top >= total ) return;
    g_top = top;
    Rebuild ();
}

static void CheckClick ( Button *button )
{
    SyncRows ();
    RiNotePage *p = CurrentPage ( false );
    int idx = g_top + atoi ( button->name + strlen ( "ri_a5_check " ) );
    if ( !p || idx >= (int) p->items.size () ) return;
    p->items [idx].done = !p->items [idx].done;
    if ( p->items [idx].done ) RiStatAdd ( "a5.checklist_items_done", 1 );
    Rebuild ();
}

static void DelClick ( Button *button )
{
    SyncRows ();
    RiNotePage *p = CurrentPage ( false );
    int idx = g_top + atoi ( button->name + strlen ( "ri_a5_del " ) );
    if ( !p || !RiNotesRemoveItem ( p, idx ) ) return;
    if ( g_top > 0 && g_top >= (int) p->items.size () ) g_top -= g_rows;
    if ( g_top < 0 ) g_top = 0;
    Rebuild ();
}

static void AddLine ( const char *text )
{
    RiNotePage *p = CurrentPage ( true );
    if ( !p ) { SetStatus ( UT ( "reimagined.a5.full_book", "The notebook is full (100 pages)." ) ); return; }
    if ( !RiNotesAddItem ( p, text ) ) { SetStatus ( UT ( "reimagined.a5.page_full", "Nothing to add, or this page is full (40 lines)." ) ); return; }
    RiStatAdd ( "a5.lines_added", 1 );
    g_top = ( ( (int) p->items.size () - 1 ) / g_rows ) * g_rows;        // show the new line
    Rebuild ();
}

static void AddClick ( Button * )
{
    SyncRows ();
    Button *field = EclGetButton ( "ri_a5_new" );
    if ( !field ) return;
    std::string text = field->caption ? field->caption : "";
    AddLine ( text.c_str () );
    field->SetCaption ( "" );
}

static void PasteClick ( Button * )
{
    SyncRows ();
    std::string clip;
#ifdef USE_SDL
    char *t = SDL_GetClipboardText ();
    if ( t ) { clip = t; SDL_free ( t ); }
#endif
    RiNotePage *p = CurrentPage ( true );
    if ( !p ) { SetStatus ( UT ( "reimagined.a5.full_book", "The notebook is full (100 pages)." ) ); return; }
    int n = RiNotesAddPasted ( p, clip.c_str () );
    if ( n == 0 ) { SetStatus ( UT ( "reimagined.a5.paste_empty", "The clipboard has no text, or the page is full." ) ); return; }
    RiStatAdd ( "a5.lines_added", n );
    RiStatAdd ( "a5.pastes", 1 );
    g_top = ( ( (int) p->items.size () - 1 ) / g_rows ) * g_rows;
    Rebuild ();
    char msg [96];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a5.pasted", "Pasted {1} line(s)." ), UtArg ( n ) );
    SetStatus ( msg );
}

static void IpClick ( Button * )
{
    SyncRows ();
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( !player->IsConnected () ) { SetStatus ( UT ( "reimagined.a5.not_connected", "Connect to a server first." ) ); return; }
    VLocation *vl = player->GetRemoteHost ();
    std::string text = vl->ip;
    Computer *c = game->GetWorld ()->GetComputer ( vl->computer );
    if ( c ) text = std::string ( c->name ) + "  " + vl->ip;
    AddLine ( text.c_str () );
}

static void ClearClick ( Button * )
{
    SyncRows ();
    RiNotePage *p = CurrentPage ( false );
    int n = RiNotesClearDone ( p );
    g_top = 0;
    Rebuild ();
    char msg [96];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.a5.cleared", "Removed {1} ticked line(s)." ), UtArg ( n ) );
    SetStatus ( msg );
}

static void HitClick ( Button *button )
{
    int row = atoi ( button->name + strlen ( "ri_p7_hit " ) );
    int at = g_top + row;
    if ( at < 0 || at >= (int) g_hits.size () ) return;
    g_pageKey = g_hits [at].key;
    g_top = ( g_hits [at].index / g_rows ) * g_rows;
    g_filter.clear ();
    if ( EclGetButton ( "ri_p7_notes_search" ) ) EclRegisterCaptionChange ( "ri_p7_notes_search", "" );
    Rebuild ();
}

// Matching lines of every page (title + line text).
static void ShowSearch ( const std::vector<PageRef> &pages )
{
    g_hits.clear ();
    std::vector<std::string> shown;
    std::vector<RiNotePage> book;
    for ( int pi = 0; pi < RiNotesPageCount (); ++pi ) { book.push_back ( *RiNotesPageAt ( pi ) ); book.back ().title = PageTitle ( pages, book.back ().key ); }
    std::vector<RiNoteHit> found = RiNotesSearch ( book, g_filter );
    for ( size_t f = 0; f < found.size (); ++f ) {
        const RiNotePage &page = book [found [f].page];
        Hit h; h.key = page.key; h.index = found [f].item;
        g_hits.push_back ( h );
        std::string line = page.title.substr ( 0, 14 ) + ": " + page.items [found [f].item].text;
        if ( line.size () > 70 ) line.resize ( 70 );
        shown.push_back ( line );
    }
    if ( g_top >= (int) g_hits.size () ) g_top = 0;
    for ( int i = 0; i < g_rows && g_top + i < (int) g_hits.size (); ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_p7_hit %d", i );
        EclRegisterButton ( g_x0, g_y0 + 44 + i * ROW_H, g_w, 15, (char *) shown [g_top + i].c_str (), UT ( "reimagined.p7.hit_tip", "Open this line's page" ), n );
        EclRegisterButtonCallbacks ( n, textbutton_draw, HitClick, button_click, button_highlight );
    }
    char st [96];
    UtFormat ( st, sizeof ( st ), UT ( "reimagined.p7.hits", "{1} matching line(s)" ), UtArg ( (int) g_hits.size () ) );
    SetStatus ( st );
}

static void Rebuild ()
{
    if ( !EclGetButton ( "ri_a5_title" ) ) return;
    RemoveRows ();
    RiNotePage *p = CurrentPage ( false );

    std::vector<PageRef> pages = BuildPages ();
    if ( !g_filter.empty () ) { ShowSearch ( pages ); return; }
    char cap [128];
    UtFormat ( cap, sizeof ( cap ), UT ( "reimagined.a5.page", "Page: {1}  (click for next)" ), PageTitle ( pages, g_pageKey ).c_str () );
    EclGetButton ( "ri_a5_page" )->SetCaption ( cap );

    for ( int i = 0; i < g_rows; ++i ) {
        int idx = g_top + i;
        if ( !p || idx >= (int) p->items.size () ) break;
        const RiNoteItem &it = p->items [idx];
        char c [32], t [32], d [32];
        UplinkSnprintf ( c, sizeof ( c ), "ri_a5_check %d", i );
        UplinkSnprintf ( t, sizeof ( t ), "ri_a5_text %d", i );
        UplinkSnprintf ( d, sizeof ( d ), "ri_a5_del %d", i );
        int y = g_y0 + 44 + i * ROW_H;
        EclRegisterButton ( g_x0, y, 24, 15, it.done ? "[x]" : "[ ]", UT ( "reimagined.a5.tick_tip", "Tick or untick this line" ), c );
        EclRegisterButtonCallbacks ( c, textbutton_draw, CheckClick, button_click, button_highlight );
        EclRegisterButton ( g_x0 + 28, y, g_w - 28 - 22, 15, (char *) it.text.c_str (), UT ( "reimagined.a5.edit_tip", "Click and type to edit" ), t );
        EclRegisterButtonCallbacks ( t, textbutton_draw, NULL, button_click, button_highlight );
        EclMakeButtonEditable ( t );
        EclRegisterButton ( g_x0 + g_w - 18, y, 18, 15, "x", UT ( "reimagined.a5.del_tip", "Remove this line" ), d );
        EclRegisterButtonCallbacks ( d, textbutton_draw, DelClick, button_click, button_highlight );
    }
    if ( !p || p->items.empty () )
        SetStatus ( UT ( "reimagined.a5.empty", "Empty page. Type below and press Add, or Paste." ) );
    else {
        char st [96];
        UtFormat ( st, sizeof ( st ), UT ( "reimagined.a5.counts", "{1} of {2} lines open" ), UtArg ( RiNotesOpenCount ( p ) ), UtArg ( (int) p->items.size () ) );
        SetStatus ( st );
    }
}

NotepadInterface::NotepadInterface () {}
NotepadInterface::~NotepadInterface () {}

void NotepadInterface::Create ()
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
    g_rows = ( g_h - 44 - 98 ) / ROW_H;		// ReImagined: P7, room for the search box
    if ( g_rows < 3 ) g_rows = 3;
    if ( g_rows > 40 ) g_rows = 40;

    LocalInterfaceScreen::CreateHeight ( g_h );

    // open on the mission last looked at, if it is still running
    const std::string &focus = RiNotesGetFocus ();
    if ( !focus.empty () ) {
        std::vector<PageRef> pages = BuildPages ();
        for ( size_t i = 0; i < pages.size (); ++i ) if ( pages [i].key == focus ) g_pageKey = focus;
        RiNotesSetFocus ( "" );
    }
    {
        std::vector<PageRef> pages = BuildPages ();
        bool ok = false;
        for ( size_t i = 0; i < pages.size (); ++i ) if ( pages [i].key == g_pageKey ) ok = true;
        if ( !ok ) g_pageKey = RI_NOTES_GENERAL_KEY;
    }
    g_top = 0;

    EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "reimagined.a5.title", "NOTES" ), UT ( "reimagined.a5.title_tip", "Close the notes" ), "ri_a5_title" );
    EclRegisterButtonCallback ( "ri_a5_title", TitleClick );

    EclRegisterButton ( g_x0, g_y0 + 20, g_w - 56, 15, "", UT ( "reimagined.a5.page_tip", "Switch between the general page and your missions" ), "ri_a5_page" );
    EclRegisterButtonCallbacks ( "ri_a5_page", textbutton_draw, PageClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 52, g_y0 + 20, 24, 15, "^", UT ( "reimagined.a5.up", "Earlier lines" ), "ri_a5_up" );
    EclRegisterButtonCallbacks ( "ri_a5_up", textbutton_draw, ScrollClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 26, g_y0 + 20, 24, 15, "v", UT ( "reimagined.a5.down", "Later lines" ), "ri_a5_down" );
    EclRegisterButtonCallbacks ( "ri_a5_down", textbutton_draw, ScrollClick, button_click, button_highlight );

    int by = g_y0 + g_h - 94;
    EclRegisterButton ( g_x0, by, g_w - 54, 15, "", UT ( "reimagined.a5.new_tip", "Type a new line here" ), "ri_a5_new" );
    EclRegisterButtonCallbacks ( "ri_a5_new", textbutton_draw, NULL, button_click, button_highlight );
    EclMakeButtonEditable ( "ri_a5_new" );
    EclRegisterButton ( g_x0 + g_w - 50, by, 50, 15, UT ( "reimagined.a5.add", "Add" ), UT ( "reimagined.a5.add_tip", "Add the line to this page" ), "ri_a5_add" );
    EclRegisterButtonCallbacks ( "ri_a5_add", textbutton_draw, AddClick, button_click, button_highlight );

    int bw = ( g_w - 6 ) / 3;
    EclRegisterButton ( g_x0, by + 20, bw, 15, UT ( "reimagined.a5.paste", "Paste" ), UT ( "reimagined.a5.paste_tip", "Add the clipboard text, one line per line" ), "ri_a5_paste" );
    EclRegisterButtonCallbacks ( "ri_a5_paste", textbutton_draw, PasteClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + bw + 3, by + 20, bw, 15, UT ( "reimagined.a5.addip", "+ Server" ), UT ( "reimagined.a5.addip_tip", "Add the name and address of the server you are connected to" ), "ri_a5_ip" );
    EclRegisterButtonCallbacks ( "ri_a5_ip", textbutton_draw, IpClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + 2 * ( bw + 3 ), by + 20, bw, 15, UT ( "reimagined.a5.cleardone", "Clear ticked" ), UT ( "reimagined.a5.cleardone_tip", "Remove the ticked lines from this page" ), "ri_a5_clear" );
    EclRegisterButtonCallbacks ( "ri_a5_clear", textbutton_draw, ClearClick, button_click, button_highlight );

    EclRegisterButton ( g_x0, by + 42, g_w, 15, "", "", "ri_a5_status" );
    EclRegisterButtonCallbacks ( "ri_a5_status", textbutton_draw, NULL, NULL, NULL );

    g_filter.clear ();
    EclRegisterButton ( g_x0, by + 62, 40, 15, UT ( "reimagined.p7.find", "Find" ), "", "ri_p7_notes_find" );
    EclRegisterButtonCallbacks ( "ri_p7_notes_find", textbutton_draw, NULL, NULL, NULL );
    EclRegisterButton ( g_x0 + 44, by + 62, g_w - 44, 15, "", UT ( "reimagined.p7.search_notes_tip", "Type to search the lines of every page" ), "ri_p7_notes_search" );
    EclRegisterButtonCallbacks ( "ri_p7_notes_search", textbutton_draw, NULL, button_click, button_highlight );
    EclMakeButtonEditable ( "ri_p7_notes_search" );

    Rebuild ();
}

void NotepadInterface::Remove ()
{
    if ( !IsVisible () ) return;
    SyncRows ();
    // drop lines the player blanked out
    for ( int i = 0; i < RiNotesPageCount (); ++i ) {
        RiNotePage *p = RiNotesPageAt ( i );
        for ( int k = (int) p->items.size () - 1; k >= 0; --k )
            if ( p->items [k].text.find_first_not_of ( ' ' ) == std::string::npos ) RiNotesRemoveItem ( p, k );
    }
    RemoveRows ();
    const char *names [] = { "ri_a5_title", "ri_a5_page", "ri_a5_up", "ri_a5_down", "ri_a5_new", "ri_a5_add",
                             "ri_a5_paste", "ri_a5_ip", "ri_a5_clear", "ri_a5_status", "ri_p7_notes_search", "ri_p7_notes_find", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    LocalInterfaceScreen::Remove ();
}

void NotepadInterface::Update ()
{
    SyncRows ();
    Button *s = EclGetButton ( "ri_p7_notes_search" );             // ReImagined: P7
    if ( s && g_filter != ( s->caption ? s->caption : "" ) ) {
        g_filter = s->caption ? s->caption : "";
        g_top = 0;
        Rebuild ();
    }
}

bool NotepadInterface::IsVisible ()
{
    return EclGetButton ( "ri_a5_title" ) != NULL;
}

int NotepadInterface::ScreenID ()
{
    return SCREEN_RI_NOTEPAD;
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_NOTEPAD, NotepadInterface );

static const RiHudButton kNotesButton = {
    "ri_a5_notes", "Notes", "Your notes and checklists",
    NULL, NULL, NULL, SCREEN_RI_NOTEPAD, NULL, NULL, 30
};
RI_REGISTER_HUD_BUTTON ( kNotesButton );
