// ReImagined (B3): play-on after an ending, and New Game+. See ngplus.h.

#include "stdafx.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"

#include "reimagined/cond/cond.h"
#include "reimagined/cond/cond_game.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/endgame/endgame.h"           // ReImagined (E5): New Game+ variants, endings for the Hall of Agents
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"
#include "reimagined/story/story_game.h"

#include "mmgr.h"

namespace {

// ---- data/ngplus/*.json --------------------------------------------------------------------

struct PerkSoftware { std::string name; double version; int size; int type; };

struct Perk
{
    Perk () : money ( 0 ), ratingSteps ( 0 ) {}
    std::string id, title, tip;
    int money, ratingSteps;
    std::vector<PerkSoftware> software;
    std::vector<std::string>  links, flags;
};

std::vector<Perk> g_perks;
RiNgLevels        g_levels;
bool              g_dataLoaded = false;

int SoftwareType ( const std::string &name )
{
    if ( name == "fileutil" ) return SOFTWARETYPE_FILEUTIL;
    if ( name == "security" ) return SOFTWARETYPE_SECURITY;
    if ( name == "crackers" ) return SOFTWARETYPE_CRACKERS;
    if ( name == "bypasser" ) return SOFTWARETYPE_BYPASSER;
    if ( name == "lantool" )  return SOFTWARETYPE_LANTOOL;
    return SOFTWARETYPE_OTHER;
}

double Num ( const RiJson &j, const char *key, double def )
{
    const RiJson *v = j.Get ( key );
    return v && v->IsNumber () ? v->number : def;
}

void Strings ( const RiJson &j, const char *field, std::vector<std::string> &out )
{
    const RiJson *v = j.Get ( field );
    if ( v && v->IsArray () ) for ( size_t i = 0; i < v->items.size (); ++i ) if ( v->items [i].IsString () ) out.push_back ( v->items [i].string );
}

void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    const RiJson *ng = root.Get ( "ngplus" );
    if ( !ng || !ng->IsObject () ) { printf ( "DATA : %s: no \"ngplus\" object\n", source.c_str () ); return; }
    const RiJson *l = ng->Get ( "levels" );
    if ( l && l->IsObject () ) {
        g_levels.maxLevel = l->GetInt ( "max_level", g_levels.maxLevel );
        if ( g_levels.maxLevel < 1 ) g_levels.maxLevel = 1;
        if ( g_levels.maxLevel > 9 ) g_levels.maxLevel = 9;
        g_levels.traceSpeedPerLevel = Num ( *l, "trace_speed_per_level", g_levels.traceSpeedPerLevel );
        g_levels.securityPerLevel   = l->GetInt ( "security_per_level", g_levels.securityPerLevel );
        g_levels.paymentPerLevel    = Num ( *l, "payment_per_level", g_levels.paymentPerLevel );
        g_levels.aggressionPerLevel = Num ( *l, "aggression_per_level", g_levels.aggressionPerLevel );
    }
    const RiJson *perks = ng->Get ( "perks" );
    if ( perks && perks->IsArray () ) for ( size_t i = 0; i < perks->items.size (); ++i ) {
        const RiJson &p = perks->items [i];
        std::string id = p.GetString ( "id", "" );
        if ( id.empty () || id.find ( ' ' ) != std::string::npos ) { printf ( "DATA : %s: perk needs an \"id\" without spaces (skipped)\n", source.c_str () ); continue; }
        size_t at = 0;
        while ( at < g_perks.size () && g_perks [at].id != id ) ++at;
        if ( p.GetBool ( "remove", false ) ) { if ( at < g_perks.size () ) g_perks.erase ( g_perks.begin () + at ); continue; }
        Perk perk;
        perk.id = id;
        perk.title = p.GetString ( "title", id.c_str () );
        perk.tip = p.GetString ( "tip", "" );
        perk.money = p.GetInt ( "money", 0 );
        perk.ratingSteps = p.GetInt ( "rating_steps", 0 );
        Strings ( p, "links", perk.links );
        Strings ( p, "flags", perk.flags );
        const RiJson *sw = p.Get ( "software" );
        if ( sw && sw->IsArray () ) for ( size_t k = 0; k < sw->items.size (); ++k ) {
            const RiJson &s = sw->items [k];
            PerkSoftware ps;
            ps.name = s.GetString ( "name", "" );
            ps.version = Num ( s, "version", 1.0 );
            ps.size = s.GetInt ( "size", 1 );
            ps.type = SoftwareType ( s.GetString ( "type", "other" ) );
            if ( !ps.name.empty () && ps.name.size () < SIZE_DATA_TITLE && ps.size > 0 ) perk.software.push_back ( ps );
        }
        if ( at < g_perks.size () ) g_perks [at] = perk; else g_perks.push_back ( perk );
    }
}

void LoadData ()
{
    if ( g_dataLoaded ) return;
    g_dataLoaded = true;
    g_perks.clear ();
    g_levels = RiNgLevels ();
    RiForEachDataFile ( "data/ngplus/", DataFileFn, NULL );
}

const Perk *FindPerk ( const std::string &id )
{
    LoadData ();
    for ( size_t i = 0; i < g_perks.size (); ++i ) if ( g_perks [i].id == id ) return &g_perks [i];
    return NULL;
}

// ---- profile ---------------------------------------------------------------------------------

RiNgProfile g_profile;
bool        g_profileLoaded = false;

std::string ProfilePath () { return std::string ( app->userpath ) + "ngplus.txt"; }

// ---- this agent ------------------------------------------------------------------------------

struct State
{
    State () : level ( 0 ), perksApplied ( false ) {}
    int level;
    bool perksApplied;
    std::vector<std::string> perks, inherited;
    std::string previousHandle, previousEnding, previousDate;
};

State      g_state;
RiNgChoice g_choice;
int        g_adjusted = 0;

void State_Reset () { g_state = State (); }

void WriteList ( FILE *f, const std::vector<std::string> &v )
{
    RiWriteInt ( f, (int) v.size () );
    for ( size_t i = 0; i < v.size (); ++i ) RiWriteStr ( f, v [i] );
}

bool ReadList ( FILE *f, std::vector<std::string> &v )
{
    int n = 0;
    if ( !RiReadCount ( f, n, 64 ) ) return false;
    v.resize ( n );
    for ( int i = 0; i < n; ++i ) if ( !RiReadStr ( f, v [i] ) ) return false;
    return true;
}

void State_Save ( FILE *f )
{
    RiWriteInt ( f, g_state.level );
    RiWriteInt ( f, g_state.perksApplied ? 1 : 0 );
    WriteList ( f, g_state.perks );
    WriteList ( f, g_state.inherited );
    RiWriteStr ( f, g_state.previousHandle );
    RiWriteStr ( f, g_state.previousEnding );
    RiWriteStr ( f, g_state.previousDate );
}

bool State_Load ( FILE *f, int )
{
    State s;
    int applied = 0;
    if ( !RiReadInt ( f, s.level ) || !RiReadInt ( f, applied ) || !ReadList ( f, s.perks ) || !ReadList ( f, s.inherited ) ) return false;
    if ( !RiReadStr ( f, s.previousHandle ) || !RiReadStr ( f, s.previousEnding ) || !RiReadStr ( f, s.previousDate ) ) return false;
    if ( s.level < 0 || s.level > 9 ) return false;
    s.perksApplied = applied != 0;
    g_state = s;
    return true;
}

RI_REGISTER_SAVE_EXTENSION ( "B3.ngplus", 1, State_Save, State_Load, State_Reset );

bool Has ( const std::vector<std::string> &v, const std::string &s )
{
    for ( size_t i = 0; i < v.size (); ++i ) if ( v [i] == s ) return true;
    return false;
}

// ---- conditions --------------------------------------------------------------------------------
//   { "ngplus_level": { "min": 1 } }          this agent's New Game+ level (0 in an ordinary game)
//   { "ngplus_ending": "sinkhole" }           an earlier agent of this profile reached that ending
//   { "ngplus_perk": "contacts" }             this agent started with that perk

bool C_Level ( const RiJson &a, const RiCondContext * )
{
    if ( a.IsNumber () ) return g_state.level >= (int) a.number;
    if ( !a.IsObject () ) return g_state.level > 0;
    return g_state.level >= a.GetInt ( "min", 0 ) && g_state.level <= a.GetInt ( "max", 99 );
}
bool C_Ending ( const RiJson &a, const RiCondContext *ctx ) { return Has ( g_state.inherited, RiCondArg ( a, "id", ctx ) ); }
bool C_Perk   ( const RiJson &a, const RiCondContext *ctx ) { return Has ( g_state.perks, RiCondArg ( a, "id", ctx ) ); }

RI_REGISTER_COND ( "ngplus_level", C_Level );
RI_REGISTER_COND ( "ngplus_ending", C_Ending );
RI_REGISTER_COND ( "ngplus_perk", C_Perk );

struct EndingHook { EndingHook () { RiStorySetEndingHook ( RiNgEndingReached ); } };
EndingHook g_endingHook;

// Ordinary BBS contracts pay more at higher New Game+ levels (story missions scale through RiNgScalePayment).
double NgPay ( const RiMissionOffer &, Mission *, void * )
{
    return g_state.level <= 0 ? 1.0 : RiNgScalePayment ( 100000 ) / 100000.0;
}
RiMissionHookRegistrar g_ngPayHook ( "B3.ngplus", NULL, NgPay, NULL );

// ---- login screen panel ------------------------------------------------------------------------

int  g_px = 0, g_py = 0;
void (*g_draw) ( Button *, bool, bool ) = NULL;

void PerkName ( char *out, size_t size, int i ) { snprintf ( out, size, "ri_b3_ngperk %d", i ); }

void Refresh ()
{
    if ( !EclGetButton ( (char *) "ri_b3_ng" ) ) return;
    char caption [128], number [16];
    if ( g_choice.level <= 0 ) EclRegisterCaptionChange ( (char *) "ri_b3_ng", UT ( "reimagined.b3.ng_toggle_off", "New Game+: off" ) );
    else {
        snprintf ( number, sizeof ( number ), "%d", g_choice.level );
        UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.b3.ng_level", "New Game+: level {1}" ), number );
        EclRegisterCaptionChange ( (char *) "ri_b3_ng", caption );
    }
    for ( int i = 0; i < (int) g_perks.size (); ++i ) {
        char name [64];
        PerkName ( name, sizeof ( name ), i );
        if ( !EclGetButton ( name ) ) continue;
        std::string text = std::string ( Has ( g_choice.perks, g_perks [i].id ) ? "[x] " : "[  ] " ) + UT ( ( "reimagined.b3.ng_perk_" + g_perks [i].id ).c_str (), g_perks [i].title.c_str () );
        EclRegisterCaptionChange ( name, (char *) text.c_str () );
    }
}

void RemovePerkButtons ()
{
    for ( int i = 0; i < 16; ++i ) {
        char name [64];
        PerkName ( name, sizeof ( name ), i );
        EclRemoveButton ( name );
    }
}

void PerkClick ( Button *button )
{
    int i = -1;
    if ( !button || sscanf ( button->name, "ri_b3_ngperk %d", &i ) != 1 || i < 0 || i >= (int) g_perks.size () ) return;
    RiNgTogglePerk ( g_perks [i].id.c_str () );
    Refresh ();
}

void CreatePerkButtons ()
{
    RemovePerkButtons ();
    if ( g_choice.level <= 0 ) return;
    int n = (int) g_perks.size ();
    for ( int i = 0; i < n && i < 16; ++i ) {
        char name [64];
        PerkName ( name, sizeof ( name ), i );
        std::string tip = UT ( ( "reimagined.b3.ng_perk_" + g_perks [i].id + "_tip" ).c_str (), g_perks [i].tip.c_str () );
        EclRegisterButton ( g_px, g_py - 18 * ( n - i ), 130, 15, (char *) "", (char *) tip.c_str (), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, PerkClick, button_click, button_highlight );
    }
}

void ToggleClick ( Button * )
{
    int top = RiNgHighestLevel ( RiNgGetProfile (), g_levels );
    g_choice.level = g_choice.level >= top ? 0 : g_choice.level + 1;
    if ( g_choice.level == 0 ) g_choice.perks.clear ();
    CreatePerkButtons ();
    Refresh ();
    RiEndgameVariantPanelRefresh ();                        // ReImagined (E5): variant rules while New Game+ is on
}

Data *Program ( const PerkSoftware &s )
{
    Data *d = new Data ();
    d->SetTitle ( (char *) s.name.c_str () );
    d->SetDetails ( DATATYPE_PROGRAM, s.size, 0, 0, (float) s.version, s.type );
    return d;
}

} // namespace


// ---- this agent ----------------------------------------------------------------------------

int  RiNgLevel () { return g_state.level; }
bool RiNgHasPerk ( const char *id ) { return id && Has ( g_state.perks, id ); }
bool RiNgInheritedEnding ( const char *id ) { return id && Has ( g_state.inherited, id ); }
int  RiNgScalePayment ( int payment ) { LoadData (); return RiNgPayment ( payment, g_state.level, g_levels ); }
double RiNgAggressionScale () { LoadData (); return RiNgAggression ( g_state.level, g_levels ); }
int  RiNgComputersAdjusted () { return g_adjusted; }

// ---- profile -------------------------------------------------------------------------------

const RiNgProfile &RiNgGetProfile ()
{
    if ( !g_profileLoaded ) { g_profileLoaded = true; RiNgProfileRead ( ProfilePath (), g_profile ); }
    return g_profile;
}

void RiNgReloadProfile () { g_profileLoaded = false; RiNgGetProfile (); }

void RiNgEndingReached ( const char *id )
{
    if ( !id || !*id || !game || !game->GetWorld () ) return;
    RiDiffOnEnding ();                                  // ReImagined (C6): difficulty achievements
    RiEndgameOnEnding ();                               // ReImagined (E5): remember the score (Nameless keeps it)
    RiNgGetProfile ();
    World *world = game->GetWorld ();
    if ( RiNgProfileRecord ( g_profile, id, g_state.level, world->GetPlayer ()->handle, world->date.GetLongString () ) )
        if ( !RiNgProfileWrite ( ProfilePath (), g_profile ) ) printf ( "ReImagined ngplus: could not write %s\n", ProfilePath ().c_str () );

    // Endings that leave the agent alive: play on, and say that a new identity is on offer.
    if ( !RiStoryFlag ( "b3.postgame" ) || RiStoryFlag ( "b3.postgame_mail" ) ) return;
    RiStorySetFlag ( "b3.postgame_mail", 1 );
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) "internal@Uplink.net" );
    msg->SetSubject ( UT ( "reimagined.b3.postgame_mail_subject", "A quieter life, or a new one" ) );
    msg->SetBody ( UT ( "reimagined.b3.postgame_mail_body",
        "Agent,\n\n"
        "Your part in recent events is known to very few people, and Uplink Corporation intends to keep it that way. "
        "Your account remains open and the bulletin board is as busy as ever: you are welcome to carry on working.\n\n"
        "Some agents in your position prefer to start again. Should you ever register a new agent, the registration "
        "screen now offers New Game+: a new identity that begins with a little of what you learned, in a world that "
        "has learned something too. Nothing happens to this agent if you do.\n\n"
        "Uplink Corporation" ) );
    msg->Send ();
}

// ---- the choice on the login screen ------------------------------------------------------------

RiNgChoice &RiNgPendingChoice () { return g_choice; }
int RiNgPerkCount () { LoadData (); return (int) g_perks.size (); }
const char *RiNgPerkId ( int index ) { LoadData (); return index >= 0 && index < (int) g_perks.size () ? g_perks [index].id.c_str () : ""; }

bool RiNgTogglePerk ( const char *id )
{
    if ( !id || !FindPerk ( id ) ) return false;
    for ( size_t i = 0; i < g_choice.perks.size (); ++i )
        if ( g_choice.perks [i] == id ) { g_choice.perks.erase ( g_choice.perks.begin () + i ); return true; }
    if ( g_choice.level <= 0 || (int) g_choice.perks.size () >= RiNgPerkSlots ( RiNgGetProfile () ) ) return false;
    g_choice.perks.push_back ( id );
    return true;
}

// ---- a new game ----------------------------------------------------------------------------------

void RiNgOnNewGame ()
{
    LoadData ();
    g_adjusted = 0;
    g_state = State ();
    RiNgReloadProfile ();

    RiNgChoice choice = g_choice;
    g_choice = RiNgChoice ();                               // the choice is for one new agent
    int top = RiNgHighestLevel ( g_profile, g_levels );
    if ( choice.level <= 0 || top <= 0 || !game || !game->GetWorld () ) return;

    g_state.level = choice.level > top ? top : choice.level;
    int slots = RiNgPerkSlots ( g_profile );
    for ( size_t i = 0; i < choice.perks.size () && (int) g_state.perks.size () < slots; ++i )
        if ( FindPerk ( choice.perks [i] ) && !Has ( g_state.perks, choice.perks [i] ) ) g_state.perks.push_back ( choice.perks [i] );
    g_state.inherited.assign ( g_profile.endings.begin (), g_profile.endings.end () );
    g_state.previousHandle = g_profile.lastHandle;
    g_state.previousEnding = g_profile.lastEnding;
    g_state.previousDate   = g_profile.lastDate;
    RiStatAdd ( "b3.ngplus_agents", 1 );

    // The world at this level: faster traces and stronger security on corporate systems.
    World *world = game->GetWorld ();
    DArray <Computer *> *comps = world->computers.ConvertToDArray ();
    for ( int i = 0; i < comps->Size (); ++i ) {
        if ( !comps->ValidIndex ( i ) ) continue;
        Computer *c = comps->GetData ( i );
        if ( !c ) continue;
        if ( !( c->TYPE & ( COMPUTER_TYPE_INTERNALSERVICESMACHINE | COMPUTER_TYPE_CENTRALMAINFRAME | COMPUTER_TYPE_LAN | COMPUTER_TYPE_PUBLICBANKSERVER ) ) ) continue;
        if ( strcmp ( c->companyname, "Uplink" ) == 0 || strcmp ( c->companyname, "Government" ) == 0 ) continue;
        bool changed = false;
        int speed = RiNgTraceSpeed ( c->tracespeed, g_state.level, g_levels );
        if ( speed != c->tracespeed ) { c->SetTraceSpeed ( speed ); changed = true; }
        for ( int k = 0; k < c->security.NumSystems (); ++k ) {
            SecuritySystem *sys = c->security.GetSystem ( k );
            if ( !sys ) continue;
            int level = RiNgSecurityLevel ( sys->level, g_state.level, g_levels );
            if ( level != sys->level ) { sys->SetLevel ( level ); changed = true; }
        }
        if ( changed ) ++g_adjusted;
    }
    delete comps;

    // A quiet nod: the simulation cluster has a run log about the previous agent.
    Computer *halcyon = RiCondFindComputer ( "HALCYON-7 Simulation Cluster" );
    if ( halcyon && !g_state.previousHandle.empty () ) {
        std::string title = ( "RUN " + g_state.previousHandle + " / " + g_state.previousEnding ).substr ( 0, SIZE_DATA_TITLE - 1 );
        Data *log = new Data ();
        log->SetTitle ( (char *) title.c_str () );
        log->SetDetails ( DATATYPE_DATA, 2, 0, 0 );
        if ( !halcyon->databank.PutData ( log ) ) {
            halcyon->databank.SetSize ( halcyon->databank.GetSize () + 8 );
            if ( !halcyon->databank.PutData ( log ) ) delete log;
        }
    }
}

void RiNgApplyPerks ()
{
    RiEndgameOnRegistered ();                               // ReImagined (E5): variant start and legacy bonus (any new agent)
    if ( g_state.level <= 0 || g_state.perksApplied || !game || !game->GetWorld () ) return;
    g_state.perksApplied = true;
    if ( RiEndgameSkipPerks () ) return;                    // ReImagined (E5): the Nameless variant starts without perks
    Player *player = game->GetWorld ()->GetPlayer ();

    for ( size_t i = 0; i < g_state.perks.size (); ++i ) {
        const Perk *perk = FindPerk ( g_state.perks [i] );
        if ( !perk ) continue;
        if ( perk->money != 0 ) player->ChangeBalance ( perk->money, UT ( "reimagined.b3.ng_money_reason", "Transfer from a closed account" ) );
        for ( size_t k = 0; k < perk->software.size (); ++k ) {
            Data *d = Program ( perk->software [k] );
            if ( !player->gateway.databank.PutData ( d ) ) { delete d; printf ( "ReImagined ngplus: no room for %s\n", perk->software [k].name.c_str () ); }
        }
        for ( size_t k = 0; k < perk->links.size (); ++k ) {
            Computer *c = RiCondFindComputer ( perk->links [k] );
            if ( c && !player->HasLink ( c->ip ) ) player->GiveLink ( c->ip );
        }
        for ( size_t k = 0; k < perk->flags.size (); ++k ) RiStorySetFlag ( perk->flags [k].c_str (), 1 );
        if ( perk->ratingSteps > 0 ) player->rating.SetUplinkRating ( 1 + perk->ratingSteps );
    }
}

// ---- login screen ----------------------------------------------------------------------------------

void RiNgPanelCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) )
{
    LoadData ();
    RiNgPanelRemove ();
    g_px = x; g_py = y; g_draw = draw;
    RiNgReloadProfile ();
    if ( RiNgHighestLevel ( g_profile, g_levels ) <= 0 ) { g_choice = RiNgChoice (); return; }      // no ending yet: nothing shown

    EclRegisterButton ( x, y, 130, 20, (char *) "", UT ( "reimagined.b3.ng_toggle_tip", "New agents start in New Game+: a harder world, with perks earned by your earlier endings. Click to change the level." ), (char *) "ri_b3_ng" );
    EclRegisterButtonCallbacks ( (char *) "ri_b3_ng", draw ? draw : textbutton_draw, ToggleClick, button_click, button_highlight );
    CreatePerkButtons ();
    Refresh ();
    RiEndgameVariantPanelRefresh ();                        // ReImagined (E5)
}

void RiNgPanelRefresh () { if ( g_draw || g_px || g_py ) RiNgPanelCreate ( g_px, g_py, g_draw ); }

void RiNgPanelRemove ()
{
    EclRemoveButton ( (char *) "ri_b3_ng" );
    RemovePerkButtons ();
}
