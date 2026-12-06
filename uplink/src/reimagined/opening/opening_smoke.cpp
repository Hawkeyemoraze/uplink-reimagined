// ReImagined (C6 opening): end-to-end opening-day pacing smoke on Agent difficulty.
#include "stdafx.h"

#include <stdio.h>
#include <math.h>
#include <string.h>

#include <string>

#include "eclipse.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/computer/bankcomputer.h"
#include "world/computer/bankaccount.h"
#include "world/computer/databank.h"
#include "world/computer/securitysystem.h"

#include "reimagined/cond/cond_game.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/opening/opening.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/story/story.h"
#include "reimagined/story/story_game.h"

namespace {

bool Click ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || !b->HasMouseUpFunction () ) return false;
    b->MouseUp ();
    return true;
}

bool HasProgram ( const char *name )
{
    DataBank &bank = game->GetWorld ()->GetPlayer ()->gateway.databank;
    for ( int i = 0; i < bank.GetDataSize (); ++i ) {
        Data *d = bank.GetDataFile ( i );
        if ( d && d->TYPE == DATATYPE_PROGRAM && !strcmp ( d->title, name ) ) return true;
    }
    return false;
}

bool GiveFile ( const char *title )
{
    Data *d = new Data ();
    d->SetTitle ( (char *) title );
    d->SetDetails ( DATATYPE_DATA, 1, 0, 0 );
    if ( game->GetWorld ()->GetPlayer ()->gateway.databank.PutData ( d ) ) return true;
    delete d;
    return false;
}

bool Accept ( const char *title )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    if ( !cu ) return false;
    for ( int i = 0; i < cu->missions.Size (); ++i ) {
        Mission *m = cu->missions.GetData ( i );
        if ( m && !strcmp ( m->description, title ) ) {
            cu->missions.RemoveData ( i );
            game->GetWorld ()->GetPlayer ()->GiveMission ( m );
            RiStoryUpdateNow ();
            return true;
        }
    }
    return false;
}

bool AtRegistration ( std::string &error )
{
    if ( !EclGetButton ( (char *) "ri_c6_background" ) ) { error = "background choice is missing from the registration screen"; return false; }
    if ( !EclGetButton ( (char *) "nametext 0 0" ) ) { error = "not on the registration screen"; return false; }
    if ( !Click ( "ri_c6_background" ) || RiOpeningChoiceId ( RiOpeningPendingIndex () ) != "thief" ) { error = "could not choose Thief"; return false; }
    return true;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( stage == 0 ) {
        if ( RiDiffAgentPreset () != "agent" ) { error = "opening pacing must run on Agent"; return -1; }
        if ( RiOpeningBackground () != "thief" || !HasProgram ( "File_Copier" ) || RiStatGet ( "c6.background_thief" ) != 1 ) { error = "Thief background was not applied"; return -1; }
        if ( !RiStoryFlag ( "c6.bg.thief" ) || RiStoryFlag ( "c6.perks_on" ) || fabsf ( RiDiff ( "trace_speed" ) - 0.9f ) > 0.001f ) { error = "Thief flag or % bonus (trace_speed x0.9, no perks on Agent) is wrong"; return -1; }
        RiStorySetFlag ( "c6.opening_opted_in", 1 );
        if ( !RiStoryRunBeat ( "opening", "offer" ) || !Accept ( "Day one: a quiet connection" ) || RiStoryMissionState ( "opening", "route" ) != RI_STORY_MISSION_ACCEPTED ) { error = "the opening BBS contract was not offered and accepted"; return -1; }
        return 50;
    }
    if ( stage == 1 ) {
        Connection *c = p->GetConnection ();
        c->Disconnect (); c->Reset ();
        c->AddVLocation ( (char *) RiCondFindComputer ( "Training Range Relay Alpha" )->ip );
        c->AddVLocation ( (char *) RiCondFindComputer ( "Training Range Relay Beta" )->ip );
        c->AddVLocation ( (char *) RiCondFindComputer ( "Training Range Gate" )->ip );
        c->Connect ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        RiStoryUpdateNow ();
        if ( RiStoryMissionState ( "opening", "route" ) != RI_STORY_MISSION_DONE || RiStoryMissionState ( "opening", "practice" ) != RI_STORY_MISSION_ACCEPTED ) { error = "route contract did not lead to password practice"; return -1; }
        shot = "opening-route.bmp";
        return 50;
    }
    if ( stage == 2 ) {
        game->GetInterface ()->GetRemoteInterface ()->security_level = 1;
        { // ReImagined: logged_in reads the player's access codes, so give the printed trainee login
            Computer *gate = RiCondFindComputer ( "Training Range Gate" );
            char code [128];
            if ( !gate ) { error = "the training gate is missing"; return -1; }
            Computer::GenerateAccessCode ( (char *) "trainee", (char *) "training", code, sizeof ( code ) );
            p->GiveCode ( gate->ip, code );
        }
        if ( !GiveFile ( "Training note" ) ) { error = "could not copy the practice file"; return -1; }
        RiStoryUpdateNow ();                       // complete the current mission
        RiStoryUpdateNow ();                       // run the follow-on beat, then accept its mission
        if ( RiStoryMissionState ( "opening", "practice" ) != RI_STORY_MISSION_DONE || RiStoryMissionState ( "opening", "finance" ) != RI_STORY_MISSION_ACCEPTED ) { error = "password/file contract did not lead to finance"; return -1; }
        return 50;
    }
    if ( stage == 3 ) {
        char ip [64], source [32];
        if ( p->accounts.Size () < 1 || sscanf ( p->accounts.GetData ( 0 ), "%63s %31s", ip, source ) != 2 ) { error = "player bank account is missing"; return -1; }
        int target = p->CreateNewAccount ( ip, (char *) "Opening smoke savings", (char *) "smoke", 0, 0 );
        char targetText [32]; snprintf ( targetText, sizeof ( targetText ), "%d", target );
        if ( !BankAccount::TransferMoney ( ip, source, ip, targetText, 1, p ) ) { error = "real bank transfer failed"; return -1; }
        RiStoryUpdateNow ();
        RiStoryUpdateNow ();                       // complete finance, then start the real-job beat
        if ( RiStoryMissionState ( "opening", "finance" ) != RI_STORY_MISSION_DONE || RiStoryMissionState ( "opening", "real" ) != RI_STORY_MISSION_ACCEPTED ) { error = "bank transfer did not unlock the real job"; return -1; }
        return 50;
    }
    if ( stage == 4 ) {
        Computer *target = RiCondFindComputer ( RiStoryVar ( "opening", "target.ip" ) );
        if ( !target ) { error = "the real target was not selected"; return -1; }
        for ( int i = 0; i < target->security.NumSystems (); ++i )
            if ( target->security.GetSystem ( i ) && target->security.GetSystem ( i )->level > 2 ) { error = "the real target is not low security"; return -1; }
        if ( !GiveFile ( "Day one client list" ) ) { error = "could not copy the real client list"; return -1; }
        RiOpeningOnSoftwarePurchase ();
        RiStoryUpdateNow ();
        if ( RiStatGet ( "c6.opening_completed" ) != 1 || RiStatGet ( "c6.opening_real_hack" ) != 1 || RiStoryMissionState ( "opening", "real" ) != RI_STORY_MISSION_DONE ) { error = "the real job and upgrade did not finish the chain"; return -1; }
        shot = "opening-complete.bmp";
        return 0;
    }
    error = "unexpected opening stage";
    return -1;
}

bool AfterLoad ( std::string &error )
{
    if ( RiOpeningBackground () != "thief" || RiOpeningBackgroundTitle () != "Thief" ) { error = "background did not survive save/load"; return false; }
    if ( RiStatGet ( "c6.opening_completed" ) != 1 || RiStoryMissionState ( "opening", "real" ) != RI_STORY_MISSION_DONE ) { error = "opening progress did not survive save/load"; return false; }
    return true;
}

const RiSmokeMode kMode = { "opening", Stage, AfterLoad, NULL, 0, AtRegistration };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace

// ReImagined (E5): the same opening chain, reused by the New Game+ variant smoke modes (endgame_smoke.cpp).
int  RiOpeningSmokeStage ( int stage, std::string &shot, std::string &error );
bool RiOpeningSmokeAtMenu ( std::string &error );
bool RiOpeningSmokeAfterLoad ( std::string &error );
int  RiOpeningSmokeStage ( int stage, std::string &shot, std::string &error ) { return Stage ( stage, shot, error ); }
bool RiOpeningSmokeAtMenu ( std::string &error ) { return AtRegistration ( error ); }
bool RiOpeningSmokeAfterLoad ( std::string &error ) { return AfterLoad ( error ); }
