// ReImagined (C6): smoke mode "difficulty".
//
//   uplink --smoketest=difficulty
//
// On the real login screen the Difficulty button cycles Agent, Veteran, Elite and the Custom
// knob list opens and closes. The new agent is created on Elite: knobs, hop time against the
// Agent table (about 1 / 1.5), harder systems, the achievement counters. Lowering goes one step
// to Veteran (never up), and the latched table, the lowered flag and the conditions survive the
// real save / log out / load round trip.

#include <string.h>

#include <map>
#include <string>

#include "eclipse.h"

#include "app/app.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/rating.h"
#include "world/computer/computer.h"

#include "reimagined/cond/cond.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/stats/lifestats.h"

namespace {

bool Fail ( std::string &error, const char *what ) { error = what; return false; }
#define NEED(cond, what)  do { if ( !(cond) ) return Fail ( error, what ); } while ( 0 )

bool Click ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || !b->HasMouseUpFunction () ) return false;
    b->MouseUp ();
    return true;
}

bool Cond ( const char *json )
{
    RiJson j; std::string e;
    return RiJsonParse ( json, j, e ) && RiCondCheck ( j, 0, "difficulty smoke" );
}

bool AtMenu ( std::string &error )
{
    NEED ( EclGetButton ( (char *) "ri_c6_diff" ), "no Difficulty button on the login screen" );
    NEED ( RiDiffChoiceId ( RiDiffPendingIndex () ) == "agent", "the default difficulty is not Agent" );
    NEED ( Click ( "ri_c6_diff" ) && RiDiffChoiceId ( RiDiffPendingIndex () ) == "veteran", "the button did not go to Veteran" );
    NEED ( Click ( "ri_c6_diff" ) && RiDiffChoiceId ( RiDiffPendingIndex () ) == "elite", "the button did not go to Elite" );
    NEED ( Click ( "ri_c6_diff" ) && RiDiffChoiceId ( RiDiffPendingIndex () ) == "custom" && RiDiffCustomPanelOpen (), "Custom did not open its knob list" );
    NEED ( EclGetButton ( (char *) "ri_c6_val 0" ) && EclGetButton ( (char *) "ri_c6_plus 0" ), "the knob list has no rows" );
    NEED ( Click ( "ri_c6_plus 0" ) && RiDiffPendingCustom () ["trace_speed"] > 1.04f, "a knob did not move" );
    NEED ( Click ( "ri_c6_reset" ) && RiDiffPendingCustom () ["trace_speed"] == 1.0f, "Reset to Agent did not reset" );
    NEED ( Click ( "ri_c6_done" ) && !RiDiffCustomPanelOpen (), "Done did not close the knob list" );
    NEED ( Click ( "ri_c6_diff" ) && RiDiffChoiceId ( RiDiffPendingIndex () ) == "story", "the list did not wrap to Story" );
    NEED ( Click ( "ri_c6_diff" ) && Click ( "ri_c6_diff" ) && Click ( "ri_c6_diff" ) && RiDiffChoiceId ( RiDiffPendingIndex () ) == "elite", "could not come back to Elite" );
    return true;
}

bool State ( std::string &error, const char *preset, float trace, bool lowered )
{
    NEED ( RiDiffAgentPreset () == preset && strcmp ( RiDiffPreset (), preset ) == 0, "wrong preset" );
    NEED ( RiDiff ( "trace_speed" ) == trace, "wrong trace_speed knob" );
    NEED ( RiDiffAgentLowered () == lowered, "wrong lowered flag" );
    NEED ( Cond ( "{ \"difficulty\": { \"min\": \"agent\" } }" ), "the difficulty condition is false" );
    NEED ( Cond ( "{ \"difficulty_lowered\": true }" ) == lowered, "the lowered condition is wrong" );
    return true;
}

bool AfterLoad ( std::string &error )
{
    if ( !State ( error, "veteran", 1.25f, true ) ) return false;
    NEED ( RiDiffAdd ( "security_level" ) == 1 && RiDiffLowerTargetId () == "agent", "the veteran table was not restored" );
    return true;
}

int Stage ( int, std::string &shot, std::string &error )
{
    (void) shot;
    if ( !State ( error, "elite", 1.75f, false ) ) return -1;
    if ( RiStatGet ( "c6.agents_elite" ) < 1 ) { error = "the elite agent was not counted"; return -1; }
    if ( RiDiffRankNow () != 3 || !Cond ( "{ \"difficulty\": { \"min\": \"elite\" } }" ) ) { error = "elite does not rank 3"; return -1; }

    // hop time on a real system, against the Agent table
    Computer *target = NULL;
    DArray <Computer *> *comps = game->GetWorld ()->computers.ConvertToDArray ();
    for ( int i = 0; i < comps->Size () && !target; ++i )
        if ( comps->ValidIndex ( i ) && comps->GetData ( i ) && comps->GetData ( i )->tracespeed >= 20 ) target = comps->GetData ( i );
    delete comps;
    if ( !target ) { error = "no system with a trace speed to compare"; return -1; }
    int elite = Player::TimeToTrace ( target->ip, target->ip );
    std::map<std::string, float> savedTable;
    RiDiffSet ( "trace_speed", 1.0f );
    int agent = Player::TimeToTrace ( target->ip, target->ip );
    RiDiffSet ( "trace_speed", 1.75f );
    RiSmokeLog ( "C6 hop time: agent %d s, elite %d s", agent, elite );
    double ratio = (double) elite / (double) agent;
    if ( agent <= 0 || ratio < 0.52 || ratio > 0.62 ) { error = "hop time on Elite is not about 1/1.75 of Agent"; return -1; }

    // rating_gain: the player's score gain follows the knob (and nobody else's)
    {
        Rating &rating = game->GetWorld ()->GetPlayer ()->rating;
        float oldGain = RiDiff ( "rating_gain" );
        RiDiffSet ( "rating_gain", 2.0f );
        int before = rating.uplinkscore;
        rating.ChangeUplinkScore ( 10 );
        int gained = rating.uplinkscore - before;
        RiDiffSet ( "rating_gain", oldGain );
        if ( gained != 20 ) { error = "rating_gain 2.0 did not double a rating gain"; return -1; }
    }

    // lowering: one step at a time, never up
    if ( RiDiffLowerTargetId () != "veteran" ) { error = "Elite does not lower to Veteran"; return -1; }
    if ( !RiDiffLower () ) { error = "lowering failed"; return -1; }
    if ( !State ( error, "veteran", 1.25f, true ) ) return -1;
    if ( RiStatGet ( "c6.lowered" ) < 1 ) { error = "lowering was not counted"; return -1; }
    return 0;
}

const RiSmokeMode kMode = { "difficulty", Stage, AfterLoad, AtMenu };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
