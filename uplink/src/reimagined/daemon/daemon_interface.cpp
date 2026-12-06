// ReImagined: Script Daemon chat panel (C3-AI). See daemon_interface.h.

#include "stdafx.h"

#include <stdlib.h>
#include <string.h>

#include <GL/gl.h>
#include <GL/glu.h>

#include <string>
#include <vector>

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

#include "reimagined/core/hooks.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"

#include "reimagined/daemon/daemon_api.h"
#include "reimagined/daemon/daemon_core.h"
#include "reimagined/daemon/daemon_game.h"
#include "reimagined/daemon/daemon_ids.h"
#include "reimagined/daemon/daemon_interface.h"
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette

#define ROW_H       14
#define MAX_ROWS    60
#define PROMPT      "ri_c3ai_prompt"

struct Row { std::string text; int who; };

static int  g_x0, g_y0, g_w, g_h;
static int  g_rows = 10;
static int  g_scroll = 0;                   // rows scrolled up from the newest
static unsigned g_shownRevision = 0;
static bool g_dirty = true;
static std::vector<Row> g_wrapped;
static int  g_rowWho [MAX_ROWS];

static int TextWidth ( const std::string &s ) { return GciTextWidth ( (char *) s.c_str () ); }

// Greedy word wrap to the panel width; continuation rows are indented.
static void WrapLine ( const std::string &text, int who, int width, std::vector<Row> &out )
{
    const std::string indent = "  ";
    std::string cur;
    size_t i = text.find_first_not_of ( ' ' );
    if ( i == std::string::npos ) return;
    const std::string lead = text.substr ( 0, i );      // a continuation line of the daemon starts indented
    bool first = true;
    while ( i <= text.size () ) {
        size_t sp = text.find ( ' ', i );
        if ( sp == std::string::npos ) sp = text.size ();
        std::string word = text.substr ( i, sp - i );
        i = sp + 1;
        std::string trial = cur.empty () ? ( first ? lead + word : lead + indent + word ) : cur + " " + word;
        if ( TextWidth ( trial ) <= width || cur.empty () ) {
            cur = trial;
            // a single word wider than the panel: break it by characters
            while ( TextWidth ( cur ) > width ) {
                size_t pre = cur.find_first_not_of ( ' ' );
                if ( pre == std::string::npos || cur.size () <= pre + 1 ) break;
                size_t cut = cur.size () - 1;
                while ( cut > pre + 1 && TextWidth ( cur.substr ( 0, cut ) ) > width ) --cut;
                while ( cut > pre + 1 && ( (unsigned char) cur [cut] & 0xC0 ) == 0x80 ) --cut;  // not inside a UTF-8 character
                Row r; r.text = cur.substr ( 0, cut ); r.who = who;
                out.push_back ( r );
                cur = lead + indent + cur.substr ( cut );           // always at least one character shorter
                first = false;
            }
        }
        else {
            Row r; r.text = cur; r.who = who;
            out.push_back ( r );
            first = false;
            cur = lead + indent + word;
        }
    }
    if ( cur.find_first_not_of ( ' ' ) != std::string::npos ) { Row r; r.text = cur; r.who = who; out.push_back ( r ); }
}

static void Rewrap ()
{
    Daemon &d = RiDaemon ();
    g_wrapped.clear ();
    for ( int i = 0; i < d.LineCount (); ++i ) {
        const DaemonLine &line = d.Line ( i );
        // the daemon's name leads only the first line of a run of its lines
        bool cont = ( line.who == DAEMON_WHO_DAEMON && i > 0 && d.Line ( i - 1 ).who == DAEMON_WHO_DAEMON );
        std::string text = ( line.who == DAEMON_WHO_PLAYER ) ? "> " + line.text : cont ? "  " + line.text : d.Name () + "> " + line.text;
        WrapLine ( text, line.who, g_w - 6, g_wrapped );
    }
}

static void Refresh ()
{
    if ( !EclGetButton ( "ri_c3ai_title" ) ) return;
    Rewrap ();
    int total = (int) g_wrapped.size ();
    int maxScroll = total > g_rows ? total - g_rows : 0;
    if ( g_scroll > maxScroll ) g_scroll = maxScroll;
    if ( g_scroll < 0 ) g_scroll = 0;
    int first = total - g_rows - g_scroll;              // row index shown on the top line (may be negative)
    for ( int i = 0; i < g_rows; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_c3ai_row %d", i );
        Button *b = EclGetButton ( n );
        if ( !b ) continue;
        int idx = first + i;
        bool valid = idx >= 0 && idx < total;
        g_rowWho [i] = valid ? g_wrapped [idx].who : DAEMON_WHO_DAEMON;
        const char *want = valid ? g_wrapped [idx].text.c_str () : "";
        if ( !b->caption || strcmp ( b->caption, want ) != 0 ) b->SetCaption ( (char *) want );
        EclDirtyButton ( n );
    }
    char cap [96];
    if ( g_scroll > 0 )
        UtFormat ( cap, sizeof ( cap ), UT ( "reimagined.c3ai.panel.scrolled", "({1} newer line(s) below)" ), UtArg ( g_scroll ) );
    else
        UplinkStrncpy ( cap, UT ( "reimagined.c3ai.panel.hint", "type an order, press Return. try: help" ), sizeof ( cap ) );
    if ( EclGetButton ( "ri_c3ai_status" ) ) EclGetButton ( "ri_c3ai_status" )->SetCaption ( cap );
    g_shownRevision = RiDaemon ().Revision ();
    g_dirty = false;
}

static void RowDraw ( Button *button, bool, bool )
{
    int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    glScissor ( button->x, screenheight - ( button->y + button->height ), button->width, button->height );
    glEnable ( GL_SCISSOR_TEST );
    clear_draw ( button->x, button->y, button->width, button->height );
    int row = atoi ( button->name + strlen ( "ri_c3ai_row " ) );
    if ( row >= 0 && row < MAX_ROWS && g_rowWho [row] == DAEMON_WHO_PLAYER ) RiPalColour ( RI_PAL_DIM, 1.0f, 0.55f, 0.6f, 0.75f );
    else SetColour ( "DefaultText" );
    if ( button->caption && button->caption [0] ) GciDrawText ( button->x + 3, button->y + 10, button->caption );
    glDisable ( GL_SCISSOR_TEST );
}

static void SubmitPrompt ()
{
    Button *field = EclGetButton ( PROMPT );
    if ( !field ) return;
    std::string text = field->caption ? field->caption : "";
    for ( size_t i = 0; i < text.size (); ++i ) if ( text [i] == '\n' || text [i] == '\r' ) text [i] = ' ';
    field->SetCaption ( "" );
    g_scroll = 0;
    RiDaemonSubmit ( text );
    g_dirty = true;
}

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }
static void SendClick ( Button * )  { SubmitPrompt (); EclHighlightButton ( PROMPT ); }

static void ScrollClick ( Button *button )
{
    int step = g_rows > 2 ? g_rows - 1 : 1;
    g_scroll += ( strcmp ( button->name, "ri_c3ai_up" ) == 0 ) ? step : -step;
    g_dirty = true;
}

// Return with the mouse over the prompt sends the order (before the remote screen sees the key).
static bool Daemon_ReturnKey ()
{
    char *name = EclGetHighlightedButton ();
    if ( !name || strcmp ( name, PROMPT ) != 0 || !EclGetButton ( PROMPT ) ) return false;
    SubmitPrompt ();
    return true;
}

RI_REGISTER_RETURN_KEY ( Daemon_ReturnKey );

DaemonInterface::DaemonInterface () {}
DaemonInterface::~DaemonInterface () {}

static void Btn ( int x, int y, int w, const char *cap, const char *tip, const char *name, void (*click) ( Button * ) )
{
    EclRegisterButton ( x, y, w, 15, (char *) cap, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, click, click ? button_click : NULL, click ? button_highlight : NULL );
}

void DaemonInterface::Create ()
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
    g_rows = ( g_h - 20 - 62 ) / ROW_H;
    if ( g_rows < 3 ) g_rows = 3;
    if ( g_rows > MAX_ROWS ) g_rows = MAX_ROWS;
    g_scroll = 0;

    LocalInterfaceScreen::CreateHeight ( g_h );

    char title [64];
    UtFormat ( title, sizeof ( title ), UT ( "reimagined.c3ai.panel.title", "SCRIPT DAEMON V{1}.0" ), UtArg ( RiDaemonTier () ) );
    EclRegisterButton ( g_x0, g_y0, g_w, 15, title, UT ( "reimagined.c3ai.panel.title_tip", "Close the daemon's console" ), "ri_c3ai_title" );
    EclRegisterButtonCallback ( "ri_c3ai_title", TitleClick );

    for ( int i = 0; i < g_rows; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_c3ai_row %d", i );
        EclRegisterButton ( g_x0, g_y0 + 20 + i * ROW_H, g_w, ROW_H, "", "", n );
        EclRegisterButtonCallbacks ( n, RowDraw, NULL, NULL, NULL );
        g_rowWho [i] = DAEMON_WHO_DAEMON;
    }

    int by = g_y0 + g_h - 58;
    Btn ( g_x0, by, 12, ">", "", "ri_c3ai_mark", NULL );
    EclRegisterButton ( g_x0 + 14, by, g_w - 14, 15, "", UT ( "reimagined.c3ai.panel.prompt_tip", "Type an order here and press Return" ), PROMPT );
    EclRegisterButtonCallbacks ( PROMPT, textbutton_draw, NULL, button_click, button_highlight );
    EclMakeButtonEditable ( PROMPT );

    int bw = ( g_w - 6 ) / 3;
    Btn ( g_x0, by + 20, bw, UT ( "reimagined.c3ai.panel.send", "Send" ), UT ( "reimagined.c3ai.panel.send_tip", "Give the order" ), "ri_c3ai_send", SendClick );
    Btn ( g_x0 + bw + 3, by + 20, bw, UT ( "reimagined.c3ai.panel.up", "Earlier" ), UT ( "reimagined.c3ai.panel.up_tip", "Scroll back" ), "ri_c3ai_up", ScrollClick );
    Btn ( g_x0 + 2 * ( bw + 3 ), by + 20, bw, UT ( "reimagined.c3ai.panel.down", "Later" ), UT ( "reimagined.c3ai.panel.down_tip", "Scroll forward" ), "ri_c3ai_down", ScrollClick );
    Btn ( g_x0, by + 40, g_w, "", "", "ri_c3ai_status", NULL );

    RiDaemonPanelShown ( true );
    Refresh ();
    EclHighlightButton ( PROMPT );          // typing works at once; focus follows the mouse afterwards
}

void DaemonInterface::Remove ()
{
    if ( !IsVisible () ) return;
    for ( int i = 0; i < MAX_ROWS; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_c3ai_row %d", i );
        EclRemoveButton ( n );
    }
    const char *names [] = { "ri_c3ai_title", "ri_c3ai_mark", PROMPT, "ri_c3ai_send", "ri_c3ai_up", "ri_c3ai_down", "ri_c3ai_status", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    RiDaemonPanelShown ( false );
    LocalInterfaceScreen::Remove ();
}

void DaemonInterface::Update ()
{
    if ( !IsVisible () ) return;
    if ( RiDaemonTier () == 0 ) {           // uninstalled while open
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
        return;
    }
    // Return inside a text field appends a newline when no hook took it (mouse moved off and back)
    Button *field = EclGetButton ( PROMPT );
    if ( field && field->caption && strchr ( field->caption, '\n' ) ) SubmitPrompt ();
    if ( g_dirty || RiDaemon ().Revision () != g_shownRevision ) {
        if ( RiDaemon ().Revision () != g_shownRevision ) g_scroll = 0;     // new lines: jump to the newest
        Refresh ();
    }
}

bool DaemonInterface::IsVisible ()
{
    return EclGetButton ( "ri_c3ai_title" ) != NULL;
}

int DaemonInterface::ScreenID ()
{
    return SCREEN_RI_DAEMON;
}

static LocalInterfaceScreen *CreateDaemonScreen ( int )
{
    if ( RiDaemonTier () == 0 ) return NULL;
    return new DaemonInterface ();
}

RI_REGISTER_LOCAL_SCREEN_FN ( SCREEN_RI_DAEMON, CreateDaemonScreen );
