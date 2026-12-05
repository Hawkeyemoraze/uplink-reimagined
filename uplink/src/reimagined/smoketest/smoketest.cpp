// ReImagined: F0-4 smoke-test harness. See smoketest.h for usage.

#include "stdafx.h"

#include <GL/gl.h>

#include <stdarg.h>
#include <time.h>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/scriptlibrary.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "mainmenu/mainmenu.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/smoketest/smoketest.h"

// ---------------------------------------------------------------------------

namespace {

enum Mode { MODE_NONE, MODE_MENU, MODE_SAVELOAD };

Mode  s_mode       = MODE_NONE;
char  s_outdir [512] = ".";
int   s_timeoutSec = 120;
bool  s_finished   = false;

const char *AGENT_NAME     = "SmokeTestAgent";
const char *AGENT_PASSWORD = "smoke";

void Log ( const char *fmt, ... )
{
	// Note: Init_App redirects stdout and stderr into <userpath>/debug.log,
	// so these lines end up there (the CI scripts print them from it).
	char line [1024];
	va_list args;
	va_start ( args, fmt );
	vsnprintf ( line, sizeof ( line ), fmt, args );
	va_end ( args );
	printf ( "[smoketest] %s\n", line );
	fflush ( stdout );
	fflush ( stderr );
}

void OutPath ( char *buf, size_t size, const char *name )
{
	snprintf ( buf, size, "%s/%s", s_outdir, name );
}

void Finish ( int code )
{
	if ( s_finished ) return;
	s_finished = true;

	Log ( "RESULT %s (exit code %d)", code == 0 ? "PASS" : "FAIL", code );

	// Exercise the normal shutdown (options save, archive/sound/font cleanup)
	// before leaving, then exit with our own code so CI sees failures.
	if ( app && !app->Closed () ) app->Close ();
	GciRestoreScreenSize ();
	fflush ( stdout );
	fflush ( stderr );
	exit ( code );
}

#define CHECK( cond, ... )                                   \
	do {                                                     \
		if ( !(cond) ) {                                     \
			Log ( "CHECK FAILED: %s", #cond );               \
			Log ( __VA_ARGS__ );                             \
			Finish ( 1 );                                    \
			return;                                          \
		}                                                    \
	} while ( 0 )

// Reads the front buffer (the last presented frame), checks it is not blank,
// and writes it as a BMP. Returns false if the frame looks empty.
bool CaptureScreen ( const char *name )
{
	int w = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int h = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	if ( w <= 0 || h <= 0 ) { Log ( "bad screen size %dx%d", w, h ); return false; }

	// Draw a fresh frame into the back buffer exactly as display() in
	// app/opengl.cpp does (it redraws everything every frame), then read it
	// back before any swap. Reading the front buffer after a swap is not
	// reliable on every driver (it is blank under Xvfb/llvmpipe).
	glPushMatrix ();
	glLoadIdentity ();
	glMatrixMode ( GL_PROJECTION );
	glPushMatrix ();
	glLoadIdentity ();
	glPushAttrib ( GL_ALL_ATTRIB_BITS );
	glOrtho ( 0.0, w, h, 0.0, -1.0, 1.0 );
	glTranslatef ( 0.375f, 0.375f, 0.0f );
	EclClearRectangle ( 0, 0, w, h );
	EclDrawAllButtons ();
	glPopAttrib ();
	glPopMatrix ();
	glMatrixMode ( GL_MODELVIEW );
	glPopMatrix ();
	glFinish ();

	glReadBuffer ( GL_BACK );
	glPixelStorei ( GL_PACK_ALIGNMENT, 1 );

	std::vector<unsigned char> pixels ( (size_t) w * h * 3 );
	glReadPixels ( 0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, &pixels[0] );

	long lit = 0;
	unsigned seen [64] = { 0 };       // coarse colour histogram (2 bits per channel)
	for ( size_t i = 0; i < pixels.size (); i += 3 ) {
		unsigned char r = pixels[i], g = pixels[i+1], b = pixels[i+2];
		if ( r > 16 || g > 16 || b > 16 ) ++lit;
		seen [ ((r >> 6) << 4) | ((g >> 6) << 2) | (b >> 6) ] = 1;
	}
	int colours = 0;
	for ( int i = 0; i < 64; ++i ) colours += seen[i];

	char path [600];
	OutPath ( path, sizeof ( path ), name );
	GciSaveScreenshot ( path );       // reads the same back buffer

	Log ( "screenshot %s: %dx%d, %ld lit pixels (%.2f%%), %d colour buckets",
	      path, w, h, lit, 100.0 * lit / ( (double) w * h ), colours );

	return lit >= 2000 && colours >= 3;
}

// Facts that must survive a save/load round trip.
struct WorldFacts {
	char handle [64];
	char date [64];
	int  balance, rating;
	int  computers, people, companies, locations;
	int  missions, messages, links;
};

void GatherFacts ( WorldFacts &f )
{
	World  *world  = game->GetWorld ();
	Player *player = world->GetPlayer ();
	snprintf ( f.handle, sizeof ( f.handle ), "%s", player->handle );
	snprintf ( f.date,   sizeof ( f.date ),   "%s", world->date.GetLongString () );
	f.balance   = player->GetBalance ();
	f.rating    = player->rating.uplinkrating;
	f.computers = world->computers.Size ();
	f.people    = world->people.Size ();
	f.companies = world->companies.Size ();
	f.locations = world->locations.Size ();
	f.missions  = player->missions.Size ();
	f.messages  = player->messages.Size ();
	f.links     = player->links.Size ();
}

void LogFacts ( const char *label, const WorldFacts &f )
{
	Log ( "%s: handle=%s date='%s' balance=%d rating=%d computers=%d people=%d "
	      "companies=%d locations=%d missions=%d messages=%d links=%d",
	      label, f.handle, f.date, f.balance, f.rating, f.computers, f.people,
	      f.companies, f.locations, f.missions, f.messages, f.links );
}

bool WritePlainSave ( const char *path )
{
	FILE *file = fopen ( path, "wb" );
	if ( !file ) return false;
	game->Save ( file );
	fclose ( file );
	return true;
}

bool ReadWholeFile ( const char *path, std::vector<unsigned char> &out )
{
	FILE *file = fopen ( path, "rb" );
	if ( !file ) return false;
	unsigned char buf [65536];
	size_t n;
	out.clear ();
	while ( ( n = fread ( buf, 1, sizeof ( buf ), file ) ) > 0 ) out.insert ( out.end (), buf, buf + n );
	fclose ( file );
	return true;
}

void SetButtonCaption ( const char *name, const char *caption )
{
	Button *b = EclGetButton ( (char *) name );
	if ( b ) b->SetCaption ( (char *) caption );
}

// ---- steps (run from the Gci timer, between real frames) -------------------

void Watchdog ( int )
{
	if ( s_finished ) return;
	Log ( "TIMEOUT after %d s", s_timeoutSec );
	s_finished = true;
	fflush ( stdout );
	exit ( 2 );   // don't try a clean shutdown: something is stuck
}

void StepFinalPlainRoundTrip ( int );
void StepSave ( int );
void StepLoad ( int );
void StepRegister ( int );

void StepMenu ( int )
{
	int screen = app->GetMainMenu ()->InScreen ();
	CHECK ( screen == MAINMENU_LOGIN, "main menu screen is %d, expected login (%d)", screen, MAINMENU_LOGIN );
	CHECK ( EclGetButton ( (char *) "newgame" ) || EclGetButton ( (char *) "newgame_text" ),
	        "login screen has no 'new game' button" );
	Log ( "main menu is up (screen %d)", screen );

	CHECK ( CaptureScreen ( "menu.bmp" ), "menu screenshot looks blank" );

	if ( s_mode == MODE_MENU ) { Finish ( 0 ); return; }

	// New game exactly as the login screen does it in TESTGAME builds (script 90),
	// skipping the long intro animation.
	Log ( "starting a new game (world generation)" );
	time_t t0 = time ( NULL );
	ScriptLibrary::RunScript ( 90 );
	Log ( "new game ready in %ld s", (long) ( time ( NULL ) - t0 ) );
	CHECK ( game->IsRunning (), "game is not running after NewGame" );

	// The intro would now dial the public access server; go straight to its
	// "Create your agent profile" page (screen 3 of that computer, see
	// WorldGenerator::GenerateUplinkPublicAccessServer).
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 3 );

	GciTimerFunc ( 1500, StepRegister, 0 );
}

void StepRegister ( int )
{
	CHECK ( EclGetButton ( (char *) "nametext 0 0" ), "registration screen did not appear" );
	CaptureScreen ( "registration.bmp" );

	SetButtonCaption ( "nametext 0 0",      AGENT_NAME );
	SetButtonCaption ( "passwordtext 0 0",  AGENT_PASSWORD );
	SetButtonCaption ( "passwordtext2 0 0", AGENT_PASSWORD );
	ScriptLibrary::RunScript ( 33 );   // the registration "Done" button

	CHECK ( strcmp ( game->GetWorld ()->GetPlayer ()->handle, AGENT_NAME ) == 0,
	        "player handle is '%s' after registration", game->GetWorld ()->GetPlayer ()->handle );
	Log ( "registered agent %s", AGENT_NAME );

	GciTimerFunc ( 1500, StepSave, 0 );
}

WorldFacts s_beforeSave;
char       s_handle [64];

void StepSave ( int )
{
	snprintf ( s_handle, sizeof ( s_handle ), "%s", game->GetWorld ()->GetPlayer ()->handle );

	// Real save path: users dir, encrypted .usr
	GatherFacts ( s_beforeSave );
	LogFacts ( "before save", s_beforeSave );
	app->SaveGame ( s_handle );

	char usr [600];
	snprintf ( usr, sizeof ( usr ), "%s%s.usr", app->userpath, s_handle );
	FILE *probe = fopen ( usr, "rb" );
	CHECK ( probe, "save file %s was not written", usr );
	fseek ( probe, 0, SEEK_END );
	long size = ftell ( probe );
	fclose ( probe );
	Log ( "saved %s (%ld bytes)", usr, size );
	CHECK ( size > 1024, "save file is suspiciously small (%ld bytes)", size );
#ifndef TESTGAME
	CHECK ( RsFileEncrypted ( usr ), "save file is not encrypted" );
#endif

	// Log out to the main menu the way the game does it (cf. Script51).
	game->SetGameSpeed ( GAMESPEED_PAUSED );
	EclReset ( app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ),
	           app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
	app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );

	GciTimerFunc ( 1000, StepLoad, 0 );
}

void StepLoad ( int )
{
	int screen = app->GetMainMenu ()->InScreen ();
	CHECK ( screen == MAINMENU_LOGIN, "after logging out the menu screen is %d, expected login", screen );

	// Load the way the login screen's Proceed button does it (LoginInterface::ProceedClick).
	app->GetMainMenu ()->RunScreen ( MAINMENU_LOADING );
	app->SetNextLoadGame ( s_handle );
	ScriptLibrary::RunScript ( 91 );
	CHECK ( game->IsRunning (), "game is not running after loading %s", s_handle );

	WorldFacts after;
	GatherFacts ( after );
	LogFacts ( "after load ", after );

	const WorldFacts &before = s_beforeSave;
	CHECK ( strcmp ( before.handle, after.handle ) == 0, "handle changed: %s -> %s", before.handle, after.handle );
	CHECK ( strcmp ( before.date, after.date ) == 0,     "date changed: %s -> %s", before.date, after.date );
	CHECK ( before.balance   == after.balance,   "balance changed: %d -> %d", before.balance, after.balance );
	CHECK ( before.rating    == after.rating,    "rating changed: %d -> %d", before.rating, after.rating );
	CHECK ( before.computers == after.computers, "computer count changed: %d -> %d", before.computers, after.computers );
	CHECK ( before.people    == after.people,    "people count changed: %d -> %d", before.people, after.people );
	CHECK ( before.companies == after.companies, "company count changed: %d -> %d", before.companies, after.companies );
	CHECK ( before.locations == after.locations, "location count changed: %d -> %d", before.locations, after.locations );
	CHECK ( before.missions  == after.missions,  "mission count changed: %d -> %d", before.missions, after.missions );
	CHECK ( before.messages  == after.messages,  "message count changed: %d -> %d", before.messages, after.messages );
	CHECK ( before.links     == after.links,     "link count changed: %d -> %d", before.links, after.links );
	Log ( "real save -> log out -> load round trip OK" );

	// Let the loaded game run for a couple of seconds (catches crashes in the
	// first updates of a restored world/interface) before the last step.
	GciTimerFunc ( 2000, StepFinalPlainRoundTrip, 0 );
}

bool PlainLoad ( const char *path )
{
	FILE *file = fopen ( path, "rb" );
	if ( !file ) return false;
	bool loaded = game->LoadGame ( file );
	fclose ( file );
	return loaded;
}

size_t CountDiffs ( const std::vector<unsigned char> &x, const std::vector<unsigned char> &y, size_t &first )
{
	size_t n = x.size () < y.size () ? x.size () : y.size ();
	size_t diffs = ( x.size () > y.size () ? x.size () - y.size () : y.size () - x.size () );
	first = (size_t) -1;
	for ( size_t i = 0; i < n; ++i )
		if ( x[i] != y[i] ) { if ( first == (size_t) -1 ) first = i; ++diffs; }
	if ( diffs && first == (size_t) -1 ) first = n;
	return diffs;
}

void StepFinalPlainRoundTrip ( int )
{
	CaptureScreen ( "loaded.bmp" );

	// Serialisation must reach a fixed point: save A -> load -> save B ->
	// load -> save C, and B must equal C byte for byte. A may differ from B in
	// a few fields that Load() deliberately rebuilds (for example
	// RemoteInterface::previousscreenindex, reset by Create()), so A vs B is
	// only reported. Unencrypted saves, so offsets map straight to fields.
	// This step leaves the UI half-initialised, so it must be the last one.
	char a [600], b [600], c [600];
	OutPath ( a, sizeof ( a ), "roundtrip-a.sav" );
	OutPath ( b, sizeof ( b ), "roundtrip-b.sav" );
	OutPath ( c, sizeof ( c ), "roundtrip-c.sav" );

	CHECK ( WritePlainSave ( a ), "could not write %s", a );
	CHECK ( PlainLoad ( a ),      "Game::LoadGame failed on %s", a );
	CHECK ( WritePlainSave ( b ), "could not write %s", b );
	CHECK ( PlainLoad ( b ),      "Game::LoadGame failed on %s", b );
	CHECK ( WritePlainSave ( c ), "could not write %s", c );

	std::vector<unsigned char> da, db, dc;
	CHECK ( ReadWholeFile ( a, da ) && ReadWholeFile ( b, db ) && ReadWholeFile ( c, dc ),
	        "could not read the plain saves back" );

	size_t first;
	size_t ab = CountDiffs ( da, db, first );
	if ( ab ) Log ( "info: save A vs B: %zu differing bytes, first at offset %zu (fields rebuilt on load)", ab, first );
	else      Log ( "info: save A vs B identical" );

	size_t bc = CountDiffs ( db, dc, first );
	CHECK ( bc == 0, "save B vs C differ: %zu vs %zu bytes, %zu differing, first at offset %zu",
	        db.size (), dc.size (), bc, first );
	CHECK ( ab < 64, "save A vs B differ in %zu bytes; more than the expected handful", ab );
	Log ( "plain save/load reaches a fixed point (%zu bytes)", dc.size () );

	Finish ( 0 );
}

} // namespace

// ---------------------------------------------------------------------------

bool ReSmokeTest_Init ( int argc, char **argv )
{
	for ( int i = 1; i < argc; ++i ) {
		const char *arg = argv[i];
		if ( strncmp ( arg, "--smoketest=", 12 ) == 0 ) {
			const char *m = arg + 12;
			if      ( strcmp ( m, "menu" ) == 0 )     s_mode = MODE_MENU;
			else if ( strcmp ( m, "saveload" ) == 0 ) s_mode = MODE_SAVELOAD;
			else { Log ( "unknown mode '%s' (use menu or saveload)", m ); exit ( 1 ); }
		}
		else if ( strncmp ( arg, "--smoketest-out=", 16 ) == 0 ) {
			snprintf ( s_outdir, sizeof ( s_outdir ), "%s", arg + 16 );
		}
		else if ( strncmp ( arg, "--smoketest-timeout=", 20 ) == 0 ) {
			s_timeoutSec = atoi ( arg + 20 );
			if ( s_timeoutSec <= 0 ) s_timeoutSec = 120;
		}
	}
	if ( s_mode == MODE_NONE ) return false;

	Log ( "mode=%s out=%s timeout=%ds userpath=%s",
	      s_mode == MODE_MENU ? "menu" : "saveload", s_outdir, s_timeoutSec, app->userpath );

	// Always start at the login menu: skip the first-run intro and the
	// "new patch installed" screen, both of which depend on the options file.
	float version = 0;
	sscanf ( VERSION_NUMBER, "%f", &version );
	app->GetOptions ()->SetOptionValue ( (char *) "game_version", (int) ( version * 100 ), (char *) "z", false, false );
	app->GetOptions ()->SetOptionValue ( (char *) "game_firsttime", 0 );
	return true;
}

void ReSmokeTest_Start ()
{
	if ( s_mode == MODE_NONE ) return;
	GciTimerFunc ( (unsigned) s_timeoutSec * 1000, Watchdog, 0 );
	GciTimerFunc ( 3000, StepMenu, 0 );    // give the login screen time to animate in
}
