// ReImagined (Batch 2, legibility): the Threat Radar screen. See radar_interface.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/legibility/legibility_game.h"
#include "reimagined/legibility/radar_interface.h"
#include "reimagined/localization/localization.h"

#define ROW_H       34
#define MAX_RADAR   16

static int                      g_x0, g_y0, g_w, g_h, g_rowsFit = 6;
static std::vector<RiRadarRow>  g_rows;
static bool                     g_override = false;         // the self test shows its own rows
static double                   g_lastScan = 0;

static void Rebuild ();

static void Colour ( int severity, float *r, float *g, float *b )
{
    switch ( severity ) {
        case RI_SEV_CRITICAL:   *r = 1.0f;  *g = 0.25f; *b = 0.25f; break;
        case RI_SEV_HIGH:       *r = 1.0f;  *g = 0.55f; *b = 0.2f;  break;
        case RI_SEV_MEDIUM:     *r = 1.0f;  *g = 0.85f; *b = 0.25f; break;
        case RI_SEV_LOW:        *r = 0.6f;  *g = 0.9f;  *b = 0.4f;  break;
        default:                *r = 0.6f;  *g = 0.7f;  *b = 0.9f;  break;
    }
}

// Cuts a line to the width, with "..." when it does not fit.
static std::string Fit ( const std::string &text, int width )
{
    std::string s = text;
    if ( GciTextWidth ( (char *) s.c_str () ) <= width ) return s;
    while ( s.size () > 3 ) {
        s.resize ( s.size () - 1 );
        std::string t = s + "...";
        if ( GciTextWidth ( (char *) t.c_str () ) <= width ) return t;
    }
    return s;
}

static int RowIndex ( Button *button )
{
    const char *space = strrchr ( button->name, ' ' );
    int i = space ? atoi ( space + 1 ) : -1;
    return i >= 0 && i < (int) g_rows.size () ? i : -1;
}

static void RowDraw ( Button *button, bool highlighted, bool clicked )
{
    clear_draw ( button->x, button->y, button->width, button->height );
    int i = RowIndex ( button );
    if ( i < 0 ) return;
    const RiRadarRow &row = g_rows [i];

    float r, g, b;
    Colour ( row.severity, &r, &g, &b );

    float lift = highlighted || clicked ? 0.34f : 0.2f;
    glBegin ( GL_QUADS );
        glColor4f ( r * lift, g * lift, b * lift + 0.04f, 1.0f );
        glVertex2i ( button->x, button->y );
        glVertex2i ( button->x + button->width, button->y );
        glVertex2i ( button->x + button->width, button->y + button->height - 2 );
        glVertex2i ( button->x, button->y + button->height - 2 );
        glColor4f ( r, g, b, 1.0f );
        glVertex2i ( button->x, button->y );
        glVertex2i ( button->x + 4, button->y );
        glVertex2i ( button->x + 4, button->y + button->height - 2 );
        glVertex2i ( button->x, button->y + button->height - 2 );
    glEnd ();

    int etaw = row.eta.empty () ? 0 : GciTextWidth ( (char *) row.eta.c_str () ) + 8;
    std::string reason = Fit ( row.reason, button->width - 14 - etaw );
    glColor4f ( 1.0f, 1.0f, 1.0f, highlighted ? 1.0f : 0.92f );
    GciDrawText ( button->x + 10, button->y + 13, (char *) reason.c_str () );
    if ( etaw ) {
        glColor4f ( r, g, b, 1.0f );
        GciDrawText ( button->x + button->width - etaw + 2, button->y + 13, (char *) row.eta.c_str () );
    }

    std::string detail = std::string ( RiRadarSeverityWord ( row.severity ) );
    if ( !row.where.empty () && row.screen ) detail += "  >  " + row.where;
    glColor4f ( r, g, b, 0.85f );
    GciDrawText ( button->x + 10, button->y + 27, (char *) detail.c_str () );
}

static void RowClick ( Button *button )
{
    int i = RowIndex ( button );
    if ( i < 0 || !g_rows [i].screen ) return;
    int screen = g_rows [i].screen;
    game->GetInterface ()->GetLocalInterface ()->RunScreen ( screen );
}

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

static void DigestCaption ( char *out, size_t size )
{
    UplinkSnprintf ( out, size, "%s %s", UT ( "reimagined.leg.digest_toggle", "Daily digest mail:" ),
                     RiDigestEnabled () ? UT ( "reimagined.leg.on", "ON" ) : UT ( "reimagined.leg.off", "OFF" ) );
}

static void DigestClick ( Button *button )
{
    RiDigestSetEnabled ( !RiDigestEnabled () );
    char caption [96];
    DigestCaption ( caption, sizeof ( caption ) );
    button->SetCaption ( caption );
}

static void RemoveRows ()
{
    for ( int i = 0; i < MAX_RADAR; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_leg_row %d", i );
        EclRemoveButton ( n );
    }
    EclRemoveButton ( "ri_leg_empty" );
}

static void Rebuild ()
{
    if ( !EclGetButton ( "ri_leg_title" ) ) return;
    RemoveRows ();

    int shown = (int) g_rows.size ();
    if ( shown > g_rowsFit ) shown = g_rowsFit;
    if ( shown > MAX_RADAR ) shown = MAX_RADAR;

    char count [128];
    if ( g_rows.empty () ) { UplinkSnprintf ( count, sizeof ( count ), "%s", UT ( "reimagined.leg.count_none", "Nobody is after you right now." ) ); }
    else if ( (int) g_rows.size () > shown )
        UtFormat ( count, sizeof ( count ), UT ( "reimagined.leg.count_more", "{1} on the radar, worst first ({2} not shown)" ), UtArg ( (int) g_rows.size () ), UtArg ( (int) g_rows.size () - shown ) );
    else UtFormat ( count, sizeof ( count ), UT ( "reimagined.leg.count", "{1} on the radar, worst first" ), UtArg ( (int) g_rows.size () ) );
    EclGetButton ( "ri_leg_count" )->SetCaption ( count );

    for ( int i = 0; i < shown; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_leg_row %d", i );
        std::string tip = g_rows [i].reason;
        if ( g_rows [i].screen ) tip += "  (" + std::string ( UT ( "reimagined.leg.click", "click to open" ) ) + " " + g_rows [i].where + ")";
        EclRegisterButton ( g_x0, g_y0 + 44 + i * ROW_H, g_w, ROW_H - 2, "", (char *) tip.c_str (), n );
        EclRegisterButtonCallbacks ( n, RowDraw, RowClick, button_click, button_highlight );
    }
    if ( g_rows.empty () ) {
        EclRegisterButton ( g_x0, g_y0 + 44, g_w, 15, UT ( "reimagined.leg.empty", "Quiet. No traces, no hostile companies, no open cases." ), "", "ri_leg_empty" );
        EclRegisterButtonCallbacks ( "ri_leg_empty", textbutton_draw, NULL, NULL, NULL );
    }
}

static void Scan ()
{
    if ( !g_override ) {
        std::vector<RiRadarRow> rows;
        RiRadarCollect ( rows );
        bool same = rows.size () == g_rows.size ();
        for ( size_t i = 0; same && i < rows.size (); ++i ) same = rows [i].key == g_rows [i].key;
        g_rows.swap ( rows );
        if ( !same ) { Rebuild (); return; }
    }
    for ( int i = 0; i < MAX_RADAR; ++i ) {
        char n [32];
        UplinkSnprintf ( n, sizeof ( n ), "ri_leg_row %d", i );
        if ( EclGetButton ( n ) ) EclDirtyButton ( n );
    }
}

RiRadarScreen::RiRadarScreen () {}
RiRadarScreen::~RiRadarScreen () {}

void RiRadarScreen::Create ()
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
    g_rowsFit = ( g_h - 44 - 30 ) / ROW_H;
    if ( g_rowsFit < 2 ) g_rowsFit = 2;

    LocalInterfaceScreen::CreateHeight ( g_h );

    EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "reimagined.leg.title", "THREAT RADAR" ), UT ( "reimagined.leg.title_tip", "Close the threat radar" ), "ri_leg_title" );
    EclRegisterButtonCallback ( "ri_leg_title", TitleClick );
    EclRegisterButton ( g_x0, g_y0 + 20, g_w, 15, "", UT ( "reimagined.leg.count_tip", "Everything that is after you, worst first. Click a row to open the screen where you can act on it." ), "ri_leg_count" );
    EclRegisterButtonCallbacks ( "ri_leg_count", textbutton_draw, NULL, NULL, NULL );

    char caption [96];
    DigestCaption ( caption, sizeof ( caption ) );
    EclRegisterButton ( g_x0, g_y0 + g_h - 22, g_w, 15, caption, UT ( "reimagined.leg.digest_tip", "A short mail once a day about what changed in the world while you were busy. Click to switch it on or off." ), "ri_leg_digest" );
    EclRegisterButtonCallbacks ( "ri_leg_digest", textbutton_draw, DigestClick, button_click, button_highlight );

    if ( !g_override ) { g_rows.clear (); RiRadarCollect ( g_rows ); }
    g_lastScan = EclGetAccurateTime ();
    Rebuild ();
}

void RiRadarScreen::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveRows ();
    const char *names [] = { "ri_leg_title", "ri_leg_count", "ri_leg_digest", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    LocalInterfaceScreen::Remove ();
}

void RiRadarScreen::Update ()
{
    if ( !IsVisible () ) return;
    double t = EclGetAccurateTime ();
    if ( t - g_lastScan < 500 ) return;
    g_lastScan = t;
    Scan ();
}

bool RiRadarScreen::IsVisible ()
{
    return EclGetButton ( "ri_leg_title" ) != NULL;
}

int RiRadarScreen::ScreenID ()
{
    return SCREEN_RI_RADAR;
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_RADAR, RiRadarScreen );

static const RiHudButton kRadarButton = {
    "ri_leg_radar", "Radar", "Threat radar: everyone who is after you, worst first",
    NULL, NULL, NULL, SCREEN_RI_RADAR, NULL, NULL, 47
};
RI_REGISTER_HUD_BUTTON ( kRadarButton );


// For the smoke test.
void RiRadarSmokeShowcase ( bool on )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    if ( on ) {
        g_override = true;
        RiRadarShowcaseRows ( g_rows );
        li->RunScreen ( SCREEN_RI_RADAR );
    }
    else {
        li->RunScreen ( SCREEN_NONE );
        g_override = false;
        g_rows.clear ();
    }
}

bool RiRadarScreenSelfTest ( const std::vector<RiRadarRow> &rows, std::string &report )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    g_override = true;
    g_rows = rows;
    li->RunScreen ( SCREEN_RI_RADAR );
    bool ok = true;
    if ( !EclGetButton ( "ri_leg_title" ) || !EclGetButton ( "ri_leg_count" ) ) { report += "radar did not open. "; ok = false; }
    else {
        int shown = (int) rows.size () < g_rowsFit ? (int) rows.size () : g_rowsFit;
        if ( shown > MAX_RADAR ) shown = MAX_RADAR;
        for ( int i = 0; ok && i < shown; ++i ) {
            char n [32];
            UplinkSnprintf ( n, sizeof ( n ), "ri_leg_row %d", i );
            if ( !EclGetButton ( n ) ) { report += "a radar row is missing. "; ok = false; }
        }
        if ( ok && !rows.empty () && shown > 0 ) {
            // The digest button toggles.
            bool digest = RiDigestEnabled ();
            Button *toggle = EclGetButton ( "ri_leg_digest" );
            if ( toggle ) DigestClick ( toggle );
            if ( RiDigestEnabled () == digest ) { report += "the digest button did nothing. "; ok = false; }
            RiDigestSetEnabled ( digest );

            // A click opens the screen the row points at (the map is left alone).
            int tried = 0;
            for ( int i = 0; ok && i < shown; ++i ) {
                int screen = rows [i].screen;
                if ( !screen || screen == SCREEN_MAP ) continue;
                bool seen = false;
                for ( int k = 0; k < i; ++k ) if ( rows [k].screen == screen ) seen = true;
                if ( seen ) continue;
                char n [32];
                UplinkSnprintf ( n, sizeof ( n ), "ri_leg_row %d", i );
                Button *b = EclGetButton ( n );
                if ( !b ) { report += "a radar row vanished. "; ok = false; break; }
                RowClick ( b );
                if ( li->InScreen () != screen ) { report += "a radar row did not open its screen. "; ok = false; }
                ++tried;
                li->RunScreen ( SCREEN_RI_RADAR );
                if ( !EclGetButton ( "ri_leg_title" ) ) { report += "the radar did not come back. "; ok = false; }
            }
            if ( ok && tried == 0 ) { report += "no radar row links to a screen. "; ok = false; }
        }
        g_rows.clear ();
        Rebuild ();                                     // empty state
        if ( !EclGetButton ( "ri_leg_empty" ) ) { report += "the radar has no empty state. "; ok = false; }
    }
    li->RunScreen ( SCREEN_NONE );
    g_override = false;
    g_rows.clear ();
    if ( EclGetButton ( "ri_leg_title" ) || EclGetButton ( "ri_leg_row 0" ) || EclGetButton ( "ri_leg_empty" ) ) { report += "the radar left buttons behind. "; ok = false; }
    return ok;
}
