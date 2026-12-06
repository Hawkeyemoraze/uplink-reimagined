// ReImagined (C6 opening): background choice, save block and day-one event counters.
#include "stdafx.h"

#include <stdio.h>
#include <string.h>

#include <string>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/person.h"
#include "world/computer/databank.h"

#include "reimagined/endgame/endgame.h"
#include "reimagined/cond/cond.h"
#include "reimagined/cond/cond_game.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/localization/localization.h"
#include "reimagined/opening/opening.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"

#include "mmgr.h"

namespace {

RiOpeningData g_data;
bool g_loaded = false;
int g_pending = 0;
int g_px = 0, g_py = 0;
void (*g_draw) ( Button *, bool, bool ) = NULL;

struct State
{
    State () : applied ( false ) {}
    std::string background;
    bool applied;
};
State g_state;

void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiOpeningMerge ( root, source, g_data, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

int SoftwareType ( const std::string &type )
{
    if ( type == "fileutil" ) return SOFTWARETYPE_FILEUTIL;
    if ( type == "security" ) return SOFTWARETYPE_SECURITY;
    if ( type == "cracker" || type == "crackers" ) return SOFTWARETYPE_CRACKERS;
    if ( type == "bypasser" ) return SOFTWARETYPE_BYPASSER;
    if ( type == "lantool" ) return SOFTWARETYPE_LANTOOL;
    return SOFTWARETYPE_OTHER;
}

void State_Reset () { g_state = State (); }
void State_Save ( FILE *f )
{
    RiWriteStr ( f, g_state.background );
    RiWriteInt ( f, g_state.applied ? 1 : 0 );
}
bool State_Load ( FILE *f, int )
{
    State s;
    int applied = 0;
    if ( !RiReadStr ( f, s.background, 64 ) || !RiReadInt ( f, applied ) ) return false;
    s.applied = applied != 0;
    g_state = s;
    return true;
}
RI_REGISTER_SAVE_EXTENSION ( "C6.opening", 1, State_Save, State_Load, State_Reset );

bool C_ServerExists ( const RiJson &a, const RiCondContext *ctx )
{
    std::string server = RiCondArg ( a, "server", ctx );
    return !server.empty () && RiCondFindComputer ( server ) != NULL;
}
RI_REGISTER_COND ( "server_exists", C_ServerExists );

void Refresh ()
{
    Button *b = EclGetButton ( (char *) "ri_c6_background" );
    if ( !b ) return;
    std::string id = RiOpeningChoiceId ( g_pending );
    const RiOpeningBackgroundDef *bg = RiOpeningGetData ().Find ( id );
    std::string title = bg ? UT ( ( "reimagined.c6.background_" + id ).c_str (), bg->title.c_str () ) : UT ( "reimagined.c6.background_none", "None" );
    char caption [192];
    UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.c6.background", "Background: {1}" ), title.c_str () );
    EclRegisterCaptionChange ( (char *) "ri_c6_background", caption );
    std::string tip = bg ? UT ( ( "reimagined.c6.background_" + id + "_tip" ).c_str (), bg->tip.c_str () ) : UT ( "reimagined.c6.background_none_tip", "Start with the standard gateway software." );
    b->SetTooltip ( (char *) tip.c_str () );
}

void Click ( Button * ) { RiOpeningCyclePending (); Refresh (); }

} // namespace

const RiOpeningData &RiOpeningGetData ()
{
    if ( !g_loaded ) { g_loaded = true; RiForEachDataFile ( "data/opening/", DataFileFn, NULL ); }
    return g_data;
}

int RiOpeningChoiceCount () { return (int) RiOpeningGetData ().backgrounds.size () + 1; }
std::string RiOpeningChoiceId ( int index ) { return index > 0 && index < RiOpeningChoiceCount () ? RiOpeningGetData ().backgrounds [index - 1].id : ""; }
int RiOpeningPendingIndex () { return g_pending; }
void RiOpeningCyclePending () { g_pending = ( g_pending + 1 ) % RiOpeningChoiceCount (); }

void RiOpeningPanelCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) )
{
    RiOpeningPanelRemove ();
    g_px = x; g_py = y; g_draw = draw;
    EclRegisterButton ( x, y, 180, 20, (char *) "", (char *) "", (char *) "ri_c6_background" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_background", draw ? draw : textbutton_draw, Click, button_click, button_highlight );
    Refresh ();
}

void RiOpeningPanelRemove () { EclRemoveButton ( (char *) "ri_c6_background" ); }

void RiOpeningOnNewGame ()
{
    g_state = State ();
    std::string id = RiOpeningChoiceId ( g_pending );
    g_pending = 0;
    if ( !RiOpeningGetData ().Find ( id ) ) return;
    g_state.background = id;
    RiStatAdd ( ( "c6.background_" + id ).c_str (), 1 );
    RiStatAdd ( "c6.backgrounds_chosen", 1 );
}

void RiOpeningApplyBackground ()
{
    if ( g_state.applied || g_state.background.empty () || !game || !game->GetWorld () ) return;
    g_state.applied = true;
    const RiOpeningBackgroundDef *bg = RiOpeningGetData ().Find ( g_state.background );
    if ( !bg ) { printf ( "DATA : saved opening background \"%s\" is not defined\n", g_state.background.c_str () ); return; }
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( bg->money > 0 && RiEndgameVariant () != "nameless" ) player->ChangeBalance ( bg->money, (char *) UT ( "reimagined.c6.background_money", "Opening background" ) );
    for ( int i = 0; i < player->gateway.databank.GetDataSize (); ++i ) {
        Data *d = player->gateway.databank.GetDataFile ( i );
        if ( d && d->TYPE == DATATYPE_PROGRAM && bg->tool.name == d->title ) return;
    }
    Data *tool = new Data ();
    tool->SetTitle ( (char *) bg->tool.name.c_str () );
    tool->SetDetails ( DATATYPE_PROGRAM, bg->tool.size, 0, 0, (float) bg->tool.version, SoftwareType ( bg->tool.type ) );
    if ( !player->gateway.databank.PutData ( tool ) ) { delete tool; printf ( "ReImagined: no room for opening background tool\n" ); }
}

std::string RiOpeningBackground () { return g_state.background; }
std::string RiOpeningBackgroundTitle ()
{
    const RiOpeningBackgroundDef *bg = RiOpeningGetData ().Find ( g_state.background );
    if ( bg ) return UT ( ( "reimagined.c6.background_" + bg->id ).c_str (), bg->title.c_str () );
    return g_state.background.empty () ? UT ( "reimagined.c6.background_none", "None" ) : g_state.background;
}

void RiOpeningOnBankTransfer ( Person *person, int amount )
{
    if ( game && game->GetWorld () && person == game->GetWorld ()->GetPlayer () && amount > 0 ) RiStatAdd ( "c6.bank_transfers", 1 );
}
void RiOpeningOnSoftwarePurchase () { RiStatAdd ( "c6.upgrades_bought", 1 ); }
void RiOpeningOnHardwarePurchase () { RiStatAdd ( "c6.upgrades_bought", 1 ); }
