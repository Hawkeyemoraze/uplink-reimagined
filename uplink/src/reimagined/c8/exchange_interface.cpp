// ReImagined (C8): the Exchange screen (a GenericScreen of type SCREEN_RI_C8_EXCHANGE).
//
//   For sale today            (click a line to buy)
//   Your goods                (click a line to sell; the money is dirty)
//   status line                                     [Exit]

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

#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/exchange.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define ROWS_SALE       10
#define ROWS_GOODS      10
#define ROW_H           15
#define LIST_X          30
#define LIST_W          420
#define SALE_Y          120
#define GOODS_Y         ( SALE_Y + 20 + ROWS_SALE * ROW_H + 10 )
#define STATUS_Y        ( GOODS_Y + 20 + ROWS_GOODS * ROW_H + 6 )

static std::string Money ( long long c )
{
    char raw [32], out [48];
    snprintf ( raw, sizeof ( raw ), "%lld", c );
    int len = (int) strlen ( raw ), o = 0;
    for ( int i = 0; i < len; ++i ) {
        if ( i > 0 && ( len - i ) % 3 == 0 ) out [o++] = ',';
        out [o++] = raw [i];
    }
    out [o] = '\0';
    return std::string ( out ) + "c";
}

class ExchangeScreenInterface : public RemoteInterfaceScreen
{
public:
    ExchangeScreenInterface () {}

    void Create ( ComputerScreen *newcs )
    {
        UplinkAssert ( newcs );
        cs = newcs;
        if ( IsVisible () ) return;

        EclRegisterButton ( 80, 60, 350, 25, cs->maintitle, (char *) "", (char *) "ri_c8_x_maintitle" );
        EclRegisterButtonCallbacks ( (char *) "ri_c8_x_maintitle", DrawMainTitle, NULL, NULL, NULL );
        EclRegisterButton ( 80, 80, 350, 20, cs->subtitle, (char *) "", (char *) "ri_c8_x_subtitle" );
        EclRegisterButtonCallbacks ( (char *) "ri_c8_x_subtitle", DrawSubTitle, NULL, NULL, NULL );

        EclRegisterButton ( LIST_X, SALE_Y, LIST_W, 15, (char *) UT ( "reimagined.c8.x_forsale", "For sale today (click to buy)" ), (char *) "", (char *) "ri_c8_x_salehead" );
        EclRegisterButtonCallbacks ( (char *) "ri_c8_x_salehead", textbutton_draw, NULL, NULL, NULL );
        for ( int i = 0; i < ROWS_SALE; ++i ) {
            char name [32];
            snprintf ( name, sizeof ( name ), "ri_c8_x_sale %d", i );
            EclRegisterButton ( LIST_X, SALE_Y + 20 + i * ROW_H, LIST_W, ROW_H - 1, (char *) "", (char *) UT ( "reimagined.c8.x_buy_tip", "Buy this" ), name );
            EclRegisterButtonCallbacks ( name, RowDraw, BuyClick, button_click, button_highlight );
        }
        EclRegisterButton ( LIST_X, GOODS_Y, LIST_W, 15, (char *) UT ( "reimagined.c8.x_goods", "Your goods (click to sell, the money is dirty)" ), (char *) "", (char *) "ri_c8_x_goodshead" );
        EclRegisterButtonCallbacks ( (char *) "ri_c8_x_goodshead", textbutton_draw, NULL, NULL, NULL );
        for ( int i = 0; i < ROWS_GOODS; ++i ) {
            char name [32];
            snprintf ( name, sizeof ( name ), "ri_c8_x_good %d", i );
            EclRegisterButton ( LIST_X, GOODS_Y + 20 + i * ROW_H, LIST_W, ROW_H - 1, (char *) "", (char *) UT ( "reimagined.c8.x_sell_tip", "Sell this" ), name );
            EclRegisterButtonCallbacks ( name, RowDraw, SellClick, button_click, button_highlight );
        }
        EclRegisterButton ( LIST_X, STATUS_Y, LIST_W - 90, 15, (char *) "", (char *) "", (char *) "ri_c8_x_status" );
        EclRegisterButtonCallbacks ( (char *) "ri_c8_x_status", textbutton_draw, NULL, NULL, NULL );
        EclRegisterButton ( LIST_X + LIST_W - 80, STATUS_Y, 80, 15, (char *) UT ( "reimagined.c8.x_exit", "Exit" ),
                            (char *) UT ( "reimagined.c8.x_exit_tip", "Return to the main menu" ), (char *) "ri_c8_x_exit" );
        EclRegisterButtonCallback ( (char *) "ri_c8_x_exit", ExitClick );
        Refresh ();
    }

    void Remove ()
    {
        if ( !IsVisible () ) return;
        EclRemoveButton ( (char *) "ri_c8_x_maintitle" );
        EclRemoveButton ( (char *) "ri_c8_x_subtitle" );
        EclRemoveButton ( (char *) "ri_c8_x_salehead" );
        EclRemoveButton ( (char *) "ri_c8_x_goodshead" );
        EclRemoveButton ( (char *) "ri_c8_x_status" );
        EclRemoveButton ( (char *) "ri_c8_x_exit" );
        for ( int i = 0; i < ROWS_SALE; ++i )  { char n [32]; snprintf ( n, sizeof ( n ), "ri_c8_x_sale %d", i ); EclRemoveButton ( n ); }
        for ( int i = 0; i < ROWS_GOODS; ++i ) { char n [32]; snprintf ( n, sizeof ( n ), "ri_c8_x_good %d", i ); EclRemoveButton ( n ); }
    }

    bool IsVisible () { return EclGetButton ( (char *) "ri_c8_x_exit" ) != NULL; }
    int  ScreenID ()  { return SCREEN_RI_C8_EXCHANGE; }

    bool EscapeKeyPressed () { ExitClick ( NULL ); return true; }

    // Rebuilds every line from the exchange's state.
    static void Refresh ()
    {
        std::vector<RiExchangeOffer> offers;
        RiExchangeOffers ( offers );
        for ( int i = 0; i < ROWS_SALE; ++i ) {
            char name [32], line [160];
            snprintf ( name, sizeof ( name ), "ri_c8_x_sale %d", i );
            line [0] = '\0';
            if ( i < (int) offers.size () )
                snprintf ( line, sizeof ( line ), "%s|%s%s", offers [i].label.c_str (), Money ( offers [i].ask ).c_str (),
                           offers [i].sold ? UT ( "reimagined.c8.x_soldtag", "  (sold)" ) : "" );
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, line, 0 );
        }
        std::vector<RiExchangeHolding> goods;
        RiExchangeHoldings ( goods );
        for ( int i = 0; i < ROWS_GOODS; ++i ) {
            char name [32], line [160];
            snprintf ( name, sizeof ( name ), "ri_c8_x_good %d", i );
            line [0] = '\0';
            if ( i < (int) goods.size () ) snprintf ( line, sizeof ( line ), "%s|%s", goods [i].label.c_str (), Money ( goods [i].bid ).c_str () );
            else if ( i == 0 ) snprintf ( line, sizeof ( line ), "%s", UT ( "reimagined.c8.x_nogoods", "(nothing the Exchange buys is in your memory banks)" ) );
            if ( EclGetButton ( name ) ) EclRegisterCaptionChange ( name, line, 0 );
        }
    }

    static void Status ( const std::string &s )
    {
        if ( EclGetButton ( (char *) "ri_c8_x_status" ) ) EclRegisterCaptionChange ( (char *) "ri_c8_x_status", (char *) s.c_str (), 0 );
    }

    static int Index ( Button *button )
    {
        int i = -1;
        char a [32], b [32];
        if ( sscanf ( button->name, "%31s %31s %d", a, b, &i ) == 3 ) return i;
        const char *sp = strrchr ( button->name, ' ' );
        return sp ? atoi ( sp + 1 ) : -1;
    }

    static void BuyClick ( Button *button )
    {
        if ( !button || !button->caption || !button->caption [0] ) return;
        Status ( RiExchangeBuy ( Index ( button ) ) );
        Refresh ();
    }

    static void SellClick ( Button *button )
    {
        if ( !button || !button->caption || !button->caption [0] ) return;
        std::vector<RiExchangeHolding> goods;
        RiExchangeHoldings ( goods );
        int i = Index ( button );
        if ( i < 0 || i >= (int) goods.size () ) return;
        Status ( RiExchangeSell ( goods [i] ) );
        Refresh ();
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
        // "label|price": the price goes in its own column
        std::string text = button->caption ? button->caption : "";
        size_t bar = text.find ( '|' );
        GciDrawText ( button->x + 4, button->y + 10, (char *) text.substr ( 0, bar ).c_str (), HELVETICA_10 );
        if ( bar != std::string::npos )
            GciDrawText ( button->x + button->width - 90, button->y + 10, (char *) text.substr ( bar + 1 ).c_str (), HELVETICA_10 );
    }
};

RI_REGISTER_REMOTE_SCREEN_TYPE ( SCREEN_RI_C8_EXCHANGE, ExchangeScreenInterface );
