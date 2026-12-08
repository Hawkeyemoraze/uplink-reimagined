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
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/ui/windowdrag.h"
#include "reimagined/ui/remoteglass.h"
#include "gucci.h"
#include "reimagined/platform/atomicfile.h"
#include "reimagined/localization/localization.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"

#ifdef WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

#include <map>
#include <algorithm>
#include <set>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>

#include "mmgr.h"


#define WINDOWDRAG_MAXBUTTONS 256
#define WINDOWDRAG_THRESHOLD  5					// Pixels the mouse must travel before a press becomes a drag

static char members [WINDOWDRAG_MAXBUTTONS][128];	// The buttons of the window under the last press, back to front
static int nummembers = 0;

static bool armed = false;						// Left button is down on a part of the window that can drag it
static bool dragging = false;
static int pressX = 0, pressY = 0;				// Where the button went down
static int lastX = 0, lastY = 0;				// Mouse position at the last press, drag offsets are measured from pressX/pressY
static int startL = 0, startT = 0, startR = 0, startB = 0;	// Bounding box of the window when the drag began
static int appliedX = 0, appliedY = 0;			// How far the window has been moved from there
static std::string dragkey;						// Layout key of the window being dragged: tool name or "panel_<screen>"
static bool dragispanel = false;				// A main panel (not a tool window): never raised over the tools
static bool snapOn = true;						// "Snap lock": edges snap to the screen and to other windows
static int presscursor = 0;						// Pointer shape when the button went down (GCI_CURSOR_*)
struct Rect { int l, t, r, b; };
static std::vector<Rect> obstacles;				// Other windows' boxes, gathered when a drag begins
#define WINDOWDRAG_SNAP     10					// Pixels from a screen edge at which the window snaps to it
#define WINDOWDRAG_TITLEBAND 28					// The top of a window that shows the move pointer (its title bar)
static int reservedbottom = 0;						// Rows at the bottom kept clear (a dock): windows stop above it
static int reservedtop = 0;						// Rows at the top of the screen kept clear (a menu bar): the top edge for snapping

// Resizing a main panel: a press on a corner grip, or within a few pixels of the panel's
// edge, drags that edge instead of the whole panel.
enum { EDGE_L = 1, EDGE_R = 2, EDGE_T = 4, EDGE_B = 8 };
#define WINDOWDRAG_EDGE     6					// Pixels inside the panel's border that grab the edge
#define WINDOWDRAG_ZONE     48					// Border band whose buttons keep their size and follow the edge
#define WINDOWDRAG_MINPCT   55					// A list screen's panel can shrink to this percentage of its built height
#define WINDOWDRAG_GRIP     12					// Size of the corner grips
static int resizeedges = 0;						// EDGE_* being dragged, 0 = moving the window
static Rect resizerect = { 0, 0, 0, 0 };		// Panel box during the resize
// Anchors, one letter per axis: 'a' auto, 'l' left/top, 'r' right/bottom, 's' stretch,
// 'c' centre, 'p' proportional. See data/layout/anchors.json.
struct Geom { std::string name; int x, y, w, h; char ah, av; };
static std::vector<Geom> dragstart;				// Members' boxes when the resize began


// Tools that have no MoveTo of their own, so the window can't tell us its
// buttons. They are found by name instead: "<prefix> <pid>" and "<prefix>_xxx <pid>".
static const char *nameprefixes [] = { "passwordbreaker", "dictionaryhacker", "iplookup", "probe", "defrag", NULL };


//
// Remembered window offsets: how far the player has dragged each kind of tool window from
// where the game placed it, kept in windowlayout.txt in the profile folder ("<tool> <dx> <dy>")
//

#define WINDOWLAYOUT_LIMIT 900						// Ignore absurd offsets from a hand-edited file

struct LayoutEntry { int dx, dy, dw, dh; };	// moved by dx,dy; panels also grown by dw,dh
static std::map<std::string, LayoutEntry> layout;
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
		if ( line.compare ( 0, 6, "#snap " ) == 0 ) { snapOn = atoi ( line.c_str () + 6 ) != 0; continue; }
		std::istringstream ls ( line );
		std::string name;
		int dx, dy, dw = 0, dh = 0;
		if ( !( ls >> name >> dx >> dy ) || abs ( dx ) > WINDOWLAYOUT_LIMIT || abs ( dy ) > WINDOWLAYOUT_LIMIT ) continue;
		if ( !( ls >> dw >> dh ) || abs ( dw ) > WINDOWLAYOUT_LIMIT || abs ( dh ) > WINDOWLAYOUT_LIMIT ) dw = dh = 0;	// older files: position only
		LayoutEntry e = { dx, dy, dw, dh };
		layout [name] = e;
	}
}

static void LayoutSave ()
{
	std::ostringstream out;
	out << "#snap " << ( snapOn ? 1 : 0 ) << "\n";
	for ( std::map<std::string, LayoutEntry>::iterator i = layout.begin (); i != layout.end (); ++i ) {
		out << i->first << " " << i->second.dx << " " << i->second.dy;
		if ( i->second.dw != 0 || i->second.dh != 0 ) out << " " << i->second.dw << " " << i->second.dh;
		out << "\n";
	}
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

	snprintf ( members [nummembers], sizeof ( members [0] ), "%s", name );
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
static bool FindToolWindow ( char *buttonname )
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

	char grip [64];
	snprintf ( grip, sizeof ( grip ), "riwin_tgrip %d", pid );		// its resize grip (see ToolSync)

	if ( nummembers > 0 ) {
		if ( EclGetButton ( grip ) ) AddMember ( grip );
		return IsMember ( buttonname );
	}

	//
	// A tool without MoveTo: match by name
	//

	bool isgrip = strcmp ( buttonname, grip ) == 0;		// the grip names no prefix: take whichever has buttons of this pid

	for ( int p = 0; nameprefixes [p]; ++p ) {

		size_t prefixlen = strlen ( nameprefixes [p] );
		if ( !isgrip ) {
			if ( strncmp ( buttonname, nameprefixes [p], prefixlen ) != 0 ) continue;
			if ( buttonname [prefixlen] != ' ' && buttonname [prefixlen] != '_' ) continue;
		}

		// Back to front, so raising them in this order keeps their own stacking
		for ( int i = EclGetNumButtons () - 1; i >= 0; --i ) {

			Button *b = EclGetButtonAtIndex (i);
			if ( !b || !b->name ) continue;
			if ( strncmp ( b->name, nameprefixes [p], prefixlen ) != 0 ) continue;
			if ( b->name [prefixlen] != ' ' && b->name [prefixlen] != '_' ) continue;
			if ( PidFromName ( b->name ) != pid ) continue;

			AddMember ( b->name );

		}

		if ( isgrip && nummembers == 0 ) continue;
		if ( nummembers > 0 && EclGetButton ( grip ) ) AddMember ( grip );
		return IsMember ( buttonname );

	}

	return false;

}

// The main panels (the sidebar screens: status, memory, hardware, finances, mail ...) are
// the buttons LocalInterface::RunScreen creates for the screen. WindowLayoutPanelBegin /
// WindowLayoutApplyPanel record which ones those are; buttons the screen adds later are
// recognised by sharing a name prefix ("status_", "memory_" ...) and lying inside the panel.

// The remote screen (the server you are connected to: file lists, logs, links, menus ...) is
// a second panel, tracked the same way around RemoteInterface::RunScreen.

struct PanelState {
	const char *keyprefix;						// "panel_" (local, by screen code) or "remote_" (by screen kind)
	const char *grips [2];						// bottom-left, bottom-right grip button names
	std::set<std::string> before;				// Buttons that existed before the screen was built
	std::set<std::string> members;				// Buttons the screen built
	std::set<std::string> prefixes;				// Their name prefixes, up to the first '_'
	int screen;									// Screen code of the panel, -1 = none
	Rect rect;
	Rect built;									// The panel's box as the screen built it
	std::vector<Geom> orig;						// Its buttons' boxes as built: a resize always maps from these
	int kind;									// Screen code of the panel being built (Begin to Apply) or shown
	int consumed;								// Pixels of the remembered extra height the screen used for more rows
	bool rows;									// The screen sizes its list from the panel (rebuilt after a resize)
	int cachedbase, cachedrows;					// Rows handed out since the screen was built: the screen must
												// remove exactly the rows it made, even after the layout changed
	int framex, framey;							// A frame the screen draws around its buttons (glass windows)
	bool native;								// The screen lays itself out in the box it is given
												// (WindowLayoutPanelBox): built again after a move or resize
	Rect deflt;									// Native: the box it takes by default (layout entries count from it)
	Rect box;									// Native: the box it was built in
	int minw, minh;								// Native: the smallest box it works in
	std::map<std::string, Rect> placed;			// Members' boxes as this file last left them: one that differs
												// was built again by the screen, in its built coordinates
};
enum { PANEL_LOCAL = 0, PANEL_REMOTE = 1, PANEL_COUNT = 2 };
static PanelState panelstate [PANEL_COUNT];
static PanelState *P = &panelstate [PANEL_LOCAL];	// the panel being worked on
static bool panelsinit = false;
static PanelState *building = NULL;				// the panel between its Begin and Apply
static bool nativeoverride = false;				// a live resize: WindowLayoutPanelBox hands out nativebox
static Rect nativebox = { 0, 0, 0, 0 };

static void InitPanels ()
{
	if ( panelsinit ) return;
	panelsinit = true;
	const char *prefix [PANEL_COUNT] = { "panel_", "remote_" };
	const char *gl [PANEL_COUNT] = { "riwin_grip_l", "riwin_rgrip_l" };
	const char *gr [PANEL_COUNT] = { "riwin_grip_r", "riwin_rgrip_r" };
	for ( int i = 0; i < PANEL_COUNT; ++i ) {
		panelstate [i].keyprefix = prefix [i];
		panelstate [i].grips [0] = gl [i];
		panelstate [i].grips [1] = gr [i];
		panelstate [i].screen = -1;
		panelstate [i].kind = -1;
		panelstate [i].consumed = 0;
		panelstate [i].rows = false;
		panelstate [i].cachedrows = -1;
		panelstate [i].framex = panelstate [i].framey = 0;
		panelstate [i].native = false;
		panelstate [i].minw = panelstate [i].minh = 0;
		Rect z = { 0, 0, 0, 0 };
		panelstate [i].rect = panelstate [i].built = panelstate [i].deflt = panelstate [i].box = z;
	}
}

// The panel's screen is still the one on show
static bool PanelLive ( const PanelState *ps )
{
	if ( ps->screen == -1 || !game || !game->IsRunning () ) return false;
	if ( ps == &panelstate [PANEL_LOCAL] && game->GetInterface ()->GetLocalInterface ()->InScreen () != ps->screen ) return false;
	for ( size_t i = 0; i < ps->orig.size (); ++i )			// one of the buttons the screen built must still be there
		if ( EclGetButton ( (char *) ps->orig [i].name.c_str () ) ) return true;
	return false;
}

static bool IsGrip ( const char *name )
{
	if ( !name ) return false;
	for ( int i = 0; i < PANEL_COUNT; ++i )
		if ( panelstate [i].grips [0] && ( strcmp ( name, panelstate [i].grips [0] ) == 0 || strcmp ( name, panelstate [i].grips [1] ) == 0 ) ) return true;
	return false;
}

// Where a button is, or ends up when it is sliding in (menus start their rows off screen)
static void EndGeom ( Button *b, int &x, int &y, int &w, int &h )
{
	x = b->x; y = b->y; w = b->width; h = b->height;
	EclAnimationTarget ( b->name, &x, &y, &w, &h );
}

// What the player sees of a panel: the box of its buttons that are on screen now, plus the frame the
// screen draws around them. Buttons with no size, or left of or above the screen (hidden, or still
// sliding in like a menu screen's options), do not count.
static Rect FrameOf ( const PanelState *ps )
{
	Rect f = { 0, 0, 0, 0 };
	bool any = false;
	for ( std::set<std::string>::const_iterator n = ps->members.begin (); n != ps->members.end (); ++n ) {
		Button *m = EclGetButton ( (char *) n->c_str () );
		if ( !m ) continue;
		int mx, my, mw, mh;
		EndGeom ( m, mx, my, mw, mh );						// a row sliding in counts where it stops
		if ( mw <= 0 || mh <= 0 || mx < 0 || my < 0 ) continue;
		if ( !any || mx < f.l ) f.l = mx;
		if ( !any || my < f.t ) f.t = my;
		if ( !any || mx + mw > f.r ) f.r = mx + mw;
		if ( !any || my + mh > f.b ) f.b = my + mh;
		any = true;
	}
	if ( !any ) f = ps->rect;
	f.l -= ps->framex; f.r += ps->framex;
	f.t -= ps->framey; f.b += ps->framey;
	return f;
}

// A button with no size at the screen's origin marks that a screen is up ("dialogscreen", a glass window's
// drawing hook): nothing is drawn at its place, so it never moves (moved off screen it would not be drawn)
static bool IsMarker ( const Button *b )
{
	return b->x == 0 && b->y == 0 && ( b->width <= 0 || b->height <= 0 );
}

static bool Inside ( const Rect &r, int x, int y )
{
	return x >= r.l && x < r.r && y >= r.t && y < r.b;
}

// Changes dx, dy so the box, moved by them, is wholly on screen and below the reserved top: Eclipse
// never draws a button left of or above the screen's edge, so a window half off screen would lose
// those parts. A box bigger than the screen keeps its left and top edges on screen.
static void KeepOnScreen ( const Rect &box, int &dx, int &dy )
{
	int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	if ( screenw <= 0 || screenh <= 0 || box.r <= box.l || box.b <= box.t ) return;
	int l = box.l + dx, r = box.r + dx;
	if ( r > screenw ) { dx -= r - screenw; l -= r - screenw; }
	if ( l < 0 ) dx -= l;
	int t = box.t + dy, b = box.b + dy;
	int bottom = screenh - reservedbottom;
	if ( b > bottom ) { dy -= b - bottom; t -= b - bottom; }
	if ( t < reservedtop ) dy += reservedtop - t;
}

static void SetButtonRect ( const char *name, int x, int y, int w, int h )
{
	Button *b = EclGetButton ( (char *) name );
	if ( !b ) return;
	if ( w < 1 ) w = 1;
	if ( h < 1 ) h = 1;
	if ( b->x == x && b->y == y && b->width == w && b->height == h ) return;
	EclDirtyRectangle ( b->x, b->y, b->width, b->height );
	b->x = x; b->y = y; b->width = w; b->height = h;
	EclDirtyButton ( (char *) name );
}

// Where coordinate v of the old span a0..a1 lands in the new span b0..b1. A band at each end
// keeps its size and follows that edge (title bars, close buttons, bottom rows); the middle
// stretches. The map only ever increases, so buttons never cross over each other.
static int MapSpan ( int v, int a0, int a1, int b0, int b1 )
{
	int z = ( a1 - a0 ) / 4;
	if ( z > WINDOWDRAG_ZONE ) z = WINDOWDRAG_ZONE;
	if ( v <= a0 + z ) return b0 + ( v - a0 );
	if ( v >= a1 - z ) return b1 - ( a1 - v );
	int from = ( a1 - a0 ) - 2 * z, to = ( b1 - b0 ) - 2 * z;
	if ( from <= 0 ) return b0 + ( v - a0 );
	return b0 + z + (int) ( (long long) ( v - a0 - z ) * to / from );
}

//
// Anchors: how each button of a resized panel follows the panel. Rules come from data/layout/*.json
// (mods can add their own; later rules win); buttons without a rule get "auto":
//   across: the edge bands keep their size and follow their edge, the middle stretches (MapSpan);
//   down:   the panel's tall parts (lists, text areas, 40 px or more) take the extra height and
//           everything below them moves down, so rows of text keep their spacing. A panel with no
//           tall part puts the extra space into its largest empty gap.
//

struct AnchorRule { std::string pattern; char h, v; };	// pattern: a button name, or a prefix ending in '*'
static std::vector<AnchorRule> anchorrules;
static bool anchorsloaded = false;

static char AnchorLetter ( const std::string &word, bool vertical )
{
	if ( word == "left"    && !vertical ) return 'l';
	if ( word == "top"     &&  vertical ) return 'l';
	if ( word == "right"   && !vertical ) return 'r';
	if ( word == "bottom"  &&  vertical ) return 'r';
	if ( word == "stretch" ) return 's';
	if ( word == "center"  || word == "centre" ) return 'c';
	if ( word == "scale"   ) return 'p';
	return 'a';
}

static void AnchorFile ( const RiJson &root, const std::string &source, int, void * )
{
	const RiJson *lay = root.Get ( "layout" );
	const RiJson *list = lay ? lay->Get ( "anchors" ) : NULL;
	if ( !list || !list->IsArray () ) return;
	for ( size_t i = 0; i < list->items.size (); ++i ) {
		const RiJson &e = list->items [i];
		AnchorRule rule;
		rule.pattern = e.GetString ( "button", "" );
		if ( rule.pattern.empty () ) { printf ( "DATA : %s: layout anchor without \"button\" (skipped)\n", source.c_str () ); continue; }
		rule.h = AnchorLetter ( e.GetString ( "h", "auto" ), false );
		rule.v = AnchorLetter ( e.GetString ( "v", "auto" ), true );
		anchorrules.push_back ( rule );
	}
}

static void AnchorsFor ( const std::string &name, char &h, char &v )
{
	if ( !anchorsloaded ) { anchorsloaded = true; RiForEachDataFile ( "data/layout/", AnchorFile, NULL ); }
	h = v = 'a';
	for ( size_t i = 0; i < anchorrules.size (); ++i ) {
		const std::string &p = anchorrules [i].pattern;
		bool match = !p.empty () && p [p.size () - 1] == '*' ? name.compare ( 0, p.size () - 1, p, 0, p.size () - 1 ) == 0 : name == p;
		if ( match ) { h = anchorrules [i].h; v = anchorrules [i].v; }
	}
}

static Geom MakeGeom ( Button *b )
{
	int x, y, w, h;
	EndGeom ( b, x, y, w, h );
	Geom g = { b->name, x, y, w, h, 'a', 'a' };
	AnchorsFor ( g.name, g.ah, g.av );
	return g;
}

// The vertical "flow" of a panel: the spans that take the extra height
struct Flow { std::vector< std::pair<int,int> > spans; long long total; };

static bool BuildFlow ( const std::vector<Geom> &geoms, const Rect &from, int dh, Flow &flow )
{
	flow.spans.clear ();
	flow.total = 0;
	int H = from.b - from.t;
	if ( H <= 0 ) return false;
	std::vector< std::pair<int,int> > tall, cover;
	for ( size_t i = 0; i < geoms.size (); ++i ) {
		const Geom &g = geoms [i];
		if ( g.h * 10 >= H * 8 ) continue;								// the panel's background
		int a = g.y < from.t ? from.t : g.y, b = g.y + g.h > from.b ? from.b : g.y + g.h;
		if ( b <= a ) continue;
		if ( g.av == 'a' || g.av == 's' ) cover.push_back ( std::make_pair ( a, b ) );
		if ( g.av == 's' || ( g.av == 'a' && g.h >= 40 ) ) tall.push_back ( std::make_pair ( a, b ) );
	}
	std::sort ( cover.begin (), cover.end () );
	std::sort ( tall.begin (), tall.end () );
	if ( tall.empty () ) {
		// no tall part: the largest gap between the rows takes the extra space
		int best = 0, ba = 0;
		for ( size_t i = 0, end = 0; i < cover.size (); ++i ) {
			if ( i > 0 && cover [i].first - (int) end > best ) { best = cover [i].first - (int) end; ba = (int) end; }
			if ( i == 0 || cover [i].second > (int) end ) end = cover [i].second;
		}
		if ( best < 4 ) return false;
		tall.push_back ( std::make_pair ( ba, ba + best ) );
	}
	for ( size_t i = 0; i < tall.size (); ++i ) {
		if ( !flow.spans.empty () && tall [i].first <= flow.spans.back ().second ) {
			if ( tall [i].second > flow.spans.back ().second ) flow.spans.back ().second = tall [i].second;
		}
		else flow.spans.push_back ( tall [i] );
	}
	for ( size_t i = 0; i < flow.spans.size (); ++i ) flow.total += flow.spans [i].second - flow.spans [i].first;
	if ( flow.total <= 0 ) return false;
	if ( dh < 0 && (long long) -dh * 10 > flow.total * 7 ) return false;	// too small for the flow: squeeze evenly
	return true;
}

static int FlowMap ( int v, const Rect &from, const Rect &to, const Flow &flow )
{
	long long covered = 0;
	for ( size_t i = 0; i < flow.spans.size () && v > flow.spans [i].first; ++i )
		covered += ( v < flow.spans [i].second ? v : flow.spans [i].second ) - flow.spans [i].first;
	int dh = ( to.b - to.t ) - ( from.b - from.t );
	return to.t + ( v - from.t ) + (int) ( dh * covered / flow.total );
}

// One axis of a button with a fixed anchor; 'a' (auto) is handled by the caller
static void MapAnchored ( char anchor, int lo, int len, int a0, int a1, int b0, int b1, int &nlo, int &nhi )
{
	switch ( anchor ) {
		case 'l': nlo = b0 + ( lo - a0 ); nhi = nlo + len; break;
		case 'r': nhi = b1 - ( a1 - lo - len ); nlo = nhi - len; break;
		case 's': nlo = b0 + ( lo - a0 ); nhi = b1 - ( a1 - lo - len ); break;
		case 'c': nlo = lo + ( ( b0 + b1 ) - ( a0 + a1 ) ) / 2; nhi = nlo + len; break;
		default:
			if ( a1 <= a0 ) { nlo = b0 + ( lo - a0 ); nhi = nlo + len; break; }
			nlo = b0 + (int) ( (long long) ( lo - a0 ) * ( b1 - b0 ) / ( a1 - a0 ) );
			nhi = b0 + (int) ( (long long) ( lo + len - a0 ) * ( b1 - b0 ) / ( a1 - a0 ) );
			break;
	}
}

static void MapGeom ( const Geom &g, const Rect &from, const Rect &to, const Flow *flow )
{
	if ( ( g.w <= 0 || g.h <= 0 ) && g.x == 0 && g.y == 0 ) return;		// a marker (IsMarker): left where it is
	int l, r, t, b;
	if ( g.ah == 'a' ) { l = MapSpan ( g.x, from.l, from.r, to.l, to.r ); r = MapSpan ( g.x + g.w, from.l, from.r, to.l, to.r ); }
	else MapAnchored ( g.ah, g.x, g.w, from.l, from.r, to.l, to.r, l, r );
	if ( g.av != 'a' ) MapAnchored ( g.av, g.y, g.h, from.t, from.b, to.t, to.b, t, b );
	else if ( flow ) { t = FlowMap ( g.y, from, to, *flow ); b = FlowMap ( g.y + g.h, from, to, *flow ); }
	else { t = MapSpan ( g.y, from.t, from.b, to.t, to.b ); b = MapSpan ( g.y + g.h, from.t, from.b, to.t, to.b ); }
	if ( g.w <= 0 || g.h <= 0 ) {						// a bar that has not grown yet: only its place follows
		Button *bt = EclGetButton ( (char *) g.name.c_str () );
		if ( bt ) { bt->x = l; bt->y = t; }
		return;
	}
	SetButtonRect ( g.name.c_str (), l, t, r - l, b - t );
}

// ReImagined: a corner grip sits on top of the buttons under it, so one that covers a screen's own button (a file list's
// scroll-down arrow in the corner) made it unclickable. Such a grip shrinks to a single pixel in its corner instead (the
// window's edges still resize it, and the grip stays inside the frame, so it moves and clamps with the panel).
static bool GripCoversMember ( int x, int y )
{
	for ( std::set<std::string>::const_iterator n = P->members.begin (); n != P->members.end (); ++n ) {
		if ( *n == P->grips [0] || *n == P->grips [1] ) continue;
		Button *m = EclGetButton ( (char *) n->c_str () );
		if ( !m || m->width <= 0 || m->height <= 0 ) continue;
		if ( x < m->x + m->width && x + WINDOWDRAG_GRIP > m->x && y < m->y + m->height && y + WINDOWDRAG_GRIP > m->y ) return true;
	}
	return false;
}

static void PlaceGrips ()
{
	int y = P->rect.b - WINDOWDRAG_GRIP, xl = P->rect.l, xr = P->rect.r - WINDOWDRAG_GRIP;
	if ( GripCoversMember ( xl, y ) ) SetButtonRect ( P->grips [0], xl, P->rect.b - 1, 1, 1 );
	else SetButtonRect ( P->grips [0], xl, y, WINDOWDRAG_GRIP, WINDOWDRAG_GRIP );
	if ( GripCoversMember ( xr, y ) ) SetButtonRect ( P->grips [1], P->rect.r - 1, P->rect.b - 1, 1, 1 );
	else SetButtonRect ( P->grips [1], xr, y, WINDOWDRAG_GRIP, WINDOWDRAG_GRIP );
}

// Notes where every member of the panel is now, so PanelFollow can tell which ones the screen built again
static void SnapshotPlaced ( PanelState *ps )
{
	ps->placed.clear ();
	for ( std::set<std::string>::iterator n = ps->members.begin (); n != ps->members.end (); ++n ) {
		Button *b = EclGetButton ( (char *) n->c_str () );
		if ( !b ) continue;
		int x, y, w, h;
		EndGeom ( b, x, y, w, h );						// a row sliding in is placed where it stops
		Rect r = { x, y, x + w, y + h };
		ps->placed [*n] = r;
	}
}

// Lays the panel out in the box r: buttons the screen built map from their built boxes,
// buttons it added later map from where they were when the resize began.
static void LayoutPanelInto ( const Rect &r, const std::vector<Geom> *later, const Rect &laterfrom )
{
	Flow flow;
	bool flowok = BuildFlow ( P->orig, P->built, ( r.b - r.t ) - ( P->built.b - P->built.t ), flow );
	for ( size_t i = 0; i < P->orig.size (); ++i ) MapGeom ( P->orig [i], P->built, r, flowok ? &flow : NULL );
	if ( later ) for ( size_t i = 0; i < later->size (); ++i ) MapGeom ( (*later) [i], laterfrom, r, NULL );
	P->rect = r;
	PlaceGrips ();
	SnapshotPlaced ( P );
}

// The diagonal ridges of a corner grip
static void DrawRidges ( Button *button, bool left, bool lit );
static void GripDraw ( Button *button, bool highlighted, bool clicked )
{
	PanelState *ps = &panelstate [PANEL_LOCAL];
	for ( int i = 0; i < PANEL_COUNT; ++i )
		if ( strcmp ( button->name, panelstate [i].grips [0] ) == 0 || strcmp ( button->name, panelstate [i].grips [1] ) == 0 ) ps = &panelstate [i];
	if ( !PanelLive ( ps ) ) return;
	bool left = strcmp ( button->name, ps->grips [0] ) == 0;
	DrawRidges ( button, left, highlighted || clicked );
}

static void DrawRidges ( Button *button, bool left, bool lit )
{
	float a = lit ? 1.0f : 0.55f;
	glColor4f ( 0.55f * a + 0.2f, 0.75f * a + 0.2f, 1.0f * a, 1.0f );
	glBegin ( GL_LINES );
	for ( int k = 3; k < button->width; k += 4 ) {
		int x0 = left ? button->x + 1 : button->x + button->width - 1;
		int y0 = button->y + button->height - 1 - k;
		int x1 = left ? button->x + 1 + k : button->x + button->width - 1 - k;
		int y1 = button->y + button->height - 1;
		glVertex2i ( x0, y0 );
		glVertex2i ( x1, y1 );
	}
	glEnd ();
}

// The family a button's name belongs to: up to the first '_' ("status_", "memory_"), or the second
// for feature screens ("ri_b5_"), so one feature's dialog is not taken for another feature's panel
static std::string NamePrefix ( const char *name )
{
	const char *u = strchr ( name, '_' );
	if ( u && u - name == 2 && strncmp ( name, "ri", 2 ) == 0 && strchr ( u + 1, '_' ) ) u = strchr ( u + 1, '_' );
	return u ? std::string ( name, u - name + 1 ) : std::string ();
}

// A button of a running tool window ("<something> <pid>" with that pid running)
static bool IsToolButton ( const char *name )
{
	int pid = PidFromName ( name );
	return pid != -1 && SvbGetTask ( pid ) != NULL;
}

static bool IsPanelButton ( Button *m )
{
	if ( !m || !m->name || P->screen == -1 ) return false;
	if ( P->members.count ( m->name ) ) return true;
	if ( P->before.count ( m->name ) || IsToolButton ( m->name ) || strncmp ( m->name, "hud_", 4 ) == 0 ) return false;
	for ( int i = 0; i < PANEL_COUNT; ++i )			// the other panel's buttons are not ours
		if ( &panelstate [i] != P && panelstate [i].members.count ( m->name ) ) return false;
	std::string prefix = NamePrefix ( m->name );
	if ( prefix.empty () || !P->prefixes.count ( prefix ) ) return false;
	const int tol = 4;
	return m->x >= P->rect.l - tol && m->y >= P->rect.t - tol &&
		   m->x + m->width <= P->rect.r + tol && m->y + m->height <= P->rect.b + tol;
}

// Panel buttons in drawing order, back to front
static void CollectPanel ( std::vector<std::string> &names )
{
	names.clear ();
	for ( int i = EclGetNumButtons () - 1; i >= 0; --i ) {
		Button *m = EclGetButtonAtIndex ( i );
		if ( IsPanelButton ( m ) ) names.push_back ( m->name );
	}
}

// A button the screen made after it was built (a list refilled, a page changed): one of the screen's
// name families, not a tool window's or another panel's, inside the box the screen built
static bool LateButton ( const PanelState *ps, Button *b )
{
	if ( ps->before.count ( b->name ) || IsToolButton ( b->name ) || strncmp ( b->name, "hud_", 4 ) == 0 ) return false;
	for ( int i = 0; i < PANEL_COUNT; ++i )
		if ( &panelstate [i] != ps && panelstate [i].members.count ( b->name ) ) return false;
	std::string prefix = NamePrefix ( b->name );
	if ( prefix.empty () || !ps->prefixes.count ( prefix ) ) return false;
	const int tol = 4;
	return b->x >= ps->built.l - tol && b->y >= ps->built.t - tol &&
		   b->x + b->width <= ps->built.r + tol && b->y + b->height <= ps->built.b + tol;
}

// A moved or resized panel: buttons its screen builds again later come at the screen's own
// coordinates, so they are put where the panel has them now, the same way its first buttons were.
static void PanelFollow ( PanelState *ps )
{
	if ( ps->native || ( dragging && dragispanel && P == ps ) || !PanelLive ( ps ) ) return;
	if ( ps->rect.l == ps->built.l && ps->rect.t == ps->built.t && ps->rect.r == ps->built.r && ps->rect.b == ps->built.b ) return;
	PanelState *keep = P;
	P = ps;
	Flow flow;
	bool flowok = false, flowdone = false, changed = false;
	for ( int i = 0; i < EclGetNumButtons (); ++i ) {
		Button *b = EclGetButtonAtIndex ( i );
		if ( !b || !b->name || IsGrip ( b->name ) ) continue;
		if ( EclAnimationTarget ( b->name, NULL, NULL, NULL, NULL ) ) continue;	// still sliding in: looked at where it stops
		if ( ps->members.count ( b->name ) ) {
			std::map<std::string, Rect>::const_iterator pl = ps->placed.find ( b->name );
			if ( pl != ps->placed.end () && pl->second.l == b->x && pl->second.t == b->y &&
				 pl->second.r == b->x + b->width && pl->second.b == b->y + b->height ) continue;
		}
		else if ( !LateButton ( ps, b ) ) continue;
		if ( !flowdone ) {
			flowdone = true;
			flowok = BuildFlow ( ps->orig, ps->built, ( ps->rect.b - ps->rect.t ) - ( ps->built.b - ps->built.t ), flow );
		}
		MapGeom ( MakeGeom ( b ), ps->built, ps->rect, flowok ? &flow : NULL );
		ps->members.insert ( b->name );
		changed = true;
	}
	if ( changed ) SnapshotPlaced ( ps );
	P = keep;
}

static std::string PanelKey ( int screencode )
{
	char key [64];
	snprintf ( key, sizeof ( key ), "%s%d", P->keyprefix, screencode );
	return key;
}

static bool FindPanel ( char *buttonname )
{

	nummembers = 0;
	InitPanels ();
	PanelState *found = NULL;
	for ( int i = 0; i < PANEL_COUNT && !found; ++i ) {
		P = &panelstate [i];
		if ( PanelLive ( P ) && IsPanelButton ( EclGetButton ( buttonname ) ) ) found = P;
	}
	if ( !found ) { P = &panelstate [PANEL_LOCAL]; return false; }

	std::vector<std::string> names;
	CollectPanel ( names );
	for ( size_t i = 0; i < names.size (); ++i ) { AddMember ( names [i].c_str () ); P->members.insert ( names [i] ); }

	dragkey = PanelKey ( P->screen );
	dragispanel = true;
	return IsMember ( buttonname );

}

// A press on empty space (no button) inside a panel's frame: that panel, as if its background had
// been pressed. The remote panel first: the local one has a background button over all of it.
static bool FindPanelAt ( int x, int y )
{

	nummembers = 0;
	InitPanels ();
	for ( int i = PANEL_COUNT - 1; i >= 0; --i ) {
		PanelState *ps = &panelstate [i];
		if ( !PanelLive ( ps ) || !Inside ( FrameOf ( ps ), x, y ) ) continue;
		P = ps;
		std::vector<std::string> names;
		CollectPanel ( names );
		for ( size_t k = 0; k < names.size (); ++k ) { AddMember ( names [k].c_str () ); P->members.insert ( names [k] ); }
		dragkey = PanelKey ( P->screen );
		dragispanel = true;
		return nummembers > 0;
	}
	P = &panelstate [PANEL_LOCAL];
	return false;

}

static bool FindWindow ( char *buttonname )
{

	dragispanel = false;
	dragkey.clear ();

	if ( FindToolWindow ( buttonname ) ) {
		std::string tool;
		int pid = PidFromName ( buttonname );
		if ( pid != -1 && TaskToolName ( pid, tool ) ) dragkey = tool;
		return true;
	}

	return FindPanel ( buttonname );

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

//
// Tool windows can be resized too, by a grip in their bottom-right corner or their right and
// bottom edges. A tool draws itself in its own fixed sizes (a progress bar is set to 120 * done
// every tick), so the tool keeps working in those "built" sizes and every frame its buttons are
// scaled into the size the player gave the window: ToolSync, called from the per-frame tick and
// whenever the size changes. A change the tool makes itself (a new progress width, a MoveTo) is
// taken into the built boxes first, so it shows up scaled.
//

struct ToolSize {
	int dw, dh;									// how much bigger the player made the window
	std::map<std::string, Geom> orig;			// the buttons' boxes in the tool's own sizes
	std::map<std::string, Geom> last;			// the boxes ToolSync gave them
};
static std::map<int, ToolSize> toolsizes;		// by pid
static int resizetool = -1;						// pid of the tool window being resized
static int toolstartdw = 0, toolstartdh = 0;

static std::string ToolGripName ( int pid )
{
	char name [64];
	snprintf ( name, sizeof ( name ), "riwin_tgrip %d", pid );
	return name;
}

static void ToolButtons ( int pid, std::vector<std::string> &names )
{
	names.clear ();
	UplinkTask *task = (UplinkTask *) SvbGetTask ( pid );
	if ( !task ) return;
	EclStartRecording ();
	task->MoveTo ( 0, 0, 0 );
	EclStopRecording ();
	for ( int i = 0; i < EclGetNumRecorded (); ++i )
		if ( EclGetButton ( EclGetRecorded (i) ) ) names.push_back ( EclGetRecorded (i) );
	if ( !names.empty () ) return;
	for ( int p = 0; nameprefixes [p]; ++p ) {
		size_t prefixlen = strlen ( nameprefixes [p] );
		for ( int i = 0; i < EclGetNumButtons (); ++i ) {
			Button *b = EclGetButtonAtIndex (i);
			if ( !b || !b->name || strncmp ( b->name, nameprefixes [p], prefixlen ) != 0 ) continue;
			if ( b->name [prefixlen] != ' ' && b->name [prefixlen] != '_' ) continue;
			if ( PidFromName ( b->name ) != pid ) continue;
			names.push_back ( b->name );
		}
		if ( !names.empty () ) return;
	}
}

// The window was moved as a whole (a drag, a nudge, a remembered offset): move its built boxes along
static void ToolShift ( int pid, int dx, int dy )
{
	std::map<int, ToolSize>::iterator t = toolsizes.find ( pid );
	if ( t == toolsizes.end () ) return;
	for ( std::map<std::string, Geom>::iterator g = t->second.orig.begin (); g != t->second.orig.end (); ++g ) { g->second.x += dx; g->second.y += dy; }
	for ( std::map<std::string, Geom>::iterator g = t->second.last.begin (); g != t->second.last.end (); ++g ) { g->second.x += dx; g->second.y += dy; }
}

static void ToolGripDraw ( Button *button, bool highlighted, bool clicked )
{
	DrawRidges ( button, false, highlighted || clicked );
}

// Scales the tool's buttons into its size and keeps its grip in the corner. Returns the window's box.
static bool ToolSync ( int pid, Rect *box = NULL )
{
	std::vector<std::string> names;
	ToolButtons ( pid, names );
	if ( names.empty () ) return false;
	ToolSize &ts = toolsizes [pid];
	Rect from = { 0, 0, 0, 0 };
	bool any = false;
	for ( size_t i = 0; i < names.size (); ++i ) {
		Button *b = EclGetButton ( (char *) names [i].c_str () );
		if ( !b ) continue;
		Geom cur = { names [i], b->x, b->y, b->width, b->height, 'p', 'p' };
		std::map<std::string, Geom>::iterator o = ts.orig.find ( names [i] ), l = ts.last.find ( names [i] );
		if ( o == ts.orig.end () || l == ts.last.end () ) ts.orig [names [i]] = cur;	// new: it is in the tool's sizes
		else {																	// the tool changed it since: take that in
			if ( cur.x != l->second.x || cur.y != l->second.y ) { o->second.x = cur.x; o->second.y = cur.y; }
			if ( cur.w != l->second.w ) o->second.w = cur.w;
			if ( cur.h != l->second.h ) o->second.h = cur.h;
		}
		const Geom &g = ts.orig [names [i]];
		if ( !any || g.x < from.l ) from.l = g.x;
		if ( !any || g.y < from.t ) from.t = g.y;
		if ( !any || g.x + g.w > from.r ) from.r = g.x + g.w;
		if ( !any || g.y + g.h > from.b ) from.b = g.y + g.h;
		any = true;
	}
	if ( !any ) return false;
	Rect to = { from.l, from.t, from.r + ts.dw, from.b + ts.dh };
	for ( size_t i = 0; i < names.size (); ++i ) {
		std::map<std::string, Geom>::iterator o = ts.orig.find ( names [i] );
		if ( o == ts.orig.end () || !EclGetButton ( (char *) names [i].c_str () ) ) continue;
		const Geom &g = o->second;
		int l = g.x, r = g.x + g.w, t = g.y, b = g.y + g.h;
		if ( ts.dw != 0 || ts.dh != 0 ) {
			MapAnchored ( 'p', g.x, g.w, from.l, from.r, to.l, to.r, l, r );
			MapAnchored ( 'p', g.y, g.h, from.t, from.b, to.t, to.b, t, b );
		}
		SetButtonRect ( names [i].c_str (), l, t, r - l, b - t );
		Button *nb = EclGetButton ( (char *) names [i].c_str () );
		Geom now = { names [i], nb->x, nb->y, nb->width, nb->height, 'p', 'p' };
		ts.last [names [i]] = now;
	}

	std::string grip = ToolGripName ( pid );
	if ( !EclGetButton ( (char *) grip.c_str () ) ) {
		EclRegisterButton ( 0, 0, 10, 10, (char *) "", UT ( "reimagined.ui.layout.toolgrip", "Drag to resize this window" ), (char *) grip.c_str () );
		EclRegisterButtonCallbacks ( (char *) grip.c_str (), ToolGripDraw, NULL, NULL, button_highlight );
	}
	SetButtonRect ( grip.c_str (), to.r + 1, to.b - 9, 9, 9 );		// just outside the corner: tools have buttons right up to it
	if ( box ) *box = to;
	return true;
}

static std::map<int, Rect> toolsettled;			// tool windows put down (not following the mouse), by pid

// A tool window the player put down stays between the menu bar and the dock, and one put down exactly
// on another tool window steps below it (two tools started in a row used to sit on top of each other).
static void ToolSettle ( int pid, UplinkTask *task, Rect box )
{
	bool following = task->followmouse && game->GetInterface ()->GetTaskManager ()->GetTargetProgram () == task;
	if ( following || ( dragging && !dragispanel && nummembers > 0 && PidFromName ( members [0] ) == pid ) ) {
		toolsettled.erase ( pid );
		return;
	}
	std::vector<std::string> names;
	ToolButtons ( pid, names );
	for ( size_t i = 0; i < names.size (); ++i )
		if ( EclAnimationTarget ( (char *) names [i].c_str (), NULL, NULL, NULL, NULL ) ) return;	// still sliding
	int dx = 0, dy = 0;
	if ( !toolsettled.count ( pid ) ) {
		for ( std::map<int, Rect>::const_iterator o = toolsettled.begin (); o != toolsettled.end (); ++o )
			if ( o->first != pid && abs ( o->second.l - box.l ) <= 3 && abs ( o->second.t - box.t ) <= 3 ) {
				dy = o->second.b - box.t + 4;
				break;
			}
	}
	Rect moved = { box.l, box.t + dy, box.r, box.b + dy };
	int kx = 0, ky = 0;
	KeepOnScreen ( moved, kx, ky );
	dx += kx; dy += ky;
	if ( dx != 0 || dy != 0 ) {
		for ( size_t i = 0; i < names.size (); ++i ) EclMoveButtonBy ( (char *) names [i].c_str (), dx, dy );
		ToolShift ( pid, dx, dy );
		box.l += dx; box.r += dx; box.t += dy; box.b += dy;
	}
	toolsettled [pid] = box;
}

void WindowLayoutToolsTick ()
{
	if ( !game || !game->IsRunning () ) return;
	InitPanels ();
	for ( int i = 0; i < PANEL_COUNT; ++i ) PanelFollow ( &panelstate [i] );
	for ( int t = 0; t < SvbNumTasks (); ++t ) {
		TaskWrapper *tw = SvbGetTaskWrapperAtIndex ( t );
		Rect box;
		if ( tw && tw->task && ToolSync ( tw->pid, &box ) ) ToolSettle ( tw->pid, (UplinkTask *) tw->task, box );
	}
	for ( std::map<int, Rect>::iterator t = toolsettled.begin (); t != toolsettled.end (); )
		if ( !SvbGetTask ( t->first ) ) toolsettled.erase ( t++ ); else ++t;
	// windows that closed: drop their sizes and grips
	for ( std::map<int, ToolSize>::iterator t = toolsizes.begin (); t != toolsizes.end (); ) {
		std::vector<std::string> names;
		if ( SvbGetTask ( t->first ) ) ToolButtons ( t->first, names );
		if ( names.empty () ) {
			std::string grip = ToolGripName ( t->first );
			if ( EclGetButton ( (char *) grip.c_str () ) ) EclRemoveButton ( (char *) grip.c_str () );
			toolsizes.erase ( t++ );
		}
		else ++t;
	}
}

//
// Layout edit mode: the last window pressed is selected; arrow keys nudge it (see windowdrag.h)
//

static void MovePanelBy ( int dx, int dy );

//
// Native panels: screens that lay themselves out in the box they are given (WindowLayoutPanelBox)
//

// The smallest and largest box the panel may have, and wholly on screen below the reserved top
static void ClampNativeBox ( const PanelState *ps, Rect &r )
{
	int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	int fx = ps->framex, fy = ps->framey;
	int maxw = screenw - 2 * fx, maxh = screenh - reservedbottom - reservedtop - 2 * fy;
	int w = r.r - r.l, h = r.b - r.t;
	if ( w > maxw ) w = maxw;
	if ( h > maxh ) h = maxh;
	if ( w < ps->minw ) w = ps->minw;
	if ( h < ps->minh ) h = ps->minh;
	r.r = r.l + w; r.b = r.t + h;
	if ( r.r > screenw - fx ) { r.l -= r.r - ( screenw - fx ); r.r = screenw - fx; }
	if ( r.l < fx ) { r.r += fx - r.l; r.l = fx; }
	if ( r.b > screenh - reservedbottom - fy ) { r.t -= r.b - ( screenh - reservedbottom - fy ); r.b = screenh - reservedbottom - fy; }
	if ( r.t < reservedtop + fy ) { r.b += reservedtop + fy - r.t; r.t = reservedtop + fy; }
}

// Where a native panel's box goes now that its buttons' box is ps->rect (moved or resized by the player)
static Rect NativeBoxNow ( const PanelState *ps )
{
	Rect b = { ps->box.l + ( ps->rect.l - ps->built.l ), ps->box.t + ( ps->rect.t - ps->built.t ),
			   ps->box.r + ( ps->rect.r - ps->built.r ), ps->box.b + ( ps->rect.b - ps->built.b ) };
	return b;
}

// Remembers a native panel's box, counted from the box it takes by default
static void SaveNative ( const PanelState *ps, const Rect &b )
{
	char key [64];
	snprintf ( key, sizeof ( key ), "%s%d", ps->keyprefix, ps->screen );
	LayoutLoad ();
	LayoutEntry &o = layout [key];
	o.dx = b.l - ps->deflt.l;
	o.dy = b.t - ps->deflt.t;
	o.dw = ( b.r - b.l ) - ( ps->deflt.r - ps->deflt.l );
	o.dh = ( b.b - b.t ) - ( ps->deflt.b - ps->deflt.t );
	int *v [4] = { &o.dx, &o.dy, &o.dw, &o.dh };
	for ( int k = 0; k < 4; ++k )
		if ( abs ( *v [k] ) > WINDOWLAYOUT_LIMIT ) *v [k] = *v [k] < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
	LayoutSave ();
}

// Builds the panel's screen again (it then takes its remembered place and size)
static void RebuildPanel ( PanelState *ps )
{
	if ( !game || !game->IsRunning () || !PanelLive ( ps ) ) return;
	if ( ps == &panelstate [PANEL_LOCAL] ) {
		LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
		if ( li->InScreen () != SCREEN_NONE ) li->RunScreen ( li->InScreen (), li->screenindex );
	}
	else {
		RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
		ri->RunScreen ( ri->currentscreenindex );
	}
}

// A live resize: the screen is built again in box b at once, so it reflows while the edge moves
static void RebuildNativeIn ( PanelState *ps, const Rect &b )
{
	nativeoverride = true;
	nativebox = b;
	RebuildPanel ( ps );
	nativeoverride = false;
}

static bool editmode = false;
static std::vector<std::string> selnames;		// the selected window's buttons
static std::string selkey;						// its layout key
static int selpanel = -1;						// PANEL_* when it is a panel, -1 for a tool window

static void NoteSelection ()
{
	if ( !editmode ) return;
	selnames.clear ();
	for ( int i = 0; i < nummembers; ++i ) selnames.push_back ( members [i] );
	selkey = dragkey;
	selpanel = dragispanel ? (int) ( P - panelstate ) : -1;
}

static bool SelectionBox ( Rect &box )
{
	if ( selpanel >= 0 ) {
		if ( !PanelLive ( &panelstate [selpanel] ) ) return false;
		box = panelstate [selpanel].rect;
		return box.r > box.l;
	}
	bool any = false;
	for ( size_t i = 0; i < selnames.size (); ++i ) {
		Button *b = EclGetButton ( (char *) selnames [i].c_str () );
		if ( !b ) continue;
		if ( !any || b->x < box.l ) box.l = b->x;
		if ( !any || b->y < box.t ) box.t = b->y;
		if ( !any || b->x + b->width > box.r ) box.r = b->x + b->width;
		if ( !any || b->y + b->height > box.b ) box.b = b->y + b->height;
		any = true;
	}
	return any;
}

bool WindowLayoutEditMode ()				{ return editmode; }

void WindowLayoutSetEditMode ( bool on )
{
	editmode = on;
	selnames.clear ();
	selkey.clear ();
	selpanel = -1;
}

bool WindowLayoutSelection ( std::string &label, int &x, int &y, int &w, int &h )
{
	Rect box;
	if ( !editmode || selkey.empty () || !SelectionBox ( box ) ) return false;
	label = selkey;
	x = box.l; y = box.t; w = box.r - box.l; h = box.b - box.t;
	return true;
}

bool WindowLayoutNudge ( int dx, int dy )
{
	Rect box;
	if ( !editmode || selkey.empty () || !SelectionBox ( box ) || ( dx == 0 && dy == 0 ) ) return false;
	if ( selpanel >= 0 ) box = FrameOf ( &panelstate [selpanel] );
	KeepOnScreen ( box, dx, dy );
	if ( dx == 0 && dy == 0 ) return true;
	if ( selpanel >= 0 && panelstate [selpanel].native ) {		// it lays itself out: build it again there
		PanelState *ps = &panelstate [selpanel];
		Rect b = NativeBoxNow ( ps );
		b.l += dx; b.r += dx; b.t += dy; b.b += dy;
		SaveNative ( ps, b );
		RebuildPanel ( ps );
		return true;
	}
	if ( selpanel >= 0 ) {
		PanelState *keep = P;
		P = &panelstate [selpanel];
		MovePanelBy ( dx, dy );
		P = keep;
	}
	else {
		for ( size_t i = 0; i < selnames.size (); ++i ) EclMoveButtonBy ( (char *) selnames [i].c_str (), dx, dy );
		if ( !selnames.empty () ) ToolShift ( PidFromName ( selnames [0].c_str () ), dx, dy );
	}
	LayoutLoad ();
	std::map<std::string, LayoutEntry>::iterator found = layout.find ( selkey );
	if ( found == layout.end () ) { LayoutEntry z = { 0, 0, 0, 0 }; found = layout.insert ( std::make_pair ( selkey, z ) ).first; }
	if ( selpanel >= 0 ) {										// where the panel is now (see MouseUp)
		found->second.dx = panelstate [selpanel].rect.l - panelstate [selpanel].built.l;
		found->second.dy = panelstate [selpanel].rect.t - panelstate [selpanel].built.t;
	}
	else {
		found->second.dx += dx;
		found->second.dy += dy;
	}
	LayoutSave ();
	return true;
}

bool WindowLayoutNudgeKey ( int key, bool big )
{
	if ( !editmode || selkey.empty () ) return false;
	int step = big ? 10 : 1;
	switch ( key ) {
		case GCI_KEY_LEFT:  return WindowLayoutNudge ( -step, 0 );
		case GCI_KEY_RIGHT: return WindowLayoutNudge ( step, 0 );
		case GCI_KEY_UP:    return WindowLayoutNudge ( 0, -step );
		case GCI_KEY_DOWN:  return WindowLayoutNudge ( 0, step );
	}
	return false;
}

//
// Presets: whole layouts kept in windowlayout_<slot>.txt beside windowlayout.txt
//

static std::string PresetPath ( int slot )
{
	char name [64];
	snprintf ( name, sizeof ( name ), "windowlayout_%d.txt", slot );
	return std::string ( app->userpath ) + name;
}

bool WindowLayoutSavePreset ( int slot )
{
	if ( slot < 1 || slot > 9 ) return false;
	LayoutLoad ();
	std::ostringstream out;
	for ( std::map<std::string, LayoutEntry>::iterator i = layout.begin (); i != layout.end (); ++i )
		out << i->first << " " << i->second.dx << " " << i->second.dy << " " << i->second.dw << " " << i->second.dh << "\n";
	return RiAtomicWriteText ( PresetPath ( slot ), out.str () );
}

bool WindowLayoutHasPreset ( int slot )
{
	std::ifstream in ( PresetPath ( slot ).c_str () );
	return in.good ();
}

// The sidebar screen and the remote screen on show are built again, at the places the layout gives them
static void RebuildPanelsOnShow ()
{
	if ( !game || !game->IsRunning () ) return;
	InitPanels ();
	LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
	if ( li->InScreen () != SCREEN_NONE ) li->RunScreen ( li->InScreen (), li->screenindex );
	if ( PanelLive ( &panelstate [PANEL_REMOTE] ) ) {
		RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
		ri->RunScreen ( ri->currentscreenindex );
	}
}

bool WindowLayoutLoadPreset ( int slot )
{
	if ( slot < 1 || slot > 9 ) return false;
	std::ifstream in ( PresetPath ( slot ).c_str () );
	if ( !in.good () ) return false;
	LayoutLoad ();
	layout.clear ();
	std::string line;
	while ( std::getline ( in, line ) ) {
		std::istringstream ls ( line );
		std::string name;
		int dx, dy, dw = 0, dh = 0;
		if ( !( ls >> name >> dx >> dy ) || abs ( dx ) > WINDOWLAYOUT_LIMIT || abs ( dy ) > WINDOWLAYOUT_LIMIT ) continue;
		if ( !( ls >> dw >> dh ) || abs ( dw ) > WINDOWLAYOUT_LIMIT || abs ( dh ) > WINDOWLAYOUT_LIMIT ) dw = dh = 0;
		LayoutEntry e = { dx, dy, dw, dh };
		layout [name] = e;
	}
	LayoutSave ();
	RebuildPanelsOnShow ();							// so they take their new places
	selnames.clear ();
	selkey.clear ();
	return true;
}

// Which edges of a panel a press at (x, y) would resize: its corner grips, or the band just inside
// its frame (0 = none, the press moves it)
static int PanelEdgesAt ( const PanelState *ps, const char *name, int x, int y )
{
	if ( name && strcmp ( name, ps->grips [0] ) == 0 ) return EDGE_L | EDGE_B;
	if ( name && strcmp ( name, ps->grips [1] ) == 0 ) return EDGE_R | EDGE_B;
	Rect f = FrameOf ( ps );
	int e = 0;
	if ( x < f.l + WINDOWDRAG_EDGE ) e |= EDGE_L;
	else if ( x >= f.r - WINDOWDRAG_EDGE ) e |= EDGE_R;
	if ( y < f.t + WINDOWDRAG_EDGE ) e |= EDGE_T;
	else if ( y >= f.b - WINDOWDRAG_EDGE ) e |= EDGE_B;
	return e;
}

static int EdgeCursor ( int e )
{
	bool l = ( e & EDGE_L ) != 0, r = ( e & EDGE_R ) != 0, t = ( e & EDGE_T ) != 0, b = ( e & EDGE_B ) != 0;
	if ( ( l && t ) || ( r && b ) ) return GCI_CURSOR_RESIZE_NWSE;
	if ( ( r && t ) || ( l && b ) ) return GCI_CURSOR_RESIZE_NESW;
	if ( l || r ) return GCI_CURSOR_RESIZE_EW;
	if ( t || b ) return GCI_CURSOR_RESIZE_NS;
	return GCI_CURSOR_ARROW;
}

// The pointer shape for (x, y), the same rules the press follows: resize arrows on a window's edges
// and grips, the move pointer on its title bar, a text beam in text fields, a hand on anything that
// clicks, else the arrow. While a window is held, the shape of what is being done to it.
static int HoverCursor ( int x, int y )
{

	if ( armed ) {
		if ( resizeedges ) return EdgeCursor ( resizeedges );
		return dragging ? GCI_CURSOR_MOVE : presscursor;
	}

	char *name = EclGetButtonAtCoord ( x, y );
	Button *b = name ? EclGetButton ( name ) : NULL;
	if ( b && EclIsButtonEditable ( name ) ) return GCI_CURSOR_IBEAM;

	if ( game && game->IsRunning () ) {

		// a tool window: its grip, its right and bottom edges, its title bar
		if ( b && IsToolButton ( name ) ) {
			int pid = PidFromName ( name );
			if ( ToolGripName ( pid ) == name ) return GCI_CURSOR_RESIZE_NWSE;
			if ( CanDragFrom ( name ) ) {
				std::vector<std::string> names;
				ToolButtons ( pid, names );
				Rect box = { 0, 0, 0, 0 };
				bool any = false;
				for ( size_t i = 0; i < names.size (); ++i ) {
					Button *m = EclGetButton ( (char *) names [i].c_str () );
					if ( !m || m->width <= 0 || m->height <= 0 ) continue;
					if ( !any || m->x < box.l ) box.l = m->x;
					if ( !any || m->y < box.t ) box.t = m->y;
					if ( !any || m->x + m->width > box.r ) box.r = m->x + m->width;
					if ( !any || m->y + m->height > box.b ) box.b = m->y + m->height;
					any = true;
				}
				int e = 0;
				if ( any && x >= box.r - WINDOWDRAG_EDGE ) e |= EDGE_R;
				if ( any && y >= box.b - WINDOWDRAG_EDGE ) e |= EDGE_B;
				if ( e ) return EdgeCursor ( e );
				if ( any && y < box.t + WINDOWDRAG_TITLEBAND ) return GCI_CURSOR_MOVE;
			}
			return b->HasMouseUpFunction () ? GCI_CURSOR_HAND : GCI_CURSOR_ARROW;
		}

		// a panel: empty space in its frame, or one of its own buttons that does not take the press
		InitPanels ();
		for ( int i = PANEL_COUNT - 1; i >= 0; --i ) {
			PanelState *ps = &panelstate [i];
			if ( !PanelLive ( ps ) || !Inside ( FrameOf ( ps ), x, y ) ) continue;
			bool mine = !b;
			if ( b ) { PanelState *keep = P; P = ps; mine = IsPanelButton ( b ); P = keep; }
			if ( !mine ) continue;							// something else is in front: the dock, a tool
			if ( b && !CanDragFrom ( name ) ) break;		// a control of the window
			int e = PanelEdgesAt ( ps, name, x, y );
			if ( e ) return EdgeCursor ( e );
			if ( y < ps->rect.t + WINDOWDRAG_TITLEBAND ) return GCI_CURSOR_MOVE;
			break;
		}

	}

	if ( b && b->HasMouseUpFunction () ) return GCI_CURSOR_HAND;
	return GCI_CURSOR_ARROW;

}

void WindowDragMouseDown ( char *buttonname, int x, int y )
{

	armed = false;
	dragging = false;
	presscursor = HoverCursor ( x, y );

	// A window's own button, or empty space inside a window's frame (a glass window's margin, the
	// gap below a short list): either picks the window up, like a real desktop
	bool frame = false;
	if ( !buttonname || !FindWindow ( buttonname ) ) {
		dragispanel = false;
		dragkey.clear ();
		if ( buttonname || !FindPanelAt ( x, y ) ) return;
		frame = true;
	}
	NoteSelection ();

	// Click to front (main panels stay where they are in the stack)
	if ( !dragispanel )
		for ( int i = 0; i < nummembers; ++i )
			EclButtonBringToFront ( members [i] );

	if ( frame || CanDragFrom ( buttonname ) ) {
		armed = true;
		pressX = lastX = x;
		pressY = lastY = y;
		resizeedges = 0;
		resizetool = -1;
		if ( !dragispanel && nummembers > 0 ) {
			int pid = PidFromName ( members [0] );
			Rect box;
			if ( pid != -1 && ToolSync ( pid, &box ) ) {
				if ( buttonname && ToolGripName ( pid ) == buttonname ) resizeedges = EDGE_R | EDGE_B;
				else {
					if ( x >= box.r - WINDOWDRAG_EDGE ) resizeedges |= EDGE_R;
					if ( y >= box.b - WINDOWDRAG_EDGE ) resizeedges |= EDGE_B;
				}
				if ( resizeedges ) resizetool = pid;
			}
		}
		if ( dragispanel ) resizeedges = PanelEdgesAt ( P, buttonname, x, y );
	}

}

static void DragMove ( int x, int y );

void WindowDragMouseMove ( int x, int y )
{

	DragMove ( x, y );
	GciSetCursorShape ( HoverCursor ( x, y ) );

}

static void DragMove ( int x, int y )
{

	if ( !armed ) return;

	if ( !dragging ) {

		if ( abs ( x - pressX ) < WINDOWDRAG_THRESHOLD && abs ( y - pressY ) < WINDOWDRAG_THRESHOLD )
			return;

		dragging = true;
		if ( resizetool != -1 ) {
			toolstartdw = toolsizes [resizetool].dw;
			toolstartdh = toolsizes [resizetool].dh;
			game->GetInterface ()->GetTaskManager ()->SetTargetProgram ( -1 );
			return;
		}
		if ( resizeedges ) {
			dragstart.clear ();
			for ( int i = 0; i < nummembers; ++i ) {
				Button *mb = EclGetButton ( members [i] );
				if ( !mb || IsGrip ( mb->name ) ) continue;
				bool built = false;
				for ( size_t k = 0; k < P->orig.size () && !built; ++k ) built = P->orig [k].name == mb->name;
				if ( built ) continue;
				dragstart.push_back ( MakeGeom ( mb ) );
			}
			resizerect = P->rect;
		}

		// Bounding box of the window, so it can snap to the screen edges and stay reachable
		bool any = false;
		for ( int i = 0; i < nummembers; ++i ) {
			Button *mb = EclGetButton ( members [i] );
			if ( !mb ) continue;
			int mx, my, mw, mh;
			EndGeom ( mb, mx, my, mw, mh );					// a row sliding in counts where it stops
			if ( mw <= 0 || mh <= 0 || mx < 0 || my < 0 ) continue;	// hidden parts
			if ( !any || mx < startL ) startL = mx;
			if ( !any || my < startT ) startT = my;
			if ( !any || mx + mw  > startR ) startR = mx + mw;
			if ( !any || my + mh > startB ) startB = my + mh;
			any = true;
		}
		if ( dragispanel ) {								// and the frame the screen draws round it
			startL -= P->framex; startR += P->framex;
			startT -= P->framey; startB += P->framey;
		}
		appliedX = appliedY = 0;

		// Other windows, for snapping to their edges
		obstacles.clear ();
		if ( snapOn && game && game->IsRunning () ) {
			int dragpid = nummembers > 0 ? PidFromName ( members [0] ) : -1;
			for ( int t = 0; t < SvbNumTasks (); ++t ) {
				TaskWrapper *tw = SvbGetTaskWrapperAtIndex ( t );
				if ( !tw || tw->pid == dragpid ) continue;
				UplinkTask *ot = (UplinkTask *) tw->task;
				if ( !ot ) continue;
				EclStartRecording ();
				ot->MoveTo ( 0, 0, 0 );
				EclStopRecording ();
				Rect o = { 100000, 100000, -100000, -100000 };
				for ( int k = 0; k < EclGetNumRecorded (); ++k ) {
					Button *ob = EclGetButton ( EclGetRecorded (k) );
					if ( !ob ) continue;
					if ( ob->x < o.l ) o.l = ob->x;
					if ( ob->y < o.t ) o.t = ob->y;
					if ( ob->x + ob->width > o.r ) o.r = ob->x + ob->width;
					if ( ob->y + ob->height > o.b ) o.b = ob->y + ob->height;
				}
				if ( o.r > o.l ) obstacles.push_back ( o );
			}
			for ( int i = 0; i < PANEL_COUNT; ++i ) {
				if ( dragispanel && &panelstate [i] == P ) continue;
				if ( PanelLive ( &panelstate [i] ) && panelstate [i].rect.r > panelstate [i].rect.l )
					obstacles.push_back ( panelstate [i].rect );
			}
		}

		// A window that was glued to the pointer (picked up earlier) is put down by dragging it
		if ( game && game->IsRunning () )
			game->GetInterface ()->GetTaskManager ()->SetTargetProgram ( -1 );

	}

	int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
	int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );

	if ( resizetool != -1 ) {

		// A tool window: its right and bottom edges follow the pointer, from 60% of its own size
		// up to the screen's edge
		ToolSize &ts = toolsizes [resizetool];
		Rect box;
		int olddw = ts.dw, olddh = ts.dh;
		if ( !ToolSync ( resizetool, &box ) ) return;
		int bw = ( box.r - box.l ) - olddw, bh = ( box.b - box.t ) - olddh;		// its own size
		int dw = ( resizeedges & EDGE_R ) ? toolstartdw + ( x - pressX ) : toolstartdw;
		int dh = ( resizeedges & EDGE_B ) ? toolstartdh + ( y - pressY ) : toolstartdh;
		if ( dw < -bw * 40 / 100 ) dw = -bw * 40 / 100;
		if ( dh < -bh * 40 / 100 ) dh = -bh * 40 / 100;
		if ( screenw > 0 && box.l + bw + dw > screenw ) dw = screenw - box.l - bw;
		if ( screenh > 0 && box.t + bh + dh > screenh - reservedbottom ) dh = screenh - reservedbottom - box.t - bh;
		if ( dw > WINDOWLAYOUT_LIMIT ) dw = WINDOWLAYOUT_LIMIT;
		if ( dh > WINDOWLAYOUT_LIMIT ) dh = WINDOWLAYOUT_LIMIT;
		if ( dw == olddw && dh == olddh ) return;
		ts.dw = dw; ts.dh = dh;
		ToolSync ( resizetool );
		appliedX = 1;										// something changed: the release must not click
		return;

	}

	if ( resizeedges ) {

		// The dragged edges follow the pointer, snap like a moving window, and stop at the
		// screen and at the smallest size the panel can take.
		int dx = x - pressX, dy = y - pressY;
		Rect s = resizerect, n = s;
		if ( resizeedges & EDGE_L ) n.l += dx;
		if ( resizeedges & EDGE_R ) n.r += dx;
		if ( resizeedges & EDGE_T ) n.t += dy;
		if ( resizeedges & EDGE_B ) n.b += dy;

		if ( snapOn ) {
			std::vector<Rect> targets = obstacles;
			Rect scr = { 0, reservedtop, screenw, screenh - reservedbottom };
			targets.push_back ( scr );
			int bestX = WINDOWDRAG_SNAP + 1, bestY = WINDOWDRAG_SNAP + 1, snapX = 0, snapY = 0;
			int ex = ( resizeedges & EDGE_L ) ? n.l : n.r, ey = ( resizeedges & EDGE_T ) ? n.t : n.b;
			for ( size_t k = 0; k < targets.size (); ++k ) {
				int cx [2] = { targets [k].l, targets [k].r }, cy [2] = { targets [k].t, targets [k].b };
				for ( int c = 0; c < 2; ++c ) {
					if ( abs ( cx [c] - ex ) < bestX ) { bestX = abs ( cx [c] - ex ); snapX = cx [c]; }
					if ( abs ( cy [c] - ey ) < bestY ) { bestY = abs ( cy [c] - ey ); snapY = cy [c]; }
				}
			}
			if ( bestX <= WINDOWDRAG_SNAP && ( resizeedges & ( EDGE_L | EDGE_R ) ) ) { if ( resizeedges & EDGE_L ) n.l = snapX; else n.r = snapX; }
			if ( bestY <= WINDOWDRAG_SNAP && ( resizeedges & ( EDGE_T | EDGE_B ) ) ) { if ( resizeedges & EDGE_T ) n.t = snapY; else n.b = snapY; }
		}

		// The smallest box: a screen that does not lay itself out was drawn for its built size, so it
		// never gets narrower than that (its text would run into each other or out of the window), and
		// only as much shorter as its lists and text areas can give up; a list screen builds fewer rows.
		int minw = P->built.r - P->built.l;
		int minh = P->built.b - P->built.t - P->consumed;
		if ( P->rows ) minh = minh * WINDOWDRAG_MINPCT / 100;
		else {
			Flow flow;
			if ( BuildFlow ( P->orig, P->built, -1, flow ) ) minh -= (int) ( flow.total * 7 / 10 );
		}
		if ( P->native ) {								// the smallest box its screen works in
			minw = P->minw - ( ( P->box.r - P->box.l ) - ( P->built.r - P->built.l ) );
			minh = P->minh - ( ( P->box.b - P->box.t ) - ( P->built.b - P->built.t ) );
		}
		int fx = P->framex, fy = P->framey;				// the frame stays on screen too
		if ( screenw > 0 ) { if ( n.l < fx ) n.l = fx; if ( n.r > screenw - fx ) n.r = screenw - fx; }
		if ( screenh > 0 ) { if ( n.t < reservedtop + fy ) n.t = reservedtop + fy; if ( n.b > screenh - reservedbottom - fy ) n.b = screenh - reservedbottom - fy; }
		if ( n.r - n.l < minw ) { if ( resizeedges & EDGE_L ) n.l = n.r - minw; else n.r = n.l + minw; }
		if ( n.b - n.t < minh ) { if ( resizeedges & EDGE_T ) n.t = n.b - minh; else n.b = n.t + minh; }

		if ( n.l == P->rect.l && n.r == P->rect.r && n.t == P->rect.t && n.b == P->rect.b ) return;
		if ( P->native ) {								// it lays itself out again at the new size
			Rect b = { P->box.l + ( n.l - P->built.l ), P->box.t + ( n.t - P->built.t ),
					   P->box.r + ( n.r - P->built.r ), P->box.b + ( n.b - P->built.b ) };
			ClampNativeBox ( P, b );
			if ( b.l != P->box.l || b.t != P->box.t || b.r != P->box.r || b.b != P->box.b ) RebuildNativeIn ( P, b );
			appliedX = 1;
			return;
		}
		LayoutPanelInto ( n, &dragstart, resizerect );
		appliedX = 1;										// something changed: the release must not click
		return;

	}

	// Where the window should be: follow the pointer, snap to the screen edges and other windows,
	// and stay wholly on screen (the whole window moves as one, nothing is left behind or hidden).
	int wantX = x - pressX;
	int wantY = y - pressY;

	if ( screenw > 0 && screenh > 0 && startR > startL && startB > startT ) {

		int l = startL + wantX, r = startR + wantX;
		int t = startT + wantY, b = startB + wantY;

		if ( snapOn ) {
			// nearest edge within reach: the screen's, or another window's
			int bestX = WINDOWDRAG_SNAP + 1, bestY = WINDOWDRAG_SNAP + 1, shiftX = 0, shiftY = 0;
			std::vector<Rect> targets = obstacles;
			Rect scr = { 0, reservedtop, screenw, screenh - reservedbottom };
			targets.push_back ( scr );
			for ( size_t k = 0; k < targets.size (); ++k ) {
				int cx [4] = { targets [k].l - l, targets [k].r - l, targets [k].l - r, targets [k].r - r };
				int cy [4] = { targets [k].t - t, targets [k].b - t, targets [k].t - b, targets [k].b - b };
				for ( int c = 0; c < 4; ++c ) {
					if ( abs ( cx [c] ) < bestX ) { bestX = abs ( cx [c] ); shiftX = cx [c]; }
					if ( abs ( cy [c] ) < bestY ) { bestY = abs ( cy [c] ); shiftY = cy [c]; }
				}
			}
			if ( bestX <= WINDOWDRAG_SNAP ) wantX += shiftX;
			if ( bestY <= WINDOWDRAG_SNAP ) wantY += shiftY;
		}

		Rect start = { startL, startT, startR, startB };
		KeepOnScreen ( start, wantX, wantY );				// and never up under a menu bar

	}

	int dx = wantX - appliedX;
	int dy = wantY - appliedY;
	if ( dx == 0 && dy == 0 ) return;

	for ( int i = 0; i < nummembers; ++i ) {
		Button *mb = EclGetButton ( members [i] );		// one that has gone is skipped, and markers stay put
		if ( mb && !IsMarker ( mb ) ) EclMoveButtonBy ( members [i], dx, dy );
	}
	if ( !dragispanel && nummembers > 0 ) ToolShift ( PidFromName ( members [0] ), dx, dy );

	if ( dragispanel ) {
		P->rect.l += dx; P->rect.r += dx;
		P->rect.t += dy; P->rect.b += dy;
		SnapshotPlaced ( P );
	}

	appliedX = wantX;
	appliedY = wantY;

}

void WindowLayoutApply ( int pid )
{

	std::string tool;
	if ( !game || !game->IsRunning () || !TaskToolName ( pid, tool ) ) return;

	LayoutLoad ();
	std::map<std::string, LayoutEntry>::iterator it = layout.find ( tool );
	if ( it == layout.end () && reservedtop <= 0 ) return;

	// Any button of the window will do to find the rest: ask the window itself
	UplinkTask *task = (UplinkTask *) SvbGetTask ( pid );
	if ( !task ) return;

	std::vector<std::string> names;
	EclStartRecording ();
	task->MoveTo ( 0, 0, 0 );
	EclStopRecording ();
	for ( int i = 0; i < EclGetNumRecorded (); ++i )
		if ( EclGetButton ( EclGetRecorded (i) ) ) names.push_back ( EclGetRecorded (i) );

	// Older tools without a MoveTo of their own: their buttons are "<prefix> <pid>" / "<prefix>_xxx <pid>"
	if ( names.empty () ) {
		for ( int p = 0; nameprefixes [p]; ++p ) {
			size_t prefixlen = strlen ( nameprefixes [p] );
			for ( int i = 0; i < EclGetNumButtons (); ++i ) {
				Button *b = EclGetButtonAtIndex (i);
				if ( !b || !b->name || strncmp ( b->name, nameprefixes [p], prefixlen ) != 0 ) continue;
				if ( b->name [prefixlen] != ' ' && b->name [prefixlen] != '_' ) continue;
				if ( PidFromName ( b->name ) != pid ) continue;
				names.push_back ( b->name );
			}
			if ( !names.empty () ) break;
		}
	}

	int dx = it == layout.end () ? 0 : it->second.dx, dy = it == layout.end () ? 0 : it->second.dy;
	Rect box = { 0, 0, 0, 0 };
	bool any = false;
	for ( size_t i = 0; i < names.size (); ++i ) {
		Button *b = EclGetButton ( (char *) names [i].c_str () );
		if ( !b || b->width <= 0 || b->height <= 0 ) continue;
		if ( !any || b->x < box.l ) box.l = b->x;
		if ( !any || b->y < box.t ) box.t = b->y;
		if ( !any || b->x + b->width > box.r ) box.r = b->x + b->width;
		if ( !any || b->y + b->height > box.b ) box.b = b->y + b->height;
		any = true;
	}
	if ( any ) KeepOnScreen ( box, dx, dy );					// wholly on screen, below a menu bar
	for ( size_t i = 0; i < names.size (); ++i )
		EclMoveButtonBy ( (char *) names [i].c_str (), dx, dy );
	ToolShift ( pid, dx, dy );

	// and the size the player gave this kind of tool
	ToolSize &ts = toolsizes [pid];
	ts.dw = it == layout.end () ? 0 : it->second.dw;
	ts.dh = it == layout.end () ? 0 : it->second.dh;
	if ( ts.dw != 0 || ts.dh != 0 ) ToolSync ( pid );

}

static void MovePanelBy ( int dx, int dy )
{
	if ( dx == 0 && dy == 0 ) return;
	for ( std::set<std::string>::iterator n = P->members.begin (); n != P->members.end (); ++n ) {
		Button *b = EclGetButton ( (char *) n->c_str () );
		if ( b && !IsMarker ( b ) ) EclMoveButtonBy ( (char *) n->c_str (), dx, dy );	// markers stay put
	}
	P->rect.l += dx; P->rect.r += dx;
	P->rect.t += dy; P->rect.b += dy;
	SnapshotPlaced ( P );
}

static void KeepPanelsOnScreen ( bool grew );

// A strip that grows pushes the windows on show out of it; when one shrinks they go back toward where their
// screen (or the player) put them, as far as the strips still set allow (the shell turning off clears the top
// strip first: each step starts from that place, so the bottom strip still set for a moment leaves no trace)
void WindowLayoutSetReservedTop ( int px )
{
	if ( px < 0 ) px = 0;
	if ( px > 200 ) px = 200;
	bool grew = px > reservedtop;
	reservedtop = px;
	KeepPanelsOnScreen ( grew );
}

void WindowLayoutSetReservedBottom ( int px )
{
	if ( px < 0 ) px = 0;
	if ( px > 200 ) px = 200;
	if ( px == reservedbottom ) return;
	bool grew = px > reservedbottom;
	reservedbottom = px;
	KeepPanelsOnScreen ( grew );
}

int WindowLayoutReservedBottom ()
{
	return reservedbottom;
}

// Where a panel belongs: where its screen built it, plus the place the player gave it (windowlayout.txt)
static void PanelHome ( int &x, int &y )
{
	x = P->built.l; y = P->built.t;
	LayoutLoad ();
	std::map<std::string, LayoutEntry>::iterator it = layout.find ( PanelKey ( P->screen ) );
	if ( it != layout.end () ) { x += it->second.dx; y += it->second.dy; }
}

// Panels on show move inside the strips kept clear at once (see WindowLayoutSetReservedTop); native panels
// take the new box, which can be larger again
static void KeepPanelsOnScreen ( bool grew )
{
	InitPanels ();
	PanelState *keep = P;
	for ( int i = 0; i < PANEL_COUNT; ++i ) {			// panels on show move down at once
		P = &panelstate [i];
		if ( !PanelLive ( P ) ) continue;
		if ( P->native ) { RebuildPanel ( P ); continue; }		// it takes a box below the new top
		int kx = 0, ky = 0;
		if ( !grew ) {										// a strip went away: back home, as far as the others allow
			int hx, hy;
			PanelHome ( hx, hy );
			kx = hx - P->rect.l; ky = hy - P->rect.t;
		}
		KeepOnScreen ( FrameOf ( P ), kx, ky );
		MovePanelBy ( kx, ky );
	}
	P = keep;
}

int WindowLayoutReservedTop ()
{
	return reservedtop;
}

void WindowLayoutSetRemoteFrame ( int marginx, int marginy )
{
	InitPanels ();
	panelstate [PANEL_REMOTE].framex = marginx < 0 ? 0 : marginx;
	panelstate [PANEL_REMOTE].framey = marginy < 0 ? 0 : marginy;
}

void WindowLayoutPanelBox ( int &x, int &y, int &w, int &h, int minw, int minh )
{
	InitPanels ();
	PanelState *ps = building;
	if ( !ps || !game || !game->IsRunning () ) return;
	int code = ps == &panelstate [PANEL_LOCAL] ? game->GetInterface ()->GetLocalInterface ()->InScreen () : ps->kind;
	ps->native = true;
	Rect d = { x, y, x + w, y + h };
	ps->deflt = d;
	ps->minw = minw < 16 ? 16 : minw;
	ps->minh = minh < 16 ? 16 : minh;
	Rect r = d;
	if ( nativeoverride ) r = nativebox;
	else {
		LayoutLoad ();
		char key [64];
		snprintf ( key, sizeof ( key ), "%s%d", ps->keyprefix, code );
		std::map<std::string, LayoutEntry>::iterator it = layout.find ( key );
		if ( it != layout.end () ) {
			r.l += it->second.dx; r.r += it->second.dx + it->second.dw;
			r.t += it->second.dy; r.b += it->second.dy + it->second.dh;
		}
	}
	ClampNativeBox ( ps, r );
	ps->box = r;
	x = r.l; y = r.t; w = r.r - r.l; h = r.b - r.t;
}

static void PanelBegin ( int which, int kind )
{

	InitPanels ();
	P = &panelstate [which];
	P->kind = kind;
	P->consumed = 0;
	P->rows = false;
	P->cachedrows = -1;
	P->framex = P->framey = 0;					// the screen's Create sets its frame again if it draws one
	P->native = false;							// and asks for its box again if it lays itself out
	building = P;

	for ( int g = 0; g < 2; ++g )
		if ( EclGetButton ( (char *) P->grips [g] ) ) EclRemoveButton ( (char *) P->grips [g] );

	P->before.clear ();
	for ( int i = 0; i < EclGetNumButtons (); ++i ) {
		Button *m = EclGetButtonAtIndex ( i );
		if ( m && m->name ) P->before.insert ( m->name );
	}

}

// A panel was just built: note its buttons and put it back where the player last left it.
static void PanelApply ( int which, int screencode )
{

	InitPanels ();
	P = &panelstate [which];
	building = NULL;

	P->members.clear ();
	P->prefixes.clear ();
	P->placed.clear ();
	P->screen = screencode;
	bool any = false;
	for ( int i = 0; i < EclGetNumButtons (); ++i ) {
		Button *m = EclGetButtonAtIndex ( i );
		if ( !m || !m->name || P->before.count ( m->name ) || IsToolButton ( m->name ) ) continue;
		P->members.insert ( m->name );
		std::string prefix = NamePrefix ( m->name );
		if ( !prefix.empty () ) P->prefixes.insert ( prefix );
		int mx, my, mw, mh;
		EndGeom ( m, mx, my, mw, mh );						// a row still sliding in counts where it stops
		if ( mw <= 0 || mh <= 0 ) continue;					// markers draw nothing: not part of the box
		if ( !any || mx < P->rect.l ) P->rect.l = mx;
		if ( !any || my < P->rect.t ) P->rect.t = my;
		if ( !any || mx + mw > P->rect.r ) P->rect.r = mx + mw;
		if ( !any || my + mh > P->rect.b ) P->rect.b = my + mh;
		any = true;
	}
	P->before.clear ();
	for ( int i = 0; i < EclGetNumButtons (); ++i ) {		// everything else on screen now is not the panel's
		Button *m = EclGetButtonAtIndex ( i );
		if ( m && m->name && !P->members.count ( m->name ) ) P->before.insert ( m->name );
	}
	if ( !any ) { P->screen = -1; return; }

	P->built = P->rect;
	P->orig.clear ();
	for ( std::set<std::string>::iterator n = P->members.begin (); n != P->members.end (); ++n ) {
		Button *m = EclGetButton ( (char *) n->c_str () );
		if ( !m ) continue;
		P->orig.push_back ( MakeGeom ( m ) );
	}

	if ( !game || !game->IsRunning () ) return;

	// Corner grips to resize the panel by, in front of it
	for ( int g = 0; g < 2; ++g ) {
		EclRegisterButton ( 0, 0, WINDOWDRAG_GRIP, WINDOWDRAG_GRIP, (char *) "",
							UT ( "reimagined.ui.layout.resizegrip", "Drag to resize this panel" ), (char *) P->grips [g] );
		EclRegisterButtonCallbacks ( (char *) P->grips [g], GripDraw, NULL, NULL, button_highlight );
		P->members.insert ( P->grips [g] );
	}
	PlaceGrips ();

	if ( P->native ) {								// it built itself in the box the player gave it
		SnapshotPlaced ( P );
		return;
	}

	LayoutLoad ();
	std::map<std::string, LayoutEntry>::iterator it = layout.find ( PanelKey ( screencode ) );
	if ( it != layout.end () ) {
		const LayoutEntry &e = it->second;
		int dh = e.dh - P->consumed;					// the screen built part of the height itself, as more rows
		if ( e.dw == 0 && dh == 0 ) MovePanelBy ( e.dx, e.dy );
		else {
			Rect r = { P->built.l + e.dx, P->built.t + e.dy, P->built.r + e.dx + e.dw, P->built.b + e.dy + dh };
			LayoutPanelInto ( r, NULL, P->built );
		}
	}
	int kx = 0, ky = 0;											// wholly on screen, below a menu bar
	KeepOnScreen ( FrameOf ( P ), kx, ky );
	MovePanelBy ( kx, ky );

}

void WindowLayoutPanelBegin ()						{ PanelBegin ( PANEL_LOCAL, -1 ); }
void WindowLayoutApplyPanel ( int screencode )		{ PanelApply ( PANEL_LOCAL, screencode ); }
void WindowLayoutRemoteBegin ( int screenkind )		{ PanelBegin ( PANEL_REMOTE, screenkind ); }

// ReImagined: the remote screen's current box (follows drags and resizes), for the glass card behind it
bool WindowLayoutRemoteBox ( int &x, int &y, int &w, int &h )
{
	InitPanels ();
	const PanelState *ps = &panelstate [PANEL_REMOTE];
	if ( !PanelLive ( ps ) ) return false;
	x = ps->rect.l; y = ps->rect.t; w = ps->rect.r - ps->rect.l; h = ps->rect.b - ps->rect.t;
	return w > 0 && h > 0;
}

int WindowLayoutRemoteRows ( int baserows, int rowheight )
{

	InitPanels ();
	PanelState *ps = &panelstate [PANEL_REMOTE];
	if ( ps->kind == -1 || rowheight <= 0 || !game || !game->IsRunning () ) return baserows;
	if ( ps->cachedrows >= 0 && ps->cachedbase == baserows ) return ps->cachedrows;
	LayoutLoad ();
	char key [64];
	snprintf ( key, sizeof ( key ), "%s%d", ps->keyprefix, ps->kind );
	std::map<std::string, LayoutEntry>::iterator it = layout.find ( key );
	int extra = it == layout.end () ? 0 : it->second.dh / rowheight;
	int rows = baserows + extra;
	if ( rows < 3 ) rows = baserows < 3 ? baserows : 3;
	ps->consumed = ( rows - baserows ) * rowheight;
	ps->rows = true;
	ps->cachedbase = baserows;
	ps->cachedrows = rows;
	return rows;

}
void WindowLayoutApplyRemote ( int screenkind )
{
	InitPanels ();
	PanelState *rp = &panelstate [PANEL_REMOTE];
	// The glass drawn behind every server screen stays on screen too: sideways only (tall screens need all
	// the height, and the glass is cut at the menu bar strip). A screen that draws its own frame set it already.
	if ( rp->framex == 0 && rp->framey == 0 ) { rp->framex = RiRemoteGlassMargin (); rp->framey = RiRemoteGlassMarginY (); }	// ReImagined: window controls strip
	PanelApply ( PANEL_REMOTE, screenkind );
}

bool WindowLayoutSnapLock ()
{
	LayoutLoad ();
	return snapOn;
}

void WindowLayoutSetSnapLock ( bool on )
{
	LayoutLoad ();
	snapOn = on;
	LayoutSave ();
}

void WindowLayoutReset ()
{

	layout.clear ();
	layoutloaded = true;
	LayoutSave ();
	RebuildPanelsOnShow ();							// the windows on show go back too, not only the next ones

}

bool WindowDragMouseUp ()
{

	bool wasdragging = dragging;

	if ( dragging && resizetool != -1 ) {

		if ( !dragkey.empty () ) {
			LayoutLoad ();
			std::map<std::string, LayoutEntry>::iterator found = layout.find ( dragkey );
			if ( found == layout.end () ) { LayoutEntry z = { 0, 0, 0, 0 }; found = layout.insert ( std::make_pair ( dragkey, z ) ).first; }
			found->second.dw = toolsizes [resizetool].dw;
			found->second.dh = toolsizes [resizetool].dh;
			LayoutSave ();
		}

	}
	else if ( dragging && dragispanel && P->native && !dragkey.empty () && ( resizeedges || appliedX != 0 || appliedY != 0 ) ) {

		// A screen that lays itself out: remember its box and build it there
		SaveNative ( P, NativeBoxNow ( P ) );
		armed = false;
		dragging = false;
		resizeedges = 0;
		dragstart.clear ();
		RebuildPanel ( P );
		return true;

	}
	else if ( dragging && resizeedges && dragispanel && !dragkey.empty () ) {

		// The panel's whole box, relative to how the screen built it
		LayoutLoad ();
		LayoutEntry &o = layout [dragkey];
		o.dx = P->rect.l - P->built.l;
		o.dy = P->rect.t - P->built.t;
		o.dw = ( P->rect.r - P->rect.l ) - ( P->built.r - P->built.l );
		o.dh = ( P->rect.b - P->rect.t ) - ( P->built.b - P->built.t ) + P->consumed;
		int *v [4] = { &o.dx, &o.dy, &o.dw, &o.dh };
		for ( int k = 0; k < 4; ++k )
			if ( abs ( *v [k] ) > WINDOWLAYOUT_LIMIT ) *v [k] = *v [k] < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
		LayoutSave ();

		// A list screen fills the new height with more rows: build it again at its new size
		if ( P == &panelstate [PANEL_REMOTE] && P->rows && game && game->IsRunning () ) {
			armed = false;
			dragging = false;
			resizeedges = 0;
			dragstart.clear ();
			RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
			ri->RunScreen ( ri->currentscreenindex );
			return true;
		}

	}
	else if ( dragging && ( appliedX != 0 || appliedY != 0 ) && nummembers > 0 ) {

		// Remember the move for this kind of tool, on top of any earlier one
		if ( !dragkey.empty () ) {
			LayoutLoad ();
			std::map<std::string, LayoutEntry>::iterator found = layout.find ( dragkey );
			if ( found == layout.end () ) { LayoutEntry z = { 0, 0, 0, 0 }; found = layout.insert ( std::make_pair ( dragkey, z ) ).first; }
			LayoutEntry &o = found->second;
			if ( dragispanel ) {					// where the panel is now: an entry kept on screen earlier was not
				o.dx = P->rect.l - P->built.l;		// where it was drawn, and adding to it would drift
				o.dy = P->rect.t - P->built.t;
			}
			else {
				o.dx += appliedX;
				o.dy += appliedY;
			}
			if ( abs ( o.dx ) > WINDOWLAYOUT_LIMIT ) o.dx = o.dx < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
			if ( abs ( o.dy ) > WINDOWLAYOUT_LIMIT ) o.dy = o.dy < 0 ? -WINDOWLAYOUT_LIMIT : WINDOWLAYOUT_LIMIT;
			LayoutSave ();
		}

	}

	armed = false;
	dragging = false;
	resizeedges = 0;
	resizetool = -1;
	dragstart.clear ();

	return wasdragging;

}

int WindowDragCursorAt ( int x, int y )
{
	InitPanels ();
	PanelState *keep = P;
	int c = HoverCursor ( x, y );
	P = keep;
	return c;
}

bool WindowLayoutPanelInfo ( int which, std::string &key, int &x, int &y, int &w, int &h, bool &native )
{
	InitPanels ();
	if ( which < 0 || which >= PANEL_COUNT || !PanelLive ( &panelstate [which] ) ) return false;
	const PanelState *ps = &panelstate [which];
	char k [64];
	snprintf ( k, sizeof ( k ), "%s%d", ps->keyprefix, ps->screen );
	key = k;
	Rect f = FrameOf ( ps );
	x = f.l; y = f.t; w = f.r - f.l; h = f.b - f.t;
	native = ps->native;
	return true;
}

bool WindowLayoutPanelOffset ( int which, int &dx, int &dy )
{
	InitPanels ();
	if ( which < 0 || which >= PANEL_COUNT || !PanelLive ( &panelstate [which] ) ) return false;
	dx = panelstate [which].rect.l - panelstate [which].built.l;
	dy = panelstate [which].rect.t - panelstate [which].built.t;
	return true;
}

bool WindowLayoutPanelMembers ( int which, std::vector<std::string> &names )
{
	InitPanels ();
	names.clear ();
	if ( which < 0 || which >= PANEL_COUNT || !PanelLive ( &panelstate [which] ) ) return false;
	const PanelState *ps = &panelstate [which];
	for ( std::set<std::string>::const_iterator n = ps->members.begin (); n != ps->members.end (); ++n )
		if ( EclGetButton ( (char *) n->c_str () ) && !IsGrip ( n->c_str () ) ) names.push_back ( *n );
	return true;
}

bool WindowDragInProgress ()
{

	return dragging;

}
