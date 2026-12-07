// ReImagined: F0-4 smoke-test harness. See smoketest.h for usage.

#include "interface/localinterface/worldmap/worldmap_interface.h"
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
#include "app/serialise.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/highsecurityscreen.h"
#include "world/computer/computerscreen/menuscreen.h"
#include "world/generator/worldgenerator.h"
#include "interface/taskmanager/taskmanager.h"

#include "reimagined/market/market_selftest.h"
#include "reimagined/defense/defense_ids.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/legibility/legibility_game.h"
#include "reimagined/legibility/radar_interface.h"
#include "reimagined/market/market_pacing.h"
#include "reimagined/core/toolregistry.h"
#include "reimagined/security/puzzlescreen.h"
#include "reimagined/security/puzzlescreen_interface.h"
#include "reimagined/security/securityv2_ids.h"
#include <string>
#include "reimagined/saveslots/profile.h"
#include "reimagined/taskmanager/taskmodel.h"
#include "vanbakel.h"
#include "reimagined/taskmanager/securitylog.h"
#include "reimagined/taskmanager/softwarerules.h"
#include "world/computer/logbank.h"
#include "app/opengl_interface.h"
#include "reimagined/routes/routes.h"
#include "reimagined/polish/polish_selftest.h"
#include "reimagined/routes/routes_game.h"
#include "reimagined/notes/notes.h"
#include "reimagined/notes/notes_ids.h"
#include "reimagined/saveslots/slotpanel.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/daemon/daemon_core.h"
#include "reimagined/daemon/daemon_game.h"
#include "reimagined/daemon/daemon_ids.h"
#include "world/computer/databank.h"
#include "interface/localinterface/localinterface.h"
#include "reimagined/puzzles/c5game.h"
#include "reimagined/puzzles/c5ids.h"
#include "reimagined/puzzles/c5logic.h"
#include "reimagined/puzzles/c5screen.h"
#include "reimagined/puzzles/c5screen_interface.h"
#include "world/company/mission.h"
#include "world/computer/databank.h"
#include "world/generator/namegenerator.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/plotgenerator.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/tutorial/tutorial_game.h"
#include "reimagined/industry/industry.h"
#include "reimagined/missions/missionsmoke.h"

// ---------------------------------------------------------------------------

namespace {

enum Mode { MODE_NONE, MODE_MENU, MODE_SAVELOAD, MODE_SERVERS, MODE_SECURITY, MODE_FEATURES, MODE_MISSIONS, MODE_PACING, MODE_EXTERNAL, MODE_PUZZLES };   // MODE_PUZZLES: C5   // MODE_PACING: B4/B5 market pacing report;   // MODE_SERVERS: D2-b/B1; MODE_MISSIONS: D2-c/B6; MODE_EXTERNAL: RI_REGISTER_SMOKE_MODE

// Modes registered by features (see smoketest.h). Function-local so registration order does not matter.
std::vector<RiSmokeMode> &ExternalModes () { static std::vector<RiSmokeMode> modes; return modes; }
const RiSmokeMode *s_ext = NULL;
int   s_extStage = 0;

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
	RiTutHighlightDraw ();		// same as display() in app/opengl.cpp
	glPopAttrib ();
	glPopMatrix ();
	glMatrixMode ( GL_MODELVIEW );
	glPopMatrix ();
	glFinish ();

	glReadBuffer ( GL_BACK );
	glPixelStorei ( GL_PACK_ALIGNMENT, 1 );

	// GW-5: with sharp scaling the scene is drawn at render-scale times the logical size
	int rs = GciGetRenderScale ();
	std::vector<unsigned char> pixels ( (size_t) w * rs * h * rs * 3 );
	glReadPixels ( 0, 0, w * rs, h * rs, GL_RGB, GL_UNSIGNED_BYTE, &pixels[0] );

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

	Log ( "screenshot %s: %dx%d (render scale %d), %ld lit pixels (%.2f%%), %d colour buckets",
	      path, w, h, rs, lit, 100.0 * lit / ( (double) w * rs * h * rs ), colours );

	return lit >= 2000 * rs * rs && colours >= 3;
}

// Facts that must survive a save/load round trip.
struct WorldFacts {
	char handle [64];
	char date [64];
	int  balance, rating;
	int  computers, people, companies, locations;
	int  missions, messages, links;
	int  defense;                       // C1: threat stage, strike, warning, log size and heat (RiDefenseSmokeFacts)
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
	f.defense   = RiDefenseSmokeFacts ();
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
void StepSecurityBank ( int );
void StepFeatures ( int );
void StepPuzzles ( int );
bool CheckPuzzlesAfterLoad ();
void StepMusicScreen ( int );
void StepNewGame ( int );
void StepServers ( int );
void StepExternal ( int );

// ---- servers mode (D2-b/B1): visit data-defined servers and screenshot them --
//
// UPLINK_SMOKE_SERVERS="Computer name:0,2,5|Other computer:0" connects to each
// computer (straight, no bounce) and shows the listed screen indices, writing
// server<N>-screen<M>.bmp for each. A missing computer fails the test.

struct ServerShot { std::string computer; int screen; int serial; };
std::vector<ServerShot> s_shots;
size_t s_shotIndex = 0;

void ParseServerShots ()
{
	const char *spec = getenv ( "UPLINK_SMOKE_SERVERS" );
	if ( !spec ) return;
	std::string all = spec;
	int serial = 0;
	size_t pos = 0;
	while ( pos <= all.size () ) {
		size_t bar = all.find ( '|', pos );
		std::string item = all.substr ( pos, bar == std::string::npos ? std::string::npos : bar - pos );
		pos = bar == std::string::npos ? all.size () + 1 : bar + 1;
		size_t colon = item.rfind ( ':' );
		if ( item.empty () ) continue;
		std::string name = colon == std::string::npos ? item : item.substr ( 0, colon );
		std::string list = colon == std::string::npos ? "0" : item.substr ( colon + 1 );
		++serial;
		size_t p = 0;
		while ( p < list.size () ) {
			size_t comma = list.find ( ',', p );
			ServerShot shot;
			shot.computer = name;
			shot.screen = atoi ( list.substr ( p, comma == std::string::npos ? std::string::npos : comma - p ).c_str () );
			shot.serial = serial;
			s_shots.push_back ( shot );
			p = comma == std::string::npos ? list.size () : comma + 1;
		}
	}
}

void StepServerCapture ( int );

void StepServers ( int )
{
	if ( s_shotIndex >= s_shots.size () ) { Log ( "visited %d server screen(s)", (int) s_shots.size () ); Finish ( 0 ); return; }
	const ServerShot &shot = s_shots[s_shotIndex];
	Computer *comp = game->GetWorld ()->GetComputer ( (char *) shot.computer.c_str () );
	CHECK ( comp, "computer '%s' does not exist in the new world", shot.computer.c_str () );
	CHECK ( comp->screens.ValidIndex ( shot.screen ), "computer '%s' has no screen %d", shot.computer.c_str (), shot.screen );

	Connection *conn = game->GetWorld ()->GetPlayer ()->GetConnection ();
	conn->Disconnect ();
	conn->Reset ();
	conn->AddVLocation ( comp->ip );
	conn->Connect ();
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( shot.screen, comp );
	Log ( "server %s (%s) screen %d", comp->name, comp->ip, shot.screen );
	GciTimerFunc ( 1200, StepServerCapture, 0 );
}

void StepServerCapture ( int )
{
	const ServerShot &shot = s_shots[s_shotIndex];
	char name [64];
	snprintf ( name, sizeof ( name ), "server%d-screen%d.bmp", shot.serial, shot.screen );
	CHECK ( CaptureScreen ( name ), "screenshot %s looks blank", name );
	++s_shotIndex;
	GciTimerFunc ( 200, StepServers, 0 );
}


// ---- features mode: A4 routes/logins, A5 notes, A3 slot panel, A9 music screen --
// Seeds data through the real APIs, opens the panels (screenshots must not be
// blank), then the normal save -> log out -> load round trip runs and
// CheckFeaturesAfterLoad verifies everything came back via the extension chunk.

void StepFeatures2 ( int );

void StepFeatures ( int )
{
	// A4: connecting records the route; named routes and remembered logins.
	Computer *bank = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_PUBLICBANKSERVER );
	CHECK ( bank, "no bank in the generated world" );
	Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
	c->Disconnect (); c->Reset (); c->AddVLocation ( bank->ip ); c->Connect ();
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
	CHECK ( RiRouteLast ().size () >= 1 && RiRouteLast ().back () == bank->ip,
	        "connecting did not record the last route (size %d)", (int) RiRouteLast ().size () );
	CHECK ( !RiRouteReconnectLast (), "redial while connected should be refused" );
	size_t hopsBefore = RiRouteLast ().size ();
	c->Disconnect ();
	CHECK ( RiRouteReconnectLast (), "one-click reconnect to the last route failed" );
	CHECK ( (size_t) c->vlocations.Size () == hopsBefore, "redial rebuilt a route of %d hops, recorded %d", c->vlocations.Size (), (int) hopsBefore );

	std::vector<std::string> hops;
	hops.push_back ( "1.2.3.4" ); hops.push_back ( bank->ip );
	CHECK ( RiRouteSave ( "SmokeRoute", hops ), "could not save a route" );
	RiCredRemember ( bank->ip, "smokeuser", "smokepass" );
	RiCredRemember ( bank->ip, "smokeuser", "smokepass" );     // duplicate must not stack
	const std::vector<RiCred> *cr = RiCredGet ( bank->ip );
	CHECK ( cr && cr->size () == 1, "remembered logins: %d entries after a duplicate remember, expected 1", cr ? (int) cr->size () : 0 );

	// A5: general page, a mission page, pasted lines.
	RiNotePage *gp = RiNotesGetPage ( RI_NOTES_GENERAL_KEY, "General" );
	CHECK ( gp, "no general notes page" );
	CHECK ( RiNotesAddItem ( gp, "smoke note one" ) && RiNotesAddItem ( gp, "smoke note two", true ), "could not add notes" );
	CHECK ( RiNotesAddPasted ( gp, "pasted a\r\npasted b\n\npasted c" ) == 3, "pasting 3 lines (CRLF, LF, blank line between) added a different count" );
	std::string mk = RiNotesMissionKey ( "Emp", "Con", "Desc" );
	RiNotePage *mp = RiNotesGetPage ( mk.c_str (), "Emp: Desc" );
	CHECK ( mp && RiNotesAddItem ( mp, "mission step" ), "could not add a mission note" );
	CHECK ( RiNotesOpenCount ( gp ) == 4, "open count is %d, expected 4", RiNotesOpenCount ( gp ) );


	// A7: the Task Manager refuses programs past the tier's limit (new gateway: tier 0 unless the world hands out a scheduler).
	TaskManager *tm = game->GetInterface ()->GetTaskManager ();
	RiTaskTier tier = RiTaskTierInfo ( tm->GetTier () );
	const char *tools [] = { "Password_Breaker", "Password_Breaker", "Password_Breaker", "Dictionary_Hacker", "Dictionary_Hacker",
	                         "File_Copier", "File_Copier", "File_Copier", "Log_Deleter", "Log_Deleter", "Log_Deleter", "Defrag", "Decrypter", "Decrypter", "Decrypter", "File_Deleter" };
	int first = SvbNumTasks ();
	for ( size_t i = 0; i < sizeof ( tools ) / sizeof ( tools[0] ); ++i ) {
		tm->RunSoftware ( (char *) tools[i], 1.0f );
		if ( isvisible_msgbox () ) remove_msgbox ();
		CHECK ( SvbNumTasks () <= tier.maxtasks, "Task Manager allowed %d programs, limit is %d", SvbNumTasks (), tier.maxtasks );
	}
	CHECK ( SvbNumTasks () - first >= 1 && SvbNumTasks () == tier.maxtasks, "after 16 start attempts %d programs run (limit %d, %d before)", SvbNumTasks (), tier.maxtasks, first );
	CHECK ( SvbGetTask ( (char *) "Password_Breaker" ) != NULL, "Password_Breaker is not running" );
	CHECK ( tm->CheckCanRun ( (char *) "Password_Breaker" ) != 0, "full Task Manager still says a program can start" );
	Log ( "A7 Task Manager limit held at %d programs (tier %d)", tier.maxtasks, tm->GetTier () );
	while ( SvbNumTasks () > first ) SvbRemoveTask ( SvbGetTaskWrapperAtIndex ( SvbNumTasks () - 1 )->pid );

	// A2: text editing through the real key handlers (typing, UTF-8 backspace, select all, copy, cut, paste).
	EclRegisterButton ( 10, 10, 200, 40, "", "", "smoke_edit" );
	EclRegisterButtonCallbacks ( "smoke_edit", text_draw, NULL, NULL, NULL );
	EclMakeButtonEditable ( (char *) "smoke_edit" );
	Button *eb = EclGetButton ( (char *) "smoke_edit" );
	CHECK ( eb, "could not create the edit field" );
	const char *typed = "abc\xC3\xA9";                    // abc + e-acute (2 bytes)
	for ( const char *k = typed; *k; ++k ) textbutton_keypress ( eb, *k );
	CHECK ( strcmp ( eb->caption, "abc\xC3\xA9" ) == 0, "typing gave '%s'", eb->caption );
	textbutton_keypress ( eb, 8 );
	CHECK ( strcmp ( eb->caption, "abc" ) == 0, "backspace over a UTF-8 character left '%s'", eb->caption );
	CHECK ( textbutton_specialkey ( eb, GCI_KEY_SELECTALL ), "select all not handled" );
	CHECK ( textbutton_specialkey ( eb, GCI_KEY_CUT ), "cut not handled" );
	CHECK ( strcmp ( eb->caption, "" ) == 0, "cut left '%s'", eb->caption );
	char *clip = GciGetClipboardText ();
	CHECK ( clip && strcmp ( clip, "abc" ) == 0, "clipboard after cut is '%s'", clip ? clip : "(null)" );
	delete [] clip;
	textbutton_specialkey ( eb, GCI_KEY_PASTE );
	textbutton_specialkey ( eb, GCI_KEY_PASTE );
	CHECK ( strcmp ( eb->caption, "abcabc" ) == 0, "two pastes gave '%s'", eb->caption );
	textbutton_specialkey ( eb, GCI_KEY_SELECTALL );
	textbutton_specialkey ( eb, GCI_KEY_COPY );
	textbutton_keypress ( eb, 'Z' );                      // typing replaces the selection
	CHECK ( strcmp ( eb->caption, "Z" ) == 0, "typing over a selection gave '%s'", eb->caption );
	clip = GciGetClipboardText ();
	CHECK ( clip && strcmp ( clip, "abcabc" ) == 0, "clipboard after copy is '%s'", clip ? clip : "(null)" );
	delete [] clip;
	EclRemoveButton ( (char *) "smoke_edit" );
	Log ( "A2 text editing and clipboard OK" );

	// A11: loud tools leave a suspicious log on the target (Dictionary Hacker, Firewall/Proxy Disable).
	for ( int kind = RI_LOGKIND_DICTIONARY; kind <= RI_LOGKIND_PROXY; ++kind ) {
		int suspicious = 0;
		for ( int i = 0; i < bank->logbank.logs.Size (); ++i )
			if ( bank->logbank.logs.ValidIndex ( i ) && bank->logbank.logs.GetData ( i )->SUSPICIOUS == LOG_SUSPICIOUS ) ++suspicious;
		RiLeaveSuspiciousLog ( bank, kind );
		int after = 0;
		for ( int i = 0; i < bank->logbank.logs.Size (); ++i )
			if ( bank->logbank.logs.ValidIndex ( i ) && bank->logbank.logs.GetData ( i )->SUSPICIOUS == LOG_SUSPICIOUS ) ++after;
		CHECK ( after == suspicious + 1, "tool kind %d did not leave exactly one suspicious log (%d -> %d)", kind, suspicious, after );
	}
	Log ( "A11 suspicious logs left for all three loud tools" );

	// B5: living market soak (three game weeks, a bankruptcy, contract shaping).
	{
		std::string marketReport;
		CHECK ( RiMarketSelfTest ( marketReport ), "living market: %s", marketReport.c_str () );
		Log ( "B5 living market soak OK" );
	}

	// Batch 2: world digest, consequence receipts and the threat radar.
	{
		std::string legReport;
		CHECK ( RiLegibilitySelfTest ( legReport ), "legibility: %s", legReport.c_str () );
		Log ( "Batch 2 digest, receipts and radar OK" );
	}

	// A3: Hardcore flag lives in the profile and must survive the real save/load.
	app->GetOptions ()->SetOptionValue ( (char *) "game_hardcore", 1 );      // the login-screen option, latched at the first save

	// A5 screen + A4 routes panel + A3 slot panel must draw.
	game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_RI_NOTEPAD );
	GciTimerFunc ( 800, StepFeatures2, 0 );
}

int s_featStage = 0;

void StepFeatures2 ( int )
{
	if ( s_featStage == 0 ) {
		CHECK ( CaptureScreen ( "feat-notes.bmp" ), "notes screen looks blank" );
		RiRoutesPanelOpen ();
	} else if ( s_featStage == 1 ) {
		CHECK ( CaptureScreen ( "feat-routes.bmp" ), "routes panel looks blank" );
		RiRoutesPanelClose ();
		RiSlotPanelOpen ( true, game->GetWorld ()->GetPlayer ()->handle, NULL );
		CHECK ( RiSlotPanelIsOpen (), "slot panel did not open" );
	} else if ( s_featStage == 2 ) {
		CHECK ( CaptureScreen ( "feat-slots.bmp" ), "slot panel looks blank" );
		RiSlotPanelClose ();
		// GW-10: the large world map (connect, close, route drawing)
		WorldMapInterface::CreateWorldMapInterface ( WORLDMAP_LARGE );
		CHECK ( CaptureScreen ( "feat-worldmap.bmp" ), "large world map looks blank" );
		WorldMapInterface::CreateWorldMapInterface ( WORLDMAP_SMALL );
		CHECK ( !RiSlotPanelIsOpen (), "slot panel did not close" );

		// C3-AI Script Daemon: not installed -> no tier, no panel; installed (v3) -> orders run through the real game.
		CHECK ( RiDaemonTier () == 0, "daemon tier is %d before Script_Daemon is installed", RiDaemonTier () );
		DataBank *db = &( game->GetWorld ()->GetPlayer ()->gateway.databank );
		struct { const char *title; float version; int type; } give [] = {
			{ RI_DAEMON_SOFTWARE, 3.0f, SOFTWARETYPE_OTHER }, { "Password_Breaker", 1.0f, SOFTWARETYPE_CRACKERS },
			{ "Trace_Tracker", 2.0f, SOFTWARETYPE_SECURITY } };
		for ( int i = 0; i < 3; ++i ) {
			Data *d = new Data ();
			d->SetTitle ( (char *) give [i].title );
			d->SetDetails ( DATATYPE_PROGRAM, 1, 0, 0, give [i].version, give [i].type );
			CHECK ( db->PutData ( d ), "no room in memory for %s", give [i].title );
		}
		CHECK ( RiDaemonTier () == 3, "daemon tier is %d with Script_Daemon v3 in memory", RiDaemonTier () );
		int before = SvbNumTasks ();
		RiDaemonSubmit ( "run pb; cpu password breaker 60" );
		CHECK ( SvbNumTasks () == before + 1 && SvbCountTasks ( "Password_Breaker" ) == 1, "daemon 'run pb' left %d programs running (%d before)", SvbNumTasks (), before );
		Task *pb = SvbGetTask ( (char *) "Password_Breaker" );
		double share = pb ? SvbGetShare ( SvbLookupPID ( pb ) ) : -1;
		CHECK ( share > 0.59 && share < 0.61, "daemon cpu hold gave Password Breaker %.3f of the CPU, expected 0.60", share );
		RiDaemonSubmit ( "run log" );                               // nothing matches: must do nothing
		RiDaemonSubmit ( "hack the bank" );
		CHECK ( SvbNumTasks () == before + 1, "an order the daemon cannot carry out started a program" );
		RiDaemonSubmit ( "macro smoke: run trace tracker; monitor trace" );
		RiDaemonSubmit ( "when trace 90 do disconnect" );
		RiDaemonSubmit ( "loadout save smokeset" );
		RiDaemonSubmit ( "help" );
		CHECK ( RiDaemon ().Macros ().size () == 1 && RiDaemon ().Rules ().size () == 1 && RiDaemon ().Loadouts ().size () == 1,
		        "daemon stored %d macros, %d rules, %d loadouts, expected 1 each", (int) RiDaemon ().Macros ().size (),
		        (int) RiDaemon ().Rules ().size (), (int) RiDaemon ().Loadouts ().size () );
		RiDaemonOpenPanel ();
		CHECK ( game->GetInterface ()->GetLocalInterface ()->InScreen () == SCREEN_RI_DAEMON, "daemon panel did not open" );
	} else if ( s_featStage == 3 ) {
		CHECK ( CaptureScreen ( "feat-daemon.bmp" ), "daemon panel looks blank" );
		RiDaemonSubmit ( "stop all" );
		CHECK ( SvbCountTasks ( "Password_Breaker" ) == 0, "daemon 'stop all' left Password Breaker running" );
		game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
		Log ( "C3-AI Script Daemon ran orders, held the CPU split and drew its panel" );
		game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_RI_MARKET );      // B5 market monitor
	} else if ( s_featStage == 4 ) {
		CHECK ( CaptureScreen ( "feat-market.bmp" ), "market monitor looks blank" );
		game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
		RiRadarSmokeShowcase ( true );                      // Batch 2: the threat radar on a busy made-up world
		CHECK ( game->GetInterface ()->GetLocalInterface ()->InScreen () == SCREEN_RI_RADAR, "threat radar did not open" );
	} else if ( s_featStage == 5 ) {
		CHECK ( CaptureScreen ( "feat-radar.bmp" ), "threat radar looks blank" );
		RiRadarSmokeShowcase ( false );

		// P7 polish bundle: changelog flow, 1x/2x speed persistence, manual and notes search.
		std::string polishReport;
		CHECK ( RiPolishSelfTest ( polishReport ), "polish bundle: %s", polishReport.c_str () );
		Log ( "P7 polish: %s", polishReport.c_str () );

		// C1: rival attacks and gateway defence. Rules through the real game, then the monitor mid-attack.
		std::string defenseReport;
		CHECK ( RiDefenseSelfTest ( defenseReport ), "gateway defence: %s", defenseReport.c_str () );
		Log ( "C1 threats ran: warning signs, intrusion, disconnect, restore, flood, repair, counter-hack, backtrace, frame, raid called off, BBS bounty" );

		// C1 playtest stand-in: six game weeks of a notorious agent who never defends, minute by minute.
		// At the shipped rate (x1) and at a rate that packs many threats in, every strike must be fair.
		for ( int pass = 0; pass < 2; ++pass ) {
			RiDefenseSimResult sim;
			std::string simReport;
			bool fair = RiDefenseSimulate ( 42, pass == 0 ? 1.0 : 8.0, sim, simReport );
			Log ( "C1 simulation: %s", simReport.c_str () );
			CHECK ( fair, "C1 simulation found an unfair strike: %s", simReport.c_str () );
			if ( pass == 1 ) CHECK ( sim.threats >= 4 && sim.minSigns >= 2, "C1 simulation at x8 produced %d threats, fewest signs %d", sim.threats, sim.minSigns );
		}
		RiDefenseSmokeShowcase ( true );
		game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_RI_C1_MONITOR );
		CHECK ( game->GetInterface ()->GetLocalInterface ()->InScreen () == SCREEN_RI_C1_MONITOR, "gateway monitor did not open" );
	} else {
		CHECK ( CaptureScreen ( "feat-defense.bmp" ), "gateway monitor looks blank" );
		CHECK ( EclGetButton ( "ri_c1_alert" ) != NULL, "no HUD alert during an intrusion" );
		game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
		RiDefenseSmokeShowcase ( false );
		RiDefenseSmokeLeaveThreat ();           // heat and a threat in recon must survive the real save/load
		CHECK ( RiDefenseSmokeFacts () > 1000000, "could not leave a C1 threat for the save/load round trip" );
		GciTimerFunc ( 300, StepSave, 0 );
		return;
	}
	++s_featStage;
	GciTimerFunc ( 800, StepFeatures2, 0 );
}

// Called after the real load; returns false (after logging) on a mismatch.
bool CheckFeaturesAfterLoad ()
{
	const RiRoute *r = RiRouteFind ( "smokeroute" );
	if ( !r || r->ips.size () != 2 || r->ips[0] != "1.2.3.4" ) { Log ( "named route lost or changed across save/load" ); return false; }
	if ( RiRouteLast ().empty () ) { Log ( "last route lost across save/load" ); return false; }
	const std::vector<RiCred> *cr = RiCredGet ( r->ips[1].c_str () );
	if ( !cr || cr->size () != 1 || (*cr)[0].user != "smokeuser" || (*cr)[0].pass != "smokepass" ) { Log ( "remembered login lost across save/load" ); return false; }
	RiNotePage *gp = RiNotesFind ( RI_NOTES_GENERAL_KEY );
	if ( !gp || gp->items.size () != 5 || !gp->items[1].done || gp->items[0].done ) { Log ( "general notes lost or ticks changed (%d items)", gp ? (int) gp->items.size () : -1 ); return false; }
	RiNotePage *mp = RiNotesFind ( RiNotesMissionKey ( "Emp", "Con", "Desc" ).c_str () );
	if ( !mp || mp->items.size () != 1 || mp->items[0].text != "mission step" ) { Log ( "mission notes page lost across save/load" ); return false; }
	if ( !RiProfileIsHardcore () ) { Log ( "A3 hardcore flag lost across save/load" ); return false; }
	Daemon &dm = RiDaemon ();
	if ( dm.Macros ().size () != 1 || dm.Macros ()[0].name != "smoke" || dm.Macros ()[0].steps.size () != 2 || dm.Rules ().size () != 1 ||
	     dm.Loadouts ().size () != 1 || dm.CpuHold ().size () != 1 || dm.CpuHold ()[0].percent != 60 || dm.LineCount () == 0 || RiDaemonTier () != 3 ) {
		Log ( "C3-AI daemon scripts lost across save/load (%d macros, %d rules, %d loadouts, %d holds, %d lines)", (int) dm.Macros ().size (),
		      (int) dm.Rules ().size (), (int) dm.Loadouts ().size (), (int) dm.CpuHold ().size (), dm.LineCount () );
		return false;
	}
	Log ( "A4 routes/logins, A5 notes, the A3 hardcore flag and the C3-AI daemon scripts survived save/load" );
	return true;
}

void StepMenuTail ( int );

// ReImagined: a mode may tour the login-menu screens (menuStage) before the new game starts
std::string s_menuShot;
int         s_menuStage = 0;
void StepMenuExt ( int )
{
	if ( !s_menuShot.empty () ) {
		CHECK ( CaptureScreen ( s_menuShot.c_str () ), "screenshot %s is blank", s_menuShot.c_str () );
		s_menuShot.clear ();
	}
	std::string error;
	int wait = s_ext->menuStage ( s_menuStage, s_menuShot, error );
	CHECK ( wait >= 0, "%s menu stage %d: %s", s_ext->name, s_menuStage, error.c_str () );
	++s_menuStage;
	if ( wait == 0 ) {
		if ( !s_menuShot.empty () ) {
			CHECK ( CaptureScreen ( s_menuShot.c_str () ), "screenshot %s is blank", s_menuShot.c_str () );
			s_menuShot.clear ();
		}
		GciTimerFunc ( 300, StepMenuTail, 0 );
		return;
	}
	GciTimerFunc ( (unsigned) wait, StepMenuExt, 0 );
}

void StepMenu ( int )
{
	if ( s_mode == MODE_EXTERNAL && s_ext->menuStage && s_menuStage == 0 ) { StepMenuExt ( 0 ); return; }
	StepMenuTail ( 0 );
}

void StepMenuTail ( int )
{
	int screen = app->GetMainMenu ()->InScreen ();
	CHECK ( screen == MAINMENU_LOGIN, "main menu screen is %d, expected login (%d)", screen, MAINMENU_LOGIN );
	CHECK ( EclGetButton ( (char *) "newgame" ) || EclGetButton ( (char *) "newgame_text" ),
	        "login screen has no 'new game' button" );
	Log ( "main menu is up (screen %d)", screen );

	if ( s_mode == MODE_EXTERNAL && s_ext->atMenu ) {
		std::string error;
		CHECK ( s_ext->atMenu ( error ), "%s at the menu: %s", s_ext->name, error.c_str () );
	}
	CHECK ( CaptureScreen ( "menu.bmp" ), "menu screenshot looks blank" );

	if ( s_mode == MODE_MENU ) { Finish ( 0 ); return; }

	if ( s_mode == MODE_FEATURES ) {      // A9/D4 music & sound screen, then on to the game
		app->GetMainMenu ()->RunScreen ( MAINMENU_MUSICOPTIONS );
		GciTimerFunc ( 1000, StepMusicScreen, 0 );
		return;
	}
	StepNewGame ( 0 );
}

void StepMusicScreen ( int )
{
	CHECK ( app->GetMainMenu ()->InScreen () == MAINMENU_MUSICOPTIONS, "music screen did not open" );
	CHECK ( CaptureScreen ( "feat-music.bmp" ), "music screen looks blank" );
	app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );
	GciTimerFunc ( 1000, StepNewGame, 0 );
}

void StepNewGame ( int )
{
	// New game exactly as the login screen does it in TESTGAME builds (script 90),
	// skipping the long intro animation.
	Log ( "starting a new game (world generation)" );
	time_t t0 = time ( NULL );
	{   // seed sweep: UPLINK_SEED=<n> fixes the random world (the game seeds from the clock otherwise)
		const char *seedEnv = getenv ( "UPLINK_SEED" );
		if ( seedEnv && *seedEnv ) { srand ( (unsigned) strtoul ( seedEnv, NULL, 10 ) ); Log ( "world seed %s", seedEnv ); }
	}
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

	if ( s_mode == MODE_EXTERNAL && s_ext->atRegistration ) {        // ReImagined: C6, background choice sits on this screen
		std::string regError;
		CHECK ( s_ext->atRegistration ( regError ), "%s at registration: %s", s_ext->name, regError.c_str () );
	}

	SetButtonCaption ( "nametext 0 0",      AGENT_NAME );
	SetButtonCaption ( "passwordtext 0 0",  AGENT_PASSWORD );
	SetButtonCaption ( "passwordtext2 0 0", AGENT_PASSWORD );
	ScriptLibrary::RunScript ( 33 );   // the registration "Done" button

	CHECK ( strcmp ( game->GetWorld ()->GetPlayer ()->handle, AGENT_NAME ) == 0,
	        "player handle is '%s' after registration", game->GetWorld ()->GetPlayer ()->handle );
	Log ( "registered agent %s", AGENT_NAME );

	if ( s_mode == MODE_SERVERS ) { GciTimerFunc ( 1000, StepServers, 0 ); return; }
	if ( s_mode == MODE_EXTERNAL ) { GciTimerFunc ( 1500, StepExternal, 0 ); return; }
	if ( s_mode == MODE_MISSIONS ) {          // D2-c/B6: contracts, investigation, time limit, chain
		std::string mlog, merr;
		CHECK ( RiMissionSmokeRun ( mlog, merr ), "missions: %s", merr.c_str () );
		Log ( "missions: %s", mlog.c_str () );
		std::string ireport;
		CHECK ( RiIndustrySelfTest ( ireport ), "industries: %s", ireport.c_str () );      // parody companies
		Log ( "industries: %s", ireport.c_str () );
	}
	if ( s_mode == MODE_PACING ) {            // B4/B5: months of market and world events, rates logged
		std::vector<std::string> report;
		std::string perr;
		bool pok = RiMarketPacingRun ( report, perr );
		char ppath [600];
		snprintf ( ppath, sizeof ( ppath ), "%s/pacing.log", s_outdir );
		FILE *pf = fopen ( ppath, "wt" );
		for ( size_t i = 0; i < report.size (); ++i ) {
			Log ( "%s", report [i].c_str () );
			if ( pf ) fprintf ( pf, "%s\n", report [i].c_str () );
		}
		if ( pf ) fclose ( pf );
		CHECK ( pok, "market pacing: %s", perr.c_str () );
		Finish ( 0 );
		return;
	}
	if ( s_mode == MODE_PUZZLES ) { GciTimerFunc ( 1000, StepPuzzles, 0 ); return; }
	GciTimerFunc ( 1500, s_mode == MODE_SECURITY ? StepSecurityBank : s_mode == MODE_FEATURES ? StepFeatures : StepSave, 0 );
}

WorldFacts s_beforeSave;
char       s_handle [64];

// ---- a mode registered by a feature: run its stages, then the save/load round trip ----

std::string s_extShot;

void StepExternal ( int )
{
	if ( !s_extShot.empty () ) {
		CHECK ( CaptureScreen ( s_extShot.c_str () ), "screenshot %s is blank", s_extShot.c_str () );
		s_extShot.clear ();
	}
	std::string error;
	int wait = s_ext->stage ( s_extStage, s_extShot, error );
	CHECK ( wait >= 0, "%s stage %d: %s", s_ext->name, s_extStage, error.c_str () );
	Log ( "%s stage %d OK", s_ext->name, s_extStage );
	++s_extStage;
	if ( wait == 0 && s_extShot.empty () ) { GciTimerFunc ( 500, StepSave, 0 ); return; }
	if ( wait == 0 ) {                      // last stage asked for a screenshot: take it, then go on to the save
		GciTimerFunc ( 700, [] ( int ) {
			CHECK ( CaptureScreen ( s_extShot.c_str () ), "screenshot %s is blank", s_extShot.c_str () );
			s_extShot.clear ();
			GciTimerFunc ( 300, StepSave, 0 );
		}, 0 );
		return;
	}
	GciTimerFunc ( (unsigned) wait, StepExternal, 0 );
}

// ---- security: B2 Security v2 puzzles (then the saveload round trip) -------
//
// Connects to a bank (which places the VDPIN lattice on its admin
// high-security screen), screenshots and solves it, checks the
// high-security screen counts it as bypassed, then runs a progression lock
// as an after-login gate and cracks it with the real Sequence_Analyser task.
// Ends with the full save/load round trip, so the new screens are saved too.

Computer *s_bank = NULL;
int       s_vdpinIndex = -1, s_hsIndex = -1, s_patternIndex = -1;

void StepSecurityVdpin ( int );
void StepSecurityAfterVdpin ( int );
void StepSecurityPattern ( int );
void StepSecurityAfterPattern ( int );

void StepSecurityBank ( int )
{
	CHECK ( RiFindTool ( "VDPIN_Breaker" ) && RiFindTool ( "Sequence_Analyser" ), "Security v2 tools are not registered" );

	s_bank = WorldGenerator::GetRandomComputer ( COMPUTER_TYPE_PUBLICBANKSERVER );
	CHECK ( s_bank, "no bank in the generated world" );

	Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
	c->Disconnect ();
	c->Reset ();
	c->AddVLocation ( s_bank->ip );
	c->Connect ();
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
	Log ( "connected to bank %s (%s)", s_bank->name, s_bank->ip );

	for ( int i = 0; i < s_bank->screens.Size (); ++i ) {
		if ( !s_bank->screens.ValidIndex ( i ) ) continue;
		ComputerScreen *cs = s_bank->screens.GetData ( i );
		if ( cs && cs->GetOBJECTID () == OID_RI_SECURITYPUZZLESCREEN && strcmp ( ((SecurityPuzzleScreen *) cs)->systemid, "vdpin" ) == 0 ) {
			s_vdpinIndex = i;
			s_hsIndex = ((SecurityPuzzleScreen *) cs)->nextpage;
		}
	}
	CHECK ( s_vdpinIndex >= 0, "connecting did not place the VDPIN lattice on the bank" );
	ComputerScreen *hscs = s_bank->GetComputerScreen ( s_hsIndex );
	CHECK ( hscs && hscs->GetOBJECTID () == OID_HIGHSECURITYSCREEN, "VDPIN does not lead back to a high-security screen" );
	HighSecurityScreen *hs = (HighSecurityScreen *) hscs;
	CHECK ( hs->systems.Size () == 4, "bank admin high-security screen has %d systems, expected 4", hs->systems.Size () );
	CHECK ( hs->systems.GetData ( 3 )->nextpage == s_vdpinIndex, "high-security entry does not open the lattice" );

	// Connecting again must not place it twice.
	c->Disconnect (); c->Reset (); c->AddVLocation ( s_bank->ip ); c->Connect ();
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
	CHECK ( hs->systems.Size () == 4, "second visit placed the lattice again" );

	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( s_hsIndex, s_bank );
	CaptureScreen ( "security-highsecurity-before.bmp" );
	game->GetInterface ()->GetRemoteInterface ()->RunScreen ( s_vdpinIndex, s_bank );
	SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "VDPIN screen did not open as a playable puzzle" );
	GciTimerFunc ( 800, StepSecurityVdpin, 0 );
}

void StepSecurityVdpin ( int )
{
	SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "VDPIN screen went away" );
	CHECK ( CaptureScreen ( "security-vdpin.bmp" ), "VDPIN screenshot looks blank" );

	// A lockout starts a trace (the bank traces). Stop it again at once so the
	// smoke agent isn't arrested.
	Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
	si->Lockout ();
	CHECK ( c->TraceInProgress (), "a lockout on a bank did not start a trace" );
	c->EndTrace ();
	c->traceprogress = 0;
	s_bank->SetTraceSpeed ( -1 );       // the high-security screen starts a trace too

	RiPuzzle *p = si->GetPuzzle ();
	int steps = p->ToolStepsLeft ();
	CHECK ( steps > 0, "lattice is already solved" );
	for ( int i = 0; i < 64 && !p->Solved (); ++i ) p->ToolStep ();
	CHECK ( p->Solved (), "cracker steps did not solve the lattice (%d steps)", steps );
	Log ( "VDPIN lattice solved in %d presses", steps );
	GciTimerFunc ( 1500, StepSecurityAfterVdpin, 0 );
}

void StepSecurityAfterVdpin ( int )
{
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
	CHECK ( ri->currentscreenindex == s_hsIndex, "after the lattice the screen is %d, expected high security %d", ri->currentscreenindex, s_hsIndex );
	HighSecurityScreen *hs = (HighSecurityScreen *) s_bank->GetComputerScreen ( s_hsIndex );
	CHECK ( hs->systems.GetData ( 3 )->security < 10, "high-security screen did not mark the lattice as bypassed" );
	CaptureScreen ( "security-highsecurity-after.bmp" );

	// Progression lock as an after-login gate in front of the main menu.
	SecurityPuzzleScreen *ps = new SecurityPuzzleScreen ();
	ps->SetMainTitle ( s_bank->companyname );
	ps->SetSubTitle ( (char *) "Progression lock" );
	ps->SetSystem ( "patternlock" );
	ps->SetMode ( 1 );
	ps->SetDifficulty ( 1 );
	ps->SetNextPage ( 0 );
	s_patternIndex = s_bank->AddComputerScreen ( ps );
	ri->SetSecurity ( (char *) "Smoke", 5 );
	ri->RunScreen ( s_patternIndex, s_bank );
	CHECK ( SecurityPuzzleScreenInterface::Current () && SecurityPuzzleScreenInterface::Current ()->IsPlaying (),
	        "progression lock did not open" );
	GciTimerFunc ( 800, StepSecurityPattern, 0 );
}

void StepSecurityPattern ( int )
{
	CHECK ( CaptureScreen ( "security-pattern.bmp" ), "progression lock screenshot looks blank" );

	// Crack it with the real program, as the player would.
	TaskManager *tm = game->GetInterface ()->GetTaskManager ();
	tm->RunSoftware ( (char *) "Sequence_Analyser", 3.0f );
	CHECK ( tm->GetTargetProgram (), "Sequence_Analyser did not start" );
	tm->SetProgramTarget ( s_bank->GetComputerScreen ( s_patternIndex ), (char *) "ri_b2_pg_row 0", -1 );
	GciTimerFunc ( 1000, StepSecurityAfterPattern, 0 );
}

int s_patternWaits = 0;

void StepSecurityAfterPattern ( int )
{
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
	if ( ri->currentscreenindex == s_patternIndex && s_patternWaits++ < 40 ) {
		if ( s_patternWaits == 2 ) CaptureScreen ( "security-pattern-cracking.bmp" );
		GciTimerFunc ( 500, StepSecurityAfterPattern, 0 );
		return;
	}
	CHECK ( ri->currentscreenindex == 0, "Sequence_Analyser did not open the lock (screen %d)", ri->currentscreenindex );
	CHECK ( ri->security_level == 5, "the after-login gate changed the login's security level to %d", ri->security_level );
	Log ( "progression lock cracked by Sequence_Analyser after %d checks", s_patternWaits );

	GciTimerFunc ( 500, StepSave, 0 );      // and the normal save/load round trip
}

// ---- puzzles: C5 one-off puzzle hacks (then the saveload round trip) --------
//
// Places one puzzle of each kind on generated computers (gating their file
// server screens), opens each, screenshots it and plays it to the end with
// the kind's test solver, then checks the gate was restored. Failures are
// exercised on the memory dump (hint mail after two). The Darwin dump is
// placed by the real classic-mission rule: a Darwin mission is put in the
// player's list and the player connects to the Darwin LAN. Ends with the
// save/load round trip, and the solved flags must survive it.

struct SmokePuzzle { const char *id; const char *shot; };
const SmokePuzzle kSmokePuzzles [] = {
	{ "classic_darwin_dump", "puzzle-memdump.bmp" },
	{ "echoes_ledger_maze",  "puzzle-fsmaze.bmp" },
	{ "sinkhole_switch",     "puzzle-switchboard.bmp" },
	{ "echoes_inquiry",      "puzzle-forensics.bmp" },
	{ "echoes_lastcell",     "puzzle-breach.bmp" },
};
const int kSmokePuzzleCount = (int) ( sizeof ( kSmokePuzzles ) / sizeof ( kSmokePuzzles[0] ) );

int       s_puzzle = 0;
Computer *s_puzzleComp = NULL;
int       s_puzzleIndex = -1;
int       s_puzzleWaits = 0;

void StepPuzzleOpen ( int );
void StepPuzzleShot ( int );
void StepPuzzleAfter ( int );
void StepPuzzleAnalyser ( int );
void StepPuzzleSolve ( int );

void ConnectTo ( Computer *comp )
{
	Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
	c->Disconnect ();
	c->Reset ();
	c->AddVLocation ( comp->ip );
	c->Connect ();
	game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
}

Computer *OtherComputer ( int type, Computer *notA, Computer *notB )
{
	for ( int tries = 0; tries < 50; ++tries ) {
		Computer *comp = WorldGenerator::GetRandomComputer ( type );
		if ( comp && comp != notA && comp != notB ) return comp;
	}
	return NULL;
}

void StepPuzzles ( int )
{
	RiC5EnsureLoaded ();
	CHECK ( RiC5DefCount () >= 7, "only %d C5 puzzles loaded", RiC5DefCount () );
	CHECK ( RiC5ClassicStoryOn (), "a new agent should get the classic-mission puzzles (option default on)" );
	s_puzzle = 0;
	GciTimerFunc ( 200, StepPuzzleOpen, 0 );
}

void StepPuzzleOpen ( int )
{
	if ( s_puzzle >= kSmokePuzzleCount ) { GciTimerFunc ( 500, StepSave, 0 ); return; }
	const char *id = kSmokePuzzles[s_puzzle].id;
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();

	if ( strcmp ( id, "classic_darwin_dump" ) == 0 ) {
		// The real rule: Darwin mission accepted + connect to the Darwin LAN.
		s_puzzleComp = game->GetWorld ()->GetComputer ( NameGenerator::GenerateLANName ( (char *) "Darwin Research Associates" ) );
		CHECK ( s_puzzleComp, "no Darwin Research Associates LAN in the world" );
		Mission *m = new Mission ();
		m->SetTYPE ( MISSION_SPECIAL );
		m->SetDescription ( PlotGenerator::SpecialMissionDescription ( SPECIALMISSION_DARWIN ) );
		m->SetDetails ( (char *) "smoke" );
		m->SetFullDetails ( (char *) "smoke" );
		LList <Mission *> &missions = game->GetWorld ()->GetPlayer ()->missions;
		missions.PutData ( m );
		s_puzzleComp->SetTraceSpeed ( -1 );
		ConnectTo ( s_puzzleComp );
		missions.RemoveData ( missions.Size () - 1 );
		delete m;
		s_puzzleIndex = -1;
		for ( int i = 0; i < s_puzzleComp->screens.Size (); ++i )
			if ( s_puzzleComp->screens.ValidIndex ( i ) && s_puzzleComp->screens.GetData ( i ) &&
			     s_puzzleComp->screens.GetData ( i )->GetOBJECTID () == OID_RI_C5_PUZZLESCREEN ) s_puzzleIndex = i;
		CHECK ( s_puzzleIndex >= 0, "connecting to the Darwin LAN with the mission did not place the memory dump" );
		CHECK ( ((PuzzleHackScreen *) s_puzzleComp->screens.GetData ( s_puzzleIndex ))->gateindex == s_puzzleIndex,
		        "the Darwin dump does not gate the file server" );
		int again = RiC5Place ( s_puzzleComp->name, id );
		CHECK ( again == s_puzzleIndex, "placing twice gave screen %d, first %d", again, s_puzzleIndex );
	}
	else if ( strcmp ( id, "echoes_lastcell" ) == 0 ) {
		Computer *a = OtherComputer ( COMPUTER_TYPE_INTERNALSERVICESMACHINE, NULL, NULL );
		Computer *b = OtherComputer ( COMPUTER_TYPE_INTERNALSERVICESMACHINE, a, NULL );
		Computer *c = OtherComputer ( COMPUTER_TYPE_INTERNALSERVICESMACHINE, a, b );
		CHECK ( a && b && c, "not enough internal services machines for the breach" );
		const char *names [3] = { a->name, b->name, c->name };
		CHECK ( RiC5PlaceBreach ( id, names, 3 ), "RiC5PlaceBreach failed" );
		s_puzzleComp = c;           // run it from the last node
		s_puzzleComp->SetTraceSpeed ( -1 );
		ConnectTo ( s_puzzleComp );
		s_puzzleIndex = RiC5Place ( c->name, id, 2 );
	}
	else {
		s_puzzleComp = OtherComputer ( COMPUTER_TYPE_INTERNALSERVICESMACHINE, s_puzzleComp, NULL );
		CHECK ( s_puzzleComp, "no internal services machine" );
		s_puzzleComp->SetTraceSpeed ( -1 );
		ConnectTo ( s_puzzleComp );
		s_puzzleIndex = RiC5Place ( s_puzzleComp->name, id );
	}
	CHECK ( s_puzzleIndex >= 0, "could not place %s", id );
	Log ( "placed C5 puzzle %s on %s at screen %d", id, s_puzzleComp->name, s_puzzleIndex );
	ri->SetSecurity ( (char *) "Smoke", 1 );
	ri->RunScreen ( s_puzzleIndex, s_puzzleComp );
	PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "%s did not open as a playable puzzle", id );
	GciTimerFunc ( 800, StepPuzzleShot, 0 );
}

void StepPuzzleShot ( int )
{
	const char *id = kSmokePuzzles[s_puzzle].id;
	PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "%s went away", id );
	CHECK ( CaptureScreen ( kSmokePuzzles[s_puzzle].shot ), "%s screenshot looks blank", id );

	if ( strcmp ( id, "classic_darwin_dump" ) == 0 ) {
		// Two failures: counted, and the contact's hint mail arrives.
		int before = game->GetWorld ()->GetPlayer ()->messages.Size ();
		si->Failure ( NULL );
		si->Failure ( NULL );
		CHECK ( RiC5Failures ( id ) == 2, "failures counted %d, expected 2", RiC5Failures ( id ) );
		CHECK ( game->GetWorld ()->GetPlayer ()->messages.Size () == before + 1, "no hint mail after two failures" );

		// Dump_Analyser V2 marks strings and pointers once it has scanned the dump.
		TaskManager *tm = game->GetInterface ()->GetTaskManager ();
		CHECK ( RiFindTool ( "Dump_Analyser" ), "Dump_Analyser is not registered" );
		CHECK ( RiC5DumpAnalyserLevel ( si->GetComputerScreen () ) == 0, "dump marked before the analyser ran" );
		tm->RunSoftware ( (char *) "Dump_Analyser", 2.0f );
		s_puzzleWaits = 0;
		GciTimerFunc ( 500, StepPuzzleAnalyser, 0 );
		return;
	}
	StepPuzzleSolve ( 0 );
}

void StepPuzzleAnalyser ( int )
{
	PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "the dump screen went away while the analyser ran" );
	if ( RiC5DumpAnalyserLevel ( si->GetComputerScreen () ) < 2 && s_puzzleWaits++ < 60 ) {
		GciTimerFunc ( 250, StepPuzzleAnalyser, 0 );
		return;
	}
	CHECK ( RiC5DumpAnalyserLevel ( si->GetComputerScreen () ) == 2, "Dump_Analyser V2 did not finish its scan" );
	Log ( "Dump_Analyser marked the dump after %d checks", s_puzzleWaits );
	CHECK ( CaptureScreen ( "puzzle-memdump-analyser.bmp" ), "analyser screenshot looks blank" );
	StepPuzzleSolve ( 0 );
}

void StepPuzzleSolve ( int )
{
	const char *id = kSmokePuzzles[s_puzzle].id;
	PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
	CHECK ( si && si->IsPlaying (), "%s went away", id );
	si->GetKind ()->AutoSolve ();
	si->CheckSolved ();
	CHECK ( RiC5IsSolved ( id ), "the test solver did not solve %s", id );
	s_puzzleWaits = 0;
	GciTimerFunc ( 1200, StepPuzzleAfter, 0 );
}

void StepPuzzleAfter ( int )
{
	const char *id = kSmokePuzzles[s_puzzle].id;
	RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
	PuzzleHackScreen *ps = NULL;
	for ( int i = 0; i < s_puzzleComp->screens.Size (); ++i ) {
		ComputerScreen *cs = s_puzzleComp->screens.ValidIndex ( i ) ? s_puzzleComp->screens.GetData ( i ) : NULL;
		if ( cs && cs->GetOBJECTID () == OID_RI_C5_PUZZLESCREEN && strcmp ( ((PuzzleHackScreen *) cs)->puzzleid, id ) == 0 ) ps = (PuzzleHackScreen *) cs;
	}
	CHECK ( ps, "%s screen vanished", id );
	if ( ps->nextpage >= 0 ) {
		// Gated: the file server is back at the puzzle's old index and on screen.
		ComputerScreen *back = s_puzzleComp->GetComputerScreen ( ps->nextpage );
		CHECK ( ps->gateindex == -1, "%s still gates its screen after solving", id );
		CHECK ( back && back->GetOBJECTID () == OID_GENERICSCREEN, "%s did not restore the gated screen", id );
		CHECK ( ri->currentscreenindex == ps->nextpage, "after %s the screen is %d, expected %d", id, ri->currentscreenindex, ps->nextpage );
	}
	if ( strcmp ( id, "echoes_ledger_maze" ) == 0 ) {
		DataBank *db = &game->GetWorld ()->GetPlayer ()->gateway.databank;
		bool found = false;
		for ( int i = 0; i < db->GetDataSize (); ++i ) {
			Data *d = db->GetDataFile ( i );
			if ( d && strncmp ( d->title, "IBI case", 8 ) == 0 ) found = true;
		}
		CHECK ( found, "taking the maze's goal did not copy it to the gateway" );
	}
	if ( strcmp ( id, "echoes_inquiry" ) == 0 ) CHECK ( RiC5AnswerCorrect ( id ), "the forensics solver named the wrong person" );
	Log ( "C5 puzzle %s solved", id );
	++s_puzzle;
	GciTimerFunc ( 300, StepPuzzleOpen, 0 );
}

bool CheckPuzzlesAfterLoad ()
{
	for ( int i = 0; i < kSmokePuzzleCount; ++i )
		if ( !RiC5IsSolved ( kSmokePuzzles[i].id ) ) { Log ( "%s lost its solved flag", kSmokePuzzles[i].id ); return false; }
	if ( RiC5Failures ( "classic_darwin_dump" ) != 2 ) { Log ( "failure count did not survive" ); return false; }
	if ( !RiC5ClassicStoryOn () ) { Log ( "classic-story flag did not survive" ); return false; }
	return true;
}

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
	CHECK ( before.defense   == after.defense,   "C1 threat, monitor log or heat changed: %d -> %d", before.defense, after.defense );
	CHECK ( before.messages + ( s_mode == MODE_EXTERNAL && s_ext ? s_ext->mailOnLoad : 0 ) == after.messages,  "message count changed: %d -> %d", before.messages, after.messages );
	CHECK ( before.links     == after.links,     "link count changed: %d -> %d", before.links, after.links );
	if ( s_mode == MODE_FEATURES ) CHECK ( CheckFeaturesAfterLoad (), "feature data did not survive the real save/load" );
	if ( s_mode == MODE_MISSIONS ) {
		std::string merr;
		CHECK ( RiMissionSmokeCheckAfterLoad ( merr ), "missions after load: %s", merr.c_str () );
		Log ( "missions: open chain survived save/load" );
	}
	if ( s_mode == MODE_EXTERNAL && s_ext->afterLoad ) {
		std::string error;
		CHECK ( s_ext->afterLoad ( error ), "%s after load: %s", s_ext->name, error.c_str () );
	}
	if ( s_mode == MODE_PUZZLES ) CHECK ( CheckPuzzlesAfterLoad (), "C5 puzzle state did not survive the real save/load" );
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

const char *RiSmokeOutDir () { return s_outdir; }

const char *RiSmokeModeName ()
{
	if ( s_mode == MODE_NONE ) return "";
	return s_mode == MODE_EXTERNAL && s_ext ? s_ext->name : "builtin";
}

bool ReSmokeTest_Init ( int argc, char **argv )
{
	for ( int i = 1; i < argc; ++i ) {
		const char *arg = argv[i];
		if ( strncmp ( arg, "--smoketest=", 12 ) == 0 ) {
			const char *m = arg + 12;
			if      ( strcmp ( m, "menu" ) == 0 )     s_mode = MODE_MENU;
			else if ( strcmp ( m, "saveload" ) == 0 ) s_mode = MODE_SAVELOAD;
			else if ( strcmp ( m, "servers" ) == 0 )  { s_mode = MODE_SERVERS; ParseServerShots (); }
			else if ( strcmp ( m, "security" ) == 0 ) s_mode = MODE_SECURITY;
			else if ( strcmp ( m, "features" ) == 0 ) s_mode = MODE_FEATURES;
			else if ( strcmp ( m, "missions" ) == 0 ) s_mode = MODE_MISSIONS;
			else if ( strcmp ( m, "pacing" ) == 0 )   s_mode = MODE_PACING;
			else if ( strcmp ( m, "puzzles" ) == 0 )  s_mode = MODE_PUZZLES;
			else {
				for ( size_t k = 0; k < ExternalModes ().size (); ++k )
					if ( strcmp ( m, ExternalModes () [k].name ) == 0 ) { s_mode = MODE_EXTERNAL; s_ext = &ExternalModes () [k]; }
				if ( s_mode != MODE_EXTERNAL ) { Log ( "unknown mode '%s' (use menu, saveload, servers, security, features or a registered mode)", m ); exit ( 1 ); }
			}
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
	      s_mode == MODE_MENU ? "menu" : s_mode == MODE_SERVERS ? "servers" : s_mode == MODE_SECURITY ? "security" : s_mode == MODE_FEATURES ? "features" : s_mode == MODE_MISSIONS ? "missions" : s_mode == MODE_PACING ? "pacing" : s_mode == MODE_EXTERNAL ? s_ext->name : s_mode == MODE_PUZZLES ? "puzzles" : "saveload", s_outdir, s_timeoutSec, app->userpath );

	// Always start at the login menu: skip the first-run intro and the
	// "new patch installed" screen, both of which depend on the options file.
	float version = 0;
	sscanf ( VERSION_NUMBER, "%f", &version );
	app->GetOptions ()->SetOptionValue ( (char *) "game_version", (int) ( version * 100 ), (char *) "z", false, false );
	app->GetOptions ()->SetOptionValue ( (char *) "game_firsttime", 0 );
	return true;
}

void RiSmokeRegisterMode ( const RiSmokeMode &mode )
{
	if ( mode.name && mode.stage ) ExternalModes ().push_back ( mode );
}

void RiSmokeLog ( const char *fmt, ... )
{
	char line [1024];
	va_list args;
	va_start ( args, fmt );
	vsnprintf ( line, sizeof ( line ), fmt, args );
	va_end ( args );
	Log ( "%s", line );
}

void ReSmokeTest_Start ()
{
	if ( s_mode == MODE_NONE ) return;
	GciTimerFunc ( (unsigned) s_timeoutSec * 1000, Watchdog, 0 );
	GciTimerFunc ( 3000, StepMenu, 0 );    // give the login screen time to animate in
}
