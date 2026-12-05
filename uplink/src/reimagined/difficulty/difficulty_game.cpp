// ReImagined (C6): difficulty in the running game. See difficulty_game.h.

#include "stdafx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"
#include "game/game.h"
#include "world/world.h"
#include "world/generator/numbergenerator.h"
#include "world/computer/computer.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"

#include "reimagined/cond/cond.h"
#include "reimagined/cond/cond_game.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/endgame/endgame.h"           // ReImagined (E5): New Game+ variants layer over the table
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

namespace {

RiDiffData g_data;
bool       g_loaded = false;

void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiDiffDataMerge ( root, source, g_data, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

// ---- this agent (save block "C6.difficulty", version 1) ----------------------------------------

struct State
{
    State () : lowered ( false ) {}
    std::string preset;                 // "" = Agent without a block
    bool lowered;
    RiDiffTable table;                  // empty until latched
};

State g_state;
std::map<std::string, float> g_custom;
bool g_customLoaded = false;

void Apply ()
{
    const RiDiffData &data = RiDiffGetData ();
    if ( g_state.preset.empty () ) { RiDiffReset (); return; }
    RiDiffSetTable ( g_state.table, g_state.preset.c_str (), RiDiffRank ( data, g_state.preset, g_state.table ) );
}

void State_Reset () { g_state = State (); RiDiffReset (); }

void State_Save ( FILE *f )
{
    RiWriteStr ( f, g_state.preset );
    RiWriteInt ( f, g_state.lowered ? 1 : 0 );
    RiWriteInt ( f, (int) g_state.table.size () );
    for ( RiDiffTable::const_iterator it = g_state.table.begin (); it != g_state.table.end (); ++it ) {
        RiWriteStr ( f, it->first );
        RiWriteInt ( f, (int) floorf ( it->second * 1000.0f + 0.5f ) );
    }
}

bool State_Load ( FILE *f, int )
{
    State s;
    int lowered = 0, n = 0;
    if ( !RiReadStr ( f, s.preset, 64 ) || !RiReadInt ( f, lowered ) || !RiReadCount ( f, n, 256 ) ) return false;
    s.lowered = lowered != 0;
    for ( int i = 0; i < n; ++i ) {
        std::string k;
        int v = 0;
        if ( !RiReadStr ( f, k, 64 ) || !RiReadInt ( f, v ) ) return false;
        s.table [k] = v / 1000.0f;
    }
    if ( s.preset.empty () ) return false;
    g_state = s;
    Apply ();
    return true;
}

RI_REGISTER_SAVE_EXTENSION ( "C6.difficulty", 1, State_Save, State_Load, State_Reset );

// ---- conditions ----------------------------------------------------------------------------------
//   { "difficulty": { "min": "veteran" } }     (cond.cpp, through RiCondSetDifficultyProvider)
//   { "difficulty_lowered": true }             this agent lowered the difficulty at some point

bool C_Lowered ( const RiJson &a, const RiCondContext * )
{
    bool want = a.IsBool () ? a.boolean : true;
    return g_state.lowered == want;
}
RI_REGISTER_COND ( "difficulty_lowered", C_Lowered );

int ProvideRank () { return RiDiffRankNow (); }
struct ProviderHook { ProviderHook () { RiCondSetDifficultyProvider ( ProvideRank ); } };
ProviderHook g_providerHook;

std::string CustomPath () { return std::string ( app->userpath ) + "difficulty_custom.txt"; }

} // namespace


const RiDiffData &RiDiffGetData ()
{
    if ( !g_loaded ) {
        g_loaded = true;
        RiForEachDataFile ( "data/difficulty/", DataFileFn, NULL );
        if ( !g_data.FindPreset ( "agent" ) ) { RiDiffPresetDef a; a.id = "agent"; a.label = "Agent"; a.rank = 1; g_data.presets.push_back ( a ); }
    }
    return g_data;
}

// ---- the choices -------------------------------------------------------------------------------------

namespace {
std::vector<std::string> Order ()
{
    const RiDiffData &d = RiDiffGetData ();
    std::vector<const RiDiffPresetDef *> p;
    for ( size_t i = 0; i < d.presets.size (); ++i ) p.push_back ( &d.presets [i] );
    std::stable_sort ( p.begin (), p.end (), []( const RiDiffPresetDef *a, const RiDiffPresetDef *b ) { return a->rank < b->rank; } );
    std::vector<std::string> out;
    for ( size_t i = 0; i < p.size (); ++i ) out.push_back ( p [i]->id );
    out.push_back ( "custom" );
    return out;
}
}

int RiDiffChoiceCount () { return (int) Order ().size (); }
std::string RiDiffChoiceId ( int index ) { std::vector<std::string> o = Order (); return index >= 0 && index < (int) o.size () ? o [index] : std::string ( "agent" ); }

std::string RiDiffChoiceLabel ( const std::string &id )
{
    const RiDiffData &d = RiDiffGetData ();
    const RiDiffPresetDef *p = d.FindPreset ( id );
    std::string english = id == "custom" ? "Custom" : p ? p->label : id;
    return UT ( ( "reimagined.c6.diff_" + id ).c_str (), english.c_str () );
}

std::string RiDiffChoiceTip ( const std::string &id )
{
    const char *english = "A difficulty preset.";
    if ( id == "story" )   english = "Slower traces, better pay, gentler rivals. For the story.";
    if ( id == "agent" )   english = "The original game, exactly as it was.";
    if ( id == "veteran" ) english = "Faster traces, tougher systems, leaner pay.";
    if ( id == "elite" )   english = "Fast traces, hard systems, hungry rivals. No mercy.";
    if ( id == "custom" )  english = "Set every knob yourself. Click again to edit.";
    return UT ( ( "reimagined.c6.diff_" + id + "_tip" ).c_str (), english );
}

std::string RiDiffKnobLabel ( const RiDiffKnobDef &k )
{
    return k.key.empty () ? k.label : std::string ( UT ( k.key.c_str (), k.label.c_str () ) );
}

// ---- the login choice ------------------------------------------------------------------------------------

int RiDiffPendingIndex ()
{
    std::vector<std::string> o = Order ();
    int agent = 0;
    for ( size_t i = 0; i < o.size (); ++i ) if ( o [i] == "agent" ) agent = (int) i;
    if ( !app || !app->GetOptions () || !app->GetOptions ()->GetOption ( "game_difficulty" ) ) return agent;
    int v = app->GetOptions ()->GetOptionValue ( "game_difficulty" );
    return v < 0 || v >= (int) o.size () ? agent : v;
}

void RiDiffSetPendingIndex ( int index )
{
    if ( app && app->GetOptions () ) app->GetOptions ()->SetOptionValue ( "game_difficulty", index );
}

std::map<std::string, float> &RiDiffPendingCustom ()
{
    if ( !g_customLoaded ) {
        g_customLoaded = true;
        std::string text;
        if ( app && RiReadWholeFile ( CustomPath ().c_str (), text ) ) RiDiffTableFromText ( text, g_custom );
        RiDiffTable t = RiDiffResolve ( RiDiffGetData (), "agent" );
        RiDiffApplyCustom ( RiDiffGetData (), t, g_custom );       // clamps; fills in every knob
        g_custom = t;
    }
    return g_custom;
}

void RiDiffCustomReset ()
{
    g_customLoaded = true;
    g_custom = RiDiffResolve ( RiDiffGetData (), "agent" );
}

void RiDiffCustomSave ()
{
    if ( !app ) return;
    FILE *f = fopen ( CustomPath ().c_str (), "wb" );
    if ( !f ) return;
    std::string text = RiDiffTableToText ( g_custom );
    fwrite ( text.data (), 1, text.size (), f );
    fclose ( f );
}

void RiDiffOnNewGame ()
{
    const RiDiffData &data = RiDiffGetData ();
    RiEndgameOnNewGame ();                                  // ReImagined (E5): latch the New Game+ variant and legacy choice
    std::string id = RiDiffChoiceId ( RiDiffPendingIndex () );
    g_state = State ();
    g_state.preset = id;
    g_state.table = RiDiffResolve ( data, id );
    if ( id == "custom" ) RiDiffApplyCustom ( data, g_state.table, RiDiffPendingCustom () );
    RiEndgameOverlayTable ( g_state.table );                // ReImagined (E5): the variant's knobs over the preset
    Apply ();
    RiDiffAdjustSecurity ();
    RiStatAdd ( ( "c6.agents_" + id ).c_str (), 1 );
}

// ---- this agent -------------------------------------------------------------------------------------------

std::string RiDiffAgentPreset () { return g_state.preset.empty () ? std::string ( "agent" ) : g_state.preset; }
bool RiDiffAgentLowered () { return g_state.lowered; }

std::string RiDiffLowerTargetId ()
{
    if ( g_state.preset.empty () ) return RiDiffLowerTarget ( RiDiffGetData (), "agent", RiDiffResolve ( RiDiffGetData (), "agent" ) );
    return RiDiffLowerTarget ( RiDiffGetData (), g_state.preset, g_state.table );
}

bool RiDiffLower ()
{
    std::string to = RiDiffLowerTargetId ();
    if ( to.empty () ) return false;
    g_state.preset = to;
    g_state.table = RiDiffResolve ( RiDiffGetData (), to );
    RiEndgameOverlayTable ( g_state.table );                // ReImagined (E5): a variant stays layered over the new preset
    g_state.lowered = true;
    Apply ();
    RiStatAdd ( "c6.lowered", 1 );
    return true;
}

// ReImagined (E5): the latched table, and the one-time raise (eligibility lives in endgame/).
const RiDiffTable &RiDiffAgentTable ()
{
    static RiDiffTable agent;
    if ( !g_state.preset.empty () ) return g_state.table;
    agent = RiDiffResolve ( RiDiffGetData (), "agent" );
    return agent;
}

bool RiDiffRaiseTo ( const std::string &presetId )
{
    if ( !RiDiffGetData ().FindPreset ( presetId ) ) return false;
    g_state.preset = presetId;
    g_state.table = RiDiffResolve ( RiDiffGetData (), presetId );
    RiEndgameOverlayTable ( g_state.table );
    Apply ();
    RiStatAdd ( "c6.raised", 1 );
    return true;
}

// ---- rival agents --------------------------------------------------------------------------------------------

// Below 1.0 an NPC agent's attempt at a mission sometimes fails (the contract is dropped, nothing happens).
// At 1.0 or more they never fail, as in the original, and no random number is drawn.
bool RiDiffNpcAttemptFails ()
{
    float k = RiDiff ( "npc_agent_skill" );
    if ( k >= 1.0f ) return false;
    return NumberGenerator::RandomNumber ( 1000 ) >= (int) ( k * 1000.0f );
}

// ---- the world at this difficulty --------------------------------------------------------------------------------

// New worlds only: corporate systems get their security levels moved, the same systems New Game+ touches.
int RiDiffAdjustSecurity ()
{
    int add = RiDiffAdd ( "security_level" );
    if ( add == 0 || !game || !game->GetWorld () ) return 0;
    int changed = 0;
    DArray <Computer *> *comps = game->GetWorld ()->computers.ConvertToDArray ();
    for ( int i = 0; i < comps->Size (); ++i ) {
        if ( !comps->ValidIndex ( i ) ) continue;
        Computer *c = comps->GetData ( i );
        if ( !c ) continue;
        if ( !( c->TYPE & ( COMPUTER_TYPE_INTERNALSERVICESMACHINE | COMPUTER_TYPE_CENTRALMAINFRAME | COMPUTER_TYPE_LAN | COMPUTER_TYPE_PUBLICBANKSERVER ) ) ) continue;
        if ( strcmp ( c->companyname, "Uplink" ) == 0 || strcmp ( c->companyname, "Government" ) == 0 ) continue;
        bool touched = false;
        for ( int k = 0; k < c->security.NumSystems (); ++k ) {
            SecuritySystem *sys = c->security.GetSystem ( k );
            if ( !sys ) continue;
            int level = RiDiffSecurityLevel ( sys->level, add );
            if ( level != sys->level ) { sys->SetLevel ( level ); touched = true; }
        }
        if ( touched ) ++changed;
    }
    delete comps;
    return changed;
}

// ---- ordinary contracts ---------------------------------------------------------------------------------------------

namespace {
double DiffPay ( const RiMissionOffer &, Mission *, void * ) { return RiDiff ( "payment" ); }
RiMissionHookRegistrar g_payHook ( "C6.difficulty", NULL, DiffPay, NULL );
}

// ---- endings and achievements ---------------------------------------------------------------------------------------

// Called when any storyline ending is reached. Feeds the "By the book" and "Elite" achievements.
void RiDiffOnEnding ()
{
    int rank = RiDiffRankNow ();
    if ( rank >= 1 ) RiStatAdd ( "c6.ending_agent_or_harder", 1 );
    if ( rank >= 3 && !g_state.lowered ) RiStatAdd ( "c6.ending_elite", 1 );
}
