// ReImagined: B2 Security v2 puzzle screen interface. See puzzlescreen_interface.h.

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <string>

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/taskmanager/taskmanager.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/pentest/pentest.h"
#include "reimagined/security/puzzlescreen.h"
#include "reimagined/security/puzzlescreen_interface.h"
#include "reimagined/security/securityv2_ids.h"
#include "reimagined/stats/lifestats.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

RI_REGISTER_REMOTE_SCREEN_OID ( OID_RI_SECURITYPUZZLESCREEN, SecurityPuzzleScreenInterface );

// Layout (the remote screen area used by the vanilla screens).
#define AREA_X      50
#define AREA_Y      160
#define AREA_W      380
#define AREA_H      190

#define GRANT_DELAY_MS  900

SecurityPuzzleScreenInterface::SecurityPuzzleScreenInterface ()
{
	puzzle = NULL;
	def = NULL;
	state = STATE_PLAYING;
	grantedtime = 0;
	lockouts = 0;
}

SecurityPuzzleScreenInterface::~SecurityPuzzleScreenInterface ()
{
	delete puzzle;
	puzzle = NULL;
}

SecurityPuzzleScreenInterface *SecurityPuzzleScreenInterface::Current ()
{
	if ( !game || !game->GetInterface () ) return NULL;
	RemoteInterfaceScreen *ris = game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ();
	if ( !ris || ris->ScreenID () != SCREEN_RI_SECURITYPUZZLE ) return NULL;
	return (SecurityPuzzleScreenInterface *) ris;
}

SecurityPuzzleScreen *SecurityPuzzleScreenInterface::GetComputerScreen ()
{
	UplinkAssert ( cs );
	return (SecurityPuzzleScreen *) cs;
}

// ---- RiPuzzleHost --------------------------------------------------------------

bool SecurityPuzzleScreenInterface::OfferToTool ( const char *buttonname )
{
	TaskManager *tm = game->GetInterface ()->GetTaskManager ();
	if ( !tm->GetTargetProgram () ) return false;
	tm->SetProgramTarget ( GetComputerScreen (), (char *) buttonname, -1 );
	return true;
}

void SecurityPuzzleScreenInterface::Lockout ()
{
	++lockouts;
	RiStatAdd ( "b2.lockouts", 1 );
	if ( def ) RiSecurityV2TracePenalty ( GetComputerScreen ()->GetComputer (), def->lockoutseconds );
	SgPlaySound ( RsArchiveFileOpen ( "sounds/failure.wav" ), "sounds/failure.wav", false );
	EclDirtyButton ( "ri_b2_status" );
}

void SecurityPuzzleScreenInterface::CheckSolved ()
{
	EclDirtyButton ( "ri_b2_status" );
	if ( state != STATE_PLAYING || !puzzle || !puzzle->Solved () ) return;
	state = STATE_GRANTED;
	grantedtime = (int) EclGetAccurateTime ();
	SgPlaySound ( RsArchiveFileOpen ( "sounds/success.wav" ), "sounds/success.wav", false );
	RiStatAdd ( "b2.systems_bypassed", 1 );
}

void SecurityPuzzleScreenInterface::Grant ()
{
	SecurityPuzzleScreen *ps = GetComputerScreen ();
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();

	if ( ps->mode == RI_SECV2_MODE_HIGHSECURITY ) {
		int level = def ? def->grantlevel : 1;
		ri->SetSecurity ( (char *) ( level == 1 ? "Admin" : "Valid" ), level );
	}

	RiPentestOnLockPassed ( ps );		// PENTEST: an audit finding (no-op outside an audit)

	if ( ps->nextpage != -1 )
		ri->RunScreen ( ps->nextpage, ps->GetComputer () );		// WARNING: deletes this
}

// ---- callbacks -----------------------------------------------------------------

void SecurityPuzzleScreenInterface::HelpDraw ( Button *button, bool highlighted, bool clicked )
{
	clear_draw ( button->x, button->y, button->width, button->height );
	RiPalColour ( RI_PAL_DIM, 1.0f, 0.6f, 0.6f, 0.75f );
	text_draw ( button->x, button->y + 10, button->caption, button->width );		// 15px lines: 3 fit
}

void SecurityPuzzleScreenInterface::StatusDraw ( Button *button, bool highlighted, bool clicked )
{
	SecurityPuzzleScreenInterface *thisint = Current ();
	if ( !thisint ) return;

	clear_draw ( button->x, button->y, button->width, button->height );

	char line [256];
	line [0] = '\0';
	if ( thisint->state == STATE_GRANTED || thisint->state == STATE_DONE ) {
		glColor4f ( 0.3f, 1.0f, 0.3f, 1.0f );
		snprintf ( line, sizeof ( line ), "%s", UT ( "security.screen.granted", "ACCESS GRANTED" ) );
	}
	else if ( thisint->state == STATE_OFFLINE ) {
		glColor4f ( 1.0f, 0.6f, 0.2f, 1.0f );
		snprintf ( line, sizeof ( line ), "%s", UT ( "security.screen.offline", "SECURITY SYSTEM OFFLINE - NOT RESPONDING" ) );
	}
	else if ( thisint->puzzle ) {
		RiPalColour ( RI_PAL_LIGHT, 1.0f, 0.75f, 0.75f, 1.0f );
		thisint->puzzle->StatusLine ( line, sizeof ( line ) );
		if ( thisint->lockouts > 0 ) {
			char extra [96];
			char count [16];
			snprintf ( count, sizeof ( count ), "%d", thisint->lockouts );
			UtFormat ( extra, sizeof ( extra ), UT ( "security.screen.lockouts", "   LOCKOUTS {1}" ), count );
			size_t len = strlen ( line );
			snprintf ( line + len, sizeof ( line ) - len, "%s", extra );
		}
	}

	GciDrawText ( button->x + 2, button->y + 11, line, HELVETICA_10 );

	RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
	glBegin ( GL_LINES );
		glVertex2i ( button->x, button->y );
		glVertex2i ( button->x + button->width, button->y );
	glEnd ();
}

void SecurityPuzzleScreenInterface::CancelClick ( Button *button )
{
	SecurityPuzzleScreenInterface *thisint = Current ();
	if ( !thisint ) return;
	SecurityPuzzleScreen *ps = thisint->GetComputerScreen ();
	if ( ps->returnpage == -1 ) return;

	// Leave without access: make sure the high-security screen doesn't count
	// an earlier login as this system's result.
	game->GetInterface ()->GetRemoteInterface ()->SetSecurity ( (char *) "None", 10 );
	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( ps->returnpage, ps->GetComputer () );
}

void SecurityPuzzleScreenInterface::ProceedClick ( Button *button )
{
	SecurityPuzzleScreenInterface *thisint = Current ();
	if ( thisint && thisint->state == STATE_OFFLINE ) thisint->Grant ();
}

void SecurityPuzzleScreenInterface::BypassClick ( Button *button )
{
	SecurityPuzzleScreenInterface *thisint = Current ();
	if ( thisint ) thisint->Grant ();
}

// ---- screen --------------------------------------------------------------------

bool SecurityPuzzleScreenInterface::ReturnKeyPressed ()
{
	return false;
}

void SecurityPuzzleScreenInterface::Create ( ComputerScreen *newcs )
{
	UplinkAssert ( newcs );
	cs = newcs;

	if ( IsVisible () ) return;

	SecurityPuzzleScreen *ps = GetComputerScreen ();
	def = RiSecurityV2Def ( ps );
	if ( def ) puzzle = RiCreatePuzzle ( def->kind.c_str () );
	state = puzzle ? STATE_PLAYING : STATE_OFFLINE;

	EclRegisterButton ( 80, 60, 350, 25, ps->maintitle, "", "ri_b2_maintitle" );
	EclRegisterButtonCallbacks ( "ri_b2_maintitle", DrawMainTitle, NULL, NULL, NULL );
	EclRegisterButton ( 80, 80, 350, 20, ps->subtitle, "", "ri_b2_subtitle" );
	EclRegisterButtonCallbacks ( "ri_b2_subtitle", DrawSubTitle, NULL, NULL, NULL );

	// Instructions: the data's help lines, translatable per system.
	std::string help;
	if ( def ) {
		for ( size_t i = 0; i < def->help.size (); ++i ) {
			if ( i ) help += "\n";
			help += def->help[i];
		}
		char key [128];
		snprintf ( key, sizeof ( key ), "security.%s.help", def->id.c_str () );
		help = UT ( key, help.c_str () );
	}
	EclRegisterButton ( AREA_X, 100, AREA_W, 52, (char *) help.c_str (), "", "ri_b2_help" );
	EclRegisterButtonCallbacks ( "ri_b2_help", HelpDraw, NULL, NULL, NULL );

	if ( puzzle ) {
		RiRng rng ( (unsigned int) NumberGenerator::RandomNumber ( 0x7FFFFFFF ) ^ (unsigned int) EclGetAccurateTime () );
		puzzle->Generate ( *def, ps->difficulty, rng );
		puzzle->CreateWidgets ( this, AREA_X, AREA_Y, AREA_W, AREA_H );
		if ( RiPentestLockOpen ( ps ) ) {
			// PENTEST: a withheld audit finding keeps this lock open for the player.
			state = STATE_GRANTED;
			grantedtime = (int) EclGetAccurateTime ();
		}
		else if ( def->traceonopen ) RiSecurityV2TraceIfMonitored ( ps->GetComputer () );
	}
	else {
		EclRegisterButton ( 350, AREA_Y + AREA_H - 20, 80, 15, UT ( "security.screen.proceed", "Proceed" ),
		                    UT ( "security.screen.proceed_tip", "The security system is not responding" ), "ri_b2_proceed" );
		button_assignbitmaps ( "ri_b2_proceed", "proceed.tif", "proceed_h.tif", "proceed_c.tif" );
		EclRegisterButtonCallback ( "ri_b2_proceed", ProceedClick );
	}

	EclRegisterButton ( AREA_X, AREA_Y + AREA_H + 8, AREA_W, 16, "", "", "ri_b2_status" );
	EclRegisterButtonCallbacks ( "ri_b2_status", StatusDraw, NULL, NULL, NULL );

	if ( ps->returnpage != -1 ) {
		EclRegisterButton ( 350, AREA_Y + AREA_H + 30, 80, 15, UT ( "security.screen.cancel", "Cancel" ),
		                    UT ( "security.screen.cancel_tip", "Return without bypassing this system" ), "ri_b2_cancel" );
		EclRegisterButtonCallbacks ( "ri_b2_cancel", textbutton_draw, CancelClick, button_click, button_highlight );
	}

#ifdef CHEATMODES_ENABLED
	EclRegisterButton ( 3, 20, 30, 15, "#", UT("reimagined.security.puzzlescreen.click_here_to_bypass_this_tip", "Click here to bypass this screen (DEBUG MODE ONLY)"), "ri_b2_bypass" );		// ReImagined (D1-bulk)
	EclRegisterButtonCallbacks ( "ri_b2_bypass", textbutton_draw, BypassClick, button_click, button_highlight );
#endif
}

void SecurityPuzzleScreenInterface::Remove ()
{
	if ( !IsVisible () ) return;

	if ( puzzle ) puzzle->RemoveWidgets ();

	EclRemoveButton ( "ri_b2_maintitle" );
	EclRemoveButton ( "ri_b2_subtitle" );
	EclRemoveButton ( "ri_b2_help" );
	EclRemoveButton ( "ri_b2_status" );
	EclRemoveButton ( "ri_b2_cancel" );
	EclRemoveButton ( "ri_b2_proceed" );
	EclRemoveButton ( "ri_b2_bypass" );
}

void SecurityPuzzleScreenInterface::Update ()
{
	if ( puzzle && state == STATE_PLAYING ) puzzle->Update ();

	if ( state == STATE_GRANTED && EclGetAccurateTime () > grantedtime + GRANT_DELAY_MS ) {
		state = STATE_DONE;
		Grant ();
		return;		// this object is gone
	}
}

bool SecurityPuzzleScreenInterface::IsVisible ()
{
	return EclGetButton ( "ri_b2_maintitle" ) != NULL;
}

int SecurityPuzzleScreenInterface::ScreenID ()
{
	return SCREEN_RI_SECURITYPUZZLE;
}
