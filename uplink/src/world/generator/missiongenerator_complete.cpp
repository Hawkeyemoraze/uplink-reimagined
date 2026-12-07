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

// ReImagined: split out of missiongenerator.cpp (pure move, no changes): IsMissionComplete and the per-type completion checks.

bool MissionGenerator::IsMissionComplete ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);

	switch ( mission->TYPE ) {

		case MISSION_STEALFILE:				return IsMissionComplete_StealFile	    ( mission, person, message );		break;
		case MISSION_DESTROYFILE:			return IsMissionComplete_DestroyFile    ( mission, person, message );		break;
		case MISSION_FINDDATA:				return IsMissionComplete_FindFinancial  ( mission, person, message );		break;
		case MISSION_CHANGEDATA:			return IsMissionComplete_ChangeData		( mission, person, message );		break;
		case MISSION_FRAMEUSER:				return IsMissionComplete_FrameUser		( mission, person, message );		break;
		case MISSION_TRACEUSER:				return IsMissionComplete_TraceUser		( mission, person, message );		break;
		case MISSION_CHANGEACCOUNT:			return IsMissionComplete_ChangeAccount  ( mission, person, message );		break;
		case MISSION_REMOVECOMPUTER:		return IsMissionComplete_RemoveComputer ( mission, person, message );		break;
		case MISSION_REMOVEUSER:			return IsMissionComplete_RemoveUser		( mission, person, message );		break;
		case MISSION_PAYFINE:				return IsMissionComplete_PayFine		( mission, person, message );		break;

        case MISSION_SPECIAL:               return IsMissionComplete_Special        ( mission, person, message );       break;

		default:
		{
			// ReImagined (D2-c): mission TYPEs registered by features (B8 DNS, ...)
			const RiMissionKind *rikind = RiFindMissionKindByType ( mission->TYPE );
			if ( rikind && rikind->complete ) return rikind->complete ( mission, person, message );
			printf ( "MissionGenerator::IsMissionComplete, unknown mission type %d\n", mission->TYPE );
			return false;
		}

	}

	return false;

}

bool MissionGenerator::IsMissionComplete_StealFile ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);

	char *ip		= mission->completionA;
	char *datatitle = mission->completionB;					// Required data title

	if ( strcmp ( datatitle, "ALL" ) == 0 )
		return IsMissionComplete_StealAllFiles ( mission, person, message );


	// Data must be uncompressed and not encrypted

	Data *msgdata = message->GetData ();

	if ( msgdata
		 && strcmp ( msgdata->title, datatitle ) == 0
		 && msgdata->encrypted == 0 ) {

		MissionCompleted ( mission, person, message );
		return true;

	}
	else if ( msgdata
		 && strcmp ( msgdata->title, datatitle ) == 0
		 && msgdata->encrypted > 0 ) {

		// Message is encrypted

		std::ostrstream reason;
		reason << UT ( "missions.gen.your_mission_is_not_yet_complete", "Your mission is not yet complete.\n" )		// ReImagined (D1-bulk)
			   << UT ( "missions.gen.the_data_you_sent_us_is", "The data you sent us is encrypted with level " ) << msgdata->encrypted		// ReImagined (D1-bulk)
			   << UT ( "missions.gen.encryption_which_we_are_unable_to", " encryption, which we are unable to break.\n" )		// ReImagined (D1-bulk)
			   << UT ( "missions.gen.please_break_the_encryption_on_the", "\nPlease break the encryption on the file and send it too us again.\n" )		// ReImagined (D1-bulk)
			   << UT ( "missions.gen.you_will_not_be_paid_until", "You will not be paid until this has been accomplished." )		// ReImagined (D1-bulk)
			   << '\x0';

		MissionNotCompleted ( mission, person, message, reason.str () );

		reason.rdbuf()->freeze( 0 );
		//delete [] reason.str ();
		return false;

	}
/*
	else if ( msgdata
		 && strcmp ( msgdata->title, datatitle ) == 0
		 && msgdata->compressed > 0 ) {

		// Message is compressed

		std::ostrstream reason;
		reason << "Your mission is not yet complete.\n"
			   << "The data you sent us is compressed with level " << msgdata->compressed
			   << " compression, which we are unable to decode.\n"
			   << "\nPlease decompress the file and send it too us again.\n"
			   << "You will not be paid until this has been accomplished."
			   << '\x0';

		MissionNotCompleted ( mission, person, message, reason.str () );

		reason.rdbuf()->freeze( 0 );
		//delete [] reason.str ();
		return false;

	}
*/
	else {

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.you_don_t_appear_to_have", "You don't appear to have attached the file." ) );		// ReImagined (D1-bulk)
		return false;

	}

}

bool MissionGenerator::IsMissionComplete_StealAllFiles ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);
	UplinkAssert (person);
	UplinkAssert (message);

	char *ip		= mission->completionA;
	char *datatitle = mission->completionB;					// ALL
	char *ourcompip = mission->completionC;
	int numfiles, datasize;
	sscanf ( mission->completionD, "%d %d", &numfiles, &datasize );
	char *datatype	= mission->completionE;

	//
	// Look up the target computer
	//

	VLocation *vltarget = game->GetWorld ()->GetVLocation ( ip );
	UplinkAssert ( vltarget );
	Computer *target = vltarget->GetComputer ();
	UplinkAssert (target);

	//
	// Work out the filenames that should be here
	//

	char missiontypestring [8];

	if      ( strcmp ( datatype, "SCIENTIFIC" ) == 0 ) {       UplinkStrncpy ( missiontypestring, "rsrch", sizeof ( missiontypestring ) );
	} else if	( strcmp ( datatype, "RESEARCH" ) == 0 ) {     UplinkStrncpy ( missiontypestring, "rsrch", sizeof ( missiontypestring ) );          // Not needed anymore, but older user files may have this
	} else if ( strcmp ( datatype, "CORPORATE" ) == 0 ) {      UplinkStrncpy ( missiontypestring, "corp", sizeof ( missiontypestring ) );
	} else if ( strcmp ( datatype, "CUSTOMER" ) == 0 ) {       UplinkStrncpy ( missiontypestring, "custmr", sizeof ( missiontypestring ) );
	} else if ( strcmp ( datatype, "SOFTWARE" ) == 0 ) {       UplinkStrncpy ( missiontypestring, "softw", sizeof ( missiontypestring ) );
	} else {	UplinkAbort ( "Unrecognised data type" );
	}

	char stolendatatitle [64];
	UplinkSnprintf ( stolendatatitle, sizeof ( stolendatatitle ), "%c%c%c%c-%s", target->companyname [0], target->companyname [1],
																  target->companyname [2], target->companyname [3],
																  missiontypestring );

	//
	// Lookup the dump computer
	//

	VLocation *vlourcomp = game->GetWorld ()->GetVLocation ( ourcompip );
	UplinkAssert (vlourcomp);
	Computer *ourcomp = vlourcomp->GetComputer ();
	UplinkAssert (ourcomp);

	//
	// Work out how much of the data has been successfully stolen
	// Ignore duplicate files or anything that doesn't have the
	// correct filename
	//

	int foundsize = 0;
	bool foundencrypted = false;

	bool *filefound = new bool [numfiles];
	for ( int fi = 0; fi < numfiles; ++fi )
		filefound [fi] = false;

	for ( int i = 0; i < ourcomp->databank.GetDataSize (); ++i ) {
		if ( ourcomp->databank.GetDataFile (i) ) {

			Data *thisfile = ourcomp->databank.GetDataFile (i);
			UplinkAssert (thisfile);

			if ( strstr ( thisfile->title, stolendatatitle ) != NULL ) {

				if ( thisfile->encrypted == 0 ) {

					int thisfileindex;

					char *lastspace = strrchr ( thisfile->title, ' ' );
					if ( lastspace ) {

						sscanf ( lastspace, " %d.dat", &thisfileindex );

						if ( thisfileindex >= 0 && thisfileindex < numfiles &&
							 filefound [thisfileindex] == false ) {

							foundsize += thisfile->size;
							filefound [thisfileindex] = true;

						}

					}

				}
				else {

					foundencrypted = true;

				}

			}

		}
	}

	//
	// If they've got less than half, they've failed
	// Otherwise, base their remaining payment on the
	// fraction that they successfully downloaded.
	//

	if ( foundsize == 0 ) {

		if ( foundencrypted )
			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_can_see_some_files_on", "We can see some files on the fileserver but they "		// ReImagined (D1-bulk)
															"appear to be encrypted.  You need to decrypt them "
															"before we make payment." ) );

		else
			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_can_t_find_any_of", "We can't find any of the files on the "		// ReImagined (D1-bulk)
															"file server we specified." ) );
		return false;

	}
	else if ( foundsize < datasize / 2 ) {

		if ( foundencrypted )
			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.you_haven_t_recovered_very_much", "You haven't recovered very much data and a lot of it "		// ReImagined (D1-bulk)
															"is encrypted - please copy more and decrypt all of it." ) );

		else
			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.you_haven_t_copied_very_much", "You haven't copied very much of the data - "		// ReImagined (D1-bulk)
															"we'll need more before we pay you." ) );

		return false;

	}
	else if ( foundsize == datasize ) {

		MissionCompleted ( mission, person, message );

		// Shut down the file server
		// TODO

		return true;

	}
	else {

		float fractionfound = (float) foundsize / (float) datasize;
		mission->payment = int (fractionfound * mission->payment);
		mission->payment = 100 * int (mission->payment / 100);
		if ( mission->payment < 100 ) mission->payment = 100;

		char newmessage [256];
		UplinkSnprintf ( newmessage, sizeof ( newmessage ), "We've reviewed your recent mission to copy data files.\n"
															  "It looks like you got most of the files but some are missing.\n"
															  "We've decided to reduce your remaining payment to %dc.", mission->payment );

		Message *m = new Message ();
		m->SetTo ( "PLAYER" );
		m->SetFrom ( person->name );
		m->SetSubject ( UT ( "missions.gen.your_recent_mission", "Your recent mission" ) );		// ReImagined (D1-bulk)
		m->SetBody ( newmessage );
		m->Send ();

		MissionCompleted ( mission, person, message );

		// Shut down the file server
		// TODO

		return true;

	}

}

bool MissionGenerator::IsMissionComplete_DestroyFile ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);

	char *ip = mission->completionA;
	char *filename = mission->completionB;

	VLocation *vl = game->GetWorld ()->GetVLocation (ip);
	UplinkAssert (vl);

	if ( strcmp ( filename, "ALL" ) == 0 ) {

		CompanyUplink *uplink = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
		UplinkAssert (uplink);

		for ( int in = 0; in < uplink->news.Size (); ++in ) {

			News *news = uplink->news.GetData (in);
			UplinkAssert (news);

			// method 1 - Delete all files

			if ( news->NEWSTYPE == NEWS_TYPE_DELETED && news->data1 && strcmp ( news->data1, ip ) == 0 ) {

				MissionCompleted ( mission, person, message );
				return true;

			}

			// method 2 - Destroy the entire computer

			if ( news->NEWSTYPE == NEWS_TYPE_COMPUTERDESTROYED && news->data1 && strcmp ( news->data1, ip ) == 0 ) {

				MissionCompleted ( mission, person, message );
				return true;

			}

		}

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_have_not_heard_word_yet", "We have not heard word yet that the damage has been done." ) );		// ReImagined (D1-bulk)
		return false;

	}
	else {

		Data *data = vl->GetComputer ()->databank.GetData ( filename );

		if ( !data ) {

			MissionCompleted ( mission, person, message );
			return true;

		}
		else {

			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.according_to_our_sources_the_file", "According to our sources, the file has not yet been deleted." ) );		// ReImagined (D1-bulk)
			return false;

		}

	}

}

bool MissionGenerator::IsMissionComplete_FindData ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);

	char *value1 = LowerCaseString ( mission->completionA );
	char *value2 = LowerCaseString ( mission->completionB );
	char *value3 = LowerCaseString ( mission->completionC );
	char *value4 = LowerCaseString ( mission->completionD );
	char *value5 = LowerCaseString ( mission->completionE );

	// All 5 values need to be in the message
	// (Unless they are NULL)

	char *msgbody = LowerCaseString ( message->GetBody () );
	bool success = true;

	if ( value1 && !( strstr ( msgbody, value1 ) ) ) success = false;
	if ( value2 && !( strstr ( msgbody, value2 ) ) ) success = false;
	if ( value3 && !( strstr ( msgbody, value3 ) ) ) success = false;
	if ( value4 && !( strstr ( msgbody, value4 ) ) ) success = false;
	if ( value5 && !( strstr ( msgbody, value5 ) ) ) success = false;

	delete [] value1;
	delete [] value2;
	delete [] value3;
	delete [] value4;
	delete [] value5;
	delete [] msgbody;

	if ( success ) {

		MissionCompleted ( mission, person, message );
		return true;

	}
	else {

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.this_data_appears_to_be_invalid", "This data appears to be invalid.  Please verify it." ) );		// ReImagined (D1-bulk)
		return false;

	}

}

bool MissionGenerator::IsMissionComplete_FindFinancial  ( Mission *mission, Person *person, Message *message )
{

    UplinkAssert (mission);
    UplinkAssert (message);

    // CompletionA = sourceIP accountNum
    // CompletionB = Field (balance, loan etc)
    // CompletionC = name of person responsible (if type == find source of transfer)

	char source_ip [SIZE_VLOCATION_IP];
	int source_acc;
	sscanf ( mission->completionA, "%s %d", source_ip, &source_acc );
	char source_acc_s [16];
	UplinkSnprintf ( source_acc_s, sizeof ( source_acc_s ), "%d", source_acc );

    char *field = mission->completionB;

	BankAccount *source_account = BankAccount::GetAccount ( source_ip, source_acc_s );
	UplinkAssert (source_account);

    if ( strcmp ( field, "Balance" ) == 0 ) {

        int actualbalance = source_account->balance;
        char sbalance [64];
        UplinkSnprintf ( sbalance, sizeof ( sbalance ), "%d", actualbalance );
        if ( strstr ( message->GetBody (), sbalance ) != NULL ) {

            MissionCompleted ( mission, person, message );
            return true;

        }
        else {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.could_you_please_verify_your_results", "Could you please verify your results.  We have reason to believe they are not accurate." ) );		// ReImagined (D1-bulk)
            return false;

        }

    }
    else if ( strcmp ( field, "Loan" ) == 0 ) {

        int actualloan = source_account->loan;
        char sloan [64];
        UplinkSnprintf ( sloan, sizeof ( sloan ), "%d", actualloan );
        if ( strstr ( message->GetBody (), sloan ) != NULL ) {

            MissionCompleted ( mission, person, message );
            return true;

        }
        else {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.could_you_please_verify_your_results", "Could you please verify your results.  We have reason to believe they are not accurate." ) );		// ReImagined (D1-bulk)
            return false;

        }

    }
    else if ( strcmp ( field, "TraceTransfer" ) == 0 ) {

        char *personresponsible = LowerCaseString (mission->completionC);
        UplinkAssert (personresponsible);

		char *messagebody = LowerCaseString(message->GetBody ());

		bool ispersonresponsible = ( strstr ( messagebody, personresponsible ) != NULL );

		delete [] personresponsible;
		delete [] messagebody;

		if ( ispersonresponsible ) {

            MissionCompleted ( mission, person, message );
            return true;

        }
        else {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.could_you_please_verify_your_results_2", "Could you please verify your results.  We have reason to believe that person is not responsible." ) );		// ReImagined (D1-bulk)
            return false;

        }

    }
    else {

        UplinkAbort ( "Error in IsMissionComplete_FindFinancial" );
        return false;

    }

}

bool MissionGenerator::IsMissionComplete_ChangeData	( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);

	char *ip			= mission->completionA;
	char *personname	= mission->completionB;
	char *fieldname		= mission->completionC;

	VLocation *vl = game->GetWorld ()->GetVLocation (ip);
	UplinkAssert (vl);
	Computer *comp = vl->GetComputer ();
	UplinkAssert (comp);

	Record *rec = comp->recordbank.GetRecordFromName ( personname );

	if ( rec ) {

		// This is the record that should have been jimmied
		bool foundStrings = false;
		char *fieldvalue = rec->GetField ( fieldname );

		if ( fieldvalue ) {

			char *string1 = mission->completionD ? LowerCaseString ( mission->completionD ) : NULL;      
			char *string2 = mission->completionE ? LowerCaseString ( mission->completionE ) : NULL;

			char *fieldvaluelower = LowerCaseString ( fieldvalue );
			foundStrings = ( strstr ( fieldvaluelower, string1 ) && strstr ( fieldvaluelower, string2 ) );
			delete [] fieldvaluelower;

			if ( string1 )
				delete [] string1;
			if ( string2 )
				delete [] string2;

		}

		if ( foundStrings ) {

			// Mission Accomplished
			MissionCompleted ( mission, person, message );
			return true;

		}
		else {

			MissionNotCompleted ( mission, person, message, UT ( "missions.gen.you_haven_t_changed_the_data", "You haven't changed the data yet" ) );		// ReImagined (D1-bulk)
			return false;

		}

	}

	// Oh dear.  The record hasn't been found, but it should be there

	UplinkAbort ( "MissionGenerator::IsMissionComplete_ChangeData - could not find record" );
	return false;				// Keeps the compiler happy

}

bool MissionGenerator::IsMissionComplete_FrameUser ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);
	UplinkAssert (person);
	UplinkAssert (message);

	char *personname = mission->completionA;
	char *framedfor  = mission->completionB;
	char *ip		 = mission->completionC;

	//
	// Has the person been arrested?
	// Look through recent news articles
	//

	bool arrested = false;

	CompanyUplink *uplink = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert (uplink);

	for ( int i = 0; i < uplink->news.Size (); ++i ) {

		News *news = uplink->news.GetData (i);
		UplinkAssert (news);

		if ( news->NEWSTYPE == NEWS_TYPE_ARREST && news->data1 && strcmp ( news->data1, personname ) == 0 ) {

			if ( strcmp ( framedfor, "FINANCIAL" ) == 0 || strcmp ( framedfor, "DESTROYALL" ) == 0 ) {

				// Make sure he was arrested for hacking this computer
				arrested = (news->data2 && ip && strcmp ( news->data2, ip ) == 0);
				break;

			}
			else {

				// Could have hacked anywhere - ip not important
				arrested = true;
				break;

			}

		}

	}

	if ( !arrested ) {

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.that_person_has_not_yet_been", "That person has not yet been arrested.  We will not make payment until then." ) );		// ReImagined (D1-bulk)
		return false;

	}
	else {

		// They have been arrested - but was the crime commited?

		if ( strcmp ( framedfor, "HACKING" ) == 0 ) {								// Bog standard hack

			if ( strcmp ( message->from, "PLAYER" ) == 0 )
				game->GetWorld ()->GetPlayer ()->score_peoplefucked ++;

			MissionCompleted ( mission, person, message );
			return true;

		}
		else if ( strcmp ( framedfor, "FINANCIAL" ) == 0 ) {						// Financial fraud

			for ( int in = 0; in < uplink->news.Size (); ++in ) {

				News *news = uplink->news.GetData (in);
				UplinkAssert (news);

				if ( news->NEWSTYPE == NEWS_TYPE_HACKED && news->data1 && ip && strcmp ( news->data1, ip ) == 0 ) {

					if ( strcmp ( message->from, "PLAYER" ) == 0 )
						game->GetWorld ()->GetPlayer ()->score_peoplefucked ++;

					MissionCompleted ( mission, person, message );
					return true;

				}

			}

		}
		else if ( strcmp ( framedfor, "DESTROYALL" ) == 0 ) {						// Destroying all files

			for ( int in = 0; in < uplink->news.Size (); ++in ) {

				News *news = uplink->news.GetData (in);
				UplinkAssert (news);

				if ( news->NEWSTYPE == NEWS_TYPE_DELETED && news->data1 && ip && strcmp ( news->data1, ip ) == 0 ) {

					if ( strcmp ( message->from, "PLAYER" ) == 0 ) {
						game->GetWorld ()->GetPlayer ()->score_peoplefucked ++;
						game->GetWorld ()->GetPlayer ()->score_systemsfucked ++;
					}

					MissionCompleted ( mission, person, message );
					return true;

				}

			}

		}

		// If we get here then the crime wasn't committed

		MissionFailed ( mission, person, UT ( "missions.gen.the_person_was_arrested_but_not", "The person was arrested but not for the crimes we specifically asked for.  As such we will not be making payment." ) );		// ReImagined (D1-bulk)
		return false;

	}

}

bool MissionGenerator::IsMissionComplete_TraceUser ( Mission *mission, Person *person, Message *message )
{

	char *personname    = LowerCaseString (mission->completionA);
	char *targetaccount = mission->completionC ?
                            LowerCaseString (mission->completionC) :
                            NULL;                                       // NULL unless this is a TraceUser_MoneyTransfer
    char *msgbody       = LowerCaseString ( message->GetBody () );

	// Check the person's name is in the mail

	bool success = false;

	if ( strstr ( msgbody, personname ) != NULL ) {

		if ( strcmp ( message->from, "PLAYER" ) == 0 )
			game->GetWorld ()->GetPlayer ()->score_peoplefucked ++;

		MissionCompleted ( mission, person, message );
		success = true;

	}
	else {

        if ( targetaccount && strstr ( msgbody, targetaccount ) != NULL ) {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_ve_determined_that_the_money", "We've determined that the money was transfered into "		// ReImagined (D1-bulk)
                                                            "an account owned by that person, but we do not believe "
                                                            "he was personally responsible.\n\n"
                                                            "We want the name of the Hacker who performed the transfer." ) );
        }
        else
		    MissionNotCompleted ( mission, person, message, UT ( "missions.gen.this_person_was_not_responsible", "This person was not responsible." ) );		// ReImagined (D1-bulk)

		success = false;

	}

	delete [] personname;
	if ( targetaccount )
		delete [] targetaccount;
	delete [] msgbody;

	return success;

}

bool MissionGenerator::IsMissionComplete_ChangeAccount ( Mission *mission, Person *person, Message *message )
{

	char source_ip [SIZE_VLOCATION_IP];
	char target_ip [SIZE_VLOCATION_IP];
	int source_acc;
	int target_acc;
	int amount;
	int source_balance;
	int target_balance;

	UplinkAssert (mission);

	sscanf ( mission->completionA, "%s %d", source_ip, &source_acc );
	sscanf ( mission->completionB, "%s %d", target_ip, &target_acc );
	sscanf ( mission->completionC, "%d", &amount );
	sscanf ( mission->completionD, "%d", &source_balance );
	sscanf ( mission->completionE, "%d", &target_balance );

	char source_acc_s [16];
	char target_acc_s [16];
	UplinkSnprintf ( source_acc_s, sizeof ( source_acc_s ), "%d", source_acc );
	UplinkSnprintf ( target_acc_s, sizeof ( target_acc_s ), "%d", target_acc );

	// Check the money has been transferred

	BankAccount *source_account = BankAccount::GetAccount ( source_ip, source_acc_s );
	UplinkAssert (source_account);

	BankAccount *target_account = BankAccount::GetAccount ( target_ip, target_acc_s );
	UplinkAssert (target_account);

	bool hasLogs = source_account->HasTransferOccured ( source_ip, target_ip, target_acc, amount, true );

	if ( hasLogs || ( ( source_balance - amount ) >= source_account->balance && ( target_balance + amount ) <= target_account->balance ) ) {

		MissionCompleted ( mission, person, message );
		return true;

	}
	else if ( source_balance != source_account->balance && target_balance != target_account->balance ) {

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.a_transfer_seem_to_have_occured", "A transfer seem to have occured, verify the amount transfered." ) );		// ReImagined (D1-bulk)

	}
	else {

		MissionNotCompleted ( mission, person, message, UT ( "missions.gen.the_transfer_has_not_occured", "The transfer has not occured." ) );		// ReImagined (D1-bulk)

	}

	return false;

}

bool MissionGenerator::IsMissionComplete_RemoveComputer ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);
	UplinkAssert (person);
	UplinkAssert (message);

	char *sourceip = mission->completionA;
	VLocation *vl = game->GetWorld ()->GetVLocation ( sourceip );
	UplinkAssert (vl);
	Computer *comp = vl->GetComputer ();
	UplinkAssert (comp);


	//
	// look for word that the system was shut down
	//

	CompanyUplink *uplink = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert (uplink);

	for ( int in = 0; in < uplink->news.Size (); ++in ) {

		News *news = uplink->news.GetData (in);
		UplinkAssert (news);

		if ( news->NEWSTYPE == NEWS_TYPE_COMPUTERDESTROYED &&
			 news->data1 && strcmp ( news->data1, sourceip ) == 0 ) {

			// Data bank formatted
			// System shut down

			if ( strcmp ( message->from, "PLAYER" ) == 0 )
				game->GetWorld ()->GetPlayer ()->score_systemsfucked ++;

			MissionCompleted ( mission, person, message );
			return true;

		}
		else if ( news->NEWSTYPE == NEWS_TYPE_COMPUTERSHUTDOWN &&
			  	  news->data1 && strcmp ( news->data1, sourceip ) == 0 ) {

			// System shut down
			// But files not deleted

			Message *msg = new Message ();
			msg->SetTo ( message->from );
			msg->SetFrom ( person->name );
			msg->SetSubject ( UT ( "missions.gen.problems_with_mission_completion", "Problems with mission completion" ) );		// ReImagined (D1-bulk)
			msg->SetBody ( UT ( "missions.gen.it_appears_the_target_system_was", "It appears the target system was shut down, but the files were not deleted.\n"		// ReImagined (D1-bulk)
						   "This means the company will most likely be able to recover the data.\n\n"
						   "As such, we will only be paying you half the remaining money.\n\n"
						   "In future, you should delete all files before shutting the system down." ) );
			msg->Send ();

			mission->payment /= 2;
			MissionCompleted ( mission, person, message );
			return true;

		}

	}

	MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_have_not_heard_word_yet_2", "We have not heard word yet that the system has been destroyed." ) );		// ReImagined (D1-bulk)
	return false;

}

bool MissionGenerator::IsMissionComplete_RemoveCompany ( Mission *mission, Person *person, Message *message )
{
	return false;
}

bool MissionGenerator::IsMissionComplete_RemoveUser	( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);
	UplinkAssert (person);
	UplinkAssert (message);

	char *personname = mission->completionA;

	//
	// Look through recent news articles
	//

	CompanyUplink *uplink = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert (uplink);

	for ( int i = 0; i < uplink->news.Size (); ++i ) {

		News *news = uplink->news.GetData (i);
		UplinkAssert (news);

		if ( news->NEWSTYPE == NEWS_TYPE_ARREST && news->data1 && strcmp ( news->data1, personname ) == 0 ) {

			if ( strcmp ( message->from, "PLAYER" ) == 0 )
				game->GetWorld ()->GetPlayer ()->score_peoplefucked ++;

			MissionCompleted ( mission, person, message );
			return true;

		}

	}

	MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_don_t_believe_you_have", "We don't believe you have done sufficient damage yet." ) );		// ReImagined (D1-bulk)
	return false;

}

bool MissionGenerator::IsMissionComplete_PayFine ( Mission *mission, Person *person, Message *message )
{

	UplinkAssert (mission);
	UplinkAssert (person);
	UplinkAssert (message);

	char *finedperson = mission->completionA;

	char target_ip [SIZE_VLOCATION_IP];
	char target_accno [16];
	sscanf ( mission->completionB, "%s %s", target_ip, target_accno );

	int amount;
	sscanf ( mission->completionC, "%d", &amount );

	//
	// Get the target account that should have the money in
	//

	BankAccount *target_account = BankAccount::GetAccount ( target_ip, target_accno );
	UplinkAssert (target_account);

	//
	// Check the money has been transfered
	//

	bool success = target_account->HasTransferOccured ( finedperson, amount );
	if ( !success ) {
		Player *pl = game->GetWorld()->GetPlayer();
		if ( strcmp ( finedperson, pl->handle ) == 0 ) {
			for ( int i = 0; i < pl->accounts.Size (); ++i ) {
				char ip [SIZE_VLOCATION_IP];
				char accno [16];
				sscanf ( pl->accounts.GetData (i), "%s %s", ip, accno );

				BankAccount *ba = BankAccount::GetAccount ( ip, accno );
				if ( ba && ( success = target_account->HasTransferOccured ( ba->name, amount ) ) )
					break;
			}
		}
	}

	if ( success ) {

		std::ostrstream body;

		//body << "Payment of your fine has been received for the following offence: \n"
		//	 << mission->GetDetails () << "\n\n"
		//	 << "We hope this has been a sufficient deterent to hacking "
		//		"into our systems in future." << '\x0';
		
		body << UT ( "missions.gen.payment_of_your_fine_has_been", "Payment of your fine has been received for the following offence: \n" )		// ReImagined (D1-bulk)
			 << mission->GetDetails () << "\n" << '\x0';

		Message *m = new Message ();
		m->SetTo ( message->from );
		m->SetFrom ( person->name );
		m->SetSubject ( UT ( "missions.gen.fine_paid", "Fine paid" ) );		// ReImagined (D1-bulk)
		m->SetBody ( body.str () );
		m->Send ();

		body.rdbuf()->freeze( 0 );
		//delete [] body.str ();


	}
	else {

		std::ostrstream body;
		body << UT ( "missions.gen.we_have_still_not_received_payment", "We have still not received payment for the following fine: \n" )		// ReImagined (D1-bulk)
			 << mission->GetDetails () << "\n\n"
			 << UT ( "missions.gen.please_ensure_this_payment_reaches_us", "Please ensure this payment reaches us soon to avoid further action." )		// ReImagined (D1-bulk)
			 << '\x0';

		Message *m = new Message ();
		m->SetTo ( message->from );
		m->SetFrom ( person->name );
		m->SetSubject ( UT ( "missions.gen.outstanding_fine_still_not_paid", "Outstanding fine still not paid" ) );		// ReImagined (D1-bulk)
		m->SetBody ( body.str () );
		m->Send ();

		body.rdbuf()->freeze( 0 );
		//delete [] body.str ();

	}

	return success;

}

bool MissionGenerator::IsMissionComplete_Special ( Mission *mission, Person *person, Message *message )
{

    UplinkAssert (mission);

    if ( strcmp ( mission->description, PlotGenerator::SpecialMissionDescription ( SPECIALMISSION_MOLE ) ) == 0 ) {

        // First - has the player already done this?

        if ( game->GetWorld ()->plotgenerator.PlayerCompletedSpecialMission (SPECIALMISSION_MOLE) ) {

	        Message *m = new Message ();
	        m->SetTo ( message->from );
	        m->SetFrom ( person->name );
	        m->SetSubject ( UT ( "missions.gen.mission_withdrawn", "Mission withdrawn" ) );		// ReImagined (D1-bulk)
	        m->SetBody ( UT ( "missions.gen.it_appears_you_have_already_sold", "It appears you have already sold the information.\n\n"		// ReImagined (D1-bulk)
                         "Since it is now in the public domain, we have withdrawn the mission offer." ) );
	        m->Send ();

            return true;

        }

        char *ourcompip = mission->completionA;

	    //
	    // Lookup the dump computer
	    //

	    VLocation *vlourcomp = game->GetWorld ()->GetVLocation ( ourcompip );
	    UplinkAssert (vlourcomp);
	    Computer *ourcomp = vlourcomp->GetComputer ();
	    UplinkAssert (ourcomp);

	    //
	    // Work out how much of the data has been successfully stolen
	    // Ignore duplicate files or anything that doesn't have the
	    // correct filename
	    //

	    int foundsize = 0;
        bool foundprogram = false;
        int numfiles = 10;

	    bool *filefound = new bool [numfiles];
	    for ( int fi = 0; fi < numfiles; ++fi )
		    filefound [fi] = false;

	    for ( int i = 0; i < ourcomp->databank.GetDataSize (); ++i ) {
		    if ( ourcomp->databank.GetDataFile (i) ) {

			    Data *thisfile = ourcomp->databank.GetDataFile (i);
			    UplinkAssert (thisfile);

			    if ( strstr ( thisfile->title, "Uplink_Agent_Data" ) != NULL &&
				     thisfile->encrypted == 0 ) {

				    char unused [64];
				    int thisfileindex;

				    sscanf ( thisfile->title, "%s %d.dat", unused, &thisfileindex );

				    if ( thisfileindex >= 0 && thisfileindex < numfiles &&
					     filefound [thisfileindex] == false ) {

					    foundsize += thisfile->size;
					    filefound [thisfileindex] = true;

				    }

			    }

                if ( strcmp ( thisfile->title, "Uplink_Agent_List" ) == 0 &&
                    thisfile->encrypted == 0 ) {

                    foundprogram = true;

                }

		    }
	    }

        //
        // Respond based on the data size found
        //

        if ( foundsize == 0 && foundprogram == false ) {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.we_don_t_see_any_data", "We don't see any data on our fileserver that contains "		// ReImagined (D1-bulk)
                                                            "the names of any Uplink Agents.  Did you upload and "
                                                            "decrypt the data?" ) );
            return false;

        }
        else if ( foundsize == 0 && foundprogram == true ) {

            MissionNotCompleted ( mission, person, message, UT ( "missions.gen.looks_like_you_ve_uploaded_the", "Looks like you've uploaded the Uplink Agent List program, "		// ReImagined (D1-bulk)
                                                            "but we don't see any data on our fileserver that contains "
                                                            "the names of any Uplink Agents.  The program is useless "
                                                            "without the data.\n\n"
                                                            "Did you upload and decrypt the data?" ) );
            return false;

        }
        else if ( foundsize > 0 ) {

            int foundpercent = (int) ( 100 * ((float) foundsize / (float) 50) );
            int payment = (int) ( PAYMENT_SPECIALMISSION_MOLE * 0.75 * ((float) foundpercent / (float) 100) );
            if ( foundprogram ) payment += (int) ( PAYMENT_SPECIALMISSION_MOLE * 0.25 );
            payment = 100 * (int) (payment / 100);

            std::ostrstream body;
            body << UT ( "missions.gen.weve_just_checked_our_fileserver_and", "Weve just checked our fileserver, and we can see lots of data containing the handles of "		// ReImagined (D1-bulk)
                    "Agents and their real-world names.  This data will come in very handy.\n" );

            if ( foundpercent == 100 )
                body << UT ( "missions.gen.in_the_end_we_were_able", "In the end we were able to achieve almost all of the Uplink Agent names.\n" );		// ReImagined (D1-bulk)

            else
                body << UT ( "missions.gen.in_the_end_we_were_able_2", "In the end we were able to achieve roughly " ) << 10 * (int) (foundpercent / 10)		// ReImagined (D1-bulk)
                     << UT ( "missions.gen.percent_of_the_uplink_agent_names", " percent of the Uplink Agent names.\n" );		// ReImagined (D1-bulk)

            if ( foundprogram )
                body << UT ( "missions.gen.we_also_noticed_you_uploaded_the", "We also noticed you uploaded the List program used by Uplink Corporation.\n" );		// ReImagined (D1-bulk)
            else
                body << UT ( "missions.gen.unfortunately_you_didnt_upload_the_list", "Unfortunately you didnt upload the List program used to access the data. This will make "		// ReImagined (D1-bulk)
                        "recovery of the source data more difficult.\n" );

            if ( payment == PAYMENT_SPECIALMISSION_MOLE )
                body << UT ( "missions.gen.we_will_therefore_be_paying_you", "We will therefore be paying you the full " ) << payment << UT ( "missions.gen.credits_3", " credits.\n\n" );		// ReImagined (D1-bulk)

            else
                body << UT ( "missions.gen.based_on_this_we_will_only", "Based on this, we will only be paying you " ) << payment << UT ( "missions.gen.credits_for_the_mission_out_of", " credits for the mission, "		// ReImagined (D1-bulk)
                        "out of an available " ) << PAYMENT_SPECIALMISSION_MOLE << ".\n\n";

            body << UT ( "missions.gen.once_again_congratulations_on_an_incredible", "Once again, congratulations on an incredible hack.\n\nEND" );		// ReImagined (D1-bulk)
            body << '\x0';

	        Message *m = new Message ();
	        m->SetTo ( message->from );
	        m->SetFrom ( person->name );
	        m->SetSubject ( UT ( "missions.gen.mission_completed", "Mission completed" ) );		// ReImagined (D1-bulk)
	        m->SetBody ( body.str() );
	        m->Send ();

			body.rdbuf()->freeze( 0 );
			//delete [] body.str ();

            //
            // Money, ratings etc
            //

            game->GetWorld ()->GetPlayer ()->ChangeBalance ( payment, "Services Rendered" );
            game->GetWorld ()->GetPlayer ()->rating.ChangeNeuromancerScore ( -200 );
            game->GetWorld ()->plotgenerator.specialmissionscompleted |= (1 << SPECIALMISSION_MOLE);


            //
            // Schedule the murders for a week from now
            //

            Date rundate;
            rundate.SetDate ( &game->GetWorld ()->date );
            rundate.AdvanceDay ( 7 );

	        NotificationEvent *ne = new NotificationEvent ();
	        ne->SetTYPE ( NOTIFICATIONEVENT_TYPE_AGENTSONLISTDIE );
	        ne->SetRunDate ( &rundate );
	        game->GetWorld ()->scheduler.ScheduleEvent ( ne );

            return true;

        }

    }

    return false;

}

