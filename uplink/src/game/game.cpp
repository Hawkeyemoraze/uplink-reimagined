
#include "stdafx.h"

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/serialise.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"
#include "game/gameobituary.h"
#include "game/data/data.h"

#include "mainmenu/mainmenu.h"

#include "view/view.h"

#include "interface/interface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/generator/worldgenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/plotgenerator.h"
#include "world/scheduler/notificationevent.h"

#include "reimagined/core/saveext.h"                // ReImagined: F0-3 save extension chunk
#include "reimagined/core/hooks.h"                  // ReImagined: per-frame feature hooks
#include "reimagined/security/securityv2.h"          // ReImagined: B2 Security v2
#include "reimagined/ngplus/ngplus.h"                // ReImagined: B3 New Game+
#include "reimagined/difficulty/difficulty_game.h"    // ReImagined: C6
#include "reimagined/opening/opening.h"               // ReImagined: C6 opening day
#include "reimagined/puzzles/c5game.h"               // ReImagined: C5 puzzle hacks
#include "reimagined/c8/stuffing.h"                  // ReImagined: C8 user DBs
#include "reimagined/c7/extortgame.h"                // ReImagined: C7 extortion
#include "reimagined/hardware/hwgame.h"              // ReImagined (HW): modern hardware

#include "mmgr.h"


Game::Game ()
{

	ui      = NULL;
	view    = NULL;
	world   = NULL;

	gamespeed = GAMESPEED_PAUSED;
	gob = NULL;

	loadedSavefileVer = NULL;

	createdSavefileVer = NULL;

	winningCodeWon = 0;
	winningCodeDesc = NULL;
	winningCodeExtra = NULL;
	winningCodeRandom = 0;

	whichWorldMap = defconworldmap;

}

Game::~Game () 
{

	if ( ui )      delete ui;
	if ( view )    delete view;
	if ( world )   delete world;

	if ( gob )	   delete gob;

	if ( loadedSavefileVer )  delete [] loadedSavefileVer;

	if ( createdSavefileVer ) delete [] createdSavefileVer;

	if ( winningCodeDesc )    delete [] winningCodeDesc;
	if ( winningCodeExtra )   delete [] winningCodeExtra;

}

void Game::NewGame ()
{
 
	if ( ui )      delete ui;
	if ( view )    delete view;
	if ( world )   delete world;
	if ( gob )	   delete gob;

	RiSaveExtResetAll ();								// ReImagined: feature state back to defaults for the new game

	if ( createdSavefileVer )
		delete [] createdSavefileVer;
	createdSavefileVer = new char [ sizeof( SAVEFILE_VERSION ) + 1 ];
	UplinkSafeStrcpy ( createdSavefileVer, SAVEFILE_VERSION );

	// Create a unique winning code
	winningCodeRandom = 0;
	for ( int i = 0; i < sizeof ( winningCodeRandom ); i++ )
		winningCodeRandom |= ( NumberGenerator::RandomNumber ( 254 ) + 1 ) << ( i * 8 );

	gob = NULL;

	whichWorldMap = defconworldmap;
	if ( app->GetOptions ()->GetOption ("graphics_defaultworldmap") &&
		 app->GetOptions ()->GetOption ("graphics_defaultworldmap")->value != 0 ) {

		 whichWorldMap = defaultworldmap;

	}

	// Initialise the world
	world = new World ();
	WorldGenerator::LoadDynamicsGatewayDefs ();

	NotificationEvent::ScheduleStartingEvents ();
	WorldGenerator::GenerateAll ();
	RiSecurityV2OnNewGame ();							// ReImagined: B2 Security v2 systems are placed in new games only
	RiNgOnNewGame ();									// ReImagined (B3): New Game+ level and world overlay, new profiles only
	RiDiffOnNewGame ();									// ReImagined (C6): the difficulty chosen at agent creation is latched, and new systems follow it
	RiOpeningOnNewGame ();								// ReImagined (C6): latch the optional starting background
	RiC5OnNewGame ();									// ReImagined: C5 classic-mission puzzles follow the option at agent creation
	RiC8OnNewGame ();									// ReImagined (C8): user DBs on company file servers, new profiles only
	RiExtOnNewGame ();									// ReImagined (C7 extortion): the five-stage ransom case, new profiles only
	RiHwOnNewGame ();									// ReImagined (HW): starter RAM, hardware market
	world->plotgenerator.Initialise ();
    world->demoplotgenerator.Initialise ();

    SgPlaySound ( RsArchiveFileOpen ( "sounds/ringout.wav" ), "sounds/ringout.wav", false );

	// Initialise the view		
	view = new View ();
	view->Initialise ();

	// Initialise the interface
	ui = new Interface ();
	GetInterface ()->Create ();	
	
	// Start the game running
	gamespeed = GAMESPEED_NORMAL;

	// Run until (at least) the game start date
	// Generate a few extra "easy" missions for the player to get started with

	Date gamestart;
	gamestart.SetDate ( GAME_START_DATE );
    
	do {

		GetWorld ()->Update ();
		GetWorld ()->date.AdvanceDay (1);
		GetWorld ()->date.AdvanceHour ( NumberGenerator::RandomNumber ( 12 ) - 6 );
		GetWorld ()->date.AdvanceMinute ( NumberGenerator::RandomNumber ( 60 ) );

		if ( NumberGenerator::RandomNumber (5) == 0 ) 	WorldGenerator::GenerateSimpleStartingMissionA ();	
		if ( NumberGenerator::RandomNumber (5) == 0 ) 	WorldGenerator::GenerateSimpleStartingMissionB ();

	} while ( GetWorld ()->date.Before ( &gamestart ) );

}

void Game::ExitGame ()
{

	opengl_close ();

}

void Game::SetGameSpeed ( int newspeed )
{

	gamespeed = newspeed;

}

int Game::GameSpeed ()
{

	return gamespeed;

}

bool Game::IsRunning ()
{

	return ( gamespeed > GAMESPEED_PAUSED );

}

void Game::GameOver ( char *reason )
{

	gamespeed = GAMESPEED_GAMEOVER;

	if ( !gob ) gob = new GameObituary ();
	gob->SetGameOverReason ( reason );
	gob->Evaluate ();
	
}

void Game::DemoGameOver ()
{

  	gamespeed = GAMESPEED_GAMEOVER;

	if ( !gob ) gob = new GameObituary ();
	gob->SetGameOverReason (  "You reached the maximum permissable Agent rating for a Demo user.\n"
                              "You can visit www.introversion.co.uk to buy the full product." );
	gob->SetDemoGameOver ( true );
    gob->Evaluate ();

}

void Game::WarezGameOver ()
{

    gamespeed = GAMESPEED_GAMEOVER;

    if ( !gob ) gob = new GameObituary ();
    gob->SetGameOverReason (  "You are playing an illegal copy of Uplink.\n"
                              "You can visit www.introversion.co.uk to buy the full product." );
    gob->SetWarezGameOver ( true );
    gob->Evaluate ();

}

Interface *Game::GetInterface ()
{

	UplinkAssert ( ui );
	return ui;

}

View *Game::GetView ()
{

	UplinkAssert ( view );
	return view;

}

World *Game::GetWorld ()
{

	UplinkAssert ( world );
	return world;

}

GameObituary *Game::GetObituary ()
{

	UplinkAssert (gob);
	return gob;

}

bool Game::LoadGame ( FILE *file )
{

	// Initialise the random number generator

	srand( (unsigned) time( NULL ) );  

	LoadID ( file );

	// Check the file version is correct

	if ( loadedSavefileVer )
		delete [] loadedSavefileVer;
	loadedSavefileVer = new char [sizeof (SAVEFILE_VERSION) + 1];
	if ( !FileReadData ( loadedSavefileVer, sizeof (SAVEFILE_VERSION), 1, file ) ) {
		loadedSavefileVer [ 0 ] = '\0';
	}
	else {
		loadedSavefileVer [ sizeof (SAVEFILE_VERSION) ] = '\0';
	}
    if ( loadedSavefileVer [ 0 ] == '\0' || strcmp ( loadedSavefileVer, SAVEFILE_VERSION_MIN ) < 0 || strcmp ( loadedSavefileVer, SAVEFILE_VERSION ) > 0 ) {

        //UplinkAbort ( "This save game file is from an older version of Uplink" );        

		EclReset ( app->GetOptions ()->GetOptionValue ("graphics_screenwidth"),
		           app->GetOptions ()->GetOptionValue ("graphics_screenheight") );
        app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );

        char message [256];
        UplinkSnprintf ( message, sizeof ( message ), "Failed to load user profile\n"
													   "The save file is not compatible\n\n"
													   "Save file is Version [%s]\n"
													   "Required Version is between [%s] and [%s]", loadedSavefileVer, SAVEFILE_VERSION_MIN, SAVEFILE_VERSION );
        create_msgbox ( "Error", message );

        return false;
    
    }

	if ( !Load ( file ) ) {

		EclReset ( app->GetOptions ()->GetOptionValue ("graphics_screenwidth"),
		           app->GetOptions ()->GetOptionValue ("graphics_screenheight") );
        app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );

        create_msgbox ( "Error", "Failed to load user profile\n"
		                         "The save file is either\n"
		                         "not compatible or\n"
		                         "corrupted" );

        return false;

	}

	LoadID_END ( file );

    return true;

}


bool Game::Load ( FILE *file )
{

	// Reset currently running game

	if ( ui )      delete ui;
	if ( view )    delete view;
	if ( world )   delete world;
	if ( gob )	   delete gob;

	ui	    = new Interface ();
	view    = new View ();
	world   = new World ();
	gob     = NULL;
	WorldGenerator::LoadDynamicsGatewayDefs ();

	RiSaveExtResetAll ();								// ReImagined: defaults for features absent from this save

	LoadID ( file );

	if ( strcmp( game->GetLoadedSavefileVer(), "SAV62" ) >= 0 ) {

		if ( !FileReadData ( &whichWorldMap, sizeof(whichWorldMap), 1, file ) ) return false;

	}
	else {

		whichWorldMap = defaultworldmap;

	}

	// Is this a "GameOver" game?

	if ( !FileReadData ( &gamespeed, sizeof(gamespeed), 1, file ) ) return false;

	if ( gamespeed != GAMESPEED_GAMEOVER ) {

		// Load each of the modules

		if ( !GetWorld     ()->Load ( file ) ) return false;
		if ( !GetInterface ()->Load ( file ) ) return false;
		if ( !GetView      ()->Load ( file ) ) return false;
		
	}
	else {

		// This is a "game over" game
		gob = new GameObituary ();
		if ( !gob->Load ( file ) ) return false;
		
	}

	if ( strcmp( game->GetLoadedSavefileVer(), "SAV58" ) >= 0 ) {

		if ( !LoadDynamicStringPtr ( &createdSavefileVer, file ) ) return false;

		if ( !FileReadData ( &winningCodeWon, sizeof(winningCodeWon), 1, file ) ) return false;
		if ( !LoadDynamicStringPtr ( &winningCodeDesc, file ) ) return false;
		if ( !LoadDynamicStringPtr ( &winningCodeExtra, file ) ) return false;
		if ( !FileReadData ( &winningCodeRandom, sizeof(winningCodeRandom), 1, file ) ) return false;

	}

	// ReImagined: extension chunk (SAV63+). A damaged chunk only costs the
	// ReImagined feature data, the vanilla game above has already loaded.

	if ( strcmp( game->GetLoadedSavefileVer(), "SAV63" ) >= 0 ) {

		if ( !RiSaveExtReadChunk ( file ) ) {
			printf ( "Game::Load, ReImagined extension chunk unreadable, feature data reset to defaults\n" );
			RiSaveExtResetAll ();
		}

	}

	if ( gamespeed != GAMESPEED_GAMEOVER ) RiHwOnGameLoaded ();		// ReImagined (HW): old hardware to modern parts, market resync

	LoadID_END ( file );

	return true;

}

void Game::Save ( FILE *file )
{

	if ( gamespeed != GAMESPEED_PAUSED ) {

		SaveID ( file );

		UplinkAssert ( ui );
		UplinkAssert ( view );
		UplinkAssert ( world );

		fwrite ( SAVEFILE_VERSION, sizeof (SAVEFILE_VERSION), 1, file );

		fwrite ( &whichWorldMap, sizeof(whichWorldMap), 1, file );

		fwrite ( &gamespeed, sizeof(gamespeed), 1, file );

		if ( !(gamespeed == GAMESPEED_GAMEOVER) ) {

			GetWorld     ()->Save ( file );
			GetInterface ()->Save ( file );		
			GetView      ()->Save ( file );

		}
		else {
	
			UplinkAssert ( gob );
			gob->Save ( file );

		}

		SaveDynamicString ( createdSavefileVer, file );

		fwrite ( &winningCodeWon, sizeof(winningCodeWon), 1, file );
		SaveDynamicString ( winningCodeDesc, file );
		SaveDynamicString ( winningCodeExtra, file );
		fwrite ( &winningCodeRandom, sizeof(winningCodeRandom), 1, file );

		RiSaveExtWriteChunk ( file );					// ReImagined: extension chunk, always last (SAV63+)

		SaveID_END ( file );

	}

}

void Game::Print ()
{

	printf ( "============== G A M E =====================================\n" );

	printf ( "Game speed = %d\n", gamespeed );

	if ( ui )      ui     ->Print ();		else printf ( "UI is NULL\n" );
	if ( view )    view   ->Print ();		else printf ( "View is NULL\n" );
	if ( world )   world  ->Print ();		else printf ( "World is NULL\n" );
	
	printf ( "============== E N D  O F  G A M E =========================\n" );

}

char *Game::GetID ()
{

	return "GAME";

}

void Game::Update ()
{

	//
	// Update the modules
	//

	if ( gamespeed > GAMESPEED_PAUSED ) {

		GetWorld     ()->Update ();
		GetView      ()->Update ();
		GetInterface ()->Update ();

		RiRunTicks ();									// ReImagined: per-frame feature hooks (reimagined/core/hooks.h)

	}

	//
	// Autosave every minute
	//

	if ( time(NULL) > lastsave + 1 * 60 ) {

		app->SaveGame ( GetWorld ()->GetPlayer ()->handle );
		lastsave = time(NULL);

	}

}

const char *Game::GetLoadedSavefileVer () const
{

	if ( loadedSavefileVer )
		return loadedSavefileVer;
	else
		return SAVEFILE_VERSION;

}

void Game::WinCode ( const char *desc, const char *codeExtra )
{

	UplinkAssert ( desc );

	if ( createdSavefileVer && strcmp( createdSavefileVer, "SAV58" ) >= 0 )
		winningCodeWon = 1;

	if ( winningCodeDesc )
		delete [] winningCodeDesc;

	winningCodeDesc = new char [ strlen ( desc ) + 1 ];
	UplinkSafeStrcpy ( winningCodeDesc, desc );

	if ( winningCodeExtra ) {
		delete [] winningCodeExtra;
		winningCodeExtra = NULL;
	}

	if ( codeExtra ) {
		winningCodeExtra = new char [ strlen ( codeExtra ) + 1 ];
		UplinkSafeStrcpy ( winningCodeExtra, codeExtra );
	}

}

bool Game::IsCodeWon ()
{

	return ( winningCodeWon != 0 );

}

char *Game::GetWinningCodeDesc ()
{

	if ( winningCodeDesc ) {

		char *retDesc = new char [ strlen ( winningCodeDesc ) + 1 ];
		UplinkSafeStrcpy ( retDesc, winningCodeDesc );
		return retDesc;

	}
	else {

		char *retDesc = new char [ 1 ];
		UplinkSafeStrcpy ( retDesc, "" );
		return retDesc;

	}

}

char *Game::GetWinningCode ()
{

	if ( !winningCodeWon ) {
		char *retCode = new char [ 1 ];
		UplinkSafeStrcpy ( retCode, "" );
		return retCode;
	}

	size_t lenExtra = 0;
	if ( winningCodeExtra )
		lenExtra = strlen ( winningCodeExtra );

	size_t lenRandom = sizeof ( winningCodeRandom );

	size_t lenfinal = lenExtra + lenRandom;
	unsigned char *final = new unsigned char [ lenfinal + 4 + 1 ];

	size_t lenMask = 6;
	unsigned char mask[] = "UPLINK";

	size_t i;
	for ( i = 0; i < lenExtra; i++ )
		final [ i ] = winningCodeExtra [ i ];

	for ( i = 0; i < lenRandom; i++ )
		final [ i + lenExtra ] = mask [ i % lenMask ] ^ ( unsigned char ) ( ( winningCodeRandom >> ( i * 8 ) ) & 0xff );

	for ( i = 0; i < 4; i++ ) {
		final [ i + lenfinal ] = 0;
		size_t index = i;
		size_t incr = 1;
		while ( index < lenfinal + i ) {
			final [ i + lenfinal ] ^= final [ index ] >> i;
			index += incr;
			incr <<= 1;
			if ( incr > 4 )
				incr = 4;
		}
	}

	size_t lenFinalhex = lenExtra + 2 * ( lenRandom + 4 );
	char *finalhex = new char [ lenFinalhex + 1 ];

	for ( i = 0; i < lenExtra; i++ )
		finalhex [ i ] = final [ i ];

	size_t indexHex = lenExtra;
	for ( i = 0; i < lenRandom + 4; i++ ) {
		finalhex [ indexHex++ ] = 'A' + ( final [ i + lenExtra ]  >> 4 );
		finalhex [ indexHex++ ] = 'A' + ( final [ i + lenExtra ] & 0xf );
	}

	finalhex [ lenFinalhex ] = '\0';

	delete [] final;

	return finalhex;

}

enum Game::WorldMapType Game::GetWorldMapType ()
{

	return whichWorldMap;

}


Game *game = NULL;

