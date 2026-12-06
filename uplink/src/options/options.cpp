// -*- tab-width:4; c-file-mode:"cc-mode" -*-
// Options.cpp: implementation of the Options class.
//
//////////////////////////////////////////////////////////////////////

#include <strstream>

#include <fstream>
#include "app/dos2unix.h"

#include "gucci.h"
#include "redshirt.h"

#include "app/globals.h"
#include "app/app.h"
#include "app/miscutils.h"
#include "app/serialise.h"
#include "app/opengl.h"

#include "options/options.h"
#include "reimagined/ui/themefonts.h"    // ReImagined (GW-2): theme fonts
#include "reimagined/ui/themestyle.h"    // ReImagined (GW-3): theme style switches

#include "reimagined/platform/atomicfile.h"          // ReImagined: crash-safe writes
#include "mmgr.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

static ColourOption getColourDefault ( 0.0, 0.0, 0.0 );


Options::Options()
{
    UplinkStrncpy ( themeName, "graphics", sizeof ( themeName ) );
}

Options::~Options()
{

	DeleteBTreeData ( (BTree <UplinkObject *> *) &options );


	DArray <ColourOption *> *cols = colours.ConvertToDArray ();

	for ( int i = 0; i < cols->Size (); ++i )
		if ( cols->ValidIndex (i) )
			if ( cols->GetData (i) )
				delete cols->GetData (i);

	delete cols;

}

Option *Options::GetOption ( char *name )
{

	BTree <Option *> *btree = options.LookupTree ( name );

	if ( btree )
		return btree->data;

	else
		return NULL;

}

int Options::GetOptionValue ( char *name )
{

	Option *option = GetOption ( name );

	if ( !option ) {
		char msg [256];
		UplinkSnprintf ( msg, sizeof ( msg ), "Option %s not found", name );
		UplinkAbort(msg);
	}

	return option->value;

}

bool Options::IsOptionEqualTo ( char *name, int value )
{

	Option *option = GetOption ( name );

	if ( option && option->value == value )
		return true;

	else
		return false;

}

void Options::SetOptionValue ( char *name, int newvalue )
{

	BTree <Option *> *btree = options.LookupTree ( name );

	if ( btree ) {

		UplinkAssert ( btree->data );
		Option *option = btree->data;
		option->SetValue ( newvalue );

	}
	else {

		printf ( "Tried to set unrecognised option: %s\n", name );

	}

}

void Options::SetOptionValue ( char *name, int newvalue, char *tooltip, bool yesorno, bool visible )
{

	BTree <Option *> *btree = options.LookupTree ( name );

	if ( btree ) {

		UplinkAssert ( btree->data );
		Option *option = btree->data;
		option->SetValue ( newvalue );
		option->SetTooltip ( tooltip );
		option->SetYesOrNo ( yesorno );
		option->SetVisible ( visible );

	}
	else {

		// Create a new entry
		Option *option = new Option ();
		option->SetName ( name );
		option->SetValue ( newvalue );
		option->SetTooltip ( tooltip );
		option->SetYesOrNo ( yesorno );
		option->SetVisible ( visible );

		options.PutData ( name, option );

	}


}

LList <Option *> *Options::GetAllOptions ( char *searchstring, bool returnhidden )
{

	DArray <Option *> *alloptions = options.ConvertToDArray ();
	LList <Option *> *result = new LList <Option *> ();

	for ( int i = 0; i < alloptions->Size (); ++i ) {
		if ( alloptions->ValidIndex (i) ) {

			Option *option = alloptions->GetData (i);
			UplinkAssert (option);

			if ( option->visible || returnhidden )
				if ( !searchstring || strstr ( option->name, searchstring ) != NULL )
					result->PutData ( option );

		}
	}

	delete alloptions;
	return result;

}

void Options::CreateDefaultOptions ()
{

	// Game

	if ( !GetOption ( "game_debugstart" ) )				SetOptionValue ( "game_debugstart", 1, "z", true, false );
	if ( !GetOption ( "game_hardcore" ) )				SetOptionValue ( "game_hardcore", 0, "ReImagined: new agents are created in Hardcore mode (permadeath)", false, false );	// ReImagined: A3
	if ( !GetOption ( "game_difficulty" ) )				SetOptionValue ( "game_difficulty", 1, "ReImagined: difficulty of new agents (position in the list on the login screen, 1 = Agent)", false, false );	// ReImagined: C6
	if ( !GetOption ( "game_story_delay_days" ) )		SetOptionValue ( "game_story_delay_days", 0, "ReImagined: the main plot (Revelation) runs this many days later (0 to 365)", false, true );	// ReImagined: B3
	if ( !GetOption ( "game_c5_classic_story" ) )		SetOptionValue ( "game_c5_classic_story", 1, "ReImagined: new agents get puzzle hacks in the ARC Infiltration and Darwin missions", true, true );	// ReImagined: C5
	if ( !GetOption ( "game_cheat_menu" ) )				SetOptionValue ( "game_cheat_menu", 0, "ReImagined: enable the cheat / debug menu (F1). An agent that uses it is flagged and earns no achievements", true, true );	// ReImagined: cheats
	if ( !GetOption ( "game_world_digest" ) )			SetOptionValue ( "game_world_digest", 1, "ReImagined: send a short daily mail about what changed in the world (new agents; each agent can switch it on the Threat Radar)", true, true );	// ReImagined: Batch 2 legibility

#ifndef TESTGAME
	if ( !GetOption ( "game_firsttime" ) ) {
		DArray <char *> *existing = App::ListExistingGames ();
		int lenexisting = existing->Size ();

		if ( lenexisting > 0 ) {
			SetOptionValue ( "game_firsttime", 0, "z", true, false );
		}
		else {
			SetOptionValue ( "game_firsttime", 1, "z", true, false );
		}

		for ( int i = 0; i < lenexisting; i++ )
			if ( existing->ValidIndex ( i ) )
				delete [] existing->GetData (i);

		delete existing;
	}
#else
	if ( !GetOption ( "game_firsttime" ) )				SetOptionValue ( "game_firsttime", 0, "z", true, false );
#endif

    float currentVersion;
    sscanf ( VERSION_NUMBER, "%f", &currentVersion );
    currentVersion *= 100;

    if ( !GetOption ( "game_version" ) )                SetOptionValue ( "game_version", (int) currentVersion, "z", false, false );

	// Graphics

	if ( !GetOption ( "graphics_screenwidth" ) )		SetOptionValue ( "graphics_screenwidth", 1024, "Sets the width of the screen", false, false );
	if ( !GetOption ( "graphics_screenheight" ) )		SetOptionValue ( "graphics_screenheight", 768, "Sets the height of the screen", false, false );
    if ( !GetOption ( "graphics_screendepth" ) )        SetOptionValue ( "graphics_screendepth", -1, "Sets the colour depth. -1 Means use desktop colour depth.", false, false );
    if ( !GetOption ( "graphics_screenrefresh" ) )      SetOptionValue ( "graphics_screenrefresh", -1, "Sets the refresh rate. -1 Means use desktop refresh.", false, false );
	// ReImagined: fullscreen by default again; with "borderless" (the default) that is a desktop-sized window without a
	// mode switch, so the game fills the display at its own resolution and aspect ratio from the first start
	if ( !GetOption ( "graphics_fullscreen" ) )			SetOptionValue ( "graphics_fullscreen", 1, "Sets the game to run fullscreen or in a window", true, true );
	if ( !GetOption ( "graphics_borderless" ) )			SetOptionValue ( "graphics_borderless", 1, "Fullscreen uses a borderless window at desktop resolution (no display mode change)", true, true );
#ifdef WIN32
	// ReImagined (render overhaul): Direct3D 11 presenter, on by default; falls back to the OpenGL window if it cannot
	// start.
	if ( !GetOption ( "graphics_d3d11" ) )				SetOptionValue ( "graphics_d3d11", 1, "Show the game through Direct3D 11: smooth with overlays, alt-tab and the volume pop-up. 0 = plain OpenGL. Needs a restart.", true, true );
#endif
	// ReImagined (A1): UI scaling
	if ( !GetOption ( "graphics_uiscale" ) )			SetOptionValue ( "graphics_uiscale", 0, "Size of the interface in percent (200 = double size). 0 picks a readable size for your display.", false, true );
	if ( !GetOption ( "graphics_integerscale" ) )		SetOptionValue ( "graphics_integerscale", 0, "Only enlarge the interface by whole multiples, which keeps every pixel sharp", true, true );
	// ReImagined (GW-1): antialiased text
	if ( !GetOption ( "graphics_smoothtext" ) )		SetOptionValue ( "graphics_smoothtext", 1, "Draw text with smooth (antialiased) edges. 0 uses the original sharp pixel font.", true, true );
	// ReImagined (readable text)
	if ( !GetOption ( "graphics_textsize" ) )			SetOptionValue ( "graphics_textsize", 100, "Size of text in percent, 85 to 150. Above about 120 some text may not fit its box.", true, true );
	if ( !GetOption ( "graphics_textshadow" ) )		SetOptionValue ( "graphics_textshadow", 1, "Draw a soft shadow under text so it stays readable on see-through panels. 0 turns it off.", true, true );
	// ReImagined (GW-5): draw the enlarged interface at full resolution
	if ( !GetOption ( "graphics_sharpscale" ) )		SetOptionValue ( "graphics_sharpscale", 1, "Draw an enlarged interface at full resolution so text and lines stay sharp. 0 enlarges the original-size picture.", true, true );
	if ( !GetOption ( "graphics_blur" ) )			SetOptionValue ( "graphics_blur", 1, "Blur what is behind see-through panels in themes that ask for it (frosted glass). 0 draws them more solid instead.", true, true );   // ReImagined (GW-8)
	if ( !GetOption ( "graphics_dpiaware" ) )			SetOptionValue ( "graphics_dpiaware", 1, "Never make the interface smaller than the display scale of your system (when uiscale is 0)", true, true );
	// ReImagined: one-time display setup. Options files written before this existed still hold the old windowed
	// default (a small 4:3 box with tiny text), so move them to borderless fullscreen once. An interface size the
	// player typed in is kept. Later changes made on the options screen are never touched again.
	if ( !GetOption ( "graphics_displaysetup" ) ) {
		SetOptionValue ( "graphics_fullscreen", 1 );
		SetOptionValue ( "graphics_borderless", 1 );
		SetOptionValue ( "graphics_displaysetup", 1, "z", false, false );
	}
	if ( !GetOption ( "graphics_buttonanimations" ) )	SetOptionValue ( "graphics_buttonanimations", 1, "Enables or disables button animations", true, true );
	// ReImagined: the options screens appear in place; 1 brings back the original slide-in
	if ( !GetOption ( "graphics_menuslide" ) )			SetOptionValue ( "graphics_menuslide", 0, "Options screens slide into place (the original animation)", true, true );
	if ( !GetOption ( "graphics_safemode" ) )			SetOptionValue ( "graphics_safemode", 0, "Enables graphical safemode for troubleshooting", true, true );
	if ( !GetOption ( "graphics_softwaremouse" ) )		SetOptionValue ( "graphics_softwaremouse", 0, "Render a software mouse.  Use to correct mouse problems.", true, true );
	if ( !GetOption ( "graphics_fasterbuttonanimations" ) )	SetOptionValue ( "graphics_fasterbuttonanimations", 0, "Increase the speed of button animations.", true, true );
	if ( !GetOption ( "graphics_defaultworldmap" ) )	SetOptionValue ( "graphics_defaultworldmap", 1, "Create agents with the default world map.", true, true );

	Option *optionSoftwareRendering = GetOption ( "graphics_softwarerendering" );
	if ( !optionSoftwareRendering ) {
#ifdef WIN32
		SetOptionValue ( "graphics_softwarerendering", opengl_isSoftwareRendering (), "Enable software rendering.", true, true );
#else
		SetOptionValue ( "graphics_softwarerendering", 0, "Enable software rendering.", true, false );
#endif
	}
	else {
#ifdef WIN32
		optionSoftwareRendering->SetVisible ( true );
		optionSoftwareRendering->SetValue ( opengl_isSoftwareRendering () );
#else
		optionSoftwareRendering->SetVisible ( false );
#endif
	}

	// Sound

	if ( !GetOption ( "sound_musicenabled" ) )			SetOptionValue ( "sound_musicenabled", 1, "Enables or disables music", true, true );

	// ReImagined: A9 - edited on the Music & Sound screen, hidden from the generic list
	if ( !GetOption ( "sound_musicvolume" ) )			SetOptionValue ( "sound_musicvolume", 100, "Music volume, 0-100", false, false );
	if ( !GetOption ( "sound_effectsvolume" ) )			SetOptionValue ( "sound_effectsvolume", 100, "Effects volume, 0-100", false, false );
	if ( !GetOption ( "sound_shuffle" ) )				SetOptionValue ( "sound_shuffle", 0, "Shuffle the soundtrack", true, false );

	// Network

    // Theme

    // SetThemeName ( "graphics" );


    // Repair old options files

    app->GetOptions ()->GetOption ( "graphics_screenwidth" )->SetVisible ( false );
    app->GetOptions ()->GetOption ( "graphics_screenheight" )->SetVisible ( false );
    app->GetOptions ()->GetOption ( "graphics_screendepth" )->SetVisible ( false );
    app->GetOptions ()->GetOption ( "graphics_screenrefresh" )->SetVisible ( false );

}

void Options::SetThemeName ( char *newThemeName )
{
    if ( newThemeName != themeName )                        // ReImagined: callers pass GetThemeName() (self-copy, overlapping strncpy)
        UplinkStrncpy ( themeName, newThemeName, sizeof ( themeName ) );
    RiThemeFontsReset ();                                   // ReImagined (GW-2)
    RiThemeStyleReset ();                                   // ReImagined (GW-3)

    //
    // Parse the theme.txt file

    char *themeTextFilename = ThemeFilename ( "theme.txt" );
    char *rsFilename = RsArchiveFileOpen ( themeTextFilename );

    if ( rsFilename ) {
        idos2unixstream thefile ( rsFilename );

        // Header

        char unused [64];
	    thefile >> unused >> ws;
        thefile.getline ( themeTitle, 128 );

        thefile >> unused >> ws;
        thefile.getline ( themeAuthor, 128 );

        thefile >> unused >> ws;
        thefile.getline ( themeDescription, 1024 );

        // Colours

        while ( !thefile.eof() ) {

            char lineBuffer [256];
            thefile.getline ( lineBuffer, 256 );

            if ( strlen(lineBuffer) < 2 )     continue;
		    if ( lineBuffer[0] == ';' )       continue;
            if ( RiThemeFontsParseLine ( lineBuffer ) ) continue;   // ReImagined (GW-2): "Font <slot> <file> [size]"
            if ( RiThemeStyleParseLine ( lineBuffer ) ) continue;   // ReImagined (GW-3): "Style <key> <value>"

            char colourName[64];
            float r, g, b;
    		std::istrstream thisLine ( lineBuffer );
            thisLine >> colourName >> ws >> r >> g >> b >> ws;

            BTree <ColourOption *> *exists = colours.LookupTree( colourName );
            if ( !exists ) {
                colours.PutData( colourName, new ColourOption ( r, g, b ) );
            }
            else {
                delete exists->data;
                exists->data = new ColourOption ( r, g, b );
            }

        }

        thefile.close();
    }


    RsArchiveFileClose ( themeTextFilename, NULL );
    delete [] themeTextFilename;

}

char *Options::GetThemeName ()
{
    return themeName;
}

char *Options::GetThemeTitle ()
{
    return themeTitle;
}

char *Options::GetThemeDescription ()
{
    return themeDescription;
}

ColourOption *Options::GetColour ( char *colourName )
{

    ColourOption *result = colours.GetData (colourName);

    if ( result ) {
        return result;
    }
    else {

        printf ( "Options::GetColour WARNING : Couldn't find colour %s\n", colourName );
        return &getColourDefault;

    }

}

// ReImagined (GW-3)
bool Options::HasColour ( char *colourName )
{
    return colourName && colours.GetData ( colourName ) != NULL;
}

char *Options::ThemeFilename ( char *filename )
{

	size_t resultsize = 256;
    char *result = new char [resultsize];

    if ( strcmp ( themeName, "graphics" ) == 0 ) {

        UplinkSnprintf ( result, resultsize, "graphics/%s", filename );

    }
    else {

        char fullFilename[256];
        UplinkSnprintf ( fullFilename, sizeof ( fullFilename ), "%s%s/%s", app->path, themeName, filename );
		if ( DoesFileExist ( fullFilename ) ) {
            UplinkSnprintf ( result, resultsize, "%s/%s", themeName, filename );

		} else {
            UplinkSnprintf ( result, resultsize, "graphics/%s", filename );
		}

    }

    return result;

}

void Options::RequestShutdownChange ( char *optionName, int newValue )
{

    OptionChange *oc = new OptionChange ();
    UplinkStrncpy ( oc->name, optionName, sizeof ( oc->name ) );
    oc->value = newValue;

    shutdownChanges.PutData( oc );

}

void Options::ApplyShutdownChanges ()
{

    while ( shutdownChanges.GetData(0) ) {

        OptionChange *oc = shutdownChanges.GetData(0);
        shutdownChanges.RemoveData(0);

        SetOptionValue ( oc->name, oc->value );

        delete oc;

    }

}

bool Options::Load ( FILE *file )
{

	// Read from our own options file

	char filename [256];
	UplinkSnprintf ( filename, sizeof ( filename ), "%soptions", app->userpath );
	printf ( "Loading uplink options from %s...", filename );

	FILE *optionsfile = NULL;
	bool encrypted = false;
	if ( RsFileEncryptedNoVerify ( filename ) ) {
		if ( RsFileEncrypted ( filename ) ) {
			optionsfile = RsFileOpen ( filename );
			encrypted = true;
		}
		else {
			printf ( "failed\n" );
			return false;
		}
	}
	else {
		optionsfile = fopen ( filename, "rb" );
	}

	if ( optionsfile ) {

	    char version [32];
		if ( !FileReadData ( version, sizeof (SAVEFILE_VERSION), 1, optionsfile ) ) {
			version [ 0 ] = '\0';
		}
		else {
			version [ sizeof(version) - 1 ] = '\0';
		}
        if ( version[0] == '\0' || strcmp ( version, SAVEFILE_VERSION_MIN ) < 0 || strcmp ( version, SAVEFILE_VERSION ) > 0 ) {
            printf ( "\nERROR : Could not load options due to incompatible version format\n" );
			if ( encrypted )
				RsFileClose ( filename, optionsfile );
			else
				fclose ( optionsfile );
            return false;
        }

		printf ( "success\n" );

		LoadID ( optionsfile );
		if ( !LoadBTree ( (BTree <UplinkObject *> *) &options, optionsfile ) ) {
			DeleteBTreeData ( (BTree <UplinkObject *> *) &options );
			return false;
		}
		LoadID_END ( optionsfile );

		// 't' in the optionsfile at this point signals
		// theme name comes next

		char newThemeName[sizeof(themeName)];
		size_t newThemeLen;

		if ( fgetc(optionsfile) == 't' )
			if ( fread(&newThemeLen, sizeof(newThemeLen), 1, optionsfile) == 1 )
				if ( 0 <= newThemeLen && newThemeLen + 1 < sizeof(themeName) )
					if ( fread(newThemeName, newThemeLen, 1, optionsfile) == 1 ) {
						  newThemeName[newThemeLen] = '\0';
						  UplinkStrncpy(themeName, newThemeName, sizeof ( themeName ));
					}

		if ( encrypted )
			RsFileClose ( filename, optionsfile );
		else
			fclose ( optionsfile );

	}
	else {

//        float currentVersion;
//        sscanf ( VERSION_NUMBER, "%f", &currentVersion );
//        currentVersion *= 100;
//        SetOptionValue ( "game_version", currentVersion, "z", false, false );

		printf ( "failed\n" );
		return false;

	}

	return true;

}

void Options::Save ( FILE *file )
{

	// Write to our own options file

	MakeDirectory ( app->userpath );

	char filename [256];
	UplinkSnprintf ( filename, sizeof ( filename ), "%soptions", app->userpath );

	printf ( "Saving uplink options to %s...", filename );

	// ReImagined: crash-safe write: options.tmp, flushed, then renamed over options
	char filenametmp [256];
	UplinkSnprintf ( filenametmp, sizeof ( filenametmp ), "%s.tmp", filename );

	FILE *optionsfile = fopen ( filenametmp, "wb" );

	if ( optionsfile ) {

		printf ( "success\n" );

		fwrite ( SAVEFILE_VERSION, sizeof (SAVEFILE_VERSION), 1, optionsfile );

		SaveID ( optionsfile );
		SaveBTree ( (BTree <UplinkObject *> *) &options, optionsfile );
		SaveID_END ( optionsfile );

		fputc('t', optionsfile);
		size_t themeLen = strlen(themeName);
		fwrite(&themeLen, sizeof(themeLen), 1, optionsfile);
		fwrite(themeName, themeLen, 1, optionsfile);

		RiFlushToDisk ( optionsfile );		// ReImagined
		fclose ( optionsfile );

		RsEncryptFile ( filenametmp );
		RiSyncPath ( filenametmp );			// ReImagined
		if ( !RiReplaceFile ( filenametmp, filename ) )
			printf ( "Options::Save, Failed to replace %s\n", filename );

	}
	else {

		printf ( "failed\n" );

	}

}

void Options::Print ()
{

	printf ( "============== O P T I O N S ===============================\n" );

	PrintBTree ( (BTree <UplinkObject *> *) &options );

	printf ( "============================================================\n" );

}

void Options::Update ()
{
}

char *Options::GetID ()
{

	return "OPTIONS";

}

Options *options;


// ============================================================================
// Option class


Option::Option()
{

	UplinkStrncpy ( name, "", sizeof ( name ) );
	tooltip.clear ();
	yesorno = false;
	visible = true;
	value = 0;

}

Option::~Option()
{

}

void Option::SetName ( char *newname )
{

	UplinkTextFits ( newname, SIZE_OPTION_NAME );		// ReImagined: warn instead of assert
	UplinkStrncpy ( name, newname, sizeof ( name ) );

}

void Option::SetTooltip ( char *newtooltip )
{

	tooltip = newtooltip ? newtooltip : "";		// ReImagined: no length limit (was assert < 128)

}

void Option::SetYesOrNo	( bool newyesorno )
{

	yesorno = newyesorno;

}

void Option::SetVisible ( bool newvisible )
{

	visible = newvisible;

}

void Option::SetValue ( int newvalue )
{

	value = newvalue;

}

bool Option::Load ( FILE *file )
{

	LoadID ( file );

	if ( !FileReadData ( name, sizeof(name), 1, file ) ) {
		name [ 0 ] = '\0';
		return false;
	}
	name [ sizeof(name) - 1 ] = '\0';

	// ReImagined: on-disk format unchanged (fixed SIZE_OPTION_TOOLTIP slot)
	char tooltipslot [SIZE_OPTION_TOOLTIP];
	if ( !FileReadData ( tooltipslot, sizeof(tooltipslot), 1, file ) ) {
		tooltip.clear ();
		return false;
	}
	tooltipslot [ sizeof(tooltipslot) - 1 ] = '\0';
	tooltip = tooltipslot;

	if ( !FileReadData ( &yesorno, sizeof(yesorno), 1, file ) ) return false;
	if ( !FileReadData ( &visible, sizeof(visible), 1, file ) ) return false;
	if ( !FileReadData ( &value, sizeof(value), 1, file ) ) return false;

	LoadID_END ( file );

	return true;

}

void Option::Save ( FILE *file )
{

	SaveID ( file );

	fwrite ( name, sizeof(name), 1, file );
	char tooltipslot [SIZE_OPTION_TOOLTIP];		// ReImagined: fixed slot on disk, longer text truncated (it is re-set from code at startup)
	memset ( tooltipslot, 0, sizeof(tooltipslot) );
	strncpy ( tooltipslot, tooltip.c_str (), sizeof(tooltipslot) - 1 );
	fwrite ( tooltipslot, sizeof(tooltipslot), 1, file );
	fwrite ( &yesorno, sizeof(yesorno), 1, file );
	fwrite ( &visible, sizeof(visible), 1, file );
	fwrite ( &value, sizeof(value), 1, file );

	SaveID_END ( file );

}

void Option::Print ()
{

	printf ( "Option : name=%s, value=%d\n", name, value );
	printf ( "\tYesOrNo=%d, Visible=%d\n", yesorno, visible );

}

void Option::Update ()
{
}

char *Option::GetID ()
{

	return "OPTION";

}

int Option::GetOBJECTID ()
{

	return OID_OPTION;

}
