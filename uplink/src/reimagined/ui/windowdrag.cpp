// ReImagined (A8): see windowdrag.h

#include "stdafx.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "eclipse.h"
#include "vanbakel.h"

#include "app/opengl_interface.h"

#include "app/app.h"
#include "options/options.h"
#include "game/game.h"

#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "reimagined/ui/windowdrag.h"
#include "reimagined/platform/atomicfile.h"

#include <map>
#include <string>
#include <fstream>
#include <sstream>

#include "mmgr.h"


#define WINDOWDRAG_MAXBUTTONS 64
#define WINDOWDRAG_THRESHOLD  5					// Pixels the mouse must travel before a press becomes a drag

static char members [WINDOWDRAG_MAXBUTTONS][128];	// The buttons of the window under the last press, back to front
static int nummembers = 0;

static bool armed = false;						// Left button is down on a part of the window that can drag it
static bool dragging = false;
static int pressX = 0, pressY = 0;				// Where the button went down
static int lastX = 0, lastY = 0;				// Mouse position at the last press, drag offsets are measured from pressX/pressY
static int startL = 0, startT = 0, startR = 0, startB = 0;	// Bounding box of the window when the drag began
static int appliedX = 0, appliedY = 0;			// How far the window has been moved from there
#define WINDOWDRAG_SNAP     10					// Pixels from a screen edge at which the window snaps to it
#define WINDOWDRAG_KEEPSEEN 60					// At least this much of the window stays on screen


// Tools that have no MoveTo of their own, so the window can't tell us its
// buttons. They are found by name instead: "<prefix> <pid>" and "<prefix>_xxx <pid>".
static const char *nameprefixes [] = { "passwordbreaker", "dictionaryhacker", "iplookup", "probe", "defrag", NULL };


//
// Remembered window offsets: how far the player has dragged each kind of tool window from
// where the game placed it, kept in windowlayout.txt in the profile folder ("<tool> <dx> <dy>")
//

#define WINDOWLAYOUT_LIMIT 900						// Ignore absurd offsets from a hand-edited file

static std::map<std::string, std::pair<int,int> > layout;
static bool layoutloaded = false;

static std::string LayoutPath ()
{
	return std::string ( app->userpath ) + "windowlayout.txt";
}

static void LayoutLoad ()
{
	if ( layoutloaded ) return;
	layoutloaded = true;

	std::ifstream in ( LayoutPath ().c_str () );
	std::string line;
	while ( std::getline ( in, line ) ) {
		std::istringstream ls ( line );
		std::string name;
		int dx, dy;
		if ( ls >> name >> dx >> dy && abs ( dx ) <= WINDOWLAYOUT_LIMIT && abs ( dy ) <= WINDOWLAYOUT_LIMIT )
			layout [name] = std::make_pair ( dx, dy );
	}
}

static void LayoutSave ()
{
	std::ostringstream out;
	for ( std::map<std::string, std::pair<int,int> >::iterator i = layout.begin (); i != layout.end (); ++i )
		out << i->first << " " << i->second.first << " " << i->second.second << "\n";
	RiAtomicWriteText ( LayoutPath (), out.str () );
}

static bool TaskToolName ( int pid, std::string &name )
{
	TaskWrapper *tw = SvbGetTaskWrapper ( pid );
	if ( !tw || !tw->name || !tw->name [0] ) return false;
	name = tw->name;
	for ( size_t i = 0; i < name.size (); ++i )
		if ( name [i] == ' ' ) name [i] = '_';			// names are one word in the file
	return true;
}

static void AddMember ( const char *name )
{

	if ( nummembers >= WINDOWDRAG_MAXBUTTONS ) return;
	if ( strlen ( name ) >= sizeof ( members [0] ) ) return;

	for ( int i = 0; i < nummembers; ++i )
		if ( strcmp ( members [i], name ) == 0 )
			return;

	strcpy ( members [nummembers], name );
	++nummembers;

}

static bool IsMember ( const char *name )
{

	for ( int i = 0; i < nummembers; ++i )
		if ( strcmp ( members [i], name ) == 0 )
			return true;

	return false;

}

// Tool buttons are named "<something> <pid>"
static int PidFromName ( const char *name )
{

	const char *space = strrchr ( name, ' ' );
	if ( !space || space == name || !space [1] ) return -1;

	for ( const char *c = space + 1; *c; ++c )
		if ( *c < '0' || *c > '9' )
			return -1;

	return atoi ( space + 1 );

}

// Fills members with the buttons of the tool window that buttonname is part
// of. Returns false if it is not part of one.
static bool FindWindow ( char *buttonname )
{

	nummembers = 0;

	if ( !game || !game->IsRunning () ) return false;

	int pid = PidFromName ( buttonname );
	if ( pid == -1 ) return false;

	UplinkTask *task = (UplinkTask *) SvbGetTask ( pid );
	if ( !task ) return false;

	//
	// Ask the window itself: every tool moves and raises all of its buttons
	// in MoveTo, so a recorded (not executed) MoveTo lists them, back to front
	//

	EclStartRecording ();
	task->MoveTo ( 0, 0, 0 );
	EclStopRecording ();

	for ( int i = 0; i < EclGetNumRecorded (); ++i )
		if ( EclGetButton ( EclGetRecorded (i) ) )
			AddMember ( EclGetRecorded (i) );

	if ( nummembers > 0 )
		return IsMember ( buttonname );

	//
	// A tool without MoveTo: match by name
	//

	for ( int p = 0; nameprefixes [p]; ++p ) {

		size_t prefixlen = strlen ( nameprefixes [p] );
		if ( strncmp ( buttonname, nameprefixes [p], prefixlen ) != 0 ) continue;
		if ( buttonname [prefixlen] != ' ' && buttonname [prefixlen] != '_' ) continue;

		// Back to front, so raising them in this order keeps their own stacking
		for ( int i = EclGetNumButtons () - 1; i >= 0; --i ) {

			Button *b = EclGetButtonAtIndex (i);
			if ( !b || !b->name ) continue;
			if ( strncmp ( b->name, nameprefixes [p], prefixlen ) != 0 ) continue;
			if ( b->name [prefixlen] != ' ' && b->name [prefixlen] != '_' ) continue;
			if ( PidFromName ( b->name ) != pid ) continue;

			AddMember ( b->name );

		}

		return IsMember ( buttonname );

	}

	return false;

}

// Text fields select text on a drag and scroll bars act on the press itself,
// so those never start a window drag.
static bool CanDragFrom ( char *buttonname )
{

	if ( EclIsButtonEditable ( buttonname ) ) return false;

	Button *button = EclGetButton ( buttonname );
	if ( !button ) return false;

	return button->HasMouseDownFunction ( button_click ) || button->HasMouseDownFunction ( NULL );

}

void WindowDragMouseDown ( char *buttonname, int x, int y )
{

	armed = false;
	dragging = false;

	if ( !buttonname || !FindWindow ( buttonname ) ) return;

	// Click to front
	for ( int i = 0; i < nummembers; ++i )
		EclButtonBringToFront ( members [i] );

	if ( CanDragFrom ( buttonname ) ) {
		armed = true;
		pressX = lastX = x;
		pressY = lastY = y;
	}

}

void WindowDragMouseMove ( int x, int y )
{

	if ( !armed ) return;

	if ( !dragging ) {

		if ( abs ( x - pressX ) < WINDOWDRAG_THRESHOLD && abs ( y - pressY ) < WINDOWDRAG_THRESHOLD )
			return;

		dragging = true;

		// Bounding box of the window, so it can snap to the screen edges and stay reachable
		bool any = false;
		for ( int i = 0; i < nummembers; ++i ) {
			Button *mb = EclGetButton ( members [i] );
			if ( !mb ) continue;
			if ( !any || mb->x < startL ) startL = mb->x;
			if ( !any || mb->y < startT ) startT = mb->y;
			if ( !any || mb->x + mb->width  > startR ) startR = mb->x + mb->width;
			if ( !any || mb->y + mb->height > startB ) startB = mb->y + mb->height;
			any = true;
		}
		appliedX = appliedY = 0;

		// A window that was glued to the pointer (picked up earlier) is put down by dragging it
		if ( game && game->IsRunning () )
			game->GetInterface ()->GetTaskManager ()->SetTargetProgram ( -1 );

	}

	// Where the window should be: follow the pointer, snap to the screen edges, and keep
	// part of the window on screen so it can always be grabbed again.
	int wantX = x - pressX;
	int wantY = y - pressY;

	int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );

	if ( screenw > 0 && screenh > 0 && startR > startL && startB > startT ) {

		int l = startL + wantX, r = startR + wantX;
		int t = startT + wantY, b = startB + wantY;

		if ( abs ( l ) <= WINDOWDRAG_SNAP )                wantX -= l;
		else if ( abs ( r - screenw ) <= WINDOWDRAG_SNAP ) wantX -= r - screenw;
		if ( abs ( t ) <= WINDOWDRAG_SNAP )                wantY -= t;
		else if ( abs ( b - screenh ) <= WINDOWDRAG_SNAP ) wantY -= b - screenh;

		l = startL + wantX; r = startR + wantX;
		t = startT + wantY; b = startB + wantY;
		if ( r < WINDOWDRAG_KEEPSEEN )           wantX += WINDOWDRAG_KEEPSEEN - r;
		if ( l > screenw - WINDOWDRAG_KEEPSEEN ) wantX -= l - ( screenw - WINDOWDRAG_KEEPSEEN );
		if ( b < WINDOWDRAG_KEEPSEEN )           wantY += WINDOWDRAG_KEEPSEEN - b;
		if ( t > screenh - WINDOWDRAG_KEEPSEEN ) wantY -= t - ( screenh - WINDOWDRAG_KEEPSEEN );

	}

	int dx = wantX - appliedX;
	int dy = wantY - appliedY;
	if ( dx == 0 && dy == 0 ) return;

	for ( int i = 0; i < nummembers; ++i )
		EclMoveButtonBy ( members [i], dx, dy );		// Does nothing for a button that has gone

	appliedX = wantX;
	appliedY = wantY;

}

void WindowLayoutApply ( int pid )
{

	std::string tool;
	if ( !game || !game->IsRunning () || !TaskToolName ( pid, tool ) ) return;

	LayoutLoad ();
	std::map<std::string, std::pair<int,int> >::iterator it = layout.find ( tool );
	if ( it == layout.end () ) return;

	// Any button of the window will do to find the rest: ask the window itself
	UplinkTask *task = (UplinkTask *) SvbGetTask ( pid );
	if ( !task ) return;

	EclStartRecording ();
	task->MoveTo ( 0, 0, 0 );
	EclStopRecording ();
	for ( int i = 0; i < EclGetNumRecorded (); ++i )
		EclMoveButtonBy ( EclGetRecorded (i), it->second.first, it->second.second );

}

void WindowLayoutReset ()
{

	layout.clear ();
	layoutloaded = true;
	LayoutSave ();

}

bool WindowDragMouseUp ()
{

	bool wasdragging = dragging;

	if ( dragging && ( appliedX != 0 || appliedY != 0 ) && nummembers > 0 ) {

		// Remember the move for this kind of tool, on top of any earlier one
		int pid = PidFromName ( members [0] );
		std::string tool;
		if ( pid != -1 && TaskToolName ( pid, tool ) ) {
			LayoutLoad ();
			std::pair<int,int> &o = layout [tool];
			o.first  += appliedX;
			o.second += appliedY;
			if ( abs ( o.first ) > WINDOWLAYOUT_LIMIT ) o.first = o.first < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
			if ( abs ( o.second ) > WINDOWLAYOUT_LIMIT ) o.second = o.second < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
			LayoutSave ();
		}

	}

	armed = false;
	dragging = false;

	return wasdragging;

}

bool WindowDragInProgress ()
{

	return dragging;

}
