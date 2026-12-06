// ReImagined: bot control mode. See bot.h and docs/reimagined/BOT.md.
// Each poll reads <dir>/cmd.txt (one command per line), runs it through the same
// input handlers a real mouse and keyboard use, and writes <dir>/reply.txt.

#include "stdafx.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <map>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/company/mission.h"
#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "reimagined/heat/heat.h"

#include "reimagined/bot/bot.h"
#include "interface/remoteinterface/fileserverscreen_interface.h"	// ReImagined: scroll offset for files
#include "reimagined/pursuit/pursuit_game.h"

// Input handlers defined in app/opengl.cpp
void RiSmokeKey ( unsigned char key );
void RiSmokeSpecialKey ( int key );
void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

std::string s_dir;

std::map<std::string, RiBotCommandFunc> &Commands ()
{
	static std::map<std::string, RiBotCommandFunc> commands;
	return commands;
}

std::string OneLine ( const char *text )
{
	std::string s = text ? text : "";
	for ( size_t i = 0; i < s.size (); ++i )
		if ( s [i] == '\n' || s [i] == '\r' || s [i] == '|' ) s [i] = ' ';
	return s;
}

// name|x,y,w,h|caption|tooltip, front-most first. Optional filter on name or caption.
std::string CmdList ( const std::string &filter )
{
	std::string out;
	for ( int i = 0; i < EclGetNumButtons (); ++i ) {
		Button *b = EclGetButtonAtIndex ( i );
		if ( !b || !b->name ) continue;
		std::string name = OneLine ( b->name ), caption = OneLine ( b->caption );
		if ( !filter.empty () && name.find ( filter ) == std::string::npos && caption.find ( filter ) == std::string::npos ) continue;
		char box [64];
		snprintf ( box, sizeof ( box ), "|%d,%d,%d,%d|", b->x, b->y, b->width, b->height );
		out += name + box + caption + "|" + OneLine ( b->tooltip ) + "\n";
	}
	return out;
}

void ClickAt ( int x, int y )
{
	RiSmokePassiveMouse ( x, y );
	RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x, y );
	RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x, y );
}

std::string CmdClick ( const std::string &name )
{
	Button *b = EclGetButton ( (char *) name.c_str () );
	if ( !b ) return "error: no button '" + name + "'\n";
	int x = b->x + b->width / 2, y = b->y + b->height / 2;
	char *top = EclGetButtonAtCoord ( x, y );
	if ( !top || name != top ) return std::string ( "error: covered by '" ) + ( top ? top : "" ) + "'\n";
	ClickAt ( x, y );
	return "ok\n";
}

std::string CmdClickAt ( const std::string &args )
{
	int x, y;
	if ( sscanf ( args.c_str (), "%d %d", &x, &y ) != 2 ) return "error: usage clickat x y\n";
	ClickAt ( x, y );
	return "ok\n";
}

// Types into the text field under the pointer (click it first).
std::string CmdType ( const std::string &text )
{
	for ( size_t i = 0; i < text.size (); ++i ) RiSmokeKey ( (unsigned char) text [i] );
	return "ok\n";
}

std::string CmdKey ( const std::string &key )
{
	if      ( key == "enter" )     RiSmokeKey ( 13 );
	else if ( key == "esc" )       RiSmokeKey ( 27 );
	else if ( key == "tab" )       RiSmokeKey ( 9 );
	else if ( key == "backspace" ) RiSmokeKey ( 8 );
	else return "error: key is enter, esc, tab or backspace\n";
	return "ok\n";
}

std::string CmdShot ( const std::string & )
{
	RiSmokeSpecialKey ( GCI_KEY_F12 );
	return "ok: saved to the screenshots folder in the user folder\n";
}

std::string CmdState ( const std::string & )
{
	if ( !game || !game->IsRunning () ) return "running=0\n";
	Player *player = game->GetWorld ()->GetPlayer ();
	char buf [512];
	snprintf ( buf, sizeof ( buf ), "running=1\nhandle=%s\ndate=%s\nbalance=%d\nrating=%d\nmissions=%d\nmessages=%d\n",
	           player->handle, game->GetWorld ()->date.GetLongString (), player->GetBalance (),
	           player->rating.uplinkrating, player->missions.Size (), player->messages.Size () );
	return buf;
}

// ---- reading the game, so a player-bot does not depend on what is drawn ----

Player *ThePlayer ()
{
	return game && game->IsRunning () ? game->GetWorld ()->GetPlayer () : NULL;
}

const char *NOT_RUNNING = "error: no game running\n";

std::string Format ( const char *fmt, ... )
{
	char buf [1024];
	va_list args;
	va_start ( args, fmt );
	vsnprintf ( buf, sizeof ( buf ), fmt, args );
	va_end ( args );
	return buf;
}

std::string ListData ( DataBank *bank )
{
	std::string out = Format ( "size=%d\n", bank->GetSize () );
	for ( int i = 0; i < bank->GetSize (); ++i ) {
		Data *data = bank->GetDataFile ( i );
		if ( data )
			out += Format ( "%d|%s|%s|v%.1f|size=%d|enc=%d|memory=%d\n", i, data->title,
			                data->TYPE == DATATYPE_PROGRAM ? "program" : "data", data->version, data->size,
			                data->encrypted, bank->GetMemoryIndex ( i ) );
	}
	return out;
}

Computer *RemoteComputer ()
{
	Player *player = ThePlayer ();
	VLocation *host = player ? player->GetRemoteHost () : NULL;
	return host ? host->GetComputer () : NULL;
}

std::string CmdWhere ( const std::string & )
{
	Computer *comp = RemoteComputer ();
	if ( !comp ) return NOT_RUNNING;
	return Format ( "ip=%s\ncomputer=%s\ncompany=%s\ntrace=%d\n", ThePlayer ()->remotehost, comp->name,
	                comp->companyname, ThePlayer ()->GetConnection ()->TraceInProgress () ? 1 : 0 );
}

// ReImagined: on the file server screen the buttons ("fileserverscreen_file <row>") count free-space rows too, so
// the data index is not the button number. 'row' is the number to click; free-space rows are listed as "free".
// Same walk as FileServerScreenInterface::GetInfoRowDisplayDataBank.
std::string CmdFiles ( const std::string & )
{
	Computer *comp = RemoteComputer ();
	if ( !comp ) return NOT_RUNNING;
	DataBank *db = &comp->databank;
	std::string out = Format ( "size=%d\noffset=%d\n", db->GetSize (), FileServerScreenInterface::ScrollOffset () );   // ReImagined: offset = rows scrolled off the top; button = row - offset
	int memorySize = db->GetSize (), row = 0, lastEnd = -1;
	Data *lastData = NULL;
	for ( int m = 0; m < memorySize && db->GetDataSize () > 0; ++m ) {
		int di = db->GetDataIndex ( m );
		Data *d = db->GetDataFile ( di );
		if ( !d || d == lastData ) continue;
		int gapFrom = lastEnd == -1 ? 0 : lastEnd;
		if ( m > gapFrom ) out += Format ( "row=%d|free|size=%d|memory=%d\n", row++, m - gapFrom, gapFrom );
		out += Format ( "row=%d|%d|%s|%s|v%.1f|size=%d|enc=%d|memory=%d\n", row++, di, d->title,
		                d->TYPE == DATATYPE_PROGRAM ? "program" : "data", d->version, d->size, d->encrypted, m );
		lastEnd = m + d->size;
		lastData = d;
	}
	if ( lastEnd != -1 && memorySize > lastEnd ) out += Format ( "row=%d|free|size=%d|memory=%d\n", row++, memorySize - lastEnd, lastEnd );
	if ( row == 0 && memorySize > 0 ) out += Format ( "row=0|free|size=%d|memory=0\n", memorySize );
	return out;
}

std::string CmdSoftware ( const std::string & )
{
	Player *player = ThePlayer ();
	return player ? ListData ( &player->gateway.databank ) : NOT_RUNNING;
}

std::string CmdLogs ( const std::string & )
{
	Computer *comp = RemoteComputer ();
	if ( !comp ) return NOT_RUNNING;
	std::string out;
	for ( int i = 0; i < comp->logbank.logs.Size (); ++i ) {
		if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
		AccessLog *log = comp->logbank.logs.GetData ( i );
		char *text = log->GetDescription ();
		out += Format ( "%d|type=%d|from=%s|", i, log->TYPE, log->fromip ) + OneLine ( text ) + "\n";
		delete [] text;
	}
	return out;
}

std::string CmdMissions ( const std::string & )
{
	Player *player = ThePlayer ();
	if ( !player ) return NOT_RUNNING;
	std::string out;
	for ( int i = 0; i < player->missions.Size (); ++i ) {
		Mission *m = player->missions.GetData ( i );
		if ( m ) out += Format ( "%d|%s|pay=%d|", i, m->employer, m->payment ) + OneLine ( m->description ) + "|" +
		                OneLine ( m->GetFullDetails () ) + "\n";
	}
	return out;
}

std::string CmdMessages ( const std::string & )
{
	Player *player = ThePlayer ();
	if ( !player ) return NOT_RUNNING;
	std::string out;
	for ( int i = 0; i < player->messages.Size (); ++i ) {
		Message *m = player->messages.GetData ( i );
		if ( m ) out += Format ( "%d|%s|", i, m->from ) + OneLine ( m->GetSubject () ) + "|" + OneLine ( m->GetBody () ) + "\n";
	}
	return out;
}

std::string CmdLinks ( const std::string &filter )
{
	Player *player = ThePlayer ();
	if ( !player ) return NOT_RUNNING;
	std::string out;
	for ( int i = 0; i < player->links.Size (); ++i ) {
		char *ip = player->links.GetData ( i );
		VLocation *loc = ip ? game->GetWorld ()->GetVLocation ( ip ) : NULL;
		if ( !loc ) continue;
		std::string line = std::string ( ip ) + "|" + OneLine ( loc->computer ) + "\n";
		if ( filter.empty () || line.find ( filter ) != std::string::npos ) out += line;
	}
	return out;
}

std::string CmdHeat ( const std::string & )
{
	if ( !ThePlayer () ) return NOT_RUNNING;
	std::vector<RiHeatEntry> top;
	RiHeatTop ( 20, top );
	std::string out = Format ( "total=%d\n", RiHeatTotal () );
	for ( size_t i = 0; i < top.size (); ++i ) out += Format ( "%s|%.1f\n", top [i].key.c_str (), top [i].heat );
	return out;
}

// Starts a program from the gateway memory, as the software menu does. Click its target next.
std::string CmdRun ( const std::string &title )
{
	Player *player = ThePlayer ();
	if ( !player ) return NOT_RUNNING;
	Data *best = NULL;
	DataBank *bank = &player->gateway.databank;
	for ( int i = 0; i < bank->GetSize (); ++i ) {
		Data *data = bank->GetDataFile ( i );
		if ( data && data->TYPE == DATATYPE_PROGRAM && title == data->title && ( !best || data->version > best->version ) )
			best = data;
	}
	if ( !best ) return "error: you do not own '" + title + "' (see software)\n";
	game->GetInterface ()->GetTaskManager ()->RunSoftware ( best->title, best->version );
	return "ok\n";
}

std::string Run ( const std::string &line )
{
	size_t space = line.find ( ' ' );
	std::string name = line.substr ( 0, space );
	std::string args = space == std::string::npos ? "" : line.substr ( space + 1 );
	std::map<std::string, RiBotCommandFunc>::iterator it = Commands ().find ( name );
	if ( it == Commands ().end () ) return "error: unknown command '" + name + "'\n";
	return it->second ( args );
}

// One command per timer tick, so the game updates and redraws between them.
std::vector<std::string> s_queue;
size_t s_next = 0;
std::string s_reply;

void Poll ( int )
{
	if ( app->Closed () ) return;

	if ( s_next >= s_queue.size () ) {
		std::string path = s_dir + "/cmd.txt";
		FILE *file = fopen ( path.c_str (), "rb" );
		if ( file ) {
			std::string text;
			int c;
			while ( ( c = fgetc ( file ) ) != EOF ) if ( c != '\r' ) text += (char) c;
			fclose ( file );
			remove ( path.c_str () );
			s_queue.clear ();
			s_next = 0;
			s_reply.clear ();
			size_t start = 0;
			while ( start < text.size () ) {
				size_t end = text.find ( '\n', start );
				if ( end == std::string::npos ) end = text.size ();
				if ( end > start ) s_queue.push_back ( text.substr ( start, end - start ) );
				start = end + 1;
			}
		}
	}

	if ( s_next < s_queue.size () ) {
		const std::string line = s_queue [s_next++];
		s_reply += "> " + line + "\n" + Run ( line );
		if ( s_next >= s_queue.size () ) {
			// written aside and renamed, so the reader never sees half a reply
			std::string tmp = s_dir + "/reply.tmp", done = s_dir + "/reply.txt";
			FILE *file = fopen ( tmp.c_str (), "wb" );
			if ( file ) {
				fwrite ( s_reply.data (), 1, s_reply.size (), file );
				fclose ( file );
				remove ( done.c_str () );
				rename ( tmp.c_str (), done.c_str () );
			}
		}
	}

	GciTimerFunc ( 200, Poll, 0 );
}

} // namespace

void RiBotRegisterCommand ( const char *name, RiBotCommandFunc func )
{
	Commands () [name] = func;
}

static void RegisterBuiltins ();

std::string RiBotExecute ( const std::string &line )     // ReImagined: lets the player-bot (bot_play.cpp) reuse the commands
{
	RegisterBuiltins ();
	return Run ( line );
}

// ReImagined: the built-in commands, also registered on first use by RiBotExecute so smoke modes can drive the game without a bot folder
static void RegisterBuiltins ()
{
	if ( Commands ().count ( "click" ) ) return;
	RiBotRegisterCommand ( "list", CmdList );
	RiBotRegisterCommand ( "click", CmdClick );
	RiBotRegisterCommand ( "clickat", CmdClickAt );
	RiBotRegisterCommand ( "type", CmdType );
	RiBotRegisterCommand ( "key", CmdKey );
	RiBotRegisterCommand ( "shot", CmdShot );
	RiBotRegisterCommand ( "state", CmdState );
	RiBotRegisterCommand ( "where", CmdWhere );
	RiBotRegisterCommand ( "files", CmdFiles );
	RiBotRegisterCommand ( "software", CmdSoftware );
	RiBotRegisterCommand ( "logs", CmdLogs );
	RiBotRegisterCommand ( "missions", CmdMissions );
	RiBotRegisterCommand ( "messages", CmdMessages );
	RiBotRegisterCommand ( "links", CmdLinks );
	RiBotRegisterCommand ( "heat", CmdHeat );
	RiBotRegisterCommand ( "run", CmdRun );
	RiPursuit_RegisterBot ();	// ReImagined: trace command
}

void RiBot_Start ()
{
	const char *dir = getenv ( "UPLINK_BOT_DIR" );
	if ( !dir || !*dir ) return;
	s_dir = dir;
	RegisterBuiltins ();
	printf ( "[bot] listening in %s\n", s_dir.c_str () );
	GciTimerFunc ( 500, Poll, 0 );
}
