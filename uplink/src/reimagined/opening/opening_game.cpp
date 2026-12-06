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
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/player.h"
#include "world/person.h"
#include "world/computer/databank.h"

#include "reimagined/endgame/endgame.h"
#include "reimagined/cond/cond.h"
#include "reimagined/cond/cond_game.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/endgame/endgame.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/story/actions.h"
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

// ---- ReImagined: the background's recurring effects --------------------------------------
// The % bonus is a multiplier on a difficulty knob, read through RiDiff, so it works wherever that
// knob is used for the whole game. Perks apply on the Story preset only and set "c6.perk.<id>" flags
// that the background's storyline (data/story/bg_*.json) reads for later beats.

bool PerksOn () { return RiStoryFlag ( "c6.perks_on" ); }

float Scale ( const char *knob )
{
    if ( g_state.background.empty () || !knob ) return 1.0f;
    const RiOpeningBackgroundDef *bg = g_data.Find ( g_state.background );
    if ( !bg ) return 1.0f;
    float v = 1.0f;
    std::map<std::string, float>::const_iterator it = bg->stats.find ( knob );
    if ( it != bg->stats.end () ) v *= it->second;
    if ( PerksOn () ) for ( size_t i = 0; i < bg->perks.size (); ++i ) {
        it = bg->perks [i].stats.find ( knob );
        if ( it != bg->perks [i].stats.end () ) v *= it->second;
    }
    return v;
}

struct ScaleInstaller { ScaleInstaller () { RiDiffAddScaleProvider ( Scale ); } };
ScaleInstaller g_installScale;

// { "grant_shares": { "count": 2, "shares": 20 } }: free shares in tradeable, unprotected, non-bank companies.
void A_GrantShares ( const RiJson &a, RiActionContext & )
{
    if ( !game || !game->GetWorld () || !a.IsObject () ) return;
    int count = a.GetInt ( "count", 1 ), shares = a.GetInt ( "shares", 10 );
    Player *player = game->GetWorld ()->GetPlayer ();
    RiMarket &market = RiMarketGet ();
    for ( int i = 0; i < market.NumCompanies () && count > 0; ++i ) {
        const RiMktCompany *mc = market.GetCompany ( i );
        if ( !mc || mc->isBank || mc->isProtected || !mc->IsTrading () ) continue;
        Company *c = game->GetWorld ()->GetCompany ( (char *) mc->name.c_str () );
        if ( !c || player->NumSharesOwned ( (char *) mc->name.c_str () ) > 0 ) continue;
        int cost = shares * c->GetSharePrice ();
        player->ChangeBalance ( cost, "Opening background" );          // Player::TradeShares charges, so credit the cost first
        player->TradeShares ( (char *) mc->name.c_str (), shares );
        --count;
    }
}
RI_REGISTER_ACTION ( "grant_shares", A_GrantShares );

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
    EclRegisterButton ( x, y, 360, 20, (char *) "", (char *) "", (char *) "ri_c6_background" );
    EclRegisterButtonCallbacks ( (char *) "ri_c6_background", draw ? draw : textbutton_draw, Click, button_click, button_highlight );
    Refresh ();
}

void RiOpeningPanelRemove () { EclRemoveButton ( (char *) "ri_c6_background" ); }

void RiOpeningOnNewGame ()
{
    g_state = State ();
    g_pending = 0;
}

void RiOpeningRegistrationCreate ( const char *screenSubtitle )
{
    if ( !screenSubtitle || strcmp ( screenSubtitle, "Create your agent profile" ) != 0 ) return;
    RiOpeningPanelCreate ( 80, 230, button_draw );
}

void RiOpeningApplyBackground ()
{
    if ( !game || !game->GetWorld () ) return;
    if ( !g_state.applied && g_state.background.empty () ) {                // latch the registration screen's choice, once
        std::string pick = RiOpeningChoiceId ( g_pending );
        g_pending = 0;
        if ( RiOpeningGetData ().Find ( pick ) ) {
            g_state.background = pick;
            RiStatAdd ( ( "c6.background_" + pick ).c_str (), 1 );
            RiStatAdd ( "c6.backgrounds_chosen", 1 );
        }
    }
    if ( g_state.applied || g_state.background.empty () ) return;
    g_state.applied = true;
    const RiOpeningBackgroundDef *bg = RiOpeningGetData ().Find ( g_state.background );
    if ( !bg ) { printf ( "DATA : saved opening background \"%s\" is not defined\n", g_state.background.c_str () ); return; }
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( bg->money > 0 && !RiEndgameSkipPerks () ) player->ChangeBalance ( bg->money, (char *) UT ( "reimagined.c6.background_money", "Opening background" ) );
    RiStorySetFlag ( ( "c6.bg." + bg->id ).c_str (), 1 );                   // ReImagined: the background's storyline reads these
    if ( strcmp ( RiDiffPreset (), "story" ) == 0 && !RiEndgameSkipPerks () ) {                      // perks: Story preset only
        RiStorySetFlag ( "c6.perks_on", 1 );
        for ( size_t p = 0; p < bg->perks.size (); ++p ) {
            const RiOpeningPerk &perk = bg->perks [p];
            RiStorySetFlag ( ( "c6.perk." + perk.id ).c_str (), 1 );
            if ( perk.money > 0 ) player->ChangeBalance ( perk.money, (char *) UT ( "reimagined.c6.perk_money", "Background perk" ) );
            for ( size_t k = 0; k < perk.software.size (); ++k ) {
                Data *d = new Data ();
                d->SetTitle ( (char *) perk.software [k].name.c_str () );
                d->SetDetails ( DATATYPE_PROGRAM, perk.software [k].size, 0, 0, (float) perk.software [k].version, SoftwareType ( perk.software [k].type ) );
                if ( !player->gateway.databank.PutData ( d ) ) delete d;
            }
            for ( size_t k = 0; k < perk.links.size (); ++k ) {
                Computer *c = RiCondFindComputer ( perk.links [k] );
                if ( c && !player->HasLink ( c->ip ) ) player->GiveLink ( c->ip );
            }
            for ( size_t k = 0; k < perk.flags.size (); ++k ) RiStorySetFlag ( perk.flags [k].c_str (), 1 );
            if ( perk.ratingSteps > 0 ) player->rating.SetUplinkRating ( 1 + perk.ratingSteps );
        }
    }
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
