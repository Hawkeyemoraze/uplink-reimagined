// MissionGenerator.cpp: implementation of the MissionGenerator class.
//
//////////////////////////////////////////////////////////////////////

#ifdef WIN32
#include <windows.h>
//#include <vfw.h>
#endif

#include <strstream>

#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/probability.h"
#include "app/serialise.h"
#include "app/miscutils.h"

#include "game/game.h"
#include "game/scriptlibrary.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/person.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/recordbank.h"
#include "world/computer/computer.h"
#include "world/computer/bankcomputer.h"
#include "world/computer/databank.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/company/news.h"

#include "world/generator/worldgenerator.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/namegenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/consequencegenerator.h"

#include "world/scheduler/notificationevent.h"

#include "reimagined/missions/missionregistry.h"		// ReImagined (D2-c): mission kinds from data
#include "reimagined/taskmanager/softwarerules.h"		// ReImagined: RiMissionFileSize
#include "reimagined/missions/missiontwists.h"		// ReImagined (B6): timed / multi-stage contracts
#include "reimagined/localization/localization.h"		// ReImagined (D1-bulk part 2): generated mission text through UT()

#include "mmgr.h"


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////


Probability *MissionGenerator::prob_missiontype [NUM_UPLINKRATINGS];



void MissionGenerator::Initialise()
{

	// Assign all probabilities here
/*
	prob_missiontype.InputProbability (		MISSION_SPECIAL,			PROB_MISSION_SPECIAL			);
	prob_missiontype.InputProbability (		MISSION_STEALFILE,			PROB_MISSION_STEALFILE			);
	prob_missiontype.InputProbability (		MISSION_DESTROYFILE,		PROB_MISSION_DESTROYFILE		);
	prob_missiontype.InputProbability (		MISSION_FINDDATA,			PROB_MISSION_FINDDATA			);
	prob_missiontype.InputProbability (		MISSION_CHANGEDATA,			PROB_MISSION_CHANGEDATA			);
	prob_missiontype.InputProbability (		MISSION_FRAMEUSER,			PROB_MISSION_FRAMEUSER			);
	prob_missiontype.InputProbability (		MISSION_TRACEUSER,			PROB_MISSION_TRACEUSER			);
	prob_missiontype.InputProbability (		MISSION_CHANGEACCOUNT,		PROB_MISSION_CHANGEACCOUNT		);
	prob_missiontype.InputProbability (		MISSION_REMOVECOMPUTER,		PROB_MISSION_REMOVECOMPUTER		);
	prob_missiontype.InputProbability (		MISSION_REMOVECOMPANY,		PROB_MISSION_REMOVECOMPANY		);
	prob_missiontype.InputProbability (		MISSION_REMOVEUSER,			PROB_MISSION_REMOVEUSER			);

	UplinkAssert ( prob_missiontype.Validate () );
*/

    for ( int i = 0; i < NUM_UPLINKRATINGS; ++i ) {

        prob_missiontype [i] = new Probability ();

	    prob_missiontype [i]->InputProbability (		MISSION_SPECIAL,			PROB_MISSION_SPECIAL [i]		);
	    prob_missiontype [i]->InputProbability (		MISSION_STEALFILE,			PROB_MISSION_STEALFILE [i]		);
	    prob_missiontype [i]->InputProbability (		MISSION_DESTROYFILE,		PROB_MISSION_DESTROYFILE [i]	);
	    prob_missiontype [i]->InputProbability (		MISSION_FINDDATA,			PROB_MISSION_FINDDATA [i]		);
	    prob_missiontype [i]->InputProbability (		MISSION_CHANGEDATA,			PROB_MISSION_CHANGEDATA	[i] 	);
	    prob_missiontype [i]->InputProbability (		MISSION_FRAMEUSER,			PROB_MISSION_FRAMEUSER [i]		);
	    prob_missiontype [i]->InputProbability (		MISSION_TRACEUSER,			PROB_MISSION_TRACEUSER [i]		);
	    prob_missiontype [i]->InputProbability (		MISSION_CHANGEACCOUNT,		PROB_MISSION_CHANGEACCOUNT [i]	);
	    prob_missiontype [i]->InputProbability (		MISSION_REMOVECOMPUTER,		PROB_MISSION_REMOVECOMPUTER	[i]	);
	    prob_missiontype [i]->InputProbability (		MISSION_REMOVECOMPANY,		PROB_MISSION_REMOVECOMPANY [i]	);
	    prob_missiontype [i]->InputProbability (		MISSION_REMOVEUSER,			PROB_MISSION_REMOVEUSER	[i]		);

	    UplinkAssert ( prob_missiontype [i]->Validate () );

    }

	RiMissionDataLoad ();							// ReImagined (D2-c): data/missions/*.json (once)

}

void MissionGenerator::Shutdown ()
{

    for ( int i = 0; i < NUM_UPLINKRATINGS; ++i ) {

        Probability *p = prob_missiontype [i];
        if ( p ) delete p;

    }

}

Mission *MissionGenerator::GenerateMission ()
{

    int playerRating = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    UplinkAssert ( playerRating >= 0 );
    UplinkAssert ( playerRating < NUM_UPLINKRATINGS );

	// ReImagined (D2-c): contract mix, twists and chains come from data/missions/*.json.
	// The vanilla tables below are only used if no mission data is installed.
	bool handled = false;
	Mission *rimission = RiMissionGenerateRandom ( handled );
	if ( handled ) return rimission;

	return GenerateMission ( prob_missiontype [playerRating]->GetValue () );

}

Mission *MissionGenerator::GenerateMission ( int type )
{

	Company *employer = WorldGenerator::GetRandomCompany ();

	return GenerateMission ( type, employer );

}

Mission *MissionGenerator::GenerateMission ( int type, Company *employer )
{

	Computer *source = NULL;
	Computer *target = NULL;

	switch ( type ) {

		case MISSION_STEALFILE		:

			return Generate_StealFile ( employer );
			break;

		case MISSION_DESTROYFILE    :

			return Generate_DestroyFile ( employer );
			break;

		case MISSION_FINDDATA		:

			return Generate_FindData ( employer );
			break;

		case MISSION_CHANGEDATA		:

			return Generate_ChangeData ( employer );
			break;

#ifndef DEMOGAME

		case MISSION_CHANGEACCOUNT  :

			source = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_PUBLICBANKSERVER );
			target = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_PUBLICBANKSERVER );
			return Generate_ChangeAccount ( employer, source, target );
			break;

		case MISSION_FRAMEUSER		:

			return Generate_FrameUser ( employer );
			break;

		case MISSION_TRACEUSER		:

			return Generate_TraceUser ( employer );
			break;

		case MISSION_REMOVECOMPUTER :

			target = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_CENTRALMAINFRAME );
			return Generate_RemoveComputer ( employer, target );
			break;

		case MISSION_REMOVEUSER		:

			return Generate_RemoveUser ( employer );
			break;

#endif

		default:

			return NULL;
			break;

	};

}

// ReImagined: the Generate_* builders are in missiongenerator_generate.cpp and the IsMissionComplete* checks in
// missiongenerator_complete.cpp (split to stop every mission feature editing one 4000 line file).

void MissionGenerator::MissionCompleted ( Mission *mission, Person *person, Message *message )
{

    UplinkAssert (mission);
    UplinkAssert (person);
    UplinkAssert (message);

	std::ostrstream body;
	body << UT ( "missions.gen.congratulations_on_your_success", "Congratulations on your success.\n" );		// ReImagined (D1-bulk)

	if		( mission->paymentmethod == MISSIONPAYMENT_HALFATSTART )
		body << UT ( "missions.gen.other_half_of_the_funds_transfered", "Other half of the funds transfered : " ) << mission->payment / 2 << UT ( "missions.gen.c", "c\n" );		// ReImagined (D1-bulk)
	else if ( mission->paymentmethod == MISSIONPAYMENT_AFTERCOMPLETION )
		body << UT ( "missions.gen.funds_transfered", "Funds transfered : " ) << mission->payment << UT ( "missions.gen.c", "c\n" );		// ReImagined (D1-bulk)

	body << "\n"
		 << UT ( "missions.gen.thankyou_for_working_for", "Thankyou for working for " ) << mission->employer << ".\n\n"		// ReImagined (D1-bulk)
         << UT ( "missions.gen.this_is_an_automated_response_please", "THIS IS AN AUTOMATED RESPONSE.  PLEASE DO NOT REPLY." )		// ReImagined (D1-bulk)
		 << '\x0';

	Message *m = new Message ();
	m->SetTo ( message->from );
	m->SetFrom ( person->name );
	m->SetSubject ( UT ( "missions.gen.mission_completed", "Mission completed" ) );		// ReImagined (D1-bulk)
	m->SetBody ( body.str () );
	m->Send ();

	body.rdbuf()->freeze( 0 );
	//delete [] body.str ();

	if		( mission->paymentmethod == MISSIONPAYMENT_HALFATSTART )		game->GetWorld ()->GetPlayer ()->ChangeBalance ( mission->payment / 2, "Anonymous benefactor" );
	else if ( mission->paymentmethod == MISSIONPAYMENT_AFTERCOMPLETION )	game->GetWorld ()->GetPlayer ()->ChangeBalance ( mission->payment, "Anonymous benefactor" );

	game->GetWorld ()->GetPlayer ()->rating.ChangeUplinkScore ( mission->difficulty );
	// ReImagined (D2-c): feature mission TYPEs carry their own Neuromancer change
	const RiMissionKind *rikind = RiFindMissionKindByType ( mission->TYPE );
	if ( rikind )
		game->GetWorld ()->GetPlayer ()->rating.ChangeNeuromancerScore ( rikind->neuromancer );
	else if ( mission->TYPE >= 0 && mission->TYPE <= MISSION_REMOVEUSER )		// table ends at REMOVEUSER
		game->GetWorld ()->GetPlayer ()->rating.ChangeNeuromancerScore ( NEUROMANCERCHANGE [mission->TYPE] );

	ConsequenceGenerator::MissionCompleted ( mission, game->GetWorld ()->GetPlayer () );

#ifdef DEMOGAME
    game->GetWorld ()->demoplotgenerator.PlayerCompletedMission ( mission );
#endif

    // Unselect all of the links on the world map

    for ( int i = 0; i < mission->links.Size (); ++i ) {
        char *ip = mission->links.GetData (i);
        UplinkAssert (ip);
        VLocation *vl = game->GetWorld ()->GetVLocation (ip);
        UplinkAssert (vl);
        Computer *comp = vl->GetComputer ();
        UplinkAssert (comp);
        if ( comp->istargetable )
            vl->SetDisplayed ( false );
    }

    SgPlaySound ( RsArchiveFileOpen ("sounds/success.wav"), "sounds/success.wav", false );

	RiMissionsOnCompleted ( mission, person );			// ReImagined (B6): chains, events

}

void MissionGenerator::MissionNotCompleted ( Mission *mission, Person *person, Message *message, char *reason )
{

    std::ostrstream body;
    body << reason;
    body << UT ( "missions.gen.this_is_an_automated_response_please_2", "\n\nTHIS IS AN AUTOMATED RESPONSE.  PLEASE DO NOT REPLY." );		// ReImagined (D1-bulk)
    body << '\x0';

	Message *m = new Message ();
	m->SetTo ( message->from );
	m->SetFrom ( person->name );
	m->SetSubject ( UT ( "missions.gen.mission_not_completed", "Mission NOT completed" ) );		// ReImagined (D1-bulk)
	m->SetBody ( body.str () );
	m->Send ();

	body.rdbuf()->freeze( 0 );
	//delete [] body.str ();
}

void MissionGenerator::MissionFailed ( Mission *mission, Person *person, char *reason )
{

	UplinkAssert (mission);
	UplinkAssert (person);

	// Knock off some points from the person's score
	game->GetWorld ()->GetPlayer ()->rating.ChangeUplinkScore ( mission->difficulty * -2 );

	RiMissionsOnFailed ( mission, person );				// ReImagined (B6): events

    if ( mission->TYPE == MISSION_PAYFINE ) {

        ConsequenceGenerator::DidntPayFine ( person, mission );

        Message *m = new Message ();
        m->SetTo ( "PLAYER" );
        m->SetFrom ( mission->employer );
        m->SetSubject ( UT ( "missions.gen.failure_to_pay_fine", "Failure to pay fine" ) );		// ReImagined (D1-bulk)
        m->SetBody ( UT ( "missions.gen.you_have_chosen_not_to_pay", "You have chosen not to pay a fine. As such, "		// ReImagined (D1-bulk)
                     "legal proceedings will begin against you shortly.\n\n"
                     "You are advised to seek legal assistance." ) );
        m->Send ();

    }
    else {

	    std::ostrstream body;
	    body << UT ( "missions.gen.you_have_failed_the_following_mission", "You have failed the following mission: \n" )		// ReImagined (D1-bulk)
		     << mission->description
		     << "\n"
		     << reason
		     << "\n\n"
		     << UT ( "missions.gen.in_future_we_will_employ_someone", "In future we will employ someone more qualified.\n\n" )		// ReImagined (D1-bulk)
             << UT ( "missions.gen.this_is_an_automated_response_please", "THIS IS AN AUTOMATED RESPONSE.  PLEASE DO NOT REPLY." )		// ReImagined (D1-bulk)
             << '\x0';

	    // Send a mail to the person
	    Message *m = new Message ();
	    m->SetTo ( "PLAYER" );
	    m->SetFrom ( mission->employer );
	    m->SetSubject ( UT ( "missions.gen.mission_failed", "Mission FAILED" ) );		// ReImagined (D1-bulk)
	    m->SetBody ( body.str () );
	    m->Send ();

		body.rdbuf()->freeze( 0 );
		//delete [] body.str ();

    }

}

