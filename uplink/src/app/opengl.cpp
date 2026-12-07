// -*- tab-width:4; c-file-style:"cc-mode" -*- 
/*

	All generic OpenGL code goes in here
	i.e mouse handler, keyboard handler, idle function etc

  */

#include "stdafx.h"

#include <GL/gl.h>

#include <GL/glu.h>

#include "tosser.h"
#include "eclipse.h"
#include "vanbakel.h"
#include "gucci.h"
#include "soundgarden.h"

#include "options/options.h"

#include "app/app.h"
#include "app/opengl.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "app/miscutils.h"

#include "mainmenu/mainmenu.h"
#include "mainmenu/mainmenuscreen.h"

#include "view/view.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/scrollbox.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/hud_interface.h"
#include "interface/localinterface/irc_interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "world/world.h"
#include "world/player.h"

#include "reimagined/ui/windowdrag.h"		// ReImagined (A8)
#include "reimagined/core/hooks.h"			// ReImagined: Return-key hooks
#include "reimagined/platform/screenshot.h"	// ReImagined: F12 screenshot
#include "reimagined/core/hudbuttons.h"		// ReImagined: Ops menu closes on an outside click
#include "reimagined/zephyr/zshell.h"			// ReImagined: Ctrl+D disconnect
#include "reimagined/tutorial/tutorial_game.h"	// ReImagined (C6): tutorial highlight

#include "reimagined/cheats/cheats.h"		// ReImagined: cheat menu
#include "mmgr.h"

//#define  DRAWMOUSE

// ============================================================================
// Local function definitions


local void init(void);
local void keyboard(unsigned char, int, int);
local void specialkeyboard(int, int, int);
local void mouse(int,int,int,int);
local void mousemove(int,int);
local void passivemouse(int,int);
local void resize(int, int);
local void drawcube(int, int, int);
local void idle(void);

local int lastidleupdate = 0;

// ReImagined (A1): largest usable UI scale that is no bigger than the one asked for.
local float limit_ui_scale ( float scale, float maxScale, bool integerOnly )
{

	if ( scale > maxScale ) scale = maxScale;
	if ( integerOnly ) scale = (float) (int) scale;
	else if ( scale < 1.2f ) scale = 1.0f;				// a few percent of stretch only blurs
	if ( scale < 1.0f ) scale = 1.0f;
	return scale;

}

// ReImagined (A1): automatic scale for a fullscreen picture this many pixels high. Aims
// for a logical screen about 540 lines high (800 and then 720 were still too small to read
// on a 1080p laptop), which shows the 2001 fonts at about twice their size per 1080 lines,
// and prefers a whole multiple when one lands close to that (pixel-crisp).
// 1080p = 200%, 1440p = 267%, 4K = 400%.
local float auto_fullscreen_scale ( int pixelHeight, bool integerOnly )
{

	float scale = pixelHeight / 540.0f;
	int whole = (int) ( scale + 0.5f );

	if ( whole >= 1 && pixelHeight / whole >= 520 && pixelHeight / whole <= 600 )
		return (float) whole;

	if ( integerOnly ) return scale < 1.0f ? 1.0f : (float) (int) scale;

	return scale;

}
local int mouseX = 0;
local int mouseY = 0;

// ============================================================================


void opengl_initialise (int argc, char **argv)
{

	bool debugging = false;
	if ( app->GetOptions ()->IsOptionEqualTo ( "game_debugstart", 1 ) )
		debugging = true;

	int screenWidth = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int screenHeight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	bool runFullScreen = app->GetOptions ()->IsOptionEqualTo ( "graphics_fullscreen", 1 ) &&
						!app->GetOptions ()->IsOptionEqualTo ( "graphics_safemode", 1 );
	int screenDepth = app->GetOptions ()->GetOptionValue ( "graphics_screendepth" );
    int screenRefresh = app->GetOptions ()->GetOptionValue ( "graphics_screenrefresh" );

	// ReImagined: borderless desktop fullscreen (F0-2)
	bool runBorderless = runFullScreen &&
						 app->GetOptions ()->GetOption ( "graphics_borderless" ) &&
						 app->GetOptions ()->IsOptionEqualTo ( "graphics_borderless", 1 );

	// ReImagined (render overhaul): native Direct3D 11 renderer (Windows), not in safe mode
	bool runD3D11 = app->GetOptions ()->GetOption ( "graphics_d3d11" ) &&
					app->GetOptions ()->IsOptionEqualTo ( "graphics_d3d11", 1 ) &&
					!app->GetOptions ()->IsOptionEqualTo ( "graphics_safemode", 1 );

	int graphics_flags = GCI_DOUBLE | 
	                     GCI_RGB | 
	                     (runFullScreen ? GCI_FULLSCREEN : 0) |
	                     (runBorderless ? GCI_BORDERLESS : 0) |
	                     (runD3D11 ? GCI_D3D11 : 0) |					// ReImagined (render overhaul)
	                     (debugging ? GCI_DEBUGSTART : 0);

	char *errorMessageInitLib = GciInitGraphicsLibrary ( graphics_flags );
	if ( errorMessageInitLib ) {
		UplinkAbort ( errorMessageInitLib );
	}

	// ReImagined (A1): resolution-independent UI scaling. The game lays out and draws on a
	// "logical" screen; gucci presents that picture enlarged into the real window and maps
	// the mouse back. This block picks the two sizes:
	//   windowed    logical = the configured resolution, window = logical x scale
	//   fullscreen  window  = the desktop (borderless) or a display mode (exclusive),
	//               logical = window / scale, so the picture fills the screen
	// The scale is graphics_uiscale (percent). When that is 0 it is chosen automatically: a
	// window grows to fill most of the desktop, fullscreen aims for a logical screen about
	// 800 lines high, and with graphics_dpiaware it is never less than the display scale of
	// the OS. graphics_integerscale keeps it to whole multiples, which stays pixel-crisp.
	// Safe mode switches scaling off.
	// The rest of the game reads the logical size from graphics_screenwidth/height, so those
	// are set for this session only; the configured values are put back when the game closes.
	bool safeMode = app->GetOptions ()->IsOptionEqualTo ( "graphics_safemode", 1 );
	int uiScalePercent = app->GetOptions ()->GetOption ( "graphics_uiscale" ) ?
						 app->GetOptions ()->GetOptionValue ( "graphics_uiscale" ) : 0;
	bool integerScale = !app->GetOptions ()->GetOption ( "graphics_integerscale" ) ||
						!app->GetOptions ()->IsOptionEqualTo ( "graphics_integerscale", 0 );
	bool dpiAware = !app->GetOptions ()->GetOption ( "graphics_dpiaware" ) ||
					!app->GetOptions ()->IsOptionEqualTo ( "graphics_dpiaware", 0 );

	bool autoScale = ( uiScalePercent <= 0 );
	float displayScale = GciGetDisplayScale ();
	float uiScale = 1.0f;
	if ( !autoScale )		uiScale = uiScalePercent / 100.0f;
	else if ( dpiAware )	uiScale = displayScale;
	if ( integerScale ) uiScale = (float) (int) ( uiScale + 0.5f );
	if ( uiScale > 8.0f ) uiScale = 8.0f;
	if ( uiScale < 1.0f || safeMode ) uiScale = 1.0f;

	// Smallest logical screen the scale may leave: the layouts need 640x480, and an
	// automatic choice should not make the desktop feel cramped.
	int minLogicalW = autoScale ? 960 : 640;				// ReImagined: was 1024x720, see auto_fullscreen_scale
	int minLogicalH = autoScale ? 540 : 480;

	int desktopW = 0, desktopH = 0;
	bool haveDesktop = GciGetDesktopSize ( &desktopW, &desktopH );
	int configuredW = screenWidth, configuredH = screenHeight;
	int windowW = screenWidth, windowH = screenHeight;

	if ( runFullScreen ) {

		if ( runBorderless && haveDesktop ) {
			windowW = desktopW;
			windowH = desktopH;
		}
		else {
			// Exclusive fullscreen: the configured resolution is the display mode
			GciScreenMode *mode = GciGetClosestScreenMode ( screenWidth, screenHeight );
			if ( mode->w != screenWidth || mode->h != screenHeight ) {
				app->GetOptions ()->SetOptionValue ( "graphics_screenwidth", mode->w );
				app->GetOptions ()->SetOptionValue ( "graphics_screenheight", mode->h );
				configuredW = mode->w;
				configuredH = mode->h;
			}
			windowW = mode->w;
			windowH = mode->h;
			delete mode;
		}

		if ( autoScale && !safeMode ) {
			float fullscreenScale = auto_fullscreen_scale ( windowH, integerScale );
			if ( fullscreenScale > uiScale ) uiScale = fullscreenScale;
		}

		float maxScaleW = (float) windowW / (float) minLogicalW;
		float maxScaleH = (float) windowH / (float) minLogicalH;
		uiScale = limit_ui_scale ( uiScale, maxScaleW < maxScaleH ? maxScaleW : maxScaleH, integerScale );
		screenWidth = (int) ( windowW / uiScale );
		screenHeight = (int) ( windowH / uiScale );

	}
	else {

		// Windowed: the window, its title bar and the taskbar must fit on the desktop
		int availW = 0, availH = 0;
		bool haveAvail = GciGetUsableDesktopSize ( &availW, &availH );
		if ( haveAvail ) {
			availW -= 16;
			availH -= (int) ( 40 * displayScale );
		}
		else if ( haveDesktop ) {
			availW = desktopW - 16;
			availH = desktopH - 80;
			haveAvail = true;
		}

		if ( screenWidth < 640 ) screenWidth = 640;
		if ( screenHeight < 480 ) screenHeight = 480;

		if ( haveAvail ) {
			if ( screenWidth > availW || screenHeight > availH ) {
				screenWidth = ( availW >= 1024 && availH >= 768 ) ? 1024 : 800;
				screenHeight = ( screenWidth == 1024 ) ? 768 : 600;
			}
			float maxScaleW = (float) availW / (float) screenWidth;
			float maxScaleH = (float) availH / (float) screenHeight;
			float maxScale = maxScaleW < maxScaleH ? maxScaleW : maxScaleH;
			if ( autoScale && !safeMode ) {
				// As large as fits, leaving a little desktop around the window; a whole
				// multiple when that costs less than a quarter step
				uiScale = maxScale * 0.94f;
				if ( uiScale - (float) (int) uiScale < 0.25f ) uiScale = (float) (int) uiScale;
			}
			uiScale = limit_ui_scale ( uiScale, maxScale, integerScale );
		}

		windowW = (int) ( screenWidth * uiScale + 0.5f );
		windowH = (int) ( screenHeight * uiScale + 0.5f );

	}

	GciSetScalingEnabled ( !safeMode );
	GciSetIntegerScaling ( integerScale );
	GciSetSharpScaling ( !app->GetOptions ()->IsOptionEqualTo ( "graphics_sharpscale", 0 ) );   // ReImagined (GW-5)
	GciSetWindowSize ( windowW, windowH );

	char *errorMessageInit = GciInitGraphics( "uplink",
			 graphics_flags, 
			 screenWidth, screenHeight,
			 screenDepth, screenRefresh,
			 argc, argv );
	if ( errorMessageInit ) {
		UplinkAbort ( errorMessageInit );
	}

	// Without scaling (safe mode, or a driver with no framebuffer objects) the game has
	// to lay out for the real window instead.
	GciGetRenderSize ( &screenWidth, &screenHeight );

	if ( debugging ) printf ( "UI scaling %s: logical screen %dx%d, shown at %d%%\n",
							  GciIsScalingActive () ? "on" : "off", screenWidth, screenHeight,
							  (int) ( GciGetPresentationScale () * 100 + 0.5f ) );

	// ReImagined: the main menu and loading screens place everything with SX()/SY(), whose
	// factors Init_Options took from the configured resolution. With scaling the logical
	// screen is a different size (and shape), which left those screens off-centre and partly
	// off screen, so set the factors from the size the game really lays out for.
	SetWindowScaleFactor ( screenWidth / 640.0f, screenHeight / 480.0f );

	if ( screenWidth != configuredW || screenHeight != configuredH ) {
		app->GetOptions ()->SetOptionValue ( "graphics_screenwidth", screenWidth );
		app->GetOptions ()->SetOptionValue ( "graphics_screenheight", screenHeight );
		app->GetOptions ()->RequestShutdownChange ( "graphics_screenwidth", configuredW );
		app->GetOptions ()->RequestShutdownChange ( "graphics_screenheight", configuredH );
	}

	if ( debugging ) printf ( "Initialising OpenGL...\n" );
	init();
	if ( debugging ) printf ( "Finished initialising OpenGL.\n" );
	

	if ( debugging ) printf ( "Now registering callback functions..." );
    setcallbacks ();
    if ( debugging ) printf ( "done\n ");

}

void opengl_run ()
{

	GciMainLoop ();

}

void opengl_close ()
{

	GciRestoreScreenSize ();

}

#ifdef WIN32

bool opengl_isSoftwareRendering ()
{

    char path_opengl32_dll[256];
    UplinkSnprintf ( path_opengl32_dll, sizeof ( path_opengl32_dll ), "%sopengl32.dll", app->path );

	return DoesFileExist ( path_opengl32_dll );

}

bool opengl_setSoftwareRendering ( bool softwareRendering )
{

    char path_opengl32_dll[256];
    UplinkSnprintf ( path_opengl32_dll, sizeof ( path_opengl32_dll ), "%sopengl32.dll", app->path );
    char path_opengl32_dll_bak[256];
    UplinkSnprintf ( path_opengl32_dll_bak, sizeof ( path_opengl32_dll_bak ), "%sopengl32.dll.bak", app->path );

    char new_path_opengl32_dll[256];
    UplinkSnprintf ( new_path_opengl32_dll, sizeof ( new_path_opengl32_dll ), "%sopengl32.dll", app->userpath );

	if ( softwareRendering ) {
		if ( !DoesFileExist ( path_opengl32_dll ) ) {
			if ( DoesFileExist ( path_opengl32_dll_bak ) && CopyFilePlain ( path_opengl32_dll_bak, path_opengl32_dll ) ) {
				return true;
			}
		}
		else {
			return true;
		}
	}
	else {
		if ( !DoesFileExist ( path_opengl32_dll ) ) {
			return true;
		}
		else {
			if ( !DoesFileExist ( path_opengl32_dll_bak ) ) {
				CopyFilePlain ( path_opengl32_dll, path_opengl32_dll_bak );
			}
			if ( RemoveFile( path_opengl32_dll ) ) {
				return true;
			}
			else {
				RemoveFile( new_path_opengl32_dll );
				if ( MoveFile( path_opengl32_dll, new_path_opengl32_dll ) != 0 ) {
					return true;
				}
			}
		}
	}

	return false;

}

#endif

local void init(void)
{

/*
	// First things first - show the OpenGL version in use
	printf ( "\n" );
	printf ( "OpenGL Driver Information\n" );
	printf ( "Vendor   : %s\n", glGetString ( GL_VENDOR ) );
	printf ( "Renderer : %s\n", glGetString ( GL_RENDERER ) );
	printf ( "Version  : %s\n", glGetString ( GL_VERSION ) );
	printf ( "GL Utils : %s\n", gluGetString ( (GLenum) GLU_VERSION ) );
	printf ( "\n" );
*/

	glClearColor(0.0, 0.0, 0.0, 0.0);

	// ====================================================================== 
	// Fix for Riva TNT cards (these don't automatically clear the background
	// UPDATE : Should now 	be covered by the GLUT_NORMAL_DAMAGED code in display()
	// int screenwidth = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	// int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	// clear_draw ( 0, 0, screenwidth, screenheight );
	// ======================================================================

//	glEnable(GL_DEPTH_TEST);
	glDisable ( GL_DEPTH_TEST );
		
	glMatrixMode(GL_MODELVIEW);

	glTexEnvf ( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );	

        glDisable(GL_ALPHA_TEST);        
        glDisable(GL_FOG);        
		glDisable(GL_LIGHTING);
        glDisable(GL_LOGIC_OP);        
		glDisable(GL_STENCIL_TEST);
        glDisable(GL_TEXTURE_1D);      
		glDisable(GL_TEXTURE_2D);
		glDisable(GL_BLEND);
		
        glPixelTransferi(GL_MAP_COLOR, GL_FALSE);
        glPixelTransferi(GL_RED_SCALE, 1);
        glPixelTransferi(GL_RED_BIAS, 0);
        glPixelTransferi(GL_GREEN_SCALE, 1);
        glPixelTransferi(GL_GREEN_BIAS, 0);
        glPixelTransferi(GL_BLUE_SCALE, 1);
        glPixelTransferi(GL_BLUE_BIAS, 0);
        glPixelTransferi(GL_ALPHA_SCALE, 1);
        glPixelTransferi(GL_ALPHA_BIAS, 0);

	GLuint texName;
	glGenTextures( 1, &texName );
	glBindTexture ( GL_TEXTURE_2D, texName );	

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

	glHint ( GL_POLYGON_SMOOTH_HINT, GL_NICEST );
	glHint ( GL_LINE_SMOOTH_HINT,	 GL_NICEST );
	glHint ( GL_POINT_SMOOTH_HINT,	 GL_NICEST );

    EclReset ( app->GetOptions ()->GetOptionValue ("graphics_screenwidth"),
			   app->GetOptions ()->GetOptionValue ("graphics_screenheight") );
	EclRegisterClearDrawFunction      ( clear_draw );
	EclRegisterDefaultButtonCallbacks ( button_draw, NULL, button_click, button_highlight );
	EclRegisterSuperHighlightFunction ( 3, superhighlight_draw );

	if ( app->GetOptions ()->GetOption ("graphics_buttonanimations") &&
		 app->GetOptions ()->GetOption ("graphics_buttonanimations")->value == 0 ) {

		EclDisableAnimations ();

	}

	if ( app->GetOptions ()->GetOption ("graphics_fasterbuttonanimations") &&
		 app->GetOptions ()->GetOption ("graphics_fasterbuttonanimations")->value != 0 ) {

		EclEnableFasterAnimations ();

	}

}

void display(void)
{

    if ( app->Closed () ) return;

	if ( !GciAppVisible () ) return;

	/*

	// 
	// If the display was damaged (eg by other window activity)
	// Then we need to blank and both buffers now
	//

	static bool firsttime = true;
	if (firsttime) {
		firsttime = false;
		EclDirtyRectangle ( 0, 0, app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), 
								  app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
	}

	if (GciLayerDamaged())
		EclDirtyRectangle ( 0, 0, app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), 
								  app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );

	//
	// If safe mode redraw EVERYTHING
	//

	int numFlips = 2;
	if ( //numFlips == 1 ||
		app->GetOptions ()->IsOptionEqualTo ( "graphics_safemode", 1 ) ) {
		EclDirtyRectangle ( 0, 0, app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), 
								  app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
	}

	//
	// Draw the world into both buffers
	//


	for ( int i = 0; i < numFlips; ++i ) {

	*/

		//  Draw the Eclipse buttons

		////For speed testing
		//static int counter = 0;
		//int inter1, inter2;
		//inter1 = (int) ( EclGetAccurateTime () * 100 );

		glPushMatrix ();
		glLoadIdentity ();
		glMatrixMode ( GL_PROJECTION );
		glPushMatrix ();
		glLoadIdentity ();
		glPushAttrib ( GL_ALL_ATTRIB_BITS );
        
		glOrtho ( 0.0, app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), 
					   app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ), 0.0, -1.0, 1.0 );

		glTranslatef ( 0.375f, 0.375f, 0.0f );

		// Added by François for testing new display
		EclClearRectangle ( 0, 0, app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), 
								  app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
        
		RiTutKeepInFront ();				// ReImagined: the tutorial question is never hidden by a screen opened after it

		// ReImagined: a tooltip follows its button's current text while the mouse stays on it (cycling buttons,
		// toggles and pickers change their tooltip on click; the original only refreshed it on a mouse move)
		{
			char *hover = EclGetHighlightedButton ();
			if ( hover && hover [0] && strcmp ( hover, "tooltip" ) != 0 ) {
				Button *hb = EclGetButton ( hover );
				if ( hb && hb->tooltip && hb->tooltip [0] ) tooltip_update ( hb->tooltip );
			}
		}

		EclDrawAllButtons ();
		RiTutHighlightDraw ();				// ReImagined (C6): border around the control the tutorial points at

		glPopAttrib ();
		glPopMatrix ();
		glMatrixMode ( GL_MODELVIEW );
		glPopMatrix ();

		//  Swap the buffers, do it all again to the new back-buffer
		GciSwapBuffers();
	/*
	}
	*/
	glFinish();

	////For speed testing
	//inter2 = (int) ( EclGetAccurateTime () * 100 );
	//counter++;
	////if ( counter % 5 == 0 ) {
	//	FILE *debugfile = fopen("c:/uplink_time.txt", "a");
	//	if ( debugfile ) {
	//		fprintf(debugfile, "Total Draw: %d\n", inter2 - inter1);
	//		fclose(debugfile);
	//	}
	////}

	/*

	//
	// Finished drawing to the two buffers - clear all dirty areas
	//

	EclDirtyClear ();

	*/

}


void keyboard(unsigned char key, int x, int y)
{

    if ( app->Closed () ) return;

	if ( key == 13 ) {									// ======== Return key

      	bool returned = false;

        if ( game->IsRunning () && RiDispatchReturnKey () )		// ReImagined: feature prompts (reimagined/core/hooks.h)
            returned = true;
        else if ( game->IsRunning () ) 
        {
            if ( game->GetInterface ()->GetLocalInterface ()->InScreen() != SCREEN_NONE &&
                 game->GetInterface ()->GetLocalInterface ()->GetInterfaceScreen ()->ScreenID () == SCREEN_IRC )
                returned = ((IRCInterface *) game->GetInterface ()->GetLocalInterface ()->GetInterfaceScreen ())->ReturnKeyPressed ();
            else
			    returned = game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ()->ReturnKeyPressed ();
        }
		else if ( app->GetMainMenu ()->InScreen () != MAINMENU_UNKNOWN )
			returned = app->GetMainMenu ()->GetMenuScreen ()->ReturnKeyPressed ();

	    if ( !returned ) {

		    // Pass the key press on to the box under the mouse
		    char *name = EclGetHighlightedButton ();
		    if ( EclIsButtonEditable (name) ) 
			    textbutton_keypress ( EclGetButton (name), key );

	    }

	}
    else if ( key == 27 ) {                             // ======== Esc key

		char *name = EclGetHighlightedButton ();

        if ( EclIsButtonEditable (name) ) {

            textbutton_keypress ( EclGetButton (name), key );

        }
        else {
        
            if ( game->IsRunning () )
                bool escaped = game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ()->EscapeKeyPressed ();

        }

    }
	else if ( key == 9 ) {								// ========= Tab key
		
        EclHighlightNextEditableButton ();

	}
	else if ( key == 4 && game->IsRunning () ) {		// ReImagined: Ctrl+D disconnects, like the menu bar's Disconnect button

		ZosDisconnect ();

	}
	else if ( key == 96 ) { // backtick (`)

	    char screenpath [256];
	    UplinkSnprintf ( screenpath, sizeof ( screenpath ), "%sscreenshot.bmp", app->userpath );

		GciSaveScreenshot( screenpath );

	}
    else {

		char *name = EclGetHighlightedButton ();
		if ( EclIsButtonEditable (name) ) 
			textbutton_keypress ( EclGetButton (name), key );

    }

	//GciPostRedisplay();

}

void specialkeyboard (int key, int x, int y)
{

    if ( app->Closed () ) return;

	// ReImagined (layout edit mode): the arrow keys nudge the selected window
	if ( key >= GCI_KEY_LEFT && key <= GCI_KEY_DOWN && WindowLayoutNudgeKey ( key, ( GciGetKeyModifiers () & GCI_MOD_SHIFT ) != 0 ) ) return;

	// ReImagined (A2): arrows, Home/End, Ctrl+A/C/X/V go to the text field under the mouse
	if ( key >= GCI_KEY_LEFT ) {

		char *name = EclGetHighlightedButton ();
		if ( EclIsButtonEditable (name) )
			textbutton_specialkey ( EclGetButton (name), key );
		return;

	}

	switch ( key ) {

		case GCI_KEY_F1:							// Cheat menu
			RiCheatsHotkey ();						// ReImagined: optional cheat / debug menu (off by default)

#ifdef CHEATMODES_ENABLED
            game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_CHEATS );
#else
	#ifndef DEMOGAME
		#ifndef WAREZRELEASE								// Prevent cheats from working in the warez release
//            if ( game->IsRunning () && strcmp ( game->GetWorld ()->GetPlayer ()->handle, "TooManySecrets" ) == 0 )
//                game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_CHEATS );
		#endif
	#endif
#endif  
			break;

		case GCI_KEY_F9:

			char screenpath [256];
			UplinkSnprintf ( screenpath, sizeof ( screenpath ), "%sscreenshot.bmp", app->userpath );

			GciSaveScreenshot( screenpath );

			break;


#ifndef DEMOGAME

		case GCI_KEY_F12:							// ReImagined: screenshot to <user folder>/screenshots (was Exit; close the window to quit)
			RiTakeScreenshot ();
			break;

#endif
            
	}

	//GciPostRedisplay ();

}

void idle ()
{

    if ( app->Closed () ) return;

	int timesincelastupdate = (int) ( EclGetAccurateTime () - lastidleupdate );

#ifdef WIN32
	if ( timesincelastupdate < 16 )
		Sleep( 16 - timesincelastupdate ); // Play nice with other apps. May cause issues on some systems.
#endif

	//int EclAnimationsRunning();

	////For speed testing
	//static int counter = 0;
	//int inter1, inter2, inter3, inter4;

	//inter1 = (int) ( EclGetAccurateTime () * 100 );
	EclUpdateAllAnimations ();		
	//inter2 = (int) ( EclGetAccurateTime () * 100 );
    SgUpdate ();
	//inter3 = (int) ( EclGetAccurateTime () * 100 );
	app->Update ();
	//inter4 = (int) ( EclGetAccurateTime () * 100 );

	//counter++;
	//if ( counter % 5 == 0 ) {
	//	FILE *debugfile = fopen("c:/uplink_time.txt", "a");
	//	if ( debugfile ) {
	//		fprintf(debugfile, "Total update: %d, %d, %d, %d\n", inter4 - inter1, inter2 - inter1, inter3 - inter2, inter4 - inter3);
	//		fclose(debugfile);
	//	}
	//}

	lastidleupdate = (int) EclGetAccurateTime ();

	//if (EclAnimationsRunning()) 
	//	GciPostRedisplay ();

}

void mouse ( int button, int state, int x, int y )
{

    if ( app->Closed () ) return;

	if ( button == GCI_LEFT_BUTTON && state == GCI_DOWN ) {

		char *name = EclGetButtonAtCoord ( x, y );

		RiHudOpsMouseDown ( name );						// ReImagined: a press outside the Ops menu closes it

		if ( name ) {
			Button *button = EclGetButton ( name );
			// ReImagined (A2): clicking in a text field places the caret
			if ( button && EclIsButtonEditable ( name ) ) textbutton_mousedown ( button, x, y );
			// ReImagined (A8): a click anywhere in a tool window raises it and can start a drag
			WindowDragMouseDown ( name, x, y );
			if ( button ) button->MouseDown ();			
		}
		else WindowDragMouseDown ( NULL, x, y );		// ReImagined: empty space inside a window's frame picks it up

	}
	else if ( button == GCI_LEFT_BUTTON && state == GCI_UP ) {

		EclUnClickButton ();
        ScrollBox::UnGrabScrollBar();
		textbutton_mouseup ();						// ReImagined (A2)

		// ReImagined (A8): letting go after dragging a window is not a click
		if ( WindowDragMouseUp () ) return;
		//GciPostRedisplay ();

		char *name = EclGetButtonAtCoord ( x, y );
		
		if ( name ) {			
			Button *button = EclGetButton ( name );
			if ( button ) button->MouseUp ();
		}
		else {

			// Clicked on nothing - remove the software menu
			if ( game->IsRunning () && 
				game->GetInterface ()->GetLocalInterface ()->GetHUD ()->si.IsVisibleSoftwareMenu () ) {

				game->GetInterface ()->GetLocalInterface ()->GetHUD ()->si.ToggleSoftwareMenu ();

			}

		}

	}
	else if ( button == GCI_RIGHT_BUTTON && state == GCI_UP ) {

		// Put down any programs that are linked to the cursur

		if ( game->IsRunning () ) 
			game->GetInterface ()->GetTaskManager ()->SetTargetProgram ( -1 );

	}

}

local void mousedraw ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );

	glBegin ( GL_LINES );

		glLineWidth ( 1.0 );
		glVertex2i ( button->x, button->y );
		glVertex2i ( button->x + button->width - 1, button->y + button->height - 1 );
		
		glVertex2i ( button->x, button->y );
		glVertex2i ( (int) ( button->x + button->width/1.5 ), button->y );

		glVertex2i ( button->x, button->y );
		glVertex2i ( button->x, (int) ( button->y + button->height/1.5 ) );
	glEnd ();

	glLineWidth ( 1.0 );

}

void passivemouse ( int x, int y )
{
    if ( app->Closed () ) return;

	mouseX = x;
	mouseY = y;

    bool showSWMouse = app->GetOptions ()->IsOptionEqualTo ( "graphics_softwaremouse", 1 );

	if ( showSWMouse ) {

		// Draw the mouse

		if ( !EclGetButton ( "mouse" ) ) {
			EclRegisterButton ( 0, 0, 8, 8, "", "mouse" );
			EclRegisterButtonCallbacks ( "mouse", mousedraw, NULL, NULL, NULL );
		}

		EclButtonBringToFront ( "mouse" );
		Button *mouse = EclGetButton ( "mouse" );
		UplinkAssert (mouse);
		EclDirtyRectangle ( mouse->x, mouse->y, mouse->width, mouse->height );
		EclGetButton ( "mouse" )->x = x + 1;
		EclGetButton ( "mouse" )->y = y + 1;
		EclDirtyRectangle ( mouse->x, mouse->y, mouse->width, mouse->height );

	}

	// Look for any buttons under the mouse

	char *name = EclGetButtonAtCoord ( x, y );

	if ( name ) {
		Button *button = EclGetButton ( name );
		if ( button ) button->MouseMove ();			
	}
	else {
		EclUnHighlightButton ();
		tooltip_update ( " " );
		//GciPostRedisplay ();
	}

}

void mousemove(int x, int y)
{

    if ( app->Closed () ) return;

	mouseX = x;
	mouseY = y;

	//Removed by Francois
	//return;

    // Update scroll bars

    if ( ScrollBox::IsGrabInProgress() ) ScrollBox::UpdateGrabScroll();

	textbutton_mousedrag ( x, y );					// ReImagined (A2): select text by dragging
	WindowDragMouseMove ( x, y );					// ReImagined (A8): drag a tool window


    bool showSWMouse = app->GetOptions ()->IsOptionEqualTo ( "graphics_softwaremouse", 1 );

	if ( showSWMouse ) {

		// Draw the mouse

		if ( !EclGetButton ( "mouse" ) ) {
			EclRegisterButton ( 0, 0, 8, 8, "", "mouse" );
			EclRegisterButtonCallbacks ( "mouse", mousedraw, NULL, NULL, NULL );
		}

		EclButtonBringToFront ( "mouse" );
		Button *mouse = EclGetButton ( "mouse" );
		UplinkAssert (mouse);
		EclDirtyRectangle ( mouse->x, mouse->y, mouse->width, mouse->height );
		EclGetButton ( "mouse" )->x = x + 1;
		EclGetButton ( "mouse" )->y = y + 1;
		EclDirtyRectangle ( mouse->x, mouse->y, mouse->width, mouse->height );

	}

}

int get_mouseX ()
{

	return mouseX;

}

int get_mouseY ()
{

	return mouseY;

}

void resize(int width, int height)
{

	if (height == 0) height = 1;
	
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();

	/* note we divide our width by our height to get the aspect ratio */
	gluPerspective(45.0, width / height, 1.0, 400.0);

	/* set initial position */
	glTranslatef(0.0, -5.0, -150.0);

	glMatrixMode(GL_MODELVIEW);

}

void setcallbacks ()
{
	GciDisplayFunc(display);	
	GciMouseFunc(mouse);
	GciMotionFunc(mousemove);
	GciPassiveMotionFunc(passivemouse);
	GciKeyboardFunc(keyboard);
	GciSpecialFunc(specialkeyboard);
	GciIdleFunc (idle);
	GciReshapeFunc(resize);  
}

// ReImagined: the smoke test mode "ui" feeds mouse events through the real handlers
void RiSmokeMouse ( int button, int state, int x, int y ) { mouse ( button, state, x, y ); }
void RiSmokeMouseMove ( int x, int y ) { mousemove ( x, y ); }
void RiSmokePassiveMouse ( int x, int y ) { passivemouse ( x, y ); }
void RiSmokeKey ( unsigned char key ) { keyboard ( key, 0, 0 ); }				// ReImagined: bot control
void RiSmokeSpecialKey ( int key ) { specialkeyboard ( key, 0, 0 ); }		// ReImagined: bot control
