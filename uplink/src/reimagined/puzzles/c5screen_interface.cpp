// ReImagined: C5 puzzle hack remote interface screen. See c5screen_interface.h.

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <map>
#include <string>

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/puzzles/c5game.h"
#include "reimagined/puzzles/c5ids.h"
#include "reimagined/puzzles/c5logic.h"
#include "reimagined/puzzles/c5screen.h"
#include "reimagined/puzzles/c5screen_interface.h"
#include "reimagined/security/securityv2.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

RI_REGISTER_REMOTE_SCREEN_OID ( OID_RI_C5_PUZZLESCREEN, PuzzleHackScreenInterface );

// Layout: the remote screen area the vanilla screens use (file server, console).
#define AREA_X          15
#define AREA_Y          148
#define AREA_W          420
#define AREA_H          240
#define STATUS_Y        ( AREA_Y + AREA_H + 4 )
#define BUTTONS_Y       ( STATUS_Y + 22 )

#define GRANT_DELAY_MS  900
#define FLASH_MS        4000
#define FORCE_MS        60000       // the "brute force" fallback takes a minute under trace


// ---- Kind registry ----------------------------------------------------------------

static std::map<std::string, RiC5KindFactory> &Kinds ()
{
	static std::map<std::string, RiC5KindFactory> kinds;
	return kinds;
}

bool RiRegisterC5Kind ( const char *kind, RiC5KindFactory factory )
{
	if ( !kind || !*kind || !factory ) return false;
	if ( Kinds ().count ( kind ) ) {
		printf ( "ReImagined registry warning: C5 puzzle kind '%s' registered twice\n", kind );
		return false;
	}
	Kinds () [kind] = factory;
	return true;
}

RiC5Kind *RiCreateC5Kind ( const char *kind )
{
	if ( !kind || !Kinds ().count ( kind ) ) return NULL;
	return Kinds () [kind] ();
}


// ---- Shared drawing -----------------------------------------------------------------

namespace RiC5Ui
{

void Box ( int x, int y, int w, int h, float r, float g, float b, float a )
{
	glColor4f ( r, g, b, a );
	glBegin ( GL_QUADS );
		glVertex2i ( x, y );
		glVertex2i ( x + w, y );
		glVertex2i ( x + w, y + h );
		glVertex2i ( x, y + h );
	glEnd ();
}

void Frame ( int x, int y, int w, int h, float r, float g, float b )
{
	glColor4f ( r, g, b, 1.0f );
	glBegin ( GL_LINE_LOOP );
		glVertex2i ( x, y );
		glVertex2i ( x + w, y );
		glVertex2i ( x + w, y + h );
		glVertex2i ( x, y + h );
	glEnd ();
}

void Panel ( Button *button, bool highlighted, bool clicked )
{
	clear_draw ( button->x, button->y, button->width, button->height );
	Box ( button->x, button->y, button->width, button->height, 0.02f, 0.03f, 0.10f, 1.0f );
	Frame ( button->x, button->y, button->width, button->height, 0.2f, 0.2f, 0.5f );
}

void TextLine ( int x, int y, const char *text, float r, float g, float b )
{
	glColor4f ( r, g, b, 1.0f );
	GciDrawText ( x, y, (char *) text, HELVETICA_10 );
}

void TextWrap ( int x, int y, int width, const char *text, float r, float g, float b )
{
	glColor4f ( r, g, b, 1.0f );
	text_draw ( x, y, text, width );
}

static void CommandDraw ( Button *button, bool highlighted, bool clicked )
{
	clear_draw ( button->x, button->y, button->width, button->height );
	if ( clicked )          Box ( button->x, button->y, button->width, button->height, 0.25f, 0.35f, 0.75f, 1.0f );
	else if ( highlighted ) Box ( button->x, button->y, button->width, button->height, 0.12f, 0.18f, 0.45f, 1.0f );
	else                    Box ( button->x, button->y, button->width, button->height, 0.05f, 0.07f, 0.22f, 1.0f );
	Frame ( button->x, button->y, button->width, button->height, 0.3f, 0.35f, 0.75f );
	int tw = GciTextWidth ( button->caption, HELVETICA_10 );
	int tx = button->x + ( button->width - tw ) / 2;
	if ( tx < button->x + 2 ) tx = button->x + 2;
	TextLine ( tx, button->y + 11, button->caption, 1.0f, 1.0f, 1.0f );
}

static void EditDraw ( Button *button, bool highlighted, bool clicked )
{
	clear_draw ( button->x, button->y, button->width, button->height );
	Box ( button->x, button->y, button->width, button->height, 0.0f, 0.0f, 0.05f, 1.0f );
	if ( highlighted ) Frame ( button->x, button->y, button->width, button->height, 0.7f, 0.8f, 1.0f );
	else               Frame ( button->x, button->y, button->width, button->height, 0.25f, 0.3f, 0.6f );
	std::string text = button->caption ? button->caption : "";
	if ( highlighted && ( ( (int) EclGetAccurateTime () / 500 ) % 2 ) == 0 ) text += "_";
	TextLine ( button->x + 3, button->y + 11, text.c_str (), 0.8f, 1.0f, 0.8f );
}

void Command ( const char *name, int x, int y, int w, const char *caption, const char *tip, void (*click) ( Button * ) )
{
	EclRegisterButton ( x, y, w, 15, (char *) caption, (char *) tip, (char *) name );
	EclRegisterButtonCallbacks ( (char *) name, CommandDraw, click, button_click, button_highlight );
}

void EditBox ( const char *name, int x, int y, int w, const char *tip )
{
	EclRegisterButton ( x, y, w, 15, (char *) "", (char *) tip, (char *) name );
	EclRegisterButtonCallbacks ( (char *) name, EditDraw, NULL, button_click, button_highlight );
	EclMakeButtonEditable ( (char *) name );
}

const char *Caption ( const char *name )
{
	Button *b = EclGetButton ( (char *) name );
	return b && b->caption ? b->caption : "";
}

void SetCaption ( const char *name, const char *text )
{
	if ( EclGetButton ( (char *) name ) ) EclGetButton ( (char *) name )->SetCaption ( (char *) text );
}

}


// ---- The screen -----------------------------------------------------------------------

PuzzleHackScreenInterface::PuzzleHackScreenInterface ()
{
	kind = NULL;
	def = NULL;
	state = STATE_PLAYING;
	grantedtime = 0;
	forcestart = 0;
	flashgood = false;
	flashtime = 0;
}

PuzzleHackScreenInterface::~PuzzleHackScreenInterface ()
{
	delete kind;
	kind = NULL;
}

PuzzleHackScreenInterface *PuzzleHackScreenInterface::Current ()
{
	if ( !game || !game->IsRunning () || !game->GetInterface () ) return NULL;
	RemoteInterfaceScreen *ris = game->GetInterface ()->GetRemoteInterface ()->GetInterfaceScreen ();
	if ( !ris || ris->ScreenID () != SCREEN_RI_C5_PUZZLE ) return NULL;
	return (PuzzleHackScreenInterface *) ris;
}

PuzzleHackScreen *PuzzleHackScreenInterface::GetComputerScreen ()
{
	UplinkAssert ( cs );
	return (PuzzleHackScreen *) cs;
}

Computer *PuzzleHackScreenInterface::GetComputer ()
{
	return GetComputerScreen ()->GetComputer ();
}

int PuzzleHackScreenInterface::Node ()
{
	return GetComputerScreen ()->node;
}

// ---- RiC5Host ---------------------------------------------------------------------------

void PuzzleHackScreenInterface::Flash ( const char *message, bool good )
{
	flash = message ? message : "";
	flashgood = good;
	flashtime = (int) EclGetAccurateTime ();
	EclDirtyButton ( (char *) "ri_c5_status" );
}

void PuzzleHackScreenInterface::Changed ()
{
	if ( kind && def ) RiC5SetProgress ( def->id.c_str (), kind->SaveProgress () );
	EclDirtyButton ( (char *) "ri_c5_status" );
}

void PuzzleHackScreenInterface::Failure ( const char *message )
{
	if ( !def ) return;
	RiC5RecordFailure ( def->id.c_str (), GetComputer () );
	SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/failure.wav" ), (char *) "sounds/failure.wav", false );
	Flash ( message ? message : UT ( "reimagined.c5.failed", "Attempt failed: the system logged it" ), false );
	Changed ();
	ShowFallbackButton ();
}

void PuzzleHackScreenInterface::TraceStep ( int seconds, const char *message )
{
	RiSecurityV2TracePenalty ( GetComputer (), seconds );
	SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/failure.wav" ), (char *) "sounds/failure.wav", false );
	if ( message ) Flash ( message, false );
}

void PuzzleHackScreenInterface::CheckSolved ()
{
	EclDirtyButton ( (char *) "ri_c5_status" );
	if ( state != STATE_PLAYING || !kind || !kind->Solved () || !def ) return;
	Changed ();
	RiC5RecordSolved ( def->id.c_str (), kind->Answer ().c_str (), kind->AnswerCorrect (), kind->Perfect () );
	state = STATE_GRANTED;
	grantedtime = (int) EclGetAccurateTime ();
	SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/success.wav" ), (char *) "sounds/success.wav", false );
	EclRemoveButton ( (char *) "ri_c5_force" );
}

void PuzzleHackScreenInterface::ShowFallbackButton ()
{
	if ( !def || def->fallback != "bruteforce" || !RiC5FallbackOffered ( def->id.c_str () ) ) return;
	if ( state != STATE_PLAYING || EclGetButton ( (char *) "ri_c5_force" ) ) return;
	RiC5Ui::Command ( "ri_c5_force", AREA_X, BUTTONS_Y, 150,
	                  UT ( "reimagined.c5.force", "Brute force (slow)" ),
	                  UT ( "reimagined.c5.force_tip", "Hammer the system for a minute under a trace instead of solving it" ), ForceClick );
}

// ---- callbacks ----------------------------------------------------------------------------

void PuzzleHackScreenInterface::HelpDraw ( Button *button, bool highlighted, bool clicked )
{
	clear_draw ( button->x, button->y, button->width, button->height );
	RiC5Ui::TextWrap ( button->x, button->y + 10, button->width, button->caption, 0.6f, 0.6f, 0.75f );
}

void PuzzleHackScreenInterface::StatusDraw ( Button *button, bool highlighted, bool clicked )
{
	PuzzleHackScreenInterface *thisint = Current ();
	if ( !thisint ) return;
	clear_draw ( button->x, button->y, button->width, button->height );

	char line [300];
	line [0] = '\0';
	float r = 0.75f, g = 0.75f, b = 1.0f;
	int now = (int) EclGetAccurateTime ();

	if ( thisint->state == STATE_GRANTED || thisint->state == STATE_DONE ) {
		r = 0.3f; g = 1.0f; b = 0.3f;
		snprintf ( line, sizeof ( line ), "%s", UT ( "reimagined.c5.complete", "SYSTEM BREACHED - ACCESS GRANTED" ) );
	}
	else if ( thisint->state == STATE_BROKEN ) {
		r = 1.0f; g = 0.6f; b = 0.2f;
		snprintf ( line, sizeof ( line ), "%s", UT ( "reimagined.c5.broken", "SYSTEM NOT RESPONDING" ) );
	}
	else if ( thisint->state == STATE_FORCING ) {
		r = 1.0f; g = 0.6f; b = 0.2f;
		int left = ( FORCE_MS - ( now - thisint->forcestart ) ) / 1000;
		UtFormat ( line, sizeof ( line ), UT ( "reimagined.c5.forcing", "BRUTE FORCE IN PROGRESS - {1} s LEFT" ), UtArg ( left < 0 ? 0 : left ) );
	}
	else if ( !thisint->flash.empty () && now < thisint->flashtime + FLASH_MS ) {
		if ( thisint->flashgood ) { r = 0.3f; g = 1.0f; b = 0.3f; } else { r = 1.0f; g = 0.6f; b = 0.2f; }
		snprintf ( line, sizeof ( line ), "%s", thisint->flash.c_str () );
	}
	else if ( thisint->kind ) {
		thisint->kind->StatusLine ( line, sizeof ( line ) );
		int fails = thisint->def ? RiC5Failures ( thisint->def->id.c_str () ) : 0;
		if ( fails > 0 ) {
			char extra [64];
			UtFormat ( extra, sizeof ( extra ), UT ( "reimagined.c5.failures", "   FAILED ATTEMPTS {1}" ), UtArg ( fails ) );
			size_t len = strlen ( line );
			snprintf ( line + len, sizeof ( line ) - len, "%s", extra );
		}
	}

	RiC5Ui::TextLine ( button->x + 2, button->y + 11, line, r, g, b );
	RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
	glBegin ( GL_LINES );
		glVertex2i ( button->x, button->y );
		glVertex2i ( button->x + button->width, button->y );
	glEnd ();
}

void PuzzleHackScreenInterface::ForceClick ( Button *button )
{
	PuzzleHackScreenInterface *thisint = Current ();
	if ( !thisint || thisint->state != STATE_PLAYING ) return;
	thisint->state = STATE_FORCING;
	thisint->forcestart = (int) EclGetAccurateTime ();
	RiSecurityV2TraceIfMonitored ( thisint->GetComputer () );
	EclRemoveButton ( (char *) "ri_c5_force" );
	EclDirtyButton ( (char *) "ri_c5_status" );
}

void PuzzleHackScreenInterface::ContinueClick ( Button *button )
{
	PuzzleHackScreenInterface *thisint = Current ();
	if ( thisint ) thisint->Finish ();
}

void PuzzleHackScreenInterface::BypassClick ( Button *button )
{
	PuzzleHackScreenInterface *thisint = Current ();
	if ( !thisint || !thisint->IsPlaying () ) return;
	thisint->kind->AutoSolve ();
	thisint->CheckSolved ();
}

// ---- screen ----------------------------------------------------------------------------------

void PuzzleHackScreenInterface::Finish ()
{
	PuzzleHackScreen *ps = GetComputerScreen ();
	Computer *comp = ps->GetComputer ();
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
	state = STATE_DONE;

	if ( ps->gateindex >= 0 ) {
		int gate = ps->gateindex;
		RiC5UngateSolved ( comp );
		ri->RunScreen ( gate, comp );               // WARNING: deletes this
		return;
	}
	if ( ps->nextpage >= 0 ) {
		ri->RunScreen ( ps->nextpage, comp );       // WARNING: deletes this
		return;
	}
	if ( !EclGetButton ( (char *) "ri_c5_continue" ) ) EclDirtyButton ( (char *) "ri_c5_status" );
}

bool PuzzleHackScreenInterface::ReturnKeyPressed ()
{
	return kind && state == STATE_PLAYING ? kind->ReturnKey () : false;
}

void PuzzleHackScreenInterface::Create ( ComputerScreen *newcs )
{
	UplinkAssert ( newcs );
	cs = newcs;
	if ( IsVisible () ) return;

	PuzzleHackScreen *ps = GetComputerScreen ();
	def = RiC5Def ( ps->puzzleid );
	bool solved = RiC5IsSolved ( ps->puzzleid );
	std::string error;
	if ( def ) {
		kind = RiCreateC5Kind ( def->kind.c_str () );
		if ( kind ) {
			RiC5VarsGuard vars ( def->id.c_str () );
			if ( !kind->Init ( *def, RiC5Seed ( def->id.c_str () ), ps->node, RiC5Progress ( def->id.c_str () ), error ) ) {
				printf ( "C5: puzzle \"%s\" failed to build: %s\n", def->id.c_str (), error.c_str () );
				delete kind;
				kind = NULL;
			}
		}
	}
	state = solved ? STATE_DONE : kind ? STATE_PLAYING : STATE_BROKEN;

	EclRegisterButton ( 80, 60, 350, 25, ps->maintitle, (char *) "", (char *) "ri_c5_maintitle" );
	EclRegisterButtonCallbacks ( (char *) "ri_c5_maintitle", DrawMainTitle, NULL, NULL, NULL );
	EclRegisterButton ( 80, 80, 350, 20, ps->subtitle, (char *) "", (char *) "ri_c5_subtitle" );
	EclRegisterButtonCallbacks ( (char *) "ri_c5_subtitle", DrawSubTitle, NULL, NULL, NULL );

	std::string help;
	if ( def ) {
		for ( size_t i = 0; i < def->help.size (); ++i ) {
			if ( i ) help += " ";
			help += def->help[i];
		}
		char key [128];
		snprintf ( key, sizeof ( key ), "puzzles.%s.help", def->id.c_str () );
		help = UT ( key, help.c_str () );
	}
	EclRegisterButton ( AREA_X, 100, AREA_W, 46, (char *) help.c_str (), (char *) "", (char *) "ri_c5_help" );
	EclRegisterButtonCallbacks ( (char *) "ri_c5_help", HelpDraw, NULL, NULL, NULL );

	if ( kind && state == STATE_PLAYING ) {
		kind->CreateWidgets ( this, AREA_X, AREA_Y, AREA_W, AREA_H );
		ShowFallbackButton ();
	}
	if ( state != STATE_PLAYING ) {
		const char *caption = state == STATE_BROKEN ? UT ( "reimagined.c5.proceed", "Proceed" ) : UT ( "reimagined.c5.continue", "Continue" );
		RiC5Ui::Command ( "ri_c5_continue", AREA_X + AREA_W - 80, BUTTONS_Y, 80, caption,
		                  UT ( "reimagined.c5.continue_tip", "Go on to the system behind this one" ), ContinueClick );
	}

	EclRegisterButton ( AREA_X, STATUS_Y, AREA_W, 16, (char *) "", (char *) "", (char *) "ri_c5_status" );
	EclRegisterButtonCallbacks ( (char *) "ri_c5_status", StatusDraw, NULL, NULL, NULL );

#ifdef CHEATMODES_ENABLED
	EclRegisterButton ( 3, 20, 30, 15, (char *) "#", (char *) "Click here to bypass this screen (DEBUG MODE ONLY)", (char *) "ri_c5_bypass" );
	EclRegisterButtonCallbacks ( (char *) "ri_c5_bypass", textbutton_draw, BypassClick, button_click, button_highlight );
#endif
}

void PuzzleHackScreenInterface::Remove ()
{
	if ( !IsVisible () ) return;

	if ( kind && def && state == STATE_PLAYING ) RiC5SetProgress ( def->id.c_str (), kind->SaveProgress () );
	if ( kind ) kind->RemoveWidgets ();

	EclRemoveButton ( (char *) "ri_c5_maintitle" );
	EclRemoveButton ( (char *) "ri_c5_subtitle" );
	EclRemoveButton ( (char *) "ri_c5_help" );
	EclRemoveButton ( (char *) "ri_c5_status" );
	EclRemoveButton ( (char *) "ri_c5_force" );
	EclRemoveButton ( (char *) "ri_c5_continue" );
	EclRemoveButton ( (char *) "ri_c5_bypass" );
}

void PuzzleHackScreenInterface::Update ()
{
	int now = (int) EclGetAccurateTime ();
	if ( kind && state == STATE_PLAYING ) kind->Update ();

	if ( state == STATE_FORCING ) {
		if ( ( now / 1000 ) != ( ( now - 40 ) / 1000 ) ) EclDirtyButton ( (char *) "ri_c5_status" );
		if ( now > forcestart + FORCE_MS && def ) {
			RiC5RecordSolved ( def->id.c_str (), "", false, false );
			state = STATE_GRANTED;
			grantedtime = now;
			SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/success.wav" ), (char *) "sounds/success.wav", false );
		}
	}

	if ( !flash.empty () && now > flashtime + FLASH_MS ) {
		flash.clear ();
		EclDirtyButton ( (char *) "ri_c5_status" );
	}

	if ( state == STATE_GRANTED && now > grantedtime + GRANT_DELAY_MS ) {
		PuzzleHackScreen *ps = GetComputerScreen ();
		if ( ps->gateindex >= 0 || ps->nextpage >= 0 ) {
			Finish ();
			return;		// this object is gone
		}
		state = STATE_DONE;
		EclDirtyButton ( (char *) "ri_c5_status" );
	}
}

bool PuzzleHackScreenInterface::IsVisible ()
{
	return EclGetButton ( (char *) "ri_c5_maintitle" ) != NULL;
}

int PuzzleHackScreenInterface::ScreenID ()
{
	return SCREEN_RI_C5_PUZZLE;
}
