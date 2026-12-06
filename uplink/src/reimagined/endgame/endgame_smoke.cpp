// ReImagined (E5): smoke modes "endgame" (Burned) and "endgame_nameless".
//
//   uplink --smoketest=endgame            Hall of Agents and a pending legacy on the login screen, New Game+
//                                         level 1 with the Burned variant and the Nest egg legacy, Thief
//                                         background; the opening-day chain end to end; titles, the Standing
//                                         panel, the one-time difficulty raise, #1, the Retire button and the
//                                         archive; then save / log out / load.
//   uplink --smoketest=endgame_nameless   Nameless: no money, no perks, the previous agent's rating kept (no
//                                         title mails for it), and the same opening chain; then save / load.

#include "stdafx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "eclipse.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"

#include "reimagined/cond/cond_game.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/endgame/endgame.h"
#include "reimagined/heat/heat.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"

int  RiOpeningSmokeStage ( int stage, std::string &shot, std::string &error );
bool RiOpeningSmokeAtMenu ( std::string &error );
bool RiOpeningSmokeAfterLoad ( std::string &error );

namespace {

bool Fail ( std::string &error, const char *what ) { error = what; return false; }
#define NEED(cond, what)  do { if ( !(cond) ) return Fail ( error, what ); } while ( 0 )
#define NEEDI(cond, what) do { if ( !(cond) ) { error = what; return -1; } } while ( 0 )

bool Click ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || !b->HasMouseUpFunction () ) return false;
    b->MouseUp ();
    return true;
}

bool Near ( float a, float b ) { return fabsf ( a - b ) < 0.001f; }

int Mails ( const char *subjectPart )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    int n = 0;
    for ( int i = 0; i < p->messages.Size (); ++i )
        if ( p->messages.ValidIndex ( i ) && p->messages.GetData ( i )->GetSubject () && strstr ( p->messages.GetData ( i )->GetSubject (), subjectPart ) ) ++n;
    return n;
}

void SetScore ( int score )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    p->rating.uplinkscore = score;
    p->rating.uplinkrating = RiEgGradeForScore ( score );
}

// A profile with an ending on record (New Game+ level 1), and an endgame profile with an archived agent.
bool WriteProfiles ( bool legacy, std::string &error )
{
    RiNgProfile ng;
    RiNgProfileRecord ( ng, "arunmor", 0, "OldAgent", "12:00.00, 1 June 2010" );
    NEED ( RiNgProfileWrite ( std::string ( app->userpath ) + "ngplus.txt", ng ), "could not write ngplus.txt" );
    RiEgProfile eg;
    RiEgHallEntry e;
    e.handle = "OldAgent"; e.cause = "retired"; e.score = 650; e.balance = 41000; e.systems = 30; e.days = 120;
    e.difficulty = "veteran"; e.date = "12:00.00, 1 June 2010";
    eg.hall.push_back ( e );
    eg.lastScore = 650;
    eg.lastHandle = "OldAgent";
    if ( legacy ) { eg.legacyAvailable = true; eg.legacyFrom = "OldAgent"; }
    NEED ( RiEgProfileWrite ( std::string ( app->userpath ) + "endgame.txt", eg ), "could not write endgame.txt" );
    RiNgPanelRefresh ();
    RiEndgameMenuRefresh ();
    return true;
}

// ---- Burned ---------------------------------------------------------------------------------------------

bool BurnedAtMenu ( std::string &error )
{
    NEED ( EclGetButton ( (char *) "ri_e5_hall" ), "no Hall of Agents button on the login screen" );
    NEED ( !EclGetButton ( (char *) "ri_e5_legacy" ), "a legacy is offered without one on record" );
    NEED ( !EclGetButton ( (char *) "ri_e5_variant" ), "New Game+ variants are offered while New Game+ is off" );
    if ( !WriteProfiles ( true, error ) ) return false;

    NEED ( Click ( "ri_e5_hall" ) && RiEndgameHallOpen () && EclGetButton ( (char *) "ri_e5_hallrow 0" ), "the Hall of Agents does not list the archived agent" );
    NEED ( strstr ( EclGetButton ( (char *) "ri_e5_hallrow 0" )->caption, "OldAgent" ) != NULL, "the Hall row does not name the agent" );
    NEED ( Click ( "ri_e5_hallclose" ) && !RiEndgameHallOpen (), "the Hall of Agents does not close" );

    NEED ( EclGetButton ( (char *) "ri_e5_legacy" ), "no legacy choice although one is on record" );
    NEED ( Click ( "ri_e5_legacy" ) && RiEndgameLegacyId ( RiEndgamePendingLegacy () ) == "credits", "the legacy choice does not cycle to Nest egg" );

    NEED ( Click ( "ri_b3_ng" ) && RiNgPendingChoice ().level == 1, "could not pick New Game+ level 1" );
    NEED ( EclGetButton ( (char *) "ri_e5_variant" ), "no variant choice once New Game+ is on" );
    NEED ( Click ( "ri_e5_variant" ) && RiEndgameVariantId ( RiEndgamePendingVariant () ) == "burned", "the variant does not cycle to Burned" );
    return true;                                    // ReImagined: the Thief is chosen on the registration screen now (AtRegistration)
}

int BurnedStage ( int stage, std::string &shot, std::string &error )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( stage == 0 ) {
        NEEDI ( RiNgLevel () == 1 && RiEndgameVariant () == "burned", "the agent did not start as New Game+ level 1, Burned" );
        NEEDI ( RiEndgamePendingVariant () == 0 && RiEndgamePendingLegacy () == 0, "the login choices were not used up" );
        NEEDI ( RiDiffAgentPreset () == "agent" && Near ( RiDiff ( "fine" ), 1.25f ) && Near ( RiDiff ( "b5_regulator" ), 1.3f ) && Near ( RiDiff ( "payment" ), 1.0f ),
                "Burned is not layered over the Agent table" );
        NEEDI ( RiHeatGet ( "feds" ) >= 40 && RiStoryFlag ( "e5.burned" ), "Burned did not start with the feds watching" );
        NEEDI ( RiEndgameLegacyUsed () == "credits" && p->GetBalance () == 3000 + 1500 + 1000, "the Nest egg legacy was not paid" );
        NEEDI ( !RiEndgameProfile ().legacyAvailable && RiStatGet ( "e5.legacy_used" ) == 1, "the legacy was not used up" );
    }
    if ( stage <= 4 ) {                                        // the opening-day chain, unchanged under Burned
        int r = RiOpeningSmokeStage ( stage, shot, error );
        return r == 0 ? 50 : r;
    }
    if ( stage == 5 ) {
        std::vector<RiEgRow> rows = RiEndgameStandings ();
        NEEDI ( rows.size () == RiEndgameData ().personas.size () + 1 && RiEndgameRank () == (int) rows.size (), "a new agent is not last on the board" );
        NEEDI ( !RiEndgameRaiseAllowed (), "a new agent may raise the difficulty" );
        int before = Mails ( "You are now known as" );
        SetScore ( 320 );
        RiEndgameUpdate ();
        NEEDI ( Mails ( "You are now known as" ) == before + 3 && RiStatGet ( "e5.title_operator" ) == 1 && RiEndgameTitle () == 2, "three title mails were not sent at rating 320" );
        RiEndgameUpdate ();
        NEEDI ( Mails ( "You are now known as" ) == before + 3, "a title was announced twice" );
        NEEDI ( RiEndgameRaiseAllowed () && RiEndgameRaiseTargetId () == "veteran", "rating 320 does not allow a raise to Veteran" );
        NEEDI ( RiHudActivate ( "ri_c6_hud" ) && EclGetButton ( (char *) "ri_c6g_raise" ), "no Raise button in the Level panel" );
        RiEndgameStandingToggle ();
        NEEDI ( RiEndgameStandingOpen () && EclGetButton ( (char *) "ri_e5_st_row 0" ), "the Standing panel did not open" );
        Click ( "ri_c6g_close" );
        shot = "endgame-standing.bmp";
        return 50;
    }
    if ( stage == 6 ) {
        NEEDI ( RiEndgameRaise (), "the raise failed" );
        NEEDI ( RiDiffAgentPreset () == "veteran" && Near ( RiDiff ( "fine" ), 1.25f * 1.25f ) && Near ( RiDiff ( "payment" ), 0.9f ), "the raise did not move to Veteran with Burned on top" );
        NEEDI ( RiEndgameRaised () && !RiEndgameRaiseAllowed () && !RiEndgameRaise (), "the raise is not once per agent" );
        NEEDI ( RiDiffLowerTargetId () == "agent", "a raised agent cannot lower again" );
        SetScore ( 2600 );
        RiEndgameUpdate ();
        NEEDI ( RiEndgameRank () == 1 && RiStatGet ( "e5.rank_one" ) == 1 && RiStatGet ( "e5.top10" ) == 1, "rating 2600 is not #1" );
        NEEDI ( RiStatGet ( "e5.notable_overtaken" ) >= 4, "the Daemon did not remark on the notable agents" );
        RiEndgameStandingToggle ();
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_STATUS );
        NEEDI ( EclGetButton ( (char *) "ri_e5_retire" ), "no Retire this agent button on Agent Status" );
        shot = "endgame-status.bmp";
        return 50;
    }
    if ( stage == 7 ) {
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
        RiEgHallEntry e = RiEndgameArchiveRetired ();          // the archive half of Retire (the real one leaves the game)
        RiEgProfile prof;
        NEEDI ( RiEgProfileRead ( std::string ( app->userpath ) + "endgame.txt", prof ), "endgame.txt is missing" );
        NEEDI ( prof.hall.size () == 2 && prof.hall [1].handle == p->handle && prof.hall [1].cause == "retired" && prof.hall [1].score == 2600, "the retired agent is not in the Hall" );
        NEEDI ( prof.hall [1].variant == "burned" && prof.hall [1].difficulty == "veteran" && prof.hall [1].ngLevel == 1, "the Hall entry lost the rules it was played under" );
        NEEDI ( prof.legacyAvailable && prof.legacyFrom == p->handle && prof.lastScore == 2600, "retiring at 2600 did not leave a legacy" );
        NEEDI ( RiStatGet ( "e5.retired" ) == 1 && e.score == 2600, "the retirement was not counted" );
        return 0;
    }
    error = "unexpected endgame stage";
    return -1;
}

bool BurnedAfterLoad ( std::string &error )
{
    NEED ( RiEndgameVariant () == "burned" && RiEndgameRaised () && RiEndgameLegacyUsed () == "credits", "the endgame state did not survive save/load" );
    NEED ( RiDiffAgentPreset () == "veteran" && Near ( RiDiff ( "fine" ), 1.25f * 1.25f ), "the raised, Burned table did not survive save/load" );
    NEED ( RiEndgameRank () == 1 && RiEndgameTitle () == (int) RiEndgameData ().titles.size () - 1, "the standing did not survive save/load" );
    int mails = Mails ( "You are now known as" );
    RiEndgameUpdate ();
    NEED ( Mails ( "You are now known as" ) == mails, "titles were announced again after loading" );
    return RiOpeningSmokeAfterLoad ( error );
}

bool AtRegistration ( std::string &error ) { return RiOpeningSmokeAtMenu ( error ); }
const RiSmokeMode kBurned = { "endgame", BurnedStage, BurnedAfterLoad, BurnedAtMenu, 0, AtRegistration };
RI_REGISTER_SMOKE_MODE ( kBurned );

// ---- Nameless ------------------------------------------------------------------------------------------

bool NamelessAtMenu ( std::string &error )
{
    if ( !WriteProfiles ( false, error ) ) return false;
    NEED ( Click ( "ri_b3_ng" ) && RiNgPendingChoice ().level == 1, "could not pick New Game+ level 1" );
    NEED ( Click ( "ri_b3_ngperk 0" ) && RiNgPendingChoice ().perks.size () == 1, "could not tick the seed money perk" );
    NEED ( Click ( "ri_e5_variant" ) && Click ( "ri_e5_variant" ) && RiEndgameVariantId ( RiEndgamePendingVariant () ) == "nameless", "the variant does not cycle to Nameless" );
    return true;                                    // ReImagined: the Thief is chosen on the registration screen now (AtRegistration)
}

int NamelessStage ( int stage, std::string &shot, std::string &error )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( stage == 0 ) {
        NEEDI ( RiEndgameVariant () == "nameless" && RiNgLevel () == 1 && RiNgHasPerk ( "seed_money" ), "the agent did not start as New Game+ level 1, Nameless" );
        NEEDI ( p->GetBalance () == 0, "Nameless did not start with zero credits (or the seed money perk was paid)" );
        NEEDI ( p->rating.uplinkscore == 650 && p->rating.uplinkrating == RiEgGradeForScore ( 650 ), "Nameless did not keep the previous agent's rating" );
        NEEDI ( RiDiffAgentPreset () == "agent" && Near ( RiDiff ( "fine" ), 1.0f ), "Nameless changed the Agent table" );
        RiEndgameUpdate ();
        NEEDI ( Mails ( "You are now known as" ) == 0 && RiEndgameTitle () == 3, "the kept rating re-announced old titles" );
        NEEDI ( RiEndgameRaiseAllowed (), "a kept rating of 650 should allow the raise" );
    }
    if ( stage <= 4 ) {
        int r = RiOpeningSmokeStage ( stage, shot, error );
        if ( r == 0 ) {
            NEEDI ( p->GetBalance () > 0, "the opening chain paid nothing under Nameless" );
            if ( stage == 4 ) shot = "endgame-nameless.bmp";
        }
        return r;
    }
    error = "unexpected endgame_nameless stage";
    return -1;
}

bool NamelessAfterLoad ( std::string &error )
{
    NEED ( RiEndgameVariant () == "nameless" && game->GetWorld ()->GetPlayer ()->rating.uplinkscore >= 650, "Nameless did not survive save/load" );
    return RiOpeningSmokeAfterLoad ( error );
}

const RiSmokeMode kNameless = { "endgame_nameless", NamelessStage, NamelessAfterLoad, NamelessAtMenu, 0, AtRegistration };
RiSmokeModeRegistrar g_namelessMode ( kNameless );     // the macro names one registrar per file

} // namespace
