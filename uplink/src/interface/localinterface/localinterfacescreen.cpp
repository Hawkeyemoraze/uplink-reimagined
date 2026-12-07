// LocalInterfaceScreen.cpp: implementation of the LocalInterfaceScreen class.
//
//////////////////////////////////////////////////////////////////////

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>

#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/localinterfacescreen.h"
#include "reimagined/ui/themedraw.h"     // ReImagined (GW-7): glass panels

#include "mmgr.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

void LocalInterfaceScreen::BackgroundDraw ( Button *button, bool highlighted, bool clicked )
{
   
	bool glassPanel = RiGlassPanelBox ( button->x, button->y, button->width, button->height );   // ReImagined (GW-7)
	if ( !glassPanel ) {

	glBegin ( GL_QUADS );		
		SetColour ( "PanelBackgroundA" );		glVertex2i ( button->x, button->y + button->height );
		SetColour ( "PanelBackgroundB" );		glVertex2i ( button->x, button->y );
		SetColour ( "PanelBackgroundA" );		glVertex2i ( button->x + button->width, button->y );
		SetColour ( "PanelBackgroundB" );		glVertex2i ( button->x + button->width, button->y + button->height );
	glEnd ();

	}

	SetColour ( "PanelBorder" );
	if ( !glassPanel ) border_draw ( button );   // ReImagined (GW-7)

}

LocalInterfaceScreen::LocalInterfaceScreen()
{

}

LocalInterfaceScreen::~LocalInterfaceScreen()
{

}

void LocalInterfaceScreen::Create ()
{

	CreateHeight ( -1 );

}

void LocalInterfaceScreen::CreateHeight ( int panelheight )
{	

	if ( !IsVisible () ) {

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");
		//int paneltop = SY(100) + 30;
		int paneltop = (int) ( 100.0 * ( (screenw * PANELSIZE) / 188.0 ) + 30 );
		int panelwidth = (int) ( screenw * PANELSIZE );

		if ( panelheight == -1 )
			EclRegisterButton ( screenw - panelwidth - 3, paneltop, panelwidth, SY(300), "", "", "localint_background" );
		else
			EclRegisterButton ( screenw - panelwidth - 3, paneltop, panelwidth, panelheight, "", "", "localint_background" );

		EclRegisterButtonCallbacks ( "localint_background", BackgroundDraw, NULL, NULL, NULL );		

	}

}

void LocalInterfaceScreen::Remove ()
{

	// ReImagined: also when the screen removed its own buttons first (its IsVisible is then false): a background
	// left behind was taken over by the next screen at the old place and size, and was not part of its panel
	if ( IsVisible () || EclGetButton ( "localint_background" ) ) {

		EclRemoveButton ( "localint_background" );

	}

}

void LocalInterfaceScreen::Update ()
{

}

bool LocalInterfaceScreen::IsVisible ()
{
	return false;
}

int LocalInterfaceScreen::ScreenID ()
{

	return 0;

}

LocalInterfaceScreen *LocalInterfaceScreen::GetInterfaceScreen ( int screenID )
{
	
	LocalInterfaceScreen *result = game->GetInterface ()->GetLocalInterface ()->GetInterfaceScreen ();
	UplinkAssert ( result );
	UplinkAssert ( result->ScreenID () == screenID );
	return result;
}

