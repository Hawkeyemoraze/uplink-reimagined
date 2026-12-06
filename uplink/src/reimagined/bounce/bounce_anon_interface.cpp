// ReImagined (bounce routing): the black market's Anonymizers screen
// (a GenericScreen of type SCREEN_RI_A4_ANONYMIZERS). Click a service to rent it, or the last
// line to stop renting.

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/remoteinterfacescreen.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/genericscreen.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/bounce/bounce_ids.h"
#include "reimagined/bounce/bounce_game.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define AROWS   8
#define LIST_X  30
#define LIST_W  420
#define LIST_Y  130
#define ROW_H   18

class AnonymizerScreenInterface : public RemoteInterfaceScreen
{
public:
    AnonymizerScreenInterface () {}

    void Create ( ComputerScreen *newcs )
    {
        UplinkAssert ( newcs );
        cs = newcs;
        if ( IsVisible () ) return;

        EclRegisterButton ( 80, 60, 350, 25, cs->maintitle, (char *) "", (char *) "ri_a4_an_maintitle" );
        EclRegisterButtonCallbacks ( (char *) "ri_a4_an_maintitle", DrawMainTitle, NULL, NULL, NULL );
        EclRegisterButton ( 80, 80, 350, 20, cs->subtitle, (char *) "", (char *) "ri_a4_an_subtitle" );
        EclRegisterButtonCallbacks ( (char *) "ri_a4_an_subtitle", DrawSubTitle, NULL, NULL, NULL );

        EclRegisterButton ( LIST_X, 105, LIST_W, 15,
                            UT ( "reimagined.bounce.anon_head", "Hide your gateway behind our relays. Paid daily; click to rent." ),
                            (char *) "", (char *) "ri_a4_an_head" );
        EclRegisterButtonCallbacks ( (char *) "ri_a4_an_head", textbutton_draw, NULL, NULL, NULL );
        for ( int i = 0; i < AROWS; ++i ) {
            char name [32];
            snprintf ( name, sizeof ( name ), "ri_a4_an_row %d", i );
            EclRegisterButton ( LIST_X, LIST_Y + i * ROW_H, LIST_W, ROW_H - 2, (char *) "", (char *) UT ( "reimagined.bounce.anon_row_tip", "Rent this service" ), name );
            EclRegisterButtonCallbacks ( name, RowDraw, RowClick, button_click, button_highlight );
        }
        EclRegisterButton ( LIST_X, LIST_Y + AROWS * ROW_H + 8, LIST_W, 30, (char *) "", (char *) "", (char *) "ri_a4_an_status" );
        EclRegisterButtonCallbacks ( (char *) "ri_a4_an_status", textbutton_draw, NULL, NULL, NULL );
        EclRegisterButton ( LIST_X + LIST_W - 80, LIST_Y + AROWS * ROW_H + 44, 80, 15, (char *) UT ( "reimagined.c8.x_exit", "Exit" ),
                            (char *) UT ( "reimagined.c8.x_exit_tip", "Return to the main menu" ), (char *) "ri_a4_an_exit" );
        EclRegisterButtonCallback ( (char *) "ri_a4_an_exit", ExitClick );
        Refresh ();
    }

    void Remove ()
    {
        if ( !IsVisible () ) return;
        const char *names [] = { "ri_a4_an_maintitle", "ri_a4_an_subtitle", "ri_a4_an_head", "ri_a4_an_status", "ri_a4_an_exit", NULL };
        for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
        for ( int i = 0; i < AROWS; ++i ) { char n [32]; snprintf ( n, sizeof ( n ), "ri_a4_an_row %d", i ); EclRemoveButton ( n ); }
    }

    bool IsVisible () { return EclGetButton ( (char *) "ri_a4_an_exit" ) != NULL; }
    int  ScreenID ()  { return SCREEN_RI_A4_ANONYMIZERS; }
    bool EscapeKeyPressed () { ExitClick ( NULL ); return true; }

    static void Refresh ()
    {
        const RiBounceConfig &c = RiBounceConf ();
        const std::string &active = RiBounceGetState ().anonymizer;
        int n = 0;
        for ( size_t i = 0; i < c.anonymizers.size () && n < AROWS - 1; ++i, ++n ) {
            const RiAnonymizer &a = c.anonymizers [i];
            char name [32], line [200];
            snprintf ( name, sizeof ( name ), "ri_a4_an_row %d", n );
            UtFormat ( line, sizeof ( line ), UT ( "reimagined.bounce.anon_row", "{1}{2}: {3} hidden hops (each {4}x an admin bounce), +{5} ms|{6}c/day" ),
                       active == a.id ? "> " : "", a.name.c_str (), UtArg ( a.hops ), UtArg ( a.hopTrace, 1 ), UtArg ( (int) a.latencyMs ), UtArg ( a.dailyCost ) );
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, line, 0 );
        }
        for ( ; n < AROWS; ++n ) {
            char name [32];
            snprintf ( name, sizeof ( name ), "ri_a4_an_row %d", n );
            const char *text = n == (int) c.anonymizers.size () ? UT ( "reimagined.bounce.anon_stop", "Stop renting" ) : "";
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, (char *) text, 0 );
        }
        if ( active.empty () ) Status ( UT ( "reimagined.bounce.anon_status_none", "You rent nothing at the moment." ) );
    }

    static void Status ( const std::string &s )
    {
        if ( EclGetButton ( (char *) "ri_a4_an_status" ) ) EclRegisterCaptionChange ( (char *) "ri_a4_an_status", (char *) s.c_str (), 0 );
    }

    static void RowClick ( Button *button )
    {
        if ( !button || !button->caption || !button->caption [0] ) return;
        const char *sp = strrchr ( button->name, ' ' );
        int i = sp ? atoi ( sp + 1 ) : -1;
        const RiBounceConfig &c = RiBounceConf ();
        std::string msg;
        if ( i >= 0 && i < (int) c.anonymizers.size () ) msg = RiBounceRent ( c.anonymizers [i].id.c_str (), NULL );
        else if ( i == (int) c.anonymizers.size () )      msg = RiBounceRent ( "", NULL );
        else return;
        Refresh ();
        Status ( msg );
    }

    static void ExitClick ( Button * )
    {
        GenericScreen *gs = (GenericScreen *) game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
        if ( gs ) game->GetInterface ()->GetRemoteInterface ()->RunScreen ( gs->nextpage, gs->GetComputer () );
    }

    static void RowDraw ( Button *button, bool highlighted, bool clicked )
    {
        if ( button->caption && button->caption [0] ) {
            glBegin ( GL_QUADS );
                if ( clicked )          RiPalColour ( RI_PAL_LIGHT, ALPHA, 0.5f, 0.5f, 0.6f );
                else if ( highlighted ) RiPalColour ( RI_PAL_CORE, ALPHA, 0.2f, 0.25f, 0.5f );
                else                    RiPalColour ( RI_PAL_GLASSBOTTOM, ALPHA, 0.1f, 0.12f, 0.3f );
                glVertex2i ( button->x, button->y );
                glVertex2i ( button->x + button->width, button->y );
                glVertex2i ( button->x + button->width, button->y + button->height );
                glVertex2i ( button->x, button->y + button->height );
            glEnd ();
        }
        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
        std::string text = button->caption ? button->caption : "";
        size_t bar = text.find ( '|' );
        GciDrawText ( button->x + 4, button->y + 11, (char *) text.substr ( 0, bar ).c_str (), HELVETICA_10 );
        if ( bar != std::string::npos )
            GciDrawText ( button->x + button->width - 70, button->y + 11, (char *) text.substr ( bar + 1 ).c_str (), HELVETICA_10 );
    }
};

RI_REGISTER_REMOTE_SCREEN_TYPE ( SCREEN_RI_A4_ANONYMIZERS, AnonymizerScreenInterface );
