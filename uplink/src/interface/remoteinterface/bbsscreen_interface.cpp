
#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>

#include <stdio.h>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/scrollbox.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/bbsscreen_interface.h"
#include "interface/remoteinterface/contactscreen_interface.h"

#include "world/computer/computerscreen/bbsscreen.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/mission.h"
#include "world/company/companyuplink.h"
#include "world/generator/missiongenerator.h"
#include "reimagined/ui/remoteglass.h"     // ReImagined: locked row colour
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels
#include "reimagined/missions/hubs.h"					// ReImagined (HUBS): legal / black market contract hubs

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "reimagined/ui/windowdrag.h"	// ReImagined: list rows follow a resized screen

#include "mmgr.h"


// === Initialise static variables ============================================


int BBSScreenInterface::baseoffset = 0;
int BBSScreenInterface::currentselect = -1;
int BBSScreenInterface::previousnummessages = 0;
int BBSScreenInterface::previousupdate = 0;

// ============================================================================


void BBSScreenInterface::ClickBBSButton ( Button *button )
{

	int index;
	sscanf ( button->name, "BBmessage %d", &index );

	index += baseoffset;

	// Dirty the old button
	char oldname [128];
	UplinkSnprintf ( oldname, sizeof ( oldname ), "BBmessage %d", currentselect - baseoffset );
	EclDirtyButton ( oldname );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( RiHubMission ( cu, RiHubCurrent (), index ) ) {		// ReImagined (HUBS)

		currentselect = index;

		if ( game->GetWorld ()->GetPlayer ()->rating.uplinkrating >= RiHubMission ( cu, RiHubCurrent (), index )->minuplinkrating ) 		// ReImagined (HUBS)
			EclRegisterCaptionChange ( "bbs_details", RiHubMission ( cu, RiHubCurrent (), index )->GetDetails (), 2000 );		// ReImagined (HUBS)

		else
			EclRegisterCaptionChange ( "bbs_details", UT("remote.bbsscreen.you_do_not_have_a", "You do not have a sufficient Uplink Rating to view this message."), 2000 );		// ReImagined (D1-bulk)

	}
	
}

void BBSScreenInterface::DrawBBSButton ( Button *button, bool highlighted, bool clicked )
{

	int index;
	sscanf ( button->name, "BBmessage %d", &index );
	index += baseoffset;

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	if ( !RiRemoteGlassActive () )		// ReImagined: rows must not paint the backdrop over the glass window
	clear_draw ( button->x, button->y, button->width, button->height );

	// Get the text from mission number (index + baseoffset)

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Mission *mission = RiHubMission ( cu, RiHubCurrent (), index );		// ReImagined (HUBS)

	if ( mission ) {
		
		if ( index == currentselect ) {

			glBegin ( GL_QUADS );
				SetColour ( "PanelHighlightA" );        glVertex2i ( button->x, button->y );
				SetColour ( "PanelHighlightB" );        glVertex2i ( button->x + button->width, button->y );
				SetColour ( "PanelHighlightA" );        glVertex2i ( button->x + button->width, button->y + button->height );
				SetColour ( "PanelHighlightB" );        glVertex2i ( button->x, button->y + button->height );
			glEnd ();

		}

		if ( highlighted ) {

			SetColour ( "PanelHighlightBorder" );
			border_draw ( button );

		}

		char date [64], subject [256];
		bool encrypted = ( game->GetWorld ()->GetPlayer ()->rating.uplinkrating < mission->minuplinkrating );

		if ( !encrypted ) {

			float ratingdif = (float)(game->GetWorld ()->GetPlayer ()->rating.uplinkrating - mission->minuplinkrating);
			if ( ratingdif > 5.0f ) ratingdif = 5.0f;
			
			UplinkStrncpy ( subject, mission->description, sizeof ( subject ) );
			UplinkStrncpy ( date, mission->createdate.GetShortString (), sizeof ( date ) );

#ifdef DEMOGAME
            glColor4f ( 1.0f - ratingdif * 0.2f, 1.0f - ratingdif * 0.2f, 1.0f - ratingdif * 0.2f, 1.0f );
#else
			glColor4f ( 1.0f - ratingdif * 0.1f, 1.0f - ratingdif * 0.1f, 1.0f - ratingdif * 0.1f, 1.0f );
#endif

		}
		else {

			UplinkStrncpy ( subject, "Encrypted (Insufficient Uplink Rating)", sizeof ( subject ) );
			UplinkStrncpy ( date, "Unknown", sizeof ( date ) );

			if ( !RiRemoteLockedColour () )		// ReImagined: readable, dimmed grey on glass
				glColor4f ( 0.2f, 0.2f, 0.2f, 1.0f );		

		}

		GciDrawText ( button->x + 110, button->y + 10, subject );
		GciDrawText ( button->x + 5, button->y + 10, date );

	}

	glDisable ( GL_SCISSOR_TEST );

}

void BBSScreenInterface::DrawDetails ( Button *button, bool highlighted, bool clicked )
{

	bool glassPanel = RiGlassPanelBox ( button->x, button->y, button->width, button->height );   // ReImagined (GW-7)
	if ( !glassPanel ) {

	glBegin ( GL_QUADS );
		SetColour ( "PanelBackgroundA" );       glVertex2i ( button->x, button->y + button->height );
		SetColour ( "PanelBackgroundB" );       glVertex2i ( button->x, button->y );
		SetColour ( "PanelBackgroundA" );       glVertex2i ( button->x + button->width, button->y );
		SetColour ( "PanelBackgroundB" );       glVertex2i ( button->x + button->width, button->y + button->height );
	glEnd ();

	}

    SetColour ( "PanelBorder" );
	if ( !glassPanel ) border_draw ( button );   // ReImagined (GW-7)

	text_draw ( button, highlighted, clicked );

}

void BBSScreenInterface::MousedownBBSButton ( Button *button )
{

	int index;
	sscanf ( button->name, "BBmessage %d", &index );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( RiHubMission ( cu, RiHubCurrent (), index + baseoffset ) ) 		// ReImagined (HUBS)
		button_click ( button );
	

}

void BBSScreenInterface::HighlightBBSButton ( Button *button )
{

	int index;
	sscanf ( button->name, "BBmessage %d", &index );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( RiHubMission ( cu, RiHubCurrent (), index + baseoffset ) )		// ReImagined (HUBS)
		button_highlight ( button );

}

void BBSScreenInterface::ExitClick ( Button *button )
{

	BBSScreen *bbs = (BBSScreen *) game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
	UplinkAssert (bbs);

	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( bbs->nextpage, bbs->GetComputer () );

}

void BBSScreenInterface::AcceptClick ( Button *button )
{

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Mission *mission = RiHubMission ( cu, RiHubCurrent (), currentselect );		// ReImagined (HUBS)

	if ( mission ) {

		// Can we auto-accept this mission?

		if ( mission->acceptrating == -1 ) {

			EclRegisterCaptionChange ( "bbs_details", "This mission cannot be auto-accepted.  You must contact the employers"
													  "to accept this mission." );

			return;

		}

		// There are some cases where a mission cannot be accepted
		// -eg trace a hacker who is in fact the player
		// This should be duplicated in the contact button code

		if ( mission->TYPE == MISSION_TRACEUSER &&
			 strcmp ( mission->completionA, "PLAYER" ) == 0 ) {

			EclRegisterCaptionChange ( "bbs_details", "We cannot allow you to accept this mission, on the specific "
													  "instructions of the employer." );

			return;

		}

		if ( game->GetWorld ()->GetPlayer ()->rating.uplinkrating >= mission->acceptrating ) {

			game->GetWorld ()->GetPlayer ()->GiveMission ( mission );
		
			cu->missions.RemoveData ( RiHubRealIndex ( cu, RiHubCurrent (), currentselect ) );		// ReImagined (HUBS): view index -> list index
		
			currentselect = -1;
			EclRegisterCaptionChange ( "bbs_details", " " );

		}		
		else {

			EclRegisterCaptionChange ( "bbs_details", "You do not have a sufficient Uplink Rating to auto-accept this mission."
													  "You must first contact the employers." );

		}

	}

}

void BBSScreenInterface::ContactClick ( Button *button )
{

	// Get the currently selected mission

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Mission *mission = RiHubMission ( cu, RiHubCurrent (), currentselect );		// ReImagined (HUBS)

	// Get the bbs screen

	BBSScreen *bbs = (BBSScreen *) game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
	UplinkAssert (bbs);
	
	if ( mission && bbs->contactpage != -1 ) {

		// There are some cases where a mission cannot be dealt with
		// -eg trace a hacker who is in fact the player
		// This code is repeated in the accept button code

		if ( mission->TYPE == MISSION_TRACEUSER &&
			 strcmp ( mission->completionA, "PLAYER" ) == 0 ) {

			EclRegisterCaptionChange ( "bbs_details", "We cannot allow you to contact this employer, "
													  "on their specific instructions." );

			return;

		}

		if ( game->GetWorld ()->GetPlayer ()->rating.uplinkrating >= mission->minuplinkrating ) {

			game->GetInterface ()->GetRemoteInterface ()->RunScreen ( bbs->contactpage, bbs->GetComputer () );
			
			ContactScreenInterface *cs = (ContactScreenInterface *) game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ();
			
			UplinkAssert ( cs );
			UplinkAssert ( cs->ScreenID () == SCREEN_CONTACTSCREEN );

			cs->SetTYPE ( CONTACT_TYPE_MISSION );
			cs->SetMission ( mission );

		}
		else {

			EclRegisterCaptionChange ( "bbs_details", UT("remote.bbsscreen.you_do_not_have_a_2", "You do not have a sufficient Uplink Rating to contact this employer.") );		// ReImagined (D1-bulk)

		}

	}

}

void BBSScreenInterface::ScrollChange ( char *scrollname, int newValue )
{

    baseoffset = newValue;

	for ( int i = 0; i < NumItemsOnScreen(); ++i ) {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "BBmessage %d", i );
		EclDirtyButton ( name );

	}

}

bool BBSScreenInterface::EscapeKeyPressed ()
{

    ExitClick (NULL);    
    return true;

}

int BBSScreenInterface::NumItemsOnScreen ()
{
    int screenheight = app->GetOptions()->GetOptionValue( "graphics_screenheight" );
    int availablePixels = screenheight - 200 - 45;
    return WindowLayoutRemoteRows ( availablePixels/20, 20 );		// ReImagined: more rows when the player made the screen taller
}

void BBSScreenInterface::Create ( ComputerScreen *newcs )
{

	if ( !IsVisible () ) {

		UplinkAssert ( newcs );
		cs = newcs;

		EclRegisterButton ( 20, 30, 100, 15, UT("remote.bbsscreen.date", "Date"), UT("remote.bbsscreen.this_column_shows_the_date_tip", "This column shows the date the message was submitted"), "bbs_date" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 125, 30, 22 + SY(388) - 125 + 15, 15, (char *) RiHubTitle ( RiHubCurrent () ), UT("remote.bbsscreen.this_column_shows_the_subject_tip", "This column shows the subject of the message"), "bbs_subject" );		// ReImagined (HUBS)

		for ( int i = 0; i < NumItemsOnScreen(); ++i ) {

			char name [128];
			UplinkSnprintf ( name, sizeof ( name ), "BBmessage %d", i );
			EclRegisterButton ( 20, i * 20 + 50, SY(388), 17, "", UT("remote.bbsscreen.read_this_bulletin_board_message_tip", "Read this Bulletin Board message"), name );		// ReImagined (D1-bulk)
			EclRegisterButtonCallbacks ( name, DrawBBSButton, ClickBBSButton, MousedownBBSButton, HighlightBBSButton ); 
						
		}
		
        int baseX = 23 + SY(388) - 55;
        int baseY = 50 + NumItemsOnScreen() * 20;

        EclRegisterButton ( 20, baseY, SY(388) - 55, 110, "", "", "bbs_details" );
		EclRegisterButtonCallbacks ( "bbs_details", DrawDetails, NULL, NULL, NULL );

		EclRegisterButton ( baseX, baseY, 70, 15, UT("remote.bbsscreen.accept", "Accept"), UT("remote.bbsscreen.accept_this_mission_tip", "Accept this mission"), "bbs_accept" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "bbs_accept", AcceptClick );

		EclRegisterButton ( baseX, baseY + 20, 70, 15, UT("remote.bbsscreen.contact", "Contact"), UT("remote.bbsscreen.contact_the_employer_of_this_tip", "Contact the employer of this mission"), "bbs_contact" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "bbs_contact", ContactClick );

		EclRegisterButton ( baseX, baseY + 110 - 15, 70, 15, UT("remote.bbsscreen.exit_bbs", "Exit BBS"), UT("remote.bbsscreen.close_the_bbs_screen_and_tip", "Close the BBS screen and return to the main menu"), "bbs_exit" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "bbs_exit", ExitClick );

    	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	    UplinkAssert ( cu );
        ScrollBox::CreateScrollBox ( "bbs_scroll", 22 + SY(388), 47, 15, NumItemsOnScreen() * 20, RiHubCount ( cu, RiHubCurrent () ), 12, 0, ScrollChange );		// ReImagined (HUBS): this hub only

		baseoffset = 0;
		currentselect = -1;

	}


}

void BBSScreenInterface::Remove ()
{

	if ( IsVisible () ) {

		for ( int i = 0; i < NumItemsOnScreen(); ++ i ) {

			char name [128];
			UplinkSnprintf ( name, sizeof ( name ), "BBmessage %d", i );

			EclRemoveButton ( name );

		}

		EclRemoveButton ( "bbs_details" );

		EclRemoveButton ( "bbs_date" );
		EclRemoveButton ( "bbs_subject" );
		
//		EclRemoveButton ( "bbs_scrollup" );
//		EclRemoveButton ( "bbs_scrolldown" );
//		EclRemoveButton ( "bbs_scrollbar" );

		EclRemoveButton ( "bbs_accept" );
		EclRemoveButton ( "bbs_contact" );

		EclRemoveButton ( "bbs_exit" );

        ScrollBox::RemoveScrollBox( "bbs_scroll" );

	}

}

bool BBSScreenInterface::IsVisible ()
{

	return ( EclGetButton ( "bbs_details" ) != 0 );	

}

void BBSScreenInterface::Update ()
{

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	int newnummessages = RiHubCount ( cu, RiHubCurrent () );		// ReImagined (HUBS): this hub only
    if ( newnummessages != previousnummessages ) {
        ScrollBox::GetScrollBox( "bbs_scroll" )->SetNumItems( newnummessages );
		previousnummessages = newnummessages;
    }

	if ( time(NULL) > previousupdate ) {

		for ( int i = 0; i < NumItemsOnScreen(); ++ i ) {

			char name [128];
			UplinkSnprintf ( name, sizeof ( name ), "BBmessage %d", i );
			EclDirtyButton ( name );

		}
		
		previousupdate = (int) ( time(NULL) + 1 );

	}

}

int BBSScreenInterface::ScreenID ()
{

	return SCREEN_BBSSCREEN;

}

BBSScreen *BBSScreenInterface::GetComputerScreen ()
{

	UplinkAssert ( cs );
	return (BBSScreen *) cs;

}
