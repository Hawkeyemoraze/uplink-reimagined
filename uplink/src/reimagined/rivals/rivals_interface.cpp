// ReImagined: persistent rivals dossier and neutralize actions.
#include "stdafx.h"
#include "eclipse.h"
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/rivals/rivals_interface.h"

static std::string g_rivalStatus;
static void RebuildRivals ();

static void RivalText ( const char *name, int x, int y, int w, const std::string &text, const char *tip = "" )
{
    EclRegisterButton ( x, y, w, 15, (char *) text.c_str (), (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, NULL, NULL, NULL );
}
static void CloseRivals ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }
static void RivalAction ( Button *b )
{
    int index = atoi ( b->name + strlen ( "ri_b3rivals_act " ) );
    std::string why;
    if ( RiRivalsAlly ( index, &why ) ) g_rivalStatus = UT ( "rivals.ui.allied", "Alliance formed. They will no longer claim your contracts." );
    else g_rivalStatus = why;
    RebuildRivals ();
}
static void RivalExpose ( Button *b )
{
    int index = atoi ( b->name + strlen ( "ri_b3rivals_expose " ) );
    std::string why;
    if ( RiRivalsExpose ( index, &why ) ) g_rivalStatus = UT ( "rivals.ui.exposed", "Evidence delivered. The rival has been exposed." );
    else g_rivalStatus = why;
    RebuildRivals ();
}
static void RemoveRows ()
{
    for ( int i = 0; i < 5; ++i ) {
        char n [64];
        snprintf ( n, sizeof ( n ), "ri_b3rivals_row %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_b3rivals_info %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_b3rivals_act %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_b3rivals_expose %d", i ); EclRemoveButton ( n );
    }
}
static void RebuildRivals ()
{
    RemoveRows ();
    int x = 40, y = 150, w = 590;
    for ( size_t i = 0; i < RiRivals ().defs.size () && i < 5; ++i ) {
        const RiRivalDef &d = RiRivals ().defs [i];
        const RiRivalState &s = RiRivals ().states [i];
        char n [64], text [512];
        snprintf ( n, sizeof ( n ), "ri_b3rivals_row %d", (int) i );
        snprintf ( text, sizeof ( text ), "%s (%s)  %s  |  %s  |  grudge %d", d.handle.c_str (), d.name.c_str (), d.specialty.c_str (), RiRivalsStatus ( (int) i ), s.grudge );
        RivalText ( n, x, y + (int) i * 58, w, text, UT ( ( "rivals.data." + d.id + ".personality" ).c_str (), d.personality.c_str () ) );
        snprintf ( n, sizeof ( n ), "ri_b3rivals_info %d", (int) i );
        snprintf ( text, sizeof ( text ), "%s  |  %lldc  |  score %lld  |  contracts %d", d.homeServer.c_str (), s.money, s.score, s.contracts );
        RivalText ( n, x + 12, y + 17 + (int) i * 58, w - 12, text, UT ( "rivals.ui.notes_tip", "Counter-trace an attack, breach the home server and copy the case notes to unlock neutralize actions." ) );
        if ( !s.exposed && !s.allied ) {
            snprintf ( n, sizeof ( n ), "ri_b3rivals_act %d", (int) i );
            EclRegisterButton ( x + 12, y + 34 + (int) i * 58, 130, 15, UT ( "rivals.ui.ally", "Offer alliance" ), UT ( "rivals.ui.ally_tip", "Requires their case notes on your gateway" ), n );
            EclRegisterButtonCallbacks ( n, textbutton_draw, RivalAction, button_click, button_highlight );
            if ( d.exposable ) {
                snprintf ( n, sizeof ( n ), "ri_b3rivals_expose %d", (int) i );
                EclRegisterButton ( x + 150, y + 34 + (int) i * 58, 130, 15, UT ( "rivals.ui.expose", "Expose" ), UT ( "rivals.ui.expose_tip", "Send their case notes to the authorities" ), n );
                EclRegisterButtonCallbacks ( n, textbutton_draw, RivalExpose, button_click, button_highlight );
            }
        }
    }
    if ( EclGetButton ( "ri_b3rivals_status" ) ) EclGetButton ( "ri_b3rivals_status" )->SetCaption ( (char *) g_rivalStatus.c_str () );
}

void RivalsInterface::Create ()
{
    if ( IsVisible () ) return;
    int w = 640, h = 490;
    EclRegisterButton ( 20, 80, w, h, "", "", "ri_b3rivals_bg" );
    EclRegisterButtonCallbacks ( "ri_b3rivals_bg", button_draw, NULL, NULL, NULL );
    EclRegisterButton ( 40, 100, 590, 18, UT ( "rivals.ui.title", "RIVAL HACKERS" ), UT ( "rivals.ui.close", "Close" ), "ri_b3rivals_title" );
    EclRegisterButtonCallbacks ( "ri_b3rivals_title", textbutton_draw, CloseRivals, button_click, button_highlight );
    RivalText ( "ri_b3rivals_help", 40, 125, 590, UT ( "rivals.ui.help", "Accept contracts before the claim window closes. Counter_Trace attacks to find a rival's home server." ) );
    RivalText ( "ri_b3rivals_status", 40, 515, 590, g_rivalStatus );
    RebuildRivals ();
}
void RivalsInterface::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveRows ();
    EclRemoveButton ( "ri_b3rivals_bg" ); EclRemoveButton ( "ri_b3rivals_title" );
    EclRemoveButton ( "ri_b3rivals_help" ); EclRemoveButton ( "ri_b3rivals_status" );
    LocalInterfaceScreen::Remove ();
}
void RivalsInterface::Update () {}
bool RivalsInterface::IsVisible () { return EclGetButton ( "ri_b3rivals_title" ) != NULL; }
int RivalsInterface::ScreenID () { return SCREEN_RI_RIVALS; }

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_RIVALS, RivalsInterface );
static const RiHudButton kRivalsButton = { "ri_b3rivals_open", "Rivals", "Persistent rival hackers", NULL, NULL, NULL, SCREEN_RI_RIVALS, NULL, NULL, 35 };
RI_REGISTER_HUD_BUTTON ( kRivalsButton );
