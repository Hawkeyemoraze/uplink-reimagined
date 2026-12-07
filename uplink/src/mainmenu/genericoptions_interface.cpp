
#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h>

#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "mainmenu/mainmenu.h"
#include "mainmenu/genericoptions_interface.h"
#include "mainmenu/login_interface.h"

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "reimagined/ui/menumotion.h"		// ReImagined: options screens appear in place
#include "reimagined/ui/optionrows.h"		// ReImagined: option rows
#include "mmgr.h"


void GenericOptionsInterface::ReturnToMainMenuClick ( Button *button )
{

	app->GetMainMenu ()->RunScreen ( MAINMENU_OPTIONS );

}

void GenericOptionsInterface::ApplyClick ( Button *button )
{

	GenericOptionsInterface *thisint = (GenericOptionsInterface *) app->GetMainMenu ()->GetMenuScreen ();
	UplinkAssert (thisint);

	int index = 0;
	char name1 [64];
	UplinkSnprintf ( name1, sizeof ( name1 ), "generic_option %d", index );

	while ( EclGetButton ( name1 ) != NULL ) {

		// Look up the next option button

		char name2 [64];
		UplinkSnprintf ( name2, sizeof ( name2 ), "generic_value %d", index );

		Button *namebutton = EclGetButton ( name1 );
		Button *valuebutton = EclGetButton ( name2 );

		UplinkAssert (namebutton);
		UplinkAssert (valuebutton);

		// Extract the values

		char optionname [64];
		int newvalue;
		UplinkSnprintf ( optionname, sizeof ( optionname ), "%s_%s", thisint->optionTYPE, namebutton->caption );
		sscanf ( valuebutton->caption, "%d", &newvalue );
		
		// If they've changed, update them

		Option *thisoption = app->GetOptions ()->GetOption (optionname);

		if ( thisoption && thisoption->value != newvalue ) 
			thisint->ChangeOptionValue ( optionname, newvalue );

		// Next button

		++index;
		UplinkSnprintf ( name1, sizeof ( name1 ), "generic_option %d", index );

	}

}

void GenericOptionsInterface::ToggleBoxDraw ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

	if ( button->caption [0] == '0' )
		imagebutton_draw ( button, false, false );

	else
		imagebutton_draw ( button, true, true );

}

void GenericOptionsInterface::ToggleBoxClick ( Button *button )
{

	UplinkAssert (button);

	// Get the button index

	char unused [64];
	int buttonindex;
	sscanf ( button->name, "%s %d", unused, &buttonindex );

	// Grab the appropriate button

	char name2 [64];
	UplinkSnprintf ( name2, sizeof ( name2 ), "generic_value %d", buttonindex );
	Button *button2 = EclGetButton ( name2 );
	UplinkAssert (button2);

	// Read the value from the button
	
	if ( button2->caption [0] == '0' ) 
		button2->SetCaption ( "1" );

	else
		button2->SetCaption ( "0" );

}


GenericOptionsInterface::GenericOptionsInterface ()
{
}

GenericOptionsInterface::~GenericOptionsInterface ()
{
}

void GenericOptionsInterface::ChangeOptionValue ( char *option, int newvalue )
{

	app->GetOptions ()->SetOptionValue ( option, newvalue );

	//
	// Deal with specific options
	//

	if ( strcmp ( option, "sound_musicenabled" ) == 0 ) {

		if ( newvalue == 0 ) 	SgPlaylist_Stop ();
		else					SgPlaylist_Play ("main");    //SgPlaylist_Play ("action");

	}

}

void GenericOptionsInterface::ExitGameClick ( Button *button )
{

	app->Close ();

}

void GenericOptionsInterface::SetOptionTYPE ( char *newtype )
{

	UplinkStrncpy ( optionTYPE, newtype, sizeof ( optionTYPE ) );

	//
	// Build a list of all options of this type
	//

	LList <Option *> *options = app->GetOptions ()->GetAllOptions ( newtype, false );
	
	//
	// Create Title
	//

	int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
	int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");

	char title [64];
	UtFormat ( title, sizeof ( title ), UT("mainmenu.genericoptions.options", "{1} options"), optionTYPE );		// ReImagined (D1-bulk)
	EclRegisterButton ( screenw - 210, screenh - 40, 200, 15, title, UT("mainmenu.genericoptions.close_this_options_screen_tip", "Close this options screen"), "generic_title" );		// ReImagined (D1-bulk)
	EclRegisterButtonCallback ( "generic_title", ReturnToMainMenuClick );
	RiMenuMovement ( "generic_title", RiOptionRowAt ( 0, options->Size (), screenw, screenh ).titleX, RiOptionRowAt ( 0, options->Size (), screenw, screenh ).titleY, 500 );	// ReImagined: columns when the list is tall

	//
	// Create Each option name and text edit box
	//

	for ( int i = 0; i < options->Size (); ++i ) {
	
		Option *option = options->GetData (i);
		UplinkAssert (option);

		char name1 [64];
		char name2 [64];

		UplinkSnprintf ( name1, sizeof ( name1 ), "generic_option %d", i );
		UplinkSnprintf ( name2, sizeof ( name2 ), "generic_value %d", i );

		char optionname [96];
		RiOptionCaption ( option->name, optionname, sizeof ( optionname ) );	// ReImagined: human caption, not the raw id
		
		char value [8];
		UplinkSnprintf ( value, sizeof ( value ), "%d", option->value );

		EclRegisterButton ( screenw - 210, screenh - 40, 150, 15, optionname, (char *) option->tooltip.c_str (), name1 );
		EclRegisterButtonCallbacks ( name1, button_draw, ToggleBoxClick, button_click, button_highlight );
        
		if ( option->yesorno ) {

			EclRegisterButton ( screenw - 60, screenh - 40, 15, 15, value, UT("mainmenu.genericoptions.click_to_enable_or_disable_tip", "click to Enable or Disable this option"), name2 );		// ReImagined (D1-bulk)
			button_assignbitmaps ( name2, "mainmenu/optionno.tif", "mainmenu/optionyes.tif", "mainmenu/optionyes.tif" );
			EclRegisterButtonCallbacks ( name2, ToggleBoxDraw, ToggleBoxClick, button_click, button_highlight );

		}
		else {

			EclRegisterButton ( screenw - 60, screenh - 40, 50, 15, value, UT("mainmenu.genericoptions.enter_the_new_value_here_tip", "enter the new value here"), name2 );		// ReImagined (D1-bulk)
			EclRegisterButtonCallbacks ( name2, textbutton_draw, NULL, button_click, button_highlight );
            EclMakeButtonEditable ( name2 );

		}

		int timems = (int) ( 500 * ((float) (i + 1) / (float) options->Size ()) );
		RiOptionRowPos rp = RiOptionRowAt ( i, options->Size (), screenw, screenh );	// ReImagined
		RiMenuMovement ( name1, rp.nameX, rp.y, timems );
		RiMenuMovement ( name2, rp.valueX, rp.y, timems );

	}

	delete options;

	// 
	// Create "Apply" button
	//

	EclRegisterButton ( screenw - 210, screenh - 40, 145, 15, UT("mainmenu.genericoptions.apply_changes", "Apply Changes"), UT("mainmenu.genericoptions.apply_all_changes_tip", "Apply all changes"), "generic_apply" );		// ReImagined (D1-bulk)
	EclRegisterButtonCallback ( "generic_apply", ApplyClick );

}

void GenericOptionsInterface::Create ()
{
	
	if ( !IsVisible () ) {

		MainMenuScreen::Create ();

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");

		// Close button

		EclRegisterButton ( screenw - 60, screenh - 40, 50, 15, UT("mainmenu.genericoptions.close", "Close"), UT("mainmenu.genericoptions.return_to_options_menu_tip", "Return to Options menu"), "generic_return" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "generic_return", ReturnToMainMenuClick );
		
	}

}

void GenericOptionsInterface::Remove ()
{

	if ( IsVisible () ) {

		EclRemoveButton ( "generic_return" );
		EclRemoveButton ( "generic_title" );

		int index = 0;
		char name1 [64];
		UplinkSnprintf ( name1, sizeof ( name1 ), "generic_option %d", index );

		while ( EclGetButton ( name1 ) != NULL ) {

			char name2 [64];
			UplinkSnprintf ( name2, sizeof ( name2 ), "generic_value %d", index );

			EclRemoveButton ( name1 );
			EclRemoveButton ( name2 );

			++index;
			UplinkSnprintf ( name1, sizeof ( name1 ), "generic_option %d", index );

		}

		EclRemoveButton ( "generic_apply" );

	}

}

void GenericOptionsInterface::Update ()
{
}

bool GenericOptionsInterface::IsVisible ()
{

	return ( EclGetButton ( "generic_return" ) != NULL );

}


int  GenericOptionsInterface::ScreenID ()
{

	return MAINMENU_GENERICOPTIONS;

}

