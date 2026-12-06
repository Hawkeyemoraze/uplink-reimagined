/*

  ReImagined (C8): Crypto_Tumbler, the program that launders dirty money.

  A small window in the task manager:

      [icon] Dirty 34,000c   in the mix 10,000c       [x]
             [Launder 10,000] [Launder all] [Auto: off]

  Laundering charges the version's fee from the bank at once and moves the money
  into a batch that settles after a few game hours (dirtymoney.cpp). Auto mode
  (V2+) launders incoming payments while the program is in memory, even when it
  is not running. See docs/reimagined/design/C8_UNDERGROUND.md section 2.

  */

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include "eclipse.h"
#include "gucci.h"
#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "world/world.h"
#include "world/player.h"

#include "reimagined/location/locbonus.h"
#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/toolregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

#define PANEL_X         265
#define PANEL_Y         420
#define PANEL_W         270
#define LAUNDER_STEP    10000

static std::string Credits ( long long c )
{
    char raw [32], out [48];
    snprintf ( raw, sizeof ( raw ), "%lld", c < 0 ? -c : c );
    int len = (int) strlen ( raw ), o = 0;
    if ( c < 0 ) out [o++] = '-';
    for ( int i = 0; i < len; ++i ) {
        if ( i > 0 && ( len - i ) % 3 == 0 ) out [o++] = ',';
        out [o++] = raw [i];
    }
    out [o] = '\0';
    return out;
}

class CryptoTumbler : public UplinkTask
{
public:
    CryptoTumbler () : lastRefresh ( 0 ), messageUntil ( 0 ) {}

    void Names ( char *title, char *text, char *step, char *all, char *autob, char *close, size_t size )
    {
        int pid = SvbLookupPID ( this );
        snprintf ( title, size, "ri_c8_tumbler_title %d", pid );
        snprintf ( text,  size, "ri_c8_tumbler_text %d", pid );
        snprintf ( step,  size, "ri_c8_tumbler_step %d", pid );
        snprintf ( all,   size, "ri_c8_tumbler_all %d", pid );
        snprintf ( autob, size, "ri_c8_tumbler_auto %d", pid );
        snprintf ( close, size, "ri_c8_tumbler_close %d", pid );
    }

    int Version () const
    {
        int v = (int) ( version + 0.01f );
        return v < 1 ? 1 : v > RI_TUMBLER_VERSIONS ? RI_TUMBLER_VERSIONS : v;
    }

    bool CanAuto () const { return RiC8GetTuning ().tumbler [Version () - 1].autoMode; }

    void Initialise () {}

    // Launders up to 'want'; returns a line for the display.
    std::string Launder ( long long want )
    {
        const RiC8Tuning &t = RiC8GetTuning ();
        RiDirtyLedger &l = RiDirtyGetLedger ();
        RiDirtyClampToBalance ( l, RiC8PlayerBalance () );
        if ( l.dirty <= 0 ) return UT ( "reimagined.c8.tumbler_nothing", "Nothing to launder" );
        if ( want > l.dirty ) want = l.dirty;

        long long today = RiC8DayNow ();
        long long amount = RiTumblerAllowance ( t, l, Version (), want, today );
        if ( amount <= 0 ) return UT ( "reimagined.c8.tumbler_cap", "Daily limit reached" );

        long long fee = RiTumblerFee ( t, Version (), amount ); fee = (long long) ( fee * RiLocMult ( "launder_fee" ) + 0.5 );   // ReImagined: starting location
        if ( fee > RiC8PlayerBalance () ) return UT ( "reimagined.c8.tumbler_nofee", "Cannot cover the fee" );

        RiTumblerLaunder ( t, l, Version (), amount, RiC8HourNow (), today );
        game->GetWorld ()->GetPlayer ()->ChangeBalance ( (int) -fee, (char *) UT ( "reimagined.c8.tumbler_fee", "Crypto tumbler fee" ) );
        RiDirtyClampToBalance ( l, RiC8PlayerBalance () );
        RiStatAdd ( "c8.tumbler_fees", fee );

        char line [128];
        snprintf ( line, sizeof ( line ), UT ( "reimagined.c8.tumbler_done", "Mixing %sc (fee %sc)" ),
                   Credits ( amount ).c_str (), Credits ( fee ).c_str () );
        return line;
    }

    void ShowMessage ( const std::string &m )
    {
        message = m;
        messageUntil = time ( NULL ) + 4;
        Refresh ();
    }

    void Refresh ()
    {
        char t [64], x [64], s [64], a [64], au [64], c [64];
        Names ( t, x, s, a, au, c, sizeof ( t ) );
        if ( !EclGetButton ( x ) ) return;

        char line [160];
        if ( !message.empty () && time ( NULL ) < messageUntil ) snprintf ( line, sizeof ( line ), "%s", message.c_str () );
        else {
            const RiDirtyLedger &l = RiDirtyGetLedger ();
            snprintf ( line, sizeof ( line ), UT ( "reimagined.c8.tumbler_status", "Dirty %sc   in the mix %sc" ),
                       Credits ( l.dirty ).c_str (), Credits ( l.PendingTotal () ).c_str () );
        }
        EclRegisterCaptionChange ( x, line, 0 );
        if ( EclGetButton ( au ) )
            EclRegisterCaptionChange ( au, RiDirtyGetLedger ().autoTumble ? UT ( "reimagined.c8.tumbler_auto_on", "Auto: on" )
                                                                           : UT ( "reimagined.c8.tumbler_auto_off", "Auto: off" ), 0 );
    }

    void Tick ( int )
    {
        if ( !IsInterfaceVisible () ) return;
        time_t now = time ( NULL );
        if ( now != lastRefresh ) { lastRefresh = now; Refresh (); }
    }

    static CryptoTumbler *FromButton ( Button *button )
    {
        int pid;
        char bname [64];
        if ( sscanf ( button->name, "%63s %d", bname, &pid ) != 2 ) return NULL;
        return (CryptoTumbler *) SvbGetTask ( pid );
    }

    static void StepClick ( Button *button )
    {
        CryptoTumbler *task = FromButton ( button );
        if ( task ) task->ShowMessage ( task->Launder ( LAUNDER_STEP ) );
    }

    static void AllClick ( Button *button )
    {
        CryptoTumbler *task = FromButton ( button );
        if ( task ) task->ShowMessage ( task->Launder ( RiDirtyGetLedger ().dirty ) );
    }

    static void AutoClick ( Button *button )
    {
        CryptoTumbler *task = FromButton ( button );
        if ( !task || !task->CanAuto () ) return;
        RiDirtyLedger &l = RiDirtyGetLedger ();
        l.autoTumble = !l.autoTumble;
        task->Refresh ();
    }

    static void CloseClick ( Button *button )
    {
        int pid;
        char bname [64];
        if ( sscanf ( button->name, "%63s %d", bname, &pid ) == 2 ) SvbRemoveTask ( pid );
    }

    static void PanelDraw ( Button *button, bool highlighted, bool clicked )
    {
        glBegin ( GL_QUADS );
            glColor4f ( 0.05f, 0.15f, 0.12f, ALPHA );   glVertex2i ( button->x, button->y );
            glColor4f ( 0.05f, 0.25f, 0.18f, ALPHA );   glVertex2i ( button->x + button->width, button->y );
            glColor4f ( 0.05f, 0.15f, 0.12f, ALPHA );   glVertex2i ( button->x + button->width, button->y + button->height );
            glColor4f ( 0.05f, 0.25f, 0.18f, ALPHA );   glVertex2i ( button->x, button->y + button->height );
        glEnd ();
        glColor4f ( 0.3f, 0.8f, 0.6f, 1.0f );
        border_draw ( button );
        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
        GciDrawText ( button->x + 5, button->y + 10, button->caption, HELVETICA_10 );
        (void) highlighted; (void) clicked;
    }

    void CreateInterface ()
    {
        if ( IsInterfaceVisible () ) return;
        char t [64], x [64], s [64], a [64], au [64], c [64];
        Names ( t, x, s, a, au, c, sizeof ( t ) );

        EclRegisterButton ( PANEL_X, PANEL_Y, 20, 15, "", UT ( "reimagined.c8.tumbler_tip", "Crypto Tumbler" ), t );
        button_assignbitmap ( t, "software/dec.tif" );
        EclRegisterButton ( PANEL_X + 20, PANEL_Y, PANEL_W - 33, 14, "", UT ( "reimagined.c8.tumbler_text_tip", "Unlaundered money and money still in the mix" ), x );
        EclRegisterButtonCallbacks ( x, PanelDraw, NULL, NULL, NULL );
        EclRegisterButton ( PANEL_X + PANEL_W - 13, PANEL_Y, 13, 13, "", UT ( "reimagined.c8.tumbler_close_tip", "Close the tumbler" ), c );
        button_assignbitmaps ( c, "close.tif", "close_h.tif", "close_c.tif" );
        EclRegisterButtonCallback ( c, CloseClick );

        char stepcap [48];
        snprintf ( stepcap, sizeof ( stepcap ), UT ( "reimagined.c8.tumbler_step", "Launder %s" ), Credits ( LAUNDER_STEP ).c_str () );
        EclRegisterButton ( PANEL_X + 20, PANEL_Y + 16, 90, 14, stepcap, UT ( "reimagined.c8.tumbler_step_tip", "Launder up to 10,000 credits (the fee is charged now)" ), s );
        EclRegisterButtonCallback ( s, StepClick );
        EclRegisterButton ( PANEL_X + 112, PANEL_Y + 16, 75, 14, UT ( "reimagined.c8.tumbler_all", "Launder all" ),
                            UT ( "reimagined.c8.tumbler_all_tip", "Launder as much as today's limit allows" ), a );
        EclRegisterButtonCallback ( a, AllClick );
        if ( CanAuto () ) {
            EclRegisterButton ( PANEL_X + 189, PANEL_Y + 16, PANEL_W - 189, 14, "",
                                UT ( "reimagined.c8.tumbler_auto_tip", "Launder incoming dirty payments automatically while this program is in memory" ), au );
            EclRegisterButtonCallback ( au, AutoClick );
        }
        Refresh ();
    }

    void RemoveInterface ()
    {
        if ( !IsInterfaceVisible () ) return;
        char t [64], x [64], s [64], a [64], au [64], c [64];
        Names ( t, x, s, a, au, c, sizeof ( t ) );
        EclRemoveButton ( t ); EclRemoveButton ( x ); EclRemoveButton ( s );
        EclRemoveButton ( a ); EclRemoveButton ( c );
        if ( EclGetButton ( au ) ) EclRemoveButton ( au );
    }

    void ShowInterface ()
    {
        if ( !IsInterfaceVisible () ) CreateInterface ();
        char t [64], x [64], s [64], a [64], au [64], c [64];
        Names ( t, x, s, a, au, c, sizeof ( t ) );
        EclButtonBringToFront ( t ); EclButtonBringToFront ( x ); EclButtonBringToFront ( s );
        EclButtonBringToFront ( a ); EclButtonBringToFront ( c );
        if ( EclGetButton ( au ) ) EclButtonBringToFront ( au );
    }

    bool IsInterfaceVisible ()
    {
        char t [64], x [64], s [64], a [64], au [64], c [64];
        Names ( t, x, s, a, au, c, sizeof ( t ) );
        return EclGetButton ( x ) != NULL;
    }

private:
    time_t lastRefresh;
    std::string message;
    time_t messageUntil;
};

RI_REGISTER_TOOL ( "Crypto_Tumbler", CryptoTumbler, RI_TOOL_NONE );

// For the smoke test: launders through a running tumbler's own code path.
std::string RiTumblerSmokeLaunder ( int version, long long amount )
{
    CryptoTumbler t;
    t.SetVersion ( (float) version );
    return t.Launder ( amount );
}
