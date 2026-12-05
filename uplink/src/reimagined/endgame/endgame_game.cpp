// ReImagined (E5): endgame goals and New Game+ variants in the running game. See endgame.h.

#include "stdafx.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "mainmenu/mainmenu.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"

#include "reimagined/cond/cond.h"
#include "reimagined/cond/cond_game.h"
#include "reimagined/core/hooks.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/endgame/endgame.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market_game.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"
#include "reimagined/world/worldstate.h"

#include "mmgr.h"

namespace {

// ---- data -------------------------------------------------------------------------------------------

RiEgData g_data;
bool     g_dataLoaded = false;

void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiEgMerge ( root, source, g_data, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

// ---- profile ------------------------------------------------------------------------------------------

RiEgProfile g_profile;
bool        g_profileLoaded = false;

std::string ProfilePath () { return std::string ( app->userpath ) + "endgame.txt"; }

void WriteProfile ()
{
    if ( !RiEgProfileWrite ( ProfilePath (), g_profile ) ) printf ( "ReImagined endgame: could not write %s\n", ProfilePath ().c_str () );
}

// ---- this agent (save block "E5.endgame", version 1) -------------------------------------------------

struct State
{
    State () : initialised ( false ), applied ( false ), raised ( false ), title ( -1 ), bestRank ( 0 ) {}
    bool initialised;                   // titles and overtakes already counted (an old save is caught up silently)
    bool applied;                       // variant start and legacy bonus applied at registration
    bool raised;
    int  title;                         // highest title announced
    int  bestRank;                      // 0: not ranked yet
    std::string variant, legacy;
    std::vector<std::string> overtaken; // notable personas the Daemon has remarked on
};

State g_state;
int   g_pendingVariant = 0;
int   g_pendingLegacy  = 0;
long long g_lastHour   = -1;

void State_Reset () { g_state = State (); g_lastHour = -1; }

void State_Save ( FILE *f )
{
    RiWriteInt ( f, ( g_state.initialised ? 1 : 0 ) | ( g_state.applied ? 2 : 0 ) | ( g_state.raised ? 4 : 0 ) );
    RiWriteInt ( f, g_state.title );
    RiWriteInt ( f, g_state.bestRank );
    RiWriteStr ( f, g_state.variant );
    RiWriteStr ( f, g_state.legacy );
    RiWriteInt ( f, (int) g_state.overtaken.size () );
    for ( size_t i = 0; i < g_state.overtaken.size (); ++i ) RiWriteStr ( f, g_state.overtaken [i] );
}

bool State_Load ( FILE *f, int )
{
    State s;
    int flags = 0, n = 0;
    if ( !RiReadInt ( f, flags ) || !RiReadInt ( f, s.title ) || !RiReadInt ( f, s.bestRank ) ) return false;
    if ( !RiReadStr ( f, s.variant, 64 ) || !RiReadStr ( f, s.legacy, 64 ) || !RiReadCount ( f, n, 256 ) ) return false;
    s.overtaken.resize ( n );
    for ( int i = 0; i < n; ++i ) if ( !RiReadStr ( f, s.overtaken [i], 64 ) ) return false;
    s.initialised = ( flags & 1 ) != 0;
    s.applied = ( flags & 2 ) != 0;
    s.raised = ( flags & 4 ) != 0;
    if ( s.title < -1 || s.title > 255 ) return false;
    g_state = s;
    g_lastHour = -1;
    return true;
}

RI_REGISTER_SAVE_EXTENSION ( "E5.endgame", 1, State_Save, State_Load, State_Reset );

bool Has ( const std::vector<std::string> &v, const std::string &s ) { return std::find ( v.begin (), v.end (), s ) != v.end (); }

Player *ThePlayer () { return game && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL; }

int PlayerScore () { Player *p = ThePlayer (); return p ? p->rating.uplinkscore : 0; }

void SendMail ( const char *subject, const char *body )
{
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) "rankings@Uplink.net" );
    msg->SetSubject ( (char *) subject );
    msg->SetBody ( (char *) body );
    msg->Send ();
}

int SoftwareType ( const std::string &name )
{
    if ( name == "fileutil" ) return SOFTWARETYPE_FILEUTIL;
    if ( name == "security" ) return SOFTWARETYPE_SECURITY;
    if ( name == "crackers" ) return SOFTWARETYPE_CRACKERS;
    if ( name == "bypasser" ) return SOFTWARETYPE_BYPASSER;
    if ( name == "lantool" )  return SOFTWARETYPE_LANTOOL;
    return SOFTWARETYPE_OTHER;
}

std::string TitleName ( const RiEgTitle &t ) { return UT ( ( "reimagined.e5.title_" + t.id ).c_str (), t.title.c_str () ); }

// ---- conditions ---------------------------------------------------------------------------------------
//   { "ngplus_variant": "burned" }          this agent started with that New Game+ variant
//   { "endgame_rank": { "max": 10 } }       the agent's place on the leaderboard right now

bool C_Variant ( const RiJson &a, const RiCondContext *ctx ) { return !g_state.variant.empty () && g_state.variant == RiCondArg ( a, "id", ctx ); }
bool C_Rank ( const RiJson &a, const RiCondContext * )
{
    int rank = RiEndgameRank ();
    if ( a.IsNumber () ) return rank <= (int) a.number;
    if ( !a.IsObject () ) return rank == 1;
    return rank >= a.GetInt ( "min", 1 ) && rank <= a.GetInt ( "max", 9999 );
}
RI_REGISTER_COND ( "ngplus_variant", C_Variant );
RI_REGISTER_COND ( "endgame_rank", C_Rank );

// ---- the game tick: once a game hour --------------------------------------------------------------------

void Tick ()
{
    if ( !game || !game->IsRunning () || !game->GetWorld () ) return;
    long long hour = RiMarketHourNow ();
    if ( hour == g_lastHour ) return;
    g_lastHour = hour;
    RiEndgameUpdate ();
}
RiTickRegistrar g_tick ( Tick, "E5.endgame" );

// ---- the Hall of Agents ------------------------------------------------------------------------------------

RiEgHallEntry MakeEntry ( const char *cause )
{
    RiEgHallEntry e;
    Player *p = ThePlayer ();
    e.cause = cause;
    if ( !p ) return e;
    e.handle = p->handle;
    e.score = p->rating.uplinkscore;
    e.balance = p->GetBalance ();
    e.systems = p->score_systemsfucked;
    e.people = p->score_peoplefucked;
    e.highsec = p->score_highsecurityhacks;
    e.days = (int) RiEndgameWorldDay ();
    e.ngLevel = RiNgLevel ();
    e.difficulty = RiDiffAgentPreset ();
    e.variant = g_state.variant;
    e.date = game->GetWorld ()->date.GetLongString ();
    return e;
}

void Remember ( int score, const std::string &handle )
{
    g_profile.lastScore = score;
    g_profile.lastHandle = handle;
}

} // namespace


// ---- data and profile ---------------------------------------------------------------------------------------

const RiEgData &RiEndgameData ()
{
    if ( !g_dataLoaded ) {
        g_dataLoaded = true;
        g_data = RiEgData ();
        RiForEachDataFile ( "data/endgame/", DataFileFn, NULL );
    }
    return g_data;
}

const RiEgProfile &RiEndgameProfile ()
{
    if ( !g_profileLoaded ) { g_profileLoaded = true; RiEgProfileRead ( ProfilePath (), g_profile ); }
    return g_profile;
}

void RiEndgameReloadProfile () { g_profileLoaded = false; RiEndgameProfile (); }

// ---- login choices ---------------------------------------------------------------------------------------------

int RiEndgameVariantCount () { return 1 + (int) RiEndgameData ().variants.size (); }
std::string RiEndgameVariantId ( int index )
{
    const RiEgData &d = RiEndgameData ();
    return index >= 1 && index <= (int) d.variants.size () ? d.variants [index - 1].id : std::string ( "standard" );
}
int  RiEndgamePendingVariant () { return g_pendingVariant >= 0 && g_pendingVariant < RiEndgameVariantCount () ? g_pendingVariant : 0; }
void RiEndgameSetPendingVariant ( int index ) { g_pendingVariant = index >= 0 && index < RiEndgameVariantCount () ? index : 0; }

int RiEndgameLegacyCount () { return 1 + (int) RiEndgameData ().legacy.size (); }
std::string RiEndgameLegacyId ( int index )
{
    const RiEgData &d = RiEndgameData ();
    return index >= 1 && index <= (int) d.legacy.size () ? d.legacy [index - 1].id : std::string ( "none" );
}
int  RiEndgamePendingLegacy () { return g_pendingLegacy >= 0 && g_pendingLegacy < RiEndgameLegacyCount () ? g_pendingLegacy : 0; }
void RiEndgameSetPendingLegacy ( int index ) { g_pendingLegacy = index >= 0 && index < RiEndgameLegacyCount () ? index : 0; }

// ---- a new game --------------------------------------------------------------------------------------------------

// Runs from RiDiffOnNewGame, after RiNgOnNewGame has latched the New Game+ level.
void RiEndgameOnNewGame ()
{
    g_state = State ();
    g_state.initialised = true;                 // a new agent: every title and overtake from here on is announced
    g_lastHour = -1;
    if ( RiNgLevel () > 0 && RiEndgamePendingVariant () > 0 ) g_state.variant = RiEndgameVariantId ( RiEndgamePendingVariant () );
    RiEndgameReloadProfile ();
    if ( g_profile.legacyAvailable && RiEndgamePendingLegacy () > 0 ) g_state.legacy = RiEndgameLegacyId ( RiEndgamePendingLegacy () );
    g_pendingVariant = 0;                       // the choices are for one new agent
    g_pendingLegacy = 0;
}

void RiEndgameOverlayTable ( RiDiffTable &table )
{
    if ( g_state.variant.empty () ) return;
    const RiEgVariant *v = RiEndgameData ().FindVariant ( g_state.variant );
    if ( v ) RiEgApplyVariant ( RiDiffGetData (), table, *v );
}

bool RiEndgameSkipPerks ()
{
    const RiEgVariant *v = g_state.variant.empty () ? NULL : RiEndgameData ().FindVariant ( g_state.variant );
    return v && v->noPerks;
}

// Runs once the agent's bank account and gateway exist (script 33, before New Game+ perks and the background).
void RiEndgameOnRegistered ()
{
    Player *player = ThePlayer ();
    if ( g_state.applied || !player ) return;
    g_state.applied = true;
    const RiEgData &d = RiEndgameData ();

    const RiEgVariant *v = g_state.variant.empty () ? NULL : d.FindVariant ( g_state.variant );
    if ( v ) {
        RiStatAdd ( ( "e5.variant_" + v->id ).c_str (), 1 );
        if ( v->heatFeds > 0 ) RiHeatRaiseTo ( "feds", v->heatFeds );
        if ( v->notoriety != 0 ) RiWorldAddNotoriety ( v->notoriety, "burned identity" );
        for ( size_t i = 0; i < v->flags.size (); ++i ) RiStorySetFlag ( v->flags [i].c_str (), 1 );
        if ( v->zeroMoney && player->GetBalance () != 0 )
            player->ChangeBalance ( -player->GetBalance (), UT ( "reimagined.e5.nameless_reason", "Loan withdrawn: no credit history" ) );
        if ( v->keepRating ) {
            RiEndgameProfile ();
            long long score = g_profile.lastScore >= 0 ? g_profile.lastScore : RiStatGet ( "a10.best_uplink_score" );
            if ( score > player->rating.uplinkscore ) {
                player->rating.uplinkscore = (int) score;
                player->rating.uplinkrating = RiEgGradeForScore ( (int) score );
                g_state.title = RiEgTitleIndex ( d, (int) score );      // titles the old identity already had are not announced again
            }
        }
    }

    const RiEgLegacyOption *o = g_state.legacy.empty () ? NULL : d.FindLegacy ( g_state.legacy );
    if ( o ) {
        RiStatAdd ( "e5.legacy_used", 1 );
        if ( o->money > 0 && !( v && v->zeroMoney ) )
            player->ChangeBalance ( o->money, UT ( "reimagined.e5.legacy_money_reason", "Transfer from a retired agent" ) );
        for ( size_t k = 0; k < o->software.size (); ++k ) {
            const RiEgSoftware &s = o->software [k];
            Data *data = new Data ();
            data->SetTitle ( (char *) s.name.c_str () );
            data->SetDetails ( DATATYPE_PROGRAM, s.size, 0, 0, (float) s.version, SoftwareType ( s.type ) );
            if ( !player->gateway.databank.PutData ( data ) ) delete data;
        }
        for ( size_t k = 0; k < o->links.size (); ++k ) {
            Computer *c = RiCondFindComputer ( o->links [k] );
            if ( c && !player->HasLink ( c->ip ) ) player->GiveLink ( c->ip );
        }
        RiEndgameReloadProfile ();
        g_profile.legacyAvailable = false;      // one-time
        g_profile.legacyFrom.clear ();
        WriteProfile ();
    }
}

// ---- this agent --------------------------------------------------------------------------------------------------

std::string RiEndgameVariant () { return g_state.variant; }
std::string RiEndgameLegacyUsed () { return g_state.legacy; }

double RiEndgameWorldDay ()
{
    if ( !game || !game->GetWorld () ) return 0.0;
    const long long start = ( ( 2010LL * 12 + ( 3 - 1 ) ) * 30 + ( 24 - 1 ) ) * 24;     // GAME_START_DATE, on the market's calendar
    double day = ( RiMarketHourNow () - start ) / 24.0;
    return day < 0.0 ? 0.0 : day;
}

std::vector<RiEgRow> RiEndgameStandings ()
{
    Player *p = ThePlayer ();
    return RiEgStandings ( RiEndgameData (), RiEndgameWorldDay (), PlayerScore (), p ? p->handle : "" );
}

int RiEndgameRank () { return RiEgPlayerRank ( RiEndgameStandings () ); }
int RiEndgameTitle () { return RiEgTitleIndex ( RiEndgameData (), PlayerScore () ); }

void RiEndgameUpdate ()
{
    Player *p = ThePlayer ();
    if ( !p ) return;
    const RiEgData &d = RiEndgameData ();
    std::vector<RiEgRow> rows = RiEndgameStandings ();
    int rank = RiEgPlayerRank ( rows );
    int score = PlayerScore ();
    bool announce = g_state.initialised;

    // Titles
    int title = RiEgTitleIndex ( d, score );
    for ( int i = g_state.title + 1; i <= title && i < (int) d.titles.size (); ++i ) {
        const RiEgTitle &t = d.titles [i];
        RiStatAdd ( ( "e5.title_" + t.id ).c_str (), 1 );
        if ( !announce ) continue;
        char subject [192], body [1024];
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.e5.title_mail_subject", "You are now known as \"{1}\"" ), TitleName ( t ).c_str () );
        std::string line = UT ( ( "reimagined.e5.title_" + t.id + "_line" ).c_str (), t.line.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.e5.title_mail_body",
                   "Agent,\n\n{1}\n\nAmong the agents we rank, you now carry the title {2}. It opens no doors and closes none: "
                   "it is simply what people call you. Your place on the leaderboard is on the Standing screen.\n\nUplink Rankings" ),
                   line.c_str (), TitleName ( t ).c_str () );
        SendMail ( subject, body );
    }
    if ( title > g_state.title ) g_state.title = title;

    // Overtakes of notable agents (the Script Daemon remarks), the top 10 and #1
    bool passedPlayer = false;
    for ( size_t i = 0; i < rows.size (); ++i ) {
        if ( rows [i].player ) { passedPlayer = true; continue; }
        if ( !passedPlayer ) continue;
        const RiEgPersona *persona = d.FindPersona ( rows [i].id );
        if ( !persona || !persona->notable || Has ( g_state.overtaken, persona->id ) ) continue;
        g_state.overtaken.push_back ( persona->id );
        if ( !announce ) continue;
        RiStatAdd ( "e5.notable_overtaken", 1 );
        char text [256];
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.e5.daemon_overtake", "we just passed {1} on the rankings. they will have noticed." ), rows [i].handle.c_str () );
        RiDaemonSay ( "e5.overtake", text );
    }
    if ( rank > 0 && rank <= 10 ) RiStatMax ( "e5.top10", 1 );
    if ( rank == 1 ) {
        RiStatMax ( "e5.rank_one", 1 );
        if ( announce && g_state.bestRank != 1 )
            RiDaemonSay ( "e5.rank_one", UT ( "reimagined.e5.daemon_rank_one", "number one. nobody on the board is rated higher than us. enjoy it while it lasts." ) );
    }
    if ( rank > 0 && ( g_state.bestRank == 0 || rank < g_state.bestRank ) ) g_state.bestRank = rank;
    g_state.initialised = true;
}

// ---- difficulty raise ------------------------------------------------------------------------------------------

std::string RiEndgameRaiseTargetId ()
{
    return RiEgRaiseTarget ( RiDiffGetData (), RiDiffAgentPreset (), RiDiffAgentTable () );
}

bool RiEndgameRaiseAllowed ()
{
    if ( !ThePlayer () ) return false;
    return RiEgRaiseAllowed ( RiEndgameData (), PlayerScore (), RiEndgameRank (), g_state.raised, !RiEndgameRaiseTargetId ().empty () );
}

bool RiEndgameRaised () { return g_state.raised; }

bool RiEndgameRaise ()
{
    if ( !RiEndgameRaiseAllowed () ) return false;
    if ( !RiDiffRaiseTo ( RiEndgameRaiseTargetId () ) ) return false;
    g_state.raised = true;
    RiStatAdd ( "e5.raised", 1 );
    return true;
}

// ---- the end of an agent -------------------------------------------------------------------------------------------

void RiEndgameOnEnding ()
{
    Player *p = ThePlayer ();
    if ( !p ) return;
    if ( !g_state.variant.empty () ) RiStatAdd ( ( "e5.ending_" + g_state.variant ).c_str (), 1 );
    RiEndgameReloadProfile ();
    Remember ( p->rating.uplinkscore, p->handle );
    WriteProfile ();
}

void RiEndgameOnDeath ( bool soft )
{
    if ( soft || !ThePlayer () ) return;        // a normal-mode agent lives on in the last autosave
    RiEndgameReloadProfile ();
    RiEgHallEntry e = MakeEntry ( "died" );
    g_profile.hall.push_back ( e );
    Remember ( e.score, e.handle );
    WriteProfile ();
}

RiEgHallEntry RiEndgameArchiveRetired ()
{
    RiEndgameReloadProfile ();
    RiEgHallEntry e = MakeEntry ( "retired" );
    g_profile.hall.push_back ( e );
    Remember ( e.score, e.handle );
    if ( RiEgLegacyEarned ( RiEndgameData (), e.score ) ) {
        g_profile.legacyAvailable = true;
        g_profile.legacyFrom = e.handle;
        RiStatAdd ( "e5.legacy_earned", 1 );
    }
    WriteProfile ();
    RiStatAdd ( "e5.retired", 1 );
    RiStatMax ( "e5.best_retired_score", e.score );
    RiStatsFlush ();
    return e;
}

bool RiEndgameRetire ()
{
    Player *p = ThePlayer ();
    if ( !p || !game->IsRunning () ) return false;
    RiEndgameArchiveRetired ();

    // Log off as the toolbar's exit does, then take the agent off the roster (copied to usersold/, never erased).
    char handle [SIZE_AGENT_HANDLE];
    UplinkStrncpy ( handle, p->handle, sizeof ( handle ) );
    p->GetConnection ()->Disconnect ();
    p->GetConnection ()->Reset ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
    app->SaveGame ( handle );
    game->SetGameSpeed ( GAMESPEED_PAUSED );
    app->RetireGame ( handle );
    EclReset ( app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
    app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );
    return true;
}
