// ReImagined: hackable FCC investigation database and its remote screen.

#include "stdafx.h"
#include <GL/gl.h>
#include <GL/glu.h>
#include <algorithm>
#include <ctype.h>
#include <string>
#include <vector>
#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "app/serialise.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/remoteinterfacescreen.h"
#include "world/world.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/world/worlddata.h"
#include "reimagined/ui/windowdrag.h"
#include "options/options.h"
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define FCC_ROWS 16
#define FCC_ROW_H 17

static int g_selected = 0;
static int g_visible [FCC_ROWS];
static int g_rows = FCC_ROWS;               // rows on show: fewer when the screen is too short to keep Exit above the dock
static std::string g_lastSearch;

static std::string Lower ( const char *s )
{
    std::string r = s ? s : "";
    std::transform ( r.begin (), r.end (), r.begin (), [] ( unsigned char c ) { return (char) tolower ( c ); } );
    return r;
}

void RiTradeEnsureFccServer ()
{
    if ( !game || !game->GetWorld () ) return;
    Computer *comp = RiWorldEnsureServer ( "fcc-investigations" );
    if ( !comp ) return;
    ComputerScreen *screen = comp->GetComputerScreen ( 5 );
    if ( screen && screen->GetOBJECTID () == OID_GENERICSCREEN ) {
        GenericScreen *gs = (GenericScreen *) screen;
        gs->SetScreenType ( SCREEN_RI_FCC_DATABASE );
        gs->SetMainTitle ( UT ( "trade.fcc.title", "Financial Conduct Commission" ) );
        gs->SetSubTitle ( UT ( "trade.fcc.subtitle", "Investigation database" ) );
        gs->SetNextPage ( 4 );
    }
}

class FccDatabaseInterface : public RemoteInterfaceScreen
{
public:
    void Create ( ComputerScreen *newcs )
    {
        cs = newcs;
        if ( IsVisible () ) return;
        {
            int sh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
            int fixed = 514 - 50 - FCC_ROWS * FCC_ROW_H;            // title to status line, without the rows
            int fit = ( sh - WindowLayoutReservedTop () - WindowLayoutReservedBottom () - fixed - 4 ) / FCC_ROW_H;
            g_rows = fit < 4 ? 4 : fit > FCC_ROWS ? FCC_ROWS : fit;
            for ( int i = 0; i < FCC_ROWS; ++i ) g_visible [i] = 0;
        }
        EclRegisterButton ( 70, 50, 500, 25, cs->maintitle, "", "ri_b5_fcc_title" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_title", DrawMainTitle, NULL, NULL, NULL );
        EclRegisterButton ( 70, 78, 500, 20, cs->subtitle, "", "ri_b5_fcc_subtitle" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_subtitle", DrawSubTitle, NULL, NULL, NULL );
        EclRegisterButton ( 30, 108, 400, 16, "", UT ( "trade.fcc.search_tip", "Type a subject or company name. Search is case insensitive." ), "ri_b5_fcc_search" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_search", textbutton_draw, NULL, NULL, button_highlight );
        EclMakeButtonEditable ( "ri_b5_fcc_search" );
        EclRegisterButton ( 440, 108, 90, 16, UT ( "trade.fcc.search", "Search" ), UT ( "trade.fcc.search_tip", "Type a subject or company name. Search is case insensitive." ), "ri_b5_fcc_do_search" );
        EclRegisterButtonCallback ( "ri_b5_fcc_do_search", SearchClick );
        EclRegisterButton ( 30, 130, 500, 16, UT ( "trade.fcc.header", "SUBJECT / COMPANY                 PROFIT    STAGE       REVIEW DAY" ), "", "ri_b5_fcc_header" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_header", textbutton_draw, NULL, NULL, NULL );
        for ( int i = 0; i < g_rows; ++i ) {
            char name [40]; snprintf ( name, sizeof ( name ), "ri_b5_fcc_row %d", i );
            EclRegisterButton ( 30, 150 + i * FCC_ROW_H, 500, 16, "", UT ( "trade.fcc.row_tip", "Select this investigation file" ), name );
            EclRegisterButtonCallbacks ( name, RowDraw, RowClick, button_click, button_highlight );
        }
        int y = 150 + g_rows * FCC_ROW_H + 8;
        EclRegisterButton ( 30, y, 500, 18, "", "", "ri_b5_fcc_detail" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_detail", textbutton_draw, NULL, NULL, NULL );
        struct Action { const char *name, *key, *caption, *tip; };
        static const Action actions [] = {
            { "ri_b5_fcc_delay", "trade.fcc.delay", "Delay review", "Push the review back; repeated delays have diminishing effect" },
            { "ri_b5_fcc_profit", "trade.fcc.profit", "Reduce profit", "Halve the profit on file; partial edits attract less attention than deletion" },
            { "ri_b5_fcc_taint", "trade.fcc.taint", "Reduce evidence", "Reduce the evidence mark by half" },
            { "ri_b5_fcc_delete", "trade.fcc.delete", "Delete file", "No finding can occur, but the missing file may be audited" },
            { "ri_b5_fcc_inflate", "trade.fcc.inflate", "Inflate / fabricate", "Inflate an NPC case, or fabricate a new one if none is selected" }
        };
        for ( int i = 0; i < 5; ++i ) {
            EclRegisterButton ( 30 + i * 103, y + 26, 98, 18, UT ( actions [i].key, actions [i].caption ), UT ( ( actions [i].key + std::string ( "_tip" ) ).c_str (), actions [i].tip ), (char *) actions [i].name );
            EclRegisterButtonCallback ( (char *) actions [i].name, ActionClick );
        }
        EclRegisterButton ( 30, y + 52, 410, 32, "", "", "ri_b5_fcc_status" );
        EclRegisterButtonCallbacks ( "ri_b5_fcc_status", textbutton_draw, NULL, NULL, NULL );
        EclRegisterButton ( 450, y + 52, 80, 18, UT ( "trade.fcc.exit", "Exit" ), UT ( "trade.fcc.exit_tip", "Return to the FCC menu" ), "ri_b5_fcc_exit" );
        EclRegisterButtonCallback ( "ri_b5_fcc_exit", ExitClick );
        g_lastSearch.clear (); Refresh ();
    }

    void Remove ()
    {
        if ( !IsVisible () ) return;
        const char *fixed [] = { "ri_b5_fcc_title", "ri_b5_fcc_subtitle", "ri_b5_fcc_search", "ri_b5_fcc_do_search", "ri_b5_fcc_header",
            "ri_b5_fcc_detail", "ri_b5_fcc_delay", "ri_b5_fcc_profit", "ri_b5_fcc_taint", "ri_b5_fcc_delete", "ri_b5_fcc_inflate",
            "ri_b5_fcc_status", "ri_b5_fcc_exit", NULL };
        for ( int i = 0; fixed [i]; ++i ) EclRemoveButton ( (char *) fixed [i] );
        for ( int i = 0; i < FCC_ROWS; ++i ) { char n [40]; snprintf ( n, sizeof ( n ), "ri_b5_fcc_row %d", i ); if ( EclGetButton ( n ) ) EclRemoveButton ( n ); }
    }

    bool IsVisible () { return EclGetButton ( "ri_b5_fcc_exit" ) != NULL; }
    int ScreenID () { return SCREEN_RI_FCC_DATABASE; }
    bool EscapeKeyPressed () { ExitClick ( NULL ); return true; }
    void Update ()
    {
        Button *b = EclGetButton ( "ri_b5_fcc_search" );
        std::string now = b && b->caption ? b->caption : "";
        if ( now != g_lastSearch ) Refresh ();
    }

    static const char *Stage ( int stage )
    {
        switch ( stage ) {
            case RI_REG_REVIEW: return UT ( "trade.fcc.stage.review", "REVIEW" );
            case RI_REG_NO_FINDING: return UT ( "trade.fcc.stage.clear", "NO FINDING" );
            case RI_REG_FINDING: return UT ( "trade.fcc.stage.finding", "FINDING" );
            case RI_REG_DELETED: return UT ( "trade.fcc.stage.deleted", "DELETED" );
        }
        return "";
    }

    static const char *TradeKind ( int kind )
    {
        switch ( kind ) {
            case RI_TRADE_SHARE: return UT ( "trade.fcc.kind.share", "share" );
            case RI_TRADE_CALL: return UT ( "trade.fcc.kind.call", "call" );
            case RI_TRADE_PUT: return UT ( "trade.fcc.kind.put", "put" );
            case RI_TRADE_SHORT: return UT ( "trade.fcc.kind.short", "short" );
        }
        return "";
    }

    static void Refresh ()
    {
        Button *searchButton = EclGetButton ( "ri_b5_fcc_search" );
        g_lastSearch = searchButton && searchButton->caption ? searchButton->caption : "";
        std::string needle = Lower ( g_lastSearch.c_str () );
        RiTrading &t = RiTradingGet ();
        int row = 0;
        for ( int i = 0; i < t.NumDatabaseCases () && row < g_rows; ++i ) {
            const RiRegCase *c = t.GetDatabaseCase ( i );
            if ( !needle.empty () && Lower ( c->subject.c_str () ).find ( needle ) == std::string::npos && Lower ( c->company.c_str () ).find ( needle ) == std::string::npos ) continue;
            char caption [220], name [40];
            snprintf ( caption, sizeof ( caption ), "%-24.24s %-22.22s %8d  %-11.11s %6d", c->subject.c_str (), c->company.c_str (), c->profit, Stage ( c->stage ), (int) ( c->reviewHour / 24 ) );
            snprintf ( name, sizeof ( name ), "ri_b5_fcc_row %d", row );
            g_visible [row] = c->id;
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, caption, 0 );
            ++row;
        }
        for ( ; row < g_rows; ++row ) {
            char name [40]; snprintf ( name, sizeof ( name ), "ri_b5_fcc_row %d", row ); g_visible [row] = 0;
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, "", 0 );
        }
        const RiRegCase *selected = t.FindDatabaseCase ( g_selected );
        char detail [256];
        if ( selected ) {
            const char *evidence = selected->taint > 0.7 ? UT ( "trade.fcc.evidence.strong", "STRONG" ) :
                ( selected->taint > 0.25 ? UT ( "trade.fcc.evidence.possible", "POSSIBLE" ) : UT ( "trade.fcc.evidence.weak", "WEAK" ) );
            snprintf ( detail, sizeof ( detail ), UT ( "trade.fcc.detail", "Case %d: %s trades; evidence %s; %d prior tamper(s)%s" ), selected->id,
                       TradeKind ( selected->kind ), evidence, selected->tampers, selected->fabricated ? UT ( "trade.fcc.fabricated", ", FABRICATED" ) : "" );
        }
        else snprintf ( detail, sizeof ( detail ), "%s", UT ( "trade.fcc.select", "Select a file. Search PLAYER to find your own." ) );
        if ( EclGetButton ( "ri_b5_fcc_detail" ) ) EclRegisterCaptionChange ( "ri_b5_fcc_detail", detail, 0 );
    }

    static int Index ( Button *b ) { const char *s = b ? strrchr ( b->name, ' ' ) : NULL; return s ? atoi ( s + 1 ) : -1; }
    static void SearchClick ( Button * ) { Refresh (); }
    static void RowClick ( Button *b ) { int i = Index ( b ); if ( i >= 0 && i < FCC_ROWS && g_visible [i] ) g_selected = g_visible [i]; Refresh (); }
    static void Status ( const std::string &s ) { if ( EclGetButton ( "ri_b5_fcc_status" ) ) EclRegisterCaptionChange ( "ri_b5_fcc_status", (char *) s.c_str (), 0 ); }

    static void ActionClick ( Button *b )
    {
        int action = RI_TAMPER_DELAY;
        if ( strcmp ( b->name, "ri_b5_fcc_profit" ) == 0 ) action = RI_TAMPER_PROFIT;
        else if ( strcmp ( b->name, "ri_b5_fcc_taint" ) == 0 ) action = RI_TAMPER_TAINT;
        else if ( strcmp ( b->name, "ri_b5_fcc_delete" ) == 0 ) action = RI_TAMPER_DELETE;
        else if ( strcmp ( b->name, "ri_b5_fcc_inflate" ) == 0 ) action = RI_TAMPER_INFLATE;
        int result = RI_TRADE_BAD_ORDER;
        const RiRegCase *c = RiTradingGet ().FindDatabaseCase ( g_selected );
        if ( action == RI_TAMPER_INFLATE ) {
            if ( c ) result = c->npc ? RiTradeTamper ( g_selected, action, 10000 ) : RI_TRADE_BAD_ORDER;
            else {
                // With no file selected, fabricate against the first company in
                // the current search (or the first listed company for a blank search).
                const RiMktCompany *target = NULL;
                std::string needle = Lower ( g_lastSearch.c_str () );
                for ( int i = 0; i < RiMarketGet ().NumCompanies () && !target; ++i ) {
                    const RiMktCompany *candidate = RiMarketGet ().GetCompany ( i );
                    if ( candidate->IsTrading () && ( needle.empty () || Lower ( candidate->name.c_str () ).find ( needle ) != std::string::npos ) ) target = candidate;
                }
                result = target ? RiTradeFabricate ( UT ( "trade.fcc.default_subject", "Rival hacker" ), target->name.c_str (), 12000 ) : RI_TRADE_NOT_FOUND;
            }
        }
        else result = RiTradeTamper ( g_selected, action, 0 );
        Status ( result == RI_TRADE_OK ? UT ( "trade.fcc.done", "Change written. The audit trail has been updated." ) : RiTradeResultText ( result ) );
        Refresh ();
    }

    static void ExitClick ( Button * )
    {
        GenericScreen *gs = (GenericScreen *) game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
        if ( gs ) game->GetInterface ()->GetRemoteInterface ()->RunScreen ( gs->nextpage, gs->GetComputer () );
    }

    static void RowDraw ( Button *button, bool highlighted, bool clicked )
    {
        if ( !button->caption || !button->caption [0] ) return;
        int i = Index ( button );
        bool selected = i >= 0 && i < FCC_ROWS && g_visible [i] == g_selected;
        glBegin ( GL_QUADS );
            if ( clicked || selected ) RiPalColour ( RI_PAL_CORE, ALPHA, 0.35f, 0.4f, 0.65f );
            else if ( highlighted ) RiPalColour ( RI_PAL_CORE, ALPHA, 0.2f, 0.25f, 0.5f );
            else RiPalColour ( RI_PAL_GLASSBOTTOM, ALPHA, 0.08f, 0.1f, 0.25f );
            glVertex2i ( button->x, button->y ); glVertex2i ( button->x + button->width, button->y );
            glVertex2i ( button->x + button->width, button->y + button->height ); glVertex2i ( button->x, button->y + button->height );
        glEnd ();
        glColor4f ( 1, 1, 1, 1 ); GciDrawText ( button->x + 3, button->y + 11, button->caption, HELVETICA_10 );
    }
};

RI_REGISTER_REMOTE_SCREEN_TYPE ( SCREEN_RI_FCC_DATABASE, FccDatabaseInterface );
