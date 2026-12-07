// ReImagined (C6-b): smoke mode "tutorial".
//
//   uplink --smoketest=tutorial
//
// A scripted player. The question for a new agent appears; Yes starts the first chapter. Each step is
// done the way a player does it where that is cheap (opening the screen a step names, adding a note
// line), and skipped otherwise, and the runner must see it through the real conditions. Both shipped
// chapters finish, the counters move, a screenshot shows the panel and the highlight, and the progress
// survives the real save / log out / load round trip.

#include <string.h>

#include <string>

#include "eclipse.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/player.h"
#include "world/world.h"

#include "reimagined/cond/cond_game.h"
#include "reimagined/heat/heat.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/tutorial/tutorial_game.h"
#include "reimagined/tutorial/training.h"

namespace {

bool Click ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || !b->HasMouseUpFunction () ) return false;
    b->MouseUp ();
    return true;
}

const char *kChapters [] = { "connect", "route", "access", "files", "logs", "taskmanager", "bank", "lan", "locks", "dns", "social", "defence", "underground", "help", NULL };

// The chapter's setup must have made its practice servers (company kept out of heat) and the programs it gives.
bool CheckSetup ( const std::string &chapter, std::string &error )
{
    const char *need = chapter == "connect" || chapter == "access" || chapter == "files" || chapter == "logs" ? "Training Range Gate" : chapter == "route" ? "Training Range Relay Beta" : NULL;
    if ( need ) {
        Computer *c = RiCondFindComputer ( need );
        if ( !c ) { error = std::string ( need ) + " was not created for chapter " + chapter; return false; }
        if ( !RiIsTrainingServer ( c ) ) { error = std::string ( need ) + " is not in the training company"; return false; }
        if ( !game->GetWorld ()->GetPlayer ()->HasLink ( c->ip ) ) { error = std::string ( need ) + " was not linked"; return false; }
    }
    if ( chapter == "access" || chapter == "logs" ) {
        const char *prog = chapter == "access" ? "Password_Breaker" : "Log_Deleter";
        DataBank &bank = game->GetWorld ()->GetPlayer ()->gateway.databank;
        bool found = false;
        for ( int i = 0; i < bank.GetDataSize (); ++i ) { Data *d = bank.GetDataFile ( i ); if ( d && d->TYPE == DATATYPE_PROGRAM && !strcmp ( d->title, prog ) ) found = true; }
        if ( !found ) { error = std::string ( prog ) + " was not handed over"; return false; }
    }
    return true;
}

std::string g_lastStep;
int g_waits = 0;
bool g_shot = false;


int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) return 5500;                              // the question is asked a few seconds after the HUD appears
    if ( stage == 1 ) {
        if ( !EclGetButton ( (char *) "ri_c6_ask_yes" ) || !EclGetButton ( (char *) "ri_c6_ask_later" ) || !EclGetButton ( (char *) "ri_c6_ask_classic" ) ) { error = "the tutorial question was not shown to a new agent"; return -1; }
        {
            // the Gateway link list opens after the question; it must not cover the question or take its clicks
            Player *pl = game->GetWorld ()->GetPlayer ();
            pl->GetConnection ()->Disconnect ();
            pl->GetConnection ()->Reset ();
            game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
            game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
            RiTutKeepInFront ();
            const char *btns [] = { "ri_c6_ask_yes", "ri_c6_ask_later", "ri_c6_ask_classic", NULL };
            for ( int i = 0; btns [i]; ++i ) {
                Button *b = EclGetButton ( (char *) btns [i] );
                char *hit = b ? EclGetButtonAtCoord ( b->x + b->width / 2, b->y + b->height / 2 ) : NULL;
                if ( !hit || strcmp ( hit, btns [i] ) != 0 ) { error = std::string ( btns [i] ) + " is covered by " + ( hit ? hit : "nothing" ); return -1; }
            }
        }
        shot = "tutorial-question.bmp";
        return 400;
    }
    if ( stage == 2 ) {
        if ( !Click ( "ri_c6_ask_yes" ) ) { error = "Yes does not click"; return -1; }
        if ( EclGetButton ( (char *) "ri_c6_ask_yes" ) ) { error = "the question stayed after Yes"; return -1; }
        if ( !RiTutRunning () || RiTutGetProgress ().chapter != "gateway" ) { error = "Yes did not start the first chapter"; return -1; }
        return 400;
    }

    // from here: one step per stage
    if ( !RiTutRunning () ) {
        const RiTutProgress &p = RiTutGetProgress ();
        if ( !p.done.count ( "gateway" ) ) { error = "the first chapter stopped without finishing"; return -1; }
        for ( int i = 0; kChapters [i]; ++i ) {
            if ( p.done.count ( kChapters [i] ) ) continue;
            if ( !RiTutStartChapter ( kChapters [i] ) ) { error = std::string ( "chapter " ) + kChapters [i] + " would not start"; return -1; }
            if ( !CheckSetup ( kChapters [i], error ) ) return -1;
            return 400;
        }
        RiHeatAdd ( "corp:Uplink Training Range", 50, NULL );
        if ( RiHeatGet ( "corp:Uplink Training Range" ) != 0 ) { error = "the training company can gain heat"; return -1; }
        if ( RiStatGet ( "c6.chapter_gateway" ) < 1 || RiStatGet ( "c6.chapter_help" ) < 1 || RiStatGet ( "c6.chapter_logs" ) < 1 || RiStatGet ( "c6.tutorial_completed" ) < 1 ) { error = "chapter counters were not written"; return -1; }
        return 0;
    }

    const RiTutStep *s = RiTutCurrentStep ();
    if ( !s ) { error = "running without a step"; return -1; }
    if ( !g_shot ) { g_shot = true; shot = "tutorial.bmp"; }
    if ( s->id != g_lastStep ) { g_lastStep = s->id; g_waits = 0; }
    else if ( ++g_waits > 6 ) { error = "stuck on step " + s->id; return -1; }

    if ( !s->showScreen.empty () ) { RiTutShowMe (); return 800; }                       // the condition must notice
    if ( s->id == "note" ) { RiStatAdd ( "a5.lines_added", 1 ); return 800; }
    if ( s->id == "read" ) { RiStatAdd ( "c6.manual_opened", 1 ); return 800; }
    RiTutSkipStep ();
    return 300;
}

bool AfterLoad ( std::string &error )
{
    const RiTutProgress &p = RiTutGetProgress ();
    if ( !p.done.count ( "gateway" ) || !p.done.count ( "help" ) || !p.done.count ( "logs" ) ) { error = "chapter progress was lost across save and load"; return false; }
    if ( !p.asked ) { error = "the 'asked' flag was lost"; return false; }
    return true;
}

const RiSmokeMode kMode = { "tutorial", Stage, AfterLoad, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
