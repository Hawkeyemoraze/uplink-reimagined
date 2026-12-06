// ReImagined: bot control mode. See bot.h and docs/reimagined/BOT.md.
// Each poll reads <dir>/cmd.txt (one command per line), runs it through the same
// input handlers a real mouse and keyboard use, and writes <dir>/reply.txt.

#include "stdafx.h"

#include <stdio.h>
#include <stdlib.h>
#include <map>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/bot/bot.h"

// Input handlers defined in app/opengl.cpp
void keyboard ( unsigned char key, int x, int y );
void specialkeyboard ( int key, int x, int y );
void mouse ( int button, int state, int x, int y );
void passivemouse ( int x, int y );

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
	passivemouse ( x, y );
	mouse ( GCI_LEFT_BUTTON, GCI_DOWN, x, y );
	mouse ( GCI_LEFT_BUTTON, GCI_UP, x, y );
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
	for ( size_t i = 0; i < text.size (); ++i ) keyboard ( (unsigned char) text [i], 0, 0 );
	return "ok\n";
}

std::string CmdKey ( const std::string &key )
{
	if      ( key == "enter" )     keyboard ( 13, 0, 0 );
	else if ( key == "esc" )       keyboard ( 27, 0, 0 );
	else if ( key == "tab" )       keyboard ( 9, 0, 0 );
	else if ( key == "backspace" ) keyboard ( 8, 0, 0 );
	else return "error: key is enter, esc, tab or backspace\n";
	return "ok\n";
}

std::string CmdShot ( const std::string & )
{
	specialkeyboard ( GCI_KEY_F12, 0, 0 );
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

void RiBot_Start ()
{
	const char *dir = getenv ( "UPLINK_BOT_DIR" );
	if ( !dir || !*dir ) return;
	s_dir = dir;
	RiBotRegisterCommand ( "list", CmdList );
	RiBotRegisterCommand ( "click", CmdClick );
	RiBotRegisterCommand ( "clickat", CmdClickAt );
	RiBotRegisterCommand ( "type", CmdType );
	RiBotRegisterCommand ( "key", CmdKey );
	RiBotRegisterCommand ( "shot", CmdShot );
	RiBotRegisterCommand ( "state", CmdState );
	printf ( "[bot] listening in %s\n", s_dir.c_str () );
	GciTimerFunc ( 500, Poll, 0 );
}
