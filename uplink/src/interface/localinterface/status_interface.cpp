// StatusInterface.cpp: implementation of the StatusInterface class.
//
//////////////////////////////////////////////////////////////////////

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>


#include "eclipse.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "game/data/data.h"

#include "options/options.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/status_interface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/recordbank.h"
#include "world/generator/recordgenerator.h"

#include "reimagined/localization/localization.h"		// ReImagined (A6)
#include "reimagined/opening/opening.h"                 // ReImagined: C6 background on agent info
#include "reimagined/endgame/endgame.h"                  // ReImagined: E5 retire this agent

#include "mmgr.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

void StatusInterface::TitleClick ( Button *button )
{

	game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );

}

void StatusInterface::MiniTitleDraw ( Button *button, bool highlighted, bool clicked )
{

	SetColour ( "TitleText" );
	GciDrawText ( button->x + 10, button->y + 10, button->caption, HELVETICA_18 );

}

void StatusInterface::Create ()
{

	if ( !IsVisible () ) {

		LocalInterfaceScreen::Create ();

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");
		int paneltop = (int) ( 100.0 * ( (screenw * PANELSIZE) / 188.0 ) + 30 );
		int panelwidth = (int) ( screenw * PANELSIZE );

		int cwidth = 95;

		EclRegisterButton ( screenw - panelwidth, paneltop + 3, panelwidth - 7, 15, UT("localint.status.title", "AGENT STATUS"), UT("localint.status.title_tip", "Your ratings, criminal record and awards. Click to close"), "status_title" );		// ReImagined (A6): was "STATUS"
		EclRegisterButtonCallback ( "status_title", TitleClick );

		//
		// Ratings
		//

		EclRegisterButton ( screenw - panelwidth + 50, paneltop + 40, 80, 20, UT("localint.status.ratings", "Ratings"), "", "status_ratingstitle" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallbacks ( "status_ratingstitle", MiniTitleDraw, NULL, NULL, NULL );

//		EclRegisterButton ( screenw - panelwidth, paneltop + 70, cwidth, 30, "UPLINK", "", "status_tuplinkrating" );		
//		EclRegisterButton ( screenw - panelwidth, paneltop + 110, cwidth, 30, "NEUROMANCER", "", "status_tneuromancerrating" );
		
//		EclRegisterButtonCallbacks ( "status_tuplinkrating", text_draw, NULL, NULL, NULL );		
//		EclRegisterButtonCallbacks ( "status_tneuromancerrating", text_draw, NULL, NULL, NULL );

		EclRegisterButton ( screenw - panelwidth, paneltop + 70, panelwidth - 5, 30, "", "", "status_uplinkrating" );
		EclRegisterButton ( screenw - panelwidth, paneltop + 120, panelwidth - 5, 30, "", "", "status_neuromancerrating" );
		
		EclRegisterButtonCallbacks ( "status_uplinkrating", text_draw, NULL, NULL, NULL );		
		EclRegisterButtonCallbacks ( "status_neuromancerrating", text_draw, NULL, NULL, NULL );


        char urating [256];        
        char nrating [256];
        UtFormat ( urating, sizeof ( urating ), UT("localint.status.grade_uplink_agent_rating", "GRADE {1} UPLINK AGENT\nRating: {2}"), UtArg ( (int) ( NUM_UPLINKRATINGS - game->GetWorld ()->GetPlayer ()->rating.uplinkrating ) ), game->GetWorld ()->GetPlayer ()->rating.GetUplinkRating () );		// ReImagined (D1-bulk)
        UtFormat ( nrating, sizeof ( nrating ), UT("localint.status.neuromancer_unofficial_rating", "NEUROMANCER (Unofficial)\nRating: {1}"), game->GetWorld ()->GetPlayer ()->rating.GetNeuromancerRating () );
		EclRegisterCaptionChange ( "status_uplinkrating", urating );
		EclRegisterCaptionChange ( "status_neuromancerrating", nrating );


		// 
		// Legal
		//

		EclRegisterButton ( screenw - panelwidth + 50, paneltop + 165, 80, 20, UT("localint.status.criminal", "Criminal"), "", "status_legaltitle" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallbacks ( "status_legaltitle", MiniTitleDraw, NULL, NULL, NULL );
			
		Record *rec = RecordGenerator::GetCriminal ( "PLAYER" );
		char *crimrec = NULL;
		if ( rec ) crimrec = rec->GetField ( "Convictions" );					

		EclRegisterButton ( screenw - panelwidth + 5, paneltop + 190, panelwidth - 15, 34, "", "", "status_legal" );	// ReImagined: compact, so the footer fits short panels
		EclRegisterButtonCallbacks ( "status_legal", text_draw, NULL, NULL, NULL );
		EclRegisterCaptionChange ( "status_legal", crimrec ? crimrec : (char *) "None" );

		EclRegisterButton ( screenw - panelwidth + 5, paneltop + ( SY(300) - 66 < 285 ? SY(300) - 66 : 285 ), panelwidth - 15, 20, "", "", "status_background" );	// ReImagined (C6)
		EclRegisterButtonCallbacks ( "status_background", text_draw, NULL, NULL, NULL );
		char background [256];
		UtFormat ( background, sizeof ( background ), UT ( "reimagined.c6.status_background", "Background: {1}" ), RiOpeningBackgroundTitle ().c_str () );
		EclRegisterCaptionChange ( "status_background", background );
		RiEndgameStatusCreate ( screenw - panelwidth + 5, paneltop + SY(300) - 42, panelwidth - 15 );	// ReImagined (E5): Retire this agent


        //
        // Awards
        //

        int x = screenw - panelwidth + 2;                        
        //int y = SY(405);
        int y = paneltop + ( SY(300) - 16 - 3 );

        for ( int i = 0; i < 16; ++i ) {
            if ( game->GetWorld ()->plotgenerator.PlayerCompletedSpecialMission (i) ) {

                char name [128];
                char tooltip [128];
                char filename [256];
                UplinkSnprintf ( name, sizeof ( name ), "status_award %d", i );
                UtFormat ( tooltip, sizeof ( tooltip ), UT("localint.status.completed_special_mission", "Completed Special Mission '{1}'"), game->GetWorld ()->plotgenerator.SpecialMissionTitle (i) );
                UplinkSnprintf ( filename, sizeof ( filename ), "awards/award%d.tif", i );

                EclRegisterButton ( x, y, 16, 16, " ", tooltip, name );                
                button_assignbitmaps_blend ( name, filename, filename, filename );
                EclRegisterButtonCallbacks ( name, imagebutton_draw, NULL, button_click, button_highlight );
                
                x += 18;

            }            
        }

	}

}

void StatusInterface::Remove ()
{

	if ( IsVisible () ) {

		LocalInterfaceScreen::Remove ();

		EclRemoveButton ( "status_title" );

		EclRemoveButton ( "status_ratingstitle" );
//		EclRemoveButton ( "status_tuplinkrating" );
//		EclRemoveButton ( "status_tneuromancerrating" );
		
		EclRemoveButton ( "status_uplinkrating" );
		EclRemoveButton ( "status_neuromancerrating" );
		
		EclRemoveButton ( "status_legaltitle" );
		EclRemoveButton ( "status_legal" );
		EclRemoveButton ( "status_background" );	// ReImagined: C6
		RiEndgameStatusRemove ();					// ReImagined: E5

        for ( int i = 0; i < 16; ++i ) {

            char name [128];
            UplinkSnprintf ( name, sizeof ( name ), "status_award %d", i );
            EclRemoveButton (name);

        }

	}

}

void StatusInterface::Update ()
{

	/*

		I don't bother checking the player's ratings here - even though they
		could conceivably change whilst he is looking at this screen.

		My justification is that it would be pretty slow to keep looking up the player
		every Update cycle, and we don't want that.
		Also, the player's Uplink Rating does not change very often - maybe 10 times in 
		a complete game, which may last several days.

	*/

}

bool StatusInterface::IsVisible ()
{

	return ( EclGetButton ( "status_title" ) != NULL );

}

int StatusInterface::ScreenID ()
{
	
	return SCREEN_STATUS;

}
