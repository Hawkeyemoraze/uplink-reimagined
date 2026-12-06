
#include "eclipse.h"

#include "app/app.h"
#include "app/opengl_interface.h"
#include "app/globals.h"

#include "mainmenu/mainmenu.h"
#include "mainmenu/options_interface.h"
#include "mainmenu/genericoptions_interface.h"

#include "options/options.h"

#include "reimagined/localization/localization.h"     // ReImagined: D1-core

#include "reimagined/ui/menumotion.h"		// ReImagined: options screens appear in place
#include "mmgr.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////
 
OptionsInterface::OptionsInterface()
{

}

OptionsInterface::~OptionsInterface()
{

}

void OptionsInterface::GameOptionsClick ( Button *button )
{

	app->GetMainMenu ()->RunScreen ( MAINMENU_GENERICOPTIONS );
	UplinkAssert ( app->GetMainMenu ()->GetMenuScreen ()->ScreenID () == MAINMENU_GENERICOPTIONS );
	((GenericOptionsInterface *) app->GetMainMenu ()->GetMenuScreen ())->SetOptionTYPE ( "game" );

}

void OptionsInterface::GraphicsOptionsClick	( Button *button )
{

//	app->GetMainMenu ()->RunScreen ( MAINMENU_GENERICOPTIONS );
//	UplinkAssert ( app->GetMainMenu ()->GetMenuScreen ()->ScreenID () == MAINMENU_GENERICOPTIONS );
//	((GenericOptionsInterface *) app->GetMainMenu ()->GetMenuScreen ())->SetOptionTYPE ( "graphics" );

	app->GetMainMenu ()->RunScreen ( MAINMENU_GRAPHICOPTIONS );

}

void OptionsInterface::SoundOptionsClick ( Button *button )
{

	// ReImagined: A9 - the sound button opens the Music & Sound screen (sliders, playlist,
	// custom tracks) instead of the generic option list.
	app->GetMainMenu ()->RunScreen ( MAINMENU_MUSICOPTIONS );

}

void OptionsInterface::ThemeOptionsClick ( Button *button )
{

    app->GetMainMenu ()->RunScreen ( MAINMENU_THEME );

}

void OptionsInterface::NetworkOptionsClick ( Button *button )
{

	app->GetMainMenu ()->RunScreen ( MAINMENU_NETWORKOPTIONS );

}

// ReImagined (D1-core): cycles through the available locales and rebuilds this screen.
void OptionsInterface::LanguageClick ( Button *button )
{
	UtSetLocale ( UtNextLocale ( UtGetLocale () ) );
	app->GetMainMenu ()->RunScreen ( MAINMENU_OPTIONS );
}

void OptionsInterface::ReturnToMainMenuClick ( Button *button )
{

	app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );

}

void OptionsInterface::Create ()
{	

	if ( !IsVisible () ) {

		MainMenuScreen::Create ();

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");

		EclRegisterButton ( -832, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_game_options_tip", "Edit GAME options"), "gameoptions" );		// ReImagined (D1-bulk)
		EclRegisterButton ( -672, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_graphics_options_tip", "Edit GRAPHICS options"), "graphicsoptions" );		// ReImagined (D1-bulk)
		EclRegisterButton ( -512, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_sound_options_tip", "Edit SOUND options"), "soundoptions" );		// ReImagined (D1-bulk)

#ifdef MULTIMONITOR_SUPPORT
		EclRegisterButton ( -352, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_multimonitor_options_tip", "Edit MULTIMONITOR options"), "networkoptions" );		// ReImagined (D1-bulk)
        EclRegisterButton ( -129, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_theme_options_tip", "Edit THEME options"), "themeoptions" );		// ReImagined (D1-bulk)
#else
        EclRegisterButton ( -352, screenh - 50, 32, 32, "", UT("mainmenu.options.edit_theme_options_tip", "Edit THEME options"), "themeoptions" );		// ReImagined (D1-bulk)
#endif

		EclRegisterButton ( -32, screenh - 50, 32, 32, "", UT("mainmenu.options.return_tip", "Return to Main Menu"), "mainmenu" );

		// ReImagined: language selector (only useful when a locale file exists besides English)
		if ( UtNumLocales () > 1 ) {
			char langcaption [128];
			UtFormat ( langcaption, sizeof ( langcaption ), UT("mainmenu.options.language", "Language: {1}"), UtGetLocaleName ( UtGetLocale () ) );
			EclRegisterButton ( 20, screenh - 40, 200, 20, langcaption, UT("mainmenu.options.language_tip", "Click to switch the language"), "language" );
			EclRegisterButtonCallbacks ( "language", button_draw, LanguageClick, button_click, button_highlight );
		}

		button_assignbitmaps ( "gameoptions",		"mainmenu/gameoptions.tif",		"mainmenu/gameoptions_h.tif",		"mainmenu/gameoptions_c.tif" );
		button_assignbitmaps ( "graphicsoptions",	"mainmenu/graphicsoptions.tif", "mainmenu/graphicsoptions_h.tif",	"mainmenu/graphicsoptions_c.tif" );
		button_assignbitmaps ( "soundoptions",		"mainmenu/soundoptions.tif",	"mainmenu/soundoptions_h.tif",		"mainmenu/soundoptions_c.tif" );
#ifdef MULTIMONITOR_SUPPORT
		button_assignbitmaps ( "networkoptions",	"mainmenu/networkoptions.tif",	"mainmenu/networkoptions_h.tif",	"mainmenu/networkoptions_c.tif" );
#endif
        button_assignbitmaps ( "themeoptions",      "mainmenu/theme.tif",           "mainmenu/theme_h.tif",             "mainmenu/theme_c.tif" );
		button_assignbitmaps ( "mainmenu",			"mainmenu/exitgame.tif",		"mainmenu/exitgame_h.tif",			"mainmenu/exitgame_c.tif" );

		EclRegisterButtonCallback ( "gameoptions",		GameOptionsClick );
		EclRegisterButtonCallback ( "graphicsoptions",	GraphicsOptionsClick );
		EclRegisterButtonCallback ( "soundoptions",		SoundOptionsClick );
		EclRegisterButtonCallback ( "mainmenu",			ReturnToMainMenuClick );

#ifdef DEMOGAME
	#ifdef MULTIMONITOR_SUPPORT
		EclGetButton ( "networkoptions" )->SetTooltip ( UT("mainmenu.options.full_game_only_edit_multimonitor", "(FULL GAME ONLY) Edit MULTIMONITOR options") );		// ReImagined (D1-bulk)
	#endif
        EclGetButton ( "themeoptions" )->SetTooltip ( UT("mainmenu.options.full_game_only_edit_theme", "(FULL GAME ONLY) Edit THEME options") );		// ReImagined (D1-bulk)
#else
	#ifdef MULTIMONITOR_SUPPORT
		EclRegisterButtonCallback ( "networkoptions",	NetworkOptionsClick );			      
	#endif
        EclRegisterButtonCallback ( "themeoptions",     ThemeOptionsClick );
#endif

		RiMenuMovement ( "mainmenu",		screenw - 40, screenh - 50, 975 );
        RiMenuMovement ( "themeoptions",   screenw - 80, screenh - 50, 1200 );
#ifdef MULTIMONITOR_SUPPORT
		RiMenuMovement ( "networkoptions", screenw - 80, screenh - 50, 1425 );		// ReImagined (ZephyrOS 1b): theme slot freed
		RiMenuMovement ( "soundoptions",   screenw - 120, screenh - 50, 1650 );
		RiMenuMovement ( "graphicsoptions",screenw - 160, screenh - 50, 1875 );
		RiMenuMovement ( "gameoptions",    screenw - 200, screenh - 50, 2100 );
#else
		RiMenuMovement ( "soundoptions",   screenw - 80, screenh - 50, 1425 );		// ReImagined (ZephyrOS 1b): theme slot freed
		RiMenuMovement ( "graphicsoptions",screenw - 120, screenh - 50, 1650 );
		RiMenuMovement ( "gameoptions",    screenw - 160, screenh - 50, 1875 );
#endif

		// ReImagined (ZephyrOS 1b): GlassWire is the only look (owner decision), so there is no Theme button
		EclRemoveButton ( "themeoptions" );

	}

}

void OptionsInterface::Remove ()
{

	if ( IsVisible () ) {

		MainMenuScreen::Remove ();

		EclRemoveButton ( "gameoptions" );
		EclRemoveButton ( "graphicsoptions" );
		EclRemoveButton ( "soundoptions" );
#ifdef MULTIMONITOR_SUPPORT
		EclRemoveButton ( "networkoptions" );
#endif
        if ( EclGetButton ( "themeoptions" ) ) EclRemoveButton ( "themeoptions" );		// ReImagined (ZephyrOS 1b): removed in Create
		EclRemoveButton ( "mainmenu" );
		if ( EclGetButton ( "language" ) ) EclRemoveButton ( "language" );     // ReImagined: D1-core

	}

}

void OptionsInterface::Update ()
{
}

bool OptionsInterface::IsVisible ()
{

	return ( EclGetButton ( "gameoptions" ) != NULL );

}

int OptionsInterface::ScreenID ()
{

	return MAINMENU_OPTIONS;

}

