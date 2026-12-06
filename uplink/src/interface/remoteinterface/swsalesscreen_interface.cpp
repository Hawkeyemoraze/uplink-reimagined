
#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>

#include <stdio.h>

#include "eclipse.h"
#include "soundgarden.h"
#include "gucci.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/scrollbox.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/swsalesscreen_interface.h"
#include "world/computer/computerscreen/genericscreen.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/sale.h"
#include "world/company/companyuplink.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels

#include "reimagined/localization/localization.h"	// ReImagined (C6)
#include "reimagined/opening/opening.h"              // ReImagined: C6 opening-day purchase counter
#include "reimagined/tutorial/manual_interface.h"	// ReImagined (C6)
#include "reimagined/location/locbonus.h"				// ReImagined: starting location
#include "reimagined/ui/windowdrag.h"	// ReImagined: list rows follow a resized screen

#include "mmgr.h"

// === Initialise static variables ============================================


int SWSalesScreenInterface::baseoffset = 0;
int SWSalesScreenInterface::currentselect = -1;
int SWSalesScreenInterface::currentversion = -1;


// ============================================================================


void SWSalesScreenInterface::ClickSWButton ( Button *button )
{

	int index;
	sscanf ( button->name, "SWsale %d", &index );

	index += baseoffset;

	// Dirty the old highlighted button

	char oldname [128];
	UplinkSnprintf ( oldname, sizeof ( oldname ), "SWsale %d", currentselect - baseoffset );
	EclDirtyButton ( oldname );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( cu->GetSWSale ( index ) && cu->GetSWSale ( index )->GetVersion (1) ) {

		currentselect = index;
		currentversion = 1;

		EclRegisterCaptionChange ( "swsales_details", cu->GetSWSale ( index )->GetVersion (1)->GetDetails (), 2000 );

	}
	
}

void SWSalesScreenInterface::DrawSWButton ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert ( button );

	clear_draw ( button->x, button->y, button->width, button->height );

	int index;
	sscanf ( button->name, "SWsale %d", &index );
	index += baseoffset;

	// Get the text from sale number (index + baseoffset)

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Sale *sale = cu->GetSWSale ( index );

	if ( sale ) {

		SaleVersion *sv;
		
		if ( index == currentselect )	sv = sale->GetVersion ( currentversion );
		else							sv = sale->GetVersion ( 1 );
		
		if ( index == currentselect ) {

			glBegin ( GL_QUADS );
				SetColour ( "PanelHighlightA" );		glVertex2i ( button->x, button->y );
				SetColour ( "PanelHighlightB" );		glVertex2i ( button->x + button->width, button->y );
				SetColour ( "PanelHighlightA" );		glVertex2i ( button->x + button->width, button->y + button->height );
				SetColour ( "PanelHighlightB" );		glVertex2i ( button->x, button->y + button->height );
			glEnd ();

		}

		if ( highlighted || index == currentselect ) {

			SetColour ( "PanelBorder" );
			border_draw ( button );

		}

		bool hasmoney = ( game->GetWorld ()->GetPlayer ()->GetBalance () >= RiLocScaleI ( "shop_software", sv->cost ) );

		if ( hasmoney ) 	SetColour ( "DefaultText" );
		else				SetColour ( "DimmedText" );

		char name [SIZE_SALE_TITLE];
		char version [8];
		char cost [32];
		char size [32];
		UplinkStrncpy ( name, sale->title, sizeof ( name ) );
		UplinkSnprintf ( version, sizeof ( version ), "v%d.0", sv->data );
		UplinkSnprintf ( cost, sizeof ( cost ), "%dc", RiLocScaleI ( "shop_software", sv->cost ) );
		if ( sale->swhwTYPE != SOFTWARETYPE_HUDUPGRADE ) {
			UplinkSnprintf ( size, sizeof ( size ), "%dGq", sv->size );
		}
		else {
			UplinkStrncpy ( size, "0Gq", sizeof ( size ) );
		}
		GciDrawText ( button->x + 5, button->y + 10, name );
		GciDrawText ( button->x + 240, button->y + 10, version );
		GciDrawText ( button->x + 270, button->y + 10, cost );
		GciDrawText ( button->x + 335, button->y + 10, size );

	}
	
}

void SWSalesScreenInterface::DrawDetails ( Button *button, bool highlighted, bool clicked )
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

void SWSalesScreenInterface::MousedownSWButton ( Button *button )
{

	int index;
	sscanf ( button->name, "SWsale %d", &index );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( cu->GetSWSale ( index + baseoffset ) ) {

		button_click ( button );

	}
	

}

void SWSalesScreenInterface::HighlightSWButton ( Button *button )
{

	int index;
	sscanf ( button->name, "SWsale %d", &index );

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	if ( cu->GetSWSale ( index + baseoffset ) )
		button_highlight ( button );

}

void SWSalesScreenInterface::ExitClick ( Button *button )
{

	GenericScreen *sss = (GenericScreen *) game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
	UplinkAssert (sss);

	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( sss->nextpage, sss->GetComputer () );

}

bool SWSalesScreenInterface::EscapeKeyPressed ()
{

    ExitClick ( NULL );
    return true;

}

void SWSalesScreenInterface::AcceptClick ( Button *button )
{

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Sale *sale = cu->GetSWSale ( currentselect );

	if ( sale ) {

		SaleVersion *sv = sale->GetVersion ( currentversion );

		Data *newsw = new Data ();
		newsw->SetTitle ( sale->title );		
		newsw->SetDetails ( DATATYPE_PROGRAM, sv->size, 0, 0, (float) sv->data, sale->swhwTYPE );

		// Check the player has space and money
		int memoryindex = game->GetWorld ()->GetPlayer ()->gateway.databank.FindValidPlacement ( newsw );
		bool hasmoney = ( game->GetWorld ()->GetPlayer ()->GetBalance () >= RiLocScaleI ( "shop_software", sv->cost ) );

		if ( ( memoryindex != -1 || sale->swhwTYPE == SOFTWARETYPE_HUDUPGRADE ) && hasmoney ) {

			if ( sale->swhwTYPE == SOFTWARETYPE_HUDUPGRADE ) {

			    //
			    // Special case - HUD upgrades
			    //
	
				if ( strcmp ( sale->title, "HUD_MapShowTrace" ) == 0 )
					game->GetWorld ()->GetPlayer ()->gateway.GiveHUDUpgrade ( HUDUPGRADE_MAPSHOWSTRACE );

				else if ( strcmp ( sale->title, "HUD_ConnectionAnalysis" ) == 0 )
					game->GetWorld ()->GetPlayer ()->gateway.GiveHUDUpgrade ( HUDUPGRADE_CONNECTIONANALYSIS );

                else if ( strcmp ( sale->title, "HUD_IRC-Client" ) == 0 )
                    game->GetWorld ()->GetPlayer ()->gateway.GiveHUDUpgrade ( HUDUPGRADE_IRCCLIENT );

                else if ( strcmp ( sale->title, "HUD_LANView" ) == 0 )
                    game->GetWorld ()->GetPlayer ()->gateway.GiveHUDUpgrade ( HUDUPGRADE_LANVIEW );

				else
					UplinkAbort ( "Unrecognised HUD upgrade" );

			}
			else if ( sale->swhwTYPE == SOFTWARETYPE_BYPASSER ) {

			    //
			    // Special case - Bypass software (requires HUD_ConnectionAnalysis)
			    //

				if ( !game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade ( HUDUPGRADE_CONNECTIONANALYSIS ) ) {

					delete newsw;

					SgPlaySound ( RsArchiveFileOpen ( "sounds/failure.wav" ), "sounds/failure.wav" );			

					EclRegisterCaptionChange ( "swsales_details", UT("remote.swsalesscreen.you_require_a_hud_connectionanal", "You require a HUD_ConnectionAnalysis upgrade before purchasing any bypasser.") );		// ReImagined (D1-bulk)
					return;					

				}
                else {

                    game->GetWorld ()->GetPlayer ()->gateway.databank.PutData ( newsw, memoryindex );

                }

			}
            else if ( sale->swhwTYPE == SOFTWARETYPE_LANTOOL ) {

                //
                // Special case - Lan Tool (requires HUD_LanView)
                //

                if ( !game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade ( HUDUPGRADE_LANVIEW ) ) {

                    delete newsw;

                    SgPlaySound ( RsArchiveFileOpen ( "sounds/failure.wav" ), "sounds/failure.wav" );

                    EclRegisterCaptionChange ( "swsales_details", UT("remote.swsalesscreen.you_require_a_hud_lanview", "You require a HUD_LanView upgrade before purchasing any LAN tools.") );		// ReImagined (D1-bulk)
                    return;

                }
                else {

                    game->GetWorld ()->GetPlayer ()->gateway.databank.PutData ( newsw, memoryindex );

                }

            }
			else {

				game->GetWorld ()->GetPlayer ()->gateway.databank.PutData ( newsw, memoryindex );

			}

			//
			// Go ahead and buy it
			//

			game->GetWorld ()->GetPlayer ()->ChangeBalance ( RiLocScaleI ( "shop_software", sv->cost ) * -1, "Uplink Corporation Software sales" );
			RiOpeningOnSoftwarePurchase ();				// ReImagined: C6 opening-day purchase counter

			EclRegisterCaptionChange ( "swsales_details", UT("remote.swsalesscreen.item_purchased", "Item purchased") );		// ReImagined (D1-bulk)

			// Force refresh of each button

			for ( int i = 0; i < 12; ++ i ) {

				char name [128];
				UplinkSnprintf ( name, sizeof ( name ), "SWsale %d", i );

				EclDirtyButton ( name );

			}

		}
		else if ( memoryindex == -1 ) {
	
			// Not enough space
			delete newsw;

			SgPlaySound ( RsArchiveFileOpen ( "sounds/failure.wav" ), "sounds/failure.wav" );			

			EclRegisterCaptionChange ( "swsales_details", UT("remote.swsalesscreen.you_do_not_have_enough", "You do not have enough memory to store this program.") );		// ReImagined (D1-bulk)

		}
		else {

			// Not enough money
			delete newsw;

			SgPlaySound ( RsArchiveFileOpen ( "sounds/failure.wav" ), "sounds/failure.wav" );			

			EclRegisterCaptionChange ( "swsales_details", UT("remote.swsalesscreen.you_do_not_have_enough_2", "You do not have enough credits to purchase this program.") );		// ReImagined (D1-bulk)

		}

	}

}

void SWSalesScreenInterface::NextVersionClick ( Button *button )
{

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Sale *sale = cu->GetSWSale ( currentselect );

	if ( sale ) {
	
		if ( sale->GetVersion ( currentversion+1 ) ) {

			++currentversion;
			SaleVersion *sv = sale->GetVersion ( currentversion );
			
			EclRegisterCaptionChange ( "swsales_details", sv->GetDetails (), 2000 );
			
			char buttonname [32];
			UplinkSnprintf ( buttonname, sizeof ( buttonname ), "SWsale %d", currentselect - baseoffset );
			EclDirtyButton ( buttonname );

		}

	}

}

void SWSalesScreenInterface::PrevVersionClick ( Button *button )
{

	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	UplinkAssert ( cu );

	Sale *sale = cu->GetSWSale ( currentselect );

	if ( sale ) {
	
		if ( currentversion > 1 ) {

			--currentversion;
			SaleVersion *sv = sale->GetVersion ( currentversion );
			
			EclRegisterCaptionChange ( "swsales_details", sv->GetDetails (), 2000 );
			
			char buttonname [32];
			UplinkSnprintf ( buttonname, sizeof ( buttonname ), "SWsale %d", currentselect - baseoffset );
			EclDirtyButton ( buttonname );

		}

	}

}

void SWSalesScreenInterface::ScrollChange ( char *scrollname, int newValue )
{

    baseoffset = newValue;

	for ( int i = 0; i < NumItemsOnScreen(); ++i ) {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "SWsale %d", i );
		EclDirtyButton ( name );

	}

}

int SWSalesScreenInterface::NumItemsOnScreen ()
{
    int screenheight = app->GetOptions()->GetOptionValue( "graphics_screenheight" );
    int availablePixels = screenheight - 200 - 45;
    return WindowLayoutRemoteRows ( availablePixels/20, 20 );		// ReImagined: more rows when the player made the screen taller
}

// ReImagined (C6): the Manual link in the shop's description pane opens the manual entry for the selected item
void SWSalesScreenInterface::ManualClick ( Button *button )
{
	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	Sale *sale = cu ? cu->GetSWSale ( currentselect ) : NULL;
	if ( !sale ) return;
	std::string id = std::string ( "sw." ) + sale->title;
	if ( !RiManualOpenTopic ( id.c_str () ) ) RiManualOpenTopic ( "screen.shop" );
}

void SWSalesScreenInterface::Create ( ComputerScreen *newcs )
{

	if ( !IsVisible () ) {

		UplinkAssert ( newcs );
		cs = newcs;

		EclRegisterButton ( 20, 30, 237, 15, UT("remote.swsalesscreen.name", "Name"), UT("remote.swsalesscreen.this_column_shows_the_name_tip", "This column shows the name of the item for sale"), "swsales_name" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 260, 30, 22, 15, UT("remote.swsalesscreen.ver", "Ver"),	 UT("remote.swsalesscreen.this_column_shows_the_version_tip", "This column shows the version number of the software"), "swsales_version" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 285, 30, 60, 15, UT("remote.swsalesscreen.cost", "Cost"), UT("remote.swsalesscreen.this_column_shows_the_cost_tip", "This column shows the cost of the item in credits"), "swsales_cost" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 350, 30, 57, 15, UT("remote.swsalesscreen.size", "Size"), UT("remote.swsalesscreen.this_column_shows_the_space_tip", "This column shows the space required for this item"), "swsales_requires" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 412, 30, 20 + SY(390) - 395, 15, "", "", "swsales_padding" );

		for ( int i = 0; i < NumItemsOnScreen(); ++i ) {

			char name [128];
			UplinkSnprintf ( name, sizeof ( name ), "SWsale %d", i );
			EclRegisterButton ( 20, i * 20 + 50, SY(390), 17, "", UT("remote.swsalesscreen.view_details_on_this_item_tip", "View details on this item"), name );		// ReImagined (D1-bulk)
			EclRegisterButtonCallbacks ( name, DrawSWButton, ClickSWButton, MousedownSWButton, HighlightSWButton ); 
						
		}
		
        int baseX = 23 + SY(388) - 55;
        int baseY = 50 + NumItemsOnScreen() * 20;

		EclRegisterButton ( 20, baseY, SY(388) - 55, 110, "", "", "swsales_details" );
		EclRegisterButtonCallbacks ( "swsales_details", DrawDetails, NULL, NULL, NULL );

		EclRegisterButton ( baseX, baseY, 72, 15, UT("remote.swsalesscreen.purchase", "Purchase"), UT("remote.swsalesscreen.purchase_this_item_tip", "Purchase this item"), "swsales_accept" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "swsales_accept", AcceptClick );

		EclRegisterButton ( baseX, baseY + 20, 72, 15, UT("remote.swsalesscreen.next_version", "Next Version"), UT("remote.swsalesscreen.view_the_next_version_tip", "View the next version"), "swsales_nextver" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "swsales_nextver", NextVersionClick );

		EclRegisterButton ( baseX, baseY + 40, 72, 15, UT("remote.swsalesscreen.prev_version", "Prev Version"), UT("remote.swsalesscreen.view_the_previous_version_tip", "View the previous version"), "swsales_prevver" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "swsales_prevver", PrevVersionClick );

		EclRegisterButton ( baseX, baseY + 60, 72, 15, UT ( "reimagined.c6.manual_link", "Manual" ), UT ( "reimagined.c6.manual_link_tip", "Read the manual entry for this item" ), "swsales_manual" );	// ReImagined (C6)
		EclRegisterButtonCallback ( "swsales_manual", ManualClick );

		EclRegisterButton ( baseX, baseY + 110 - 15, 72, 15, UT("remote.swsalesscreen.exit_market", "Exit Market"), UT("remote.swsalesscreen.close_the_screen_and_return_tip", "Close the screen and return to the main menu"), "swsales_exit" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "swsales_exit", ExitClick );

    	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	    UplinkAssert ( cu );
        ScrollBox::CreateScrollBox ( "swsales_scroll", 22 + SY(390), 47, 15, NumItemsOnScreen() * 20, cu->sw_sales.Size(), NumItemsOnScreen(), 0, ScrollChange );

		baseoffset = 0;
		currentselect = -1;

	}

}

void SWSalesScreenInterface::Remove ()
{

	if ( IsVisible () ) {

		for ( int i = 0; i < NumItemsOnScreen(); ++ i ) {

			char name [128];
			UplinkSnprintf ( name, sizeof ( name ), "SWsale %d", i );

			EclRemoveButton ( name );

		}

		EclRemoveButton ( "swsales_details" );

		EclRemoveButton ( "swsales_name" );
		EclRemoveButton ( "swsales_version" );
		EclRemoveButton ( "swsales_cost" );
		EclRemoveButton ( "swsales_requires" );
		EclRemoveButton ( "swsales_padding" );

		EclRemoveButton ( "swsales_accept" );
		EclRemoveButton ( "swsales_nextver" );
		EclRemoveButton ( "swsales_prevver" );
		EclRemoveButton ( "swsales_manual" );		// ReImagined (C6)
		EclRemoveButton ( "swsales_exit" );

        ScrollBox::RemoveScrollBox( "swsales_scroll" );

	}

}

bool SWSalesScreenInterface::IsVisible ()
{

	return ( EclGetButton ( "swsales_exit" ) != 0 );

}

int SWSalesScreenInterface::ScreenID ()
{

	return SCREEN_SWSALESSCREEN;

}

GenericScreen *SWSalesScreenInterface::GetComputerScreen ()
{

	UplinkAssert ( cs );
	return (GenericScreen *) cs;

}
