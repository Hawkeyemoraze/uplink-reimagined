
#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>


#include "app/globals.h"
#include "app/app.h"
#include "app/opengl_interface.h"
#include "app/miscutils.h"

#include "options/options.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/computer/computerscreen/genericscreen.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/nearestgatewayscreen_interface.h"

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "reimagined/ui/themedraw.h"					// ReImagined: glass panel for the city bonus box
#include "reimagined/location/locbonus.h"				// ReImagined: starting location
#include "reimagined/ui/remoteglass.h"
#include "reimagined/ui/windowdrag.h"
#include "mmgr.h"


NearestGatewayScreenInterface::NearestGatewayScreenInterface ()
{
}

NearestGatewayScreenInterface::~NearestGatewayScreenInterface ()
{
}

void NearestGatewayScreenInterface::DrawBlack ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);
	clear_draw ( button->x, button->y, button->width, button->height );

}

// ReImagined: the hovered city's bonus and perk, on screen. The tooltip line at the bottom is hidden behind the
// dock and too short for them, which is why the perks could not be seen.
static void PerksDraw ( Button *button, bool highlighted, bool clicked )
{
	if ( !RiGlassPanelBox ( button->x, button->y, button->width, button->height ) ) {
		SetColour ( "PanelBackgroundA" );
		glBegin ( GL_QUADS );
			glVertex2i ( button->x, button->y ); glVertex2i ( button->x + button->width, button->y );
			glVertex2i ( button->x + button->width, button->y + button->height ); glVertex2i ( button->x, button->y + button->height );
		glEnd ();
		SetColour ( "PanelBorder" );
		border_draw ( button );
	}

	static int last = -1;
	const char *hot = EclGetHighlightedButton ();
	int index = -1;
	if ( hot && sscanf ( hot, "nearestgateway_location %d", &index ) == 1 ) last = index;
	else if ( !hot || strncmp ( hot, "nearestgateway_location", 23 ) != 0 ) index = -1;

	const PhysicalGatewayLocation *pgl = NULL;
	if ( last >= 0 ) {
		if ( game->GetWorldMapType () == Game::defconworldmap ) { if ( last < NUM_PHYSICALGATEWAYLOCATIONS_DEFCON ) pgl = &(PHYSICALGATEWAYLOCATIONS_DEFCON[last]); }
		else if ( last < NUM_PHYSICALGATEWAYLOCATIONS ) pgl = &(PHYSICALGATEWAYLOCATIONS[last]);
	}
	std::string title, pay, perk;
	int x = button->x + 10, y = button->y + 16;
	SetColour ( "MenuText" );
	if ( pgl && RiLocBonusParts ( pgl->city, title, pay, perk ) ) {
		GciDrawText ( x, y, (char *) ( std::string ( pgl->city ) + " - " + title ).c_str (), HELVETICA_12 );
		SetColour ( "DefaultText" );
		LList <char *> *lines = wordwraptext ( (char *) ( pay + ". " + perk + "." ).c_str (), button->width - 20 );
		if ( lines ) {
			for ( int i = 0; i < lines->Size () && i < 3; ++i ) GciDrawText ( x, y + 16 + i * 14, lines->GetData ( i ) );
			if ( lines->ValidIndex ( 0 ) && lines->GetData ( 0 ) ) delete [] lines->GetData ( 0 );
			delete lines;
		}
	}
	else {
		GciDrawText ( x, y, (char *) UT ( "reimagined.loc.hint_title", "City bonus" ), HELVETICA_12 );
		SetColour ( "DefaultText" );
		GciDrawText ( x, y + 16, (char *) UT ( "reimagined.loc.hint", "Point at a city to see its pay bonus and perk." ) );
	}
}

void NearestGatewayScreenInterface::DrawLocation ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

    glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );

    glBegin ( GL_QUADS );
        glVertex2i ( button->x, button->y );
        glVertex2i ( button->x + 7, button->y );
        glVertex2i ( button->x + 7, button->y + 7 );
        glVertex2i ( button->x, button->y +7 );
    glEnd ();

	// Write some text

	char unused [64];
	int index;
	sscanf ( button->name, "%s %d", unused, &index );

	const PhysicalGatewayLocation *pgl;
	if ( game->GetWorldMapType () == Game::defconworldmap ) {
		UplinkAssert (index < NUM_PHYSICALGATEWAYLOCATIONS_DEFCON);
		pgl = &(PHYSICALGATEWAYLOCATIONS_DEFCON[index]);
	}
	else {
		UplinkAssert (index < NUM_PHYSICALGATEWAYLOCATIONS);
		pgl = &(PHYSICALGATEWAYLOCATIONS[index]);
	}
	UplinkAssert (pgl);

	GciDrawText ( button->x - 10, button->y + 20, pgl->city );
//	GciDrawText ( button->x - 10, button->y + 30, pgl->country );

}

void NearestGatewayScreenInterface::DrawMainMap ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

	imagebutton_drawtextured ( button, highlighted, clicked );

	glColor3ub ( 81, 138, 215 );
	border_draw ( button );

}

void NearestGatewayScreenInterface::ClickLocation ( Button *button )
{

	// Set the players physical location 

	char unused [64];
	int index;
	sscanf ( button->name, "%s %d", unused, &index );

	const PhysicalGatewayLocation *pgl;
	if ( game->GetWorldMapType () == Game::defconworldmap ) {
		UplinkAssert (index < NUM_PHYSICALGATEWAYLOCATIONS_DEFCON);
		pgl = &(PHYSICALGATEWAYLOCATIONS_DEFCON[index]);
	}
	else {
		UplinkAssert (index < NUM_PHYSICALGATEWAYLOCATIONS);
		pgl = &(PHYSICALGATEWAYLOCATIONS[index]);
	}
	UplinkAssert (pgl);

	game->GetWorld ()->GetPlayer ()->GetLocalHost ()->SetPLocation ( pgl->x, pgl->y );

	
	// Go on to the next screen

	NearestGatewayScreenInterface *thisint = (NearestGatewayScreenInterface *) game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ();
	UplinkAssert (thisint);
	GenericScreen *gs = thisint->GetComputerScreen ();
	UplinkAssert(gs);

	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( gs->nextpage, gs->GetComputer () );

}

bool NearestGatewayScreenInterface::ReturnKeyPressed ()
{
	
	return false;

}

void NearestGatewayScreenInterface::Create ( ComputerScreen *newcs )
{

	cs = newcs;
 
	if ( !IsVisible () ) {

		EclRegisterButton ( 40, 10, 350, 25, GetComputerScreen ()->subtitle, "", "nearestgateway_maintitle" );
		EclRegisterButtonCallbacks ( "nearestgateway_maintitle", DrawMainTitle, NULL, NULL, NULL );

		// Black out the computer picture

		EclRegisterButton ( 470, 280, 140, 140, " ", " ", "nearestgateway_black" );
		EclRegisterButtonCallbacks ( "nearestgateway_black", DrawBlack, NULL, NULL, NULL );

		// Work out the size/ratios of the map

		int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );

		int x1 = 23;
		int y1 = 50;
		int fullsizeX = screenw - x1 * 2;
		int fullsizeY = (int) ( 316.0 * ( fullsizeX / 595.0 ) );
		// ReImagined: the map, its help text and the glass window around them must end above the dock
		{
			int room = ( screenh - WindowLayoutReservedBottom () - WindowLayoutReservedTop () - 2 * RiRemoteGlassMarginY () - 8 ) + 10 - ( y1 + 20 + 70 );		// the panel's top (the title, y 10) goes below the menu bar
			if ( room < 150 ) room = 150;
			if ( fullsizeY > room ) {
				fullsizeY = room;
				fullsizeX = (int) ( fullsizeY * ( 595.0 / 316.0 ) );
				x1 = ( screenw - fullsizeX ) / 2;
			}
		}

		// Create the large map graphic

		int numPhysicalGatewayLocations;
		EclRegisterButton ( x1, y1, fullsizeX, fullsizeY, "", "", "nearestgateway_largemap" );                                               
		if ( game->GetWorldMapType () == Game::defconworldmap ) {
			numPhysicalGatewayLocations = NUM_PHYSICALGATEWAYLOCATIONS_DEFCON;
			button_assignbitmap ( "nearestgateway_largemap", "worldmaplarge_defcon.tif" );
		}
		else {
			numPhysicalGatewayLocations = NUM_PHYSICALGATEWAYLOCATIONS;
			button_assignbitmap ( "nearestgateway_largemap", "worldmaplarge.tif" );
		}
		EclRegisterButtonCallbacks ( "nearestgateway_largemap", DrawMainMap, NULL, NULL, NULL );
    
		// Create a button for each gateway

		for ( int i = 0; i < numPhysicalGatewayLocations; ++i ) {

			const PhysicalGatewayLocation *pgl;
			if ( game->GetWorldMapType () == Game::defconworldmap )
				pgl = &(PHYSICALGATEWAYLOCATIONS_DEFCON[i]);
			else
				pgl = &(PHYSICALGATEWAYLOCATIONS[i]);
			UplinkAssert (pgl);

			char bname [64];
			UplinkSnprintf ( bname, sizeof ( bname ), "nearestgateway_location %d", i );

			char tooltip [384];
			UtFormat ( tooltip, sizeof ( tooltip ), UT("remote.nearestgatewayscreen.select_as_your_local_gateway", "Select {1} as your local Gateway"), pgl->city );
			{ std::string bonus = RiLocBonusText ( pgl->city ); if ( !bonus.empty () ) { char full [384]; UplinkSnprintf ( full, sizeof ( full ), "%s - %s", tooltip, bonus.c_str () ); UplinkStrncpy ( tooltip, full, sizeof ( tooltip ) ); } }		// ReImagined: starting-location bonus


			//EclRegisterButton ( x1 + SX(pgl->x), y1 + SY(pgl->y), 7, 7, pgl->city, tooltip, bname );
			EclRegisterButton ( x1 + (int) ( ( (float) pgl->x / (float) VIRTUAL_WIDTH ) * fullsizeX ), y1 + (int) ( ( (float) pgl->y / (float) VIRTUAL_HEIGHT ) * fullsizeY ), 7, 7, pgl->city, tooltip, bname );
			EclRegisterButtonCallbacks ( bname, DrawLocation, ClickLocation, button_click, button_highlight );

		}

		// Create some helpfull text

		EclRegisterButton ( 50, y1 + fullsizeY + 20, 400, 70, " ", " ", "nearestgateway_helptext" );
		EclRegisterButtonCallbacks ( "nearestgateway_helptext", textbutton_draw, NULL, NULL, NULL );
		{
			int px = 470, pw = screenw - px - 30;
			if ( pw > 120 ) {
				EclRegisterButton ( px, y1 + fullsizeY + 20, pw, 70, " ", " ", "nearestgateway_perks" );		// ReImagined
				EclRegisterButtonCallbacks ( "nearestgateway_perks", PerksDraw, NULL, NULL, NULL );
			}
		}
		EclRegisterCaptionChange ( "nearestgateway_helptext", "Uplink Corporation has offices all around the world.\n"
															  "Please select a nearby location for your Gateway.\n"
															  "You will dial into this location when you use Uplink.", 2000 );

	}

}

void NearestGatewayScreenInterface::Remove ()
{

	if ( IsVisible () ) {
		
		EclRemoveButton ( "nearestgateway_maintitle" );
		EclRemoveButton ( "nearestgateway_black" );
		EclRemoveButton ( "nearestgateway_largemap" );

		int numPhysicalGatewayLocations;
		if ( game->GetWorldMapType () == Game::defconworldmap )
			numPhysicalGatewayLocations = NUM_PHYSICALGATEWAYLOCATIONS_DEFCON;
		else
			numPhysicalGatewayLocations = NUM_PHYSICALGATEWAYLOCATIONS;

		for ( int i = 0; i < numPhysicalGatewayLocations; ++i ) {

			char bname [64];
			UplinkSnprintf ( bname, sizeof ( bname ), "nearestgateway_location %d", i );
			EclRemoveButton ( bname );

		}

		EclRemoveButton ( "nearestgateway_helptext" );
		EclRemoveButton ( "nearestgateway_perks" );		// ReImagined

	}

}

bool NearestGatewayScreenInterface::IsVisible ()
{
	
	return ( EclGetButton ( "nearestgateway_largemap" ) != NULL );

}

int NearestGatewayScreenInterface::ScreenID ()
{

	return SCREEN_NEARESTGATEWAY;

}

GenericScreen *NearestGatewayScreenInterface::GetComputerScreen ()
{
	
	UplinkAssert (cs);
	return (GenericScreen *) cs;

}
