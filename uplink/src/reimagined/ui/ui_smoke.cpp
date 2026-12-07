// ReImagined: smoke mode "ui".
//
//   uplink --smoketest=ui
//
// Drives the real mouse handlers (the same functions the window system calls) against
// Task Manager tool windows: raise on click, drag from several buttons of the window,
// a plain click that must not move anything, the Close button, and the program limit.

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "eclipse.h"
#include "vanbakel.h"
#include "gucci.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/sw_interface.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/ui/remoteglass.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/core/hudbuttons.h"
#include "app/serialise.h"
#include "game/data/data.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "options/options.h"
#include "reimagined/market/market_monitor.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );
void RiSmokeSpecialKey ( int key );

namespace {

const char *g_tool = "";

struct Pos { std::string name; int x, y; };

bool Fail ( std::string &error, const char *fmt, const char *a = "", const char *b = "" )
{
    char buf [256];
    snprintf ( buf, sizeof ( buf ), fmt, a, b );
    error = buf;
    return false;
}

// The buttons of a task window, as the window itself reports them (same method as windowdrag.cpp)
std::vector<Pos> Members ( int pid )
{
    std::vector<Pos> out;
    UplinkTask *task = (UplinkTask *) SvbGetTask ( pid );
    if ( !task ) return out;
    EclStartRecording ();
    task->MoveTo ( 0, 0, 0 );
    EclStopRecording ();
    for ( int i = 0; i < EclGetNumRecorded (); ++i ) {
        Button *b = EclGetButton ( EclGetRecorded ( i ) );
        if ( !b ) continue;
        Pos p; p.name = b->name; p.x = b->x; p.y = b->y;
        out.push_back ( p );
    }
    if ( !out.empty () ) return out;

    // A tool without MoveTo is found by its name prefix, as windowdrag.cpp does
    std::string prefix;
    for ( const char *c = g_tool; *c; ++c ) if ( *c != '_' ) prefix += (char) tolower ( (unsigned char) *c );
    for ( int i = EclGetNumButtons () - 1; i >= 0; --i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name || strncmp ( b->name, prefix.c_str (), prefix.size () ) != 0 ) continue;
        char sep = b->name [prefix.size ()];
        if ( sep != ' ' && sep != '_' ) continue;
        const char *sp = strrchr ( b->name, ' ' );
        if ( !sp || atoi ( sp + 1 ) != pid ) continue;
        Pos p; p.name = b->name; p.x = b->x; p.y = b->y;
        out.push_back ( p );
    }
    return out;
}

bool Moved ( const std::vector<Pos> &before, int dx, int dy, std::string &why )
{
    for ( size_t i = 0; i < before.size (); ++i ) {
        Button *b = EclGetButton ( (char *) before [i].name.c_str () );
        if ( !b ) { why = "button vanished: " + before [i].name; return false; }
        if ( b->x != before [i].x + dx || b->y != before [i].y + dy ) {
            char buf [200];
            snprintf ( buf, sizeof ( buf ), "%s moved by (%d,%d), expected (%d,%d)", before [i].name.c_str (),
                       b->x - before [i].x, b->y - before [i].y, dx, dy );
            why = buf;
            return false;
        }
    }
    return true;
}

// The box around a tool window's buttons (not its grip)
bool Box ( int pid, int &l, int &t, int &r, int &b )
{
    std::vector<Pos> m = Members ( pid );
    bool any = false;
    for ( size_t i = 0; i < m.size (); ++i ) {
        Button *bt = EclGetButton ( (char *) m [i].name.c_str () );
        if ( !bt || strncmp ( bt->name, "riwin_", 6 ) == 0 ) continue;
        if ( !any || bt->x < l ) l = bt->x;
        if ( !any || bt->y < t ) t = bt->y;
        if ( !any || bt->x + bt->width > r ) r = bt->x + bt->width;
        if ( !any || bt->y + bt->height > b ) b = bt->y + bt->height;
        any = true;
    }
    return any;
}

void Drag ( int x0, int y0, int x1, int y1 )
{
    RiSmokePassiveMouse ( x0, y0 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x0, y0 );
    RiSmokeMouseMove ( x0 + ( x1 - x0 ) / 3, y0 + ( y1 - y0 ) / 3 );
    RiSmokeMouseMove ( x1, y1 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x1, y1 );
}

int g_before = 0, g_pid = 0;

bool LaunchTool ( const char *tool, std::string &error )
{
    TaskManager *tm = game->GetInterface ()->GetTaskManager ();
    g_before = SvbNumTasks ();
    tm->RunSoftware ( (char *) tool, 1.0f );
    if ( SvbNumTasks () != g_before + 1 ) return Fail ( error, "%s did not start", tool );
    g_pid = SvbGetTaskWrapperAtIndex ( SvbNumTasks () - 1 )->pid;
    // a program just started may follow the pointer until it is put down
    tm->SetTargetProgram ( -1 );
    return true;
}

// Dragging snaps a window to the screen edges, so the exact-distance checks below start
// from a window in the middle of the screen.
static void CenterWindow ( const std::vector<Pos> &members )
{
    int l = 100000, t = 100000, r = -100000, bt = -100000;
    for ( size_t i = 0; i < members.size (); ++i ) {
        Button *b = EclGetButton ( (char *) members [i].name.c_str () );
        if ( !b ) continue;
        if ( b->x < l ) l = b->x;
        if ( b->y < t ) t = b->y;
        if ( b->x + b->width > r ) r = b->x + b->width;
        if ( b->y + b->height > bt ) bt = b->y + b->height;
    }
    if ( r < l ) return;
    int dx = 400 - ( l + r ) / 2, dy = 300 - ( t + bt ) / 2;
    for ( size_t i = 0; i < members.size (); ++i ) EclMoveButtonBy ( (char *) members [i].name.c_str (), dx, dy );
}

bool TestTool ( const char *tool, std::string &error )
{
    g_tool = tool;
    int before = g_before, pid = g_pid;

    std::vector<Pos> members = Members ( pid );
    if ( members.size () < 2 ) return Fail ( error, "%s has fewer than 2 buttons", tool );

    int candidates = 0, dragged = 0;
    std::string firstProblem;
    for ( size_t i = 0; i < members.size (); ++i ) {
        CenterWindow ( Members ( pid ) );
        Button *b = EclGetButton ( (char *) members [i].name.c_str () );
        if ( !b || b->width < 6 || b->height < 6 ) continue;
        if ( strstr ( b->name, "_close" ) ) continue;
        int cx = b->x + b->width / 2, cy = b->y + b->height / 2;
        char *top = EclGetButtonAtCoord ( cx, cy );
        if ( !top || strcmp ( top, b->name ) != 0 ) continue;      // covered by another button
        if ( EclIsButtonEditable ( b->name ) ) continue;
        ++candidates;

        std::vector<Pos> start = Members ( pid );
        int tasksbefore = SvbNumTasks ();
        int dx = 23, dy = 17;
        if ( cx + dx > 790 || cy + dy > 590 ) { dx = -23; dy = -17; }
        Drag ( cx, cy, cx + dx, cy + dy );

        std::string why;
        if ( SvbNumTasks () != tasksbefore ) return Fail ( error, "a drag on %s changed the number of running tasks", b->name );
        if ( Moved ( start, dx, dy, why ) ) ++dragged;
        else if ( !Moved ( start, 0, 0, why ) && !Moved ( start, dx, dy, why ) ) {
            std::string whymoved;
            Moved ( start, dx, dy, whymoved );
            return Fail ( error, "dragging from %s moved the window partly: %s", b->name, whymoved.c_str () );
        }
    }
    if ( dragged == 0 ) return Fail ( error, "no part of the %s window could drag it", tool );
    RiSmokeLog ( "ui: %s window %d buttons, dragged from %d of %d parts", tool, (int) members.size (), dragged, candidates );
    // The drag is remembered per kind of tool (windowlayout.txt in the profile folder)
    {
        std::string text, want = g_tool;
        for ( size_t k = 0; k < want.size (); ++k ) if ( want [k] == ' ' ) want [k] = '_';
        FILE *f = fopen ( ( std::string ( app->userpath ) + "windowlayout.txt" ).c_str (), "rb" );
        if ( f ) { char buf [512]; size_t n; while ( ( n = fread ( buf, 1, sizeof ( buf ), f ) ) > 0 ) text.append ( buf, n ); fclose ( f ); }
        if ( text.find ( want + " " ) == std::string::npos ) return Fail ( error, "the %s drag was not remembered in windowlayout.txt", tool );
    }

    // The remembered offset is applied when the tool is put to work again (both kinds of tool window)
    {
        std::string want = g_tool;
        for ( size_t k = 0; k < want.size (); ++k ) if ( want [k] == ' ' ) want [k] = '_';
        int odx = 0, ody = 0;
        FILE *f = fopen ( ( std::string ( app->userpath ) + "windowlayout.txt" ).c_str (), "rb" );
        if ( f ) {
            char line [256], name [128];
            int a, c;
            while ( fgets ( line, sizeof ( line ), f ) )
                if ( sscanf ( line, "%127s %d %d", name, &a, &c ) == 3 && want == name ) { odx = a; ody = c; }
            fclose ( f );
        }
        std::vector<Pos> start = Members ( pid );
        WindowLayoutApply ( pid );
        std::string why;
        if ( !Moved ( start, odx, ody, why ) ) return Fail ( error, "the remembered offset was not applied to the whole window: %s", why.c_str () );
        for ( size_t k = 0; k < start.size (); ++k ) EclMoveButtonBy ( (char *) start [k].name.c_str (), -odx, -ody );
    }


    // resize by the grip in the corner: the buttons are scaled into the new size, stay there while
    // the tool keeps working, and a drag back gives the tool its own size again
    {
        char gripname [64];
        snprintf ( gripname, sizeof ( gripname ), "riwin_tgrip %d", pid );
        WindowLayoutToolsTick ();
        Button *grip = EclGetButton ( gripname );
        if ( !grip ) return Fail ( error, "the %s window has no resize grip", tool );
        int l0, t0, r0, b0;
        if ( !Box ( pid, l0, t0, r0, b0 ) ) return Fail ( error, "the %s window has no buttons", tool );
        int gx = grip->x + grip->width / 2, gy = grip->y + grip->height / 2;
        Drag ( gx, gy, gx + 60, gy + 12 );
        int l1, t1, r1, b1;
        Box ( pid, l1, t1, r1, b1 );
        char got [128];
        snprintf ( got, sizeof ( got ), "%d,%d-%d,%d -> %d,%d-%d,%d", l0, t0, r0, b0, l1, t1, r1, b1 );
        if ( l1 != l0 || t1 != t0 || abs ( ( r1 - l1 ) - ( r0 - l0 ) - 60 ) > 1 || abs ( ( b1 - t1 ) - ( b0 - t0 ) - 12 ) > 1 )
            return Fail ( error, "resizing the tool window by its grip gave %s", got );
        for ( int k = 0; k < 3; ++k ) { SvbCycle ( 5 ); WindowLayoutToolsTick (); }
        int l2, t2, r2, b2;
        Box ( pid, l2, t2, r2, b2 );
        if ( r2 > r1 + 1 || b2 > b1 + 1 || l2 < l1 - 1 || t2 < t1 - 1 ) return Fail ( error, "the resized tool window grew out of its size while working (%s)", got );
        grip = EclGetButton ( gripname );
        if ( !grip ) return Fail ( error, "the resize grip went away" );
        gx = grip->x + grip->width / 2; gy = grip->y + grip->height / 2;
        Drag ( gx, gy, gx - 60, gy - 12 );
        int l3, t3, r3, b3;
        Box ( pid, l3, t3, r3, b3 );
        if ( abs ( ( r3 - l3 ) - ( r0 - l0 ) ) > 1 || abs ( ( b3 - t3 ) - ( b0 - t0 ) ) > 1 ) return Fail ( error, "a drag back did not give the tool window its size again (%s)", got );
        WindowLayoutReset ();
    }

    // a plain click on a part must not move anything
    {
        std::vector<Pos> start = Members ( pid );
        Button *b = EclGetButton ( (char *) start [0].name.c_str () );
        int cx = b->x + b->width / 2, cy = b->y + b->height / 2;
        RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
        RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );
        std::string why;
        if ( !Moved ( start, 0, 0, why ) ) return Fail ( error, "a plain click moved a window: %s", why.c_str () );
    }

    // Close
    char closename [64];
    snprintf ( closename, sizeof ( closename ), "%s_close %d", "", pid );
    for ( size_t i = 0; i < members.size (); ++i )
        if ( strstr ( members [i].name.c_str (), "_close " ) ) { snprintf ( closename, sizeof ( closename ), "%s", members [i].name.c_str () ); break; }
    Button *close = EclGetButton ( closename );
    if ( close ) {
        int cx = close->x + close->width / 2, cy = close->y + close->height / 2;
        RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
        RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );
        if ( SvbNumTasks () != before ) return Fail ( error, "the Close button of %s did not close the task", tool );
        if ( !Members ( pid ).empty () ) return Fail ( error, "buttons of %s are left after Close", tool );
    }
    else {
        SvbRemoveTask ( pid );
    }
    return true;
}

// The sidebar panel can be dragged as a whole, and remembers where it was put.
// Resize the status panel by its bottom-left grip: the background follows the corner, every
// button stays inside the new box, and a rebuild brings back the same size.
bool TestResize ( LocalInterface *li, std::string &error )
{
    Button *grip = EclGetButton ( (char *) "riwin_grip_l" );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( !grip || !bg ) return Fail ( error, "the status panel has no resize grip" );
    int l = bg->x, t = bg->y, w = bg->width, h = bg->height;
    std::vector<Pos> heights;                               // short rows keep their height (auto anchors)
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( !m || !m->name || strncmp ( m->name, "status", 6 ) != 0 || m->height >= 40 ) continue;
        Pos ps; ps.name = m->name; ps.x = m->width; ps.y = m->height;
        heights.push_back ( ps );
    }
    int gx = grip->x + grip->width / 2, gy = grip->y + grip->height / 2;
    char *top = EclGetButtonAtCoord ( gx, gy );
    if ( !top || strcmp ( top, "riwin_grip_l" ) != 0 ) return Fail ( error, "the resize grip is covered by %s", top ? top : "nothing" );

    Drag ( gx, gy, gx - 60, gy + 20 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "the background went away during a resize" );
    char got [128];
    snprintf ( got, sizeof ( got ), "%d,%d %dx%d -> %d,%d %dx%d", l, t, w, h, bg->x, bg->y, bg->width, bg->height );
    int sh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int room = sh - WindowLayoutReservedBottom () - ( t + h );   // it stops at the dock
    int grow = room < 20 ? ( room > 0 ? room : 0 ) : 20;
    if ( bg->x != l - 60 || bg->y != t || bg->width != w + 60 || bg->height != h + grow )
        return Fail ( error, "resizing from the bottom-left grip gave %s", got );
    if ( bg->y + bg->height > sh - WindowLayoutReservedBottom () )
        return Fail ( error, "resizing stretched the panel under the dock (%s)", got );
    int nl = bg->x, nt = bg->y, nw = bg->width, nh = bg->height;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( !m || !m->name || strncmp ( m->name, "status", 6 ) != 0 ) continue;
        if ( m->x < nl - 2 || m->y < nt - 2 || m->x + m->width > nl + nw + 2 || m->y + m->height > nt + nh + 2 )
            return Fail ( error, "%s is outside the resized panel (%s)", m->name, got );
    }

    for ( size_t i = 0; i < heights.size (); ++i ) {
        Button *m = EclGetButton ( (char *) heights [i].name.c_str () );
        if ( m && m->height != heights [i].y ) return Fail ( error, "%s changed height in a resize (%s)", heights [i].name.c_str (), got );
    }

    li->RunScreen ( SCREEN_STATUS, -1 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->x != nl || bg->y != nt || bg->width != nw || bg->height != nh )
        return Fail ( error, "the resized panel came back at another size (%s)", got );
    grip = EclGetButton ( (char *) "riwin_grip_r" );
    if ( !grip || grip->x + grip->width != nl + nw || grip->y + grip->height != nt + nh )
        return Fail ( error, "the right grip is not at the corner of the rebuilt panel" );

    // too small: stops at the smallest size
    gx = grip->x + grip->width / 2; gy = grip->y + grip->height / 2;
    Drag ( gx, gy, gx - 400, gy - 400 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->width < w / 2 || bg->height < h / 2 ) return Fail ( error, "a panel could be shrunk below its smallest size" );
    return true;
}

int CountPrefix ( const char *prefix )
{
    int n = 0;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( m && m->name && strncmp ( m->name, prefix, strlen ( prefix ) ) == 0 ) ++n;
    }
    return n;
}

// The remote screen is a panel too: InterNIC's link list made taller by its grip is built
// again with more rows (not stretched), and comes back with them.
bool TestRemote ( std::string &error )
{
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) IP_INTERNIC );
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( !comp ) return Fail ( error, "no InterNIC" );
    int index = -1;
    for ( int i = 0; i < comp->screens.Size () && index < 0; ++i )
        if ( comp->screens.ValidIndex ( i ) && comp->screens.GetData ( i )->GetOBJECTID () == OID_LINKSSCREEN ) index = i;
    if ( index < 0 ) return Fail ( error, "InterNIC has no link list" );
    Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
    c->Disconnect (); c->Reset (); c->AddVLocation ( comp->ip ); c->Connect ();
    RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
    ri->RunNewLocation ();
    ri->RunScreen ( index, comp );

    int rows = CountPrefix ( "linksscreen_link " );
    Button *grip = EclGetButton ( (char *) "riwin_rgrip_r" );
    if ( rows < 3 || !grip ) return Fail ( error, "the link list has no rows or no resize grip" );
    int gx = grip->x + grip->width / 2, gy = grip->y + grip->height / 2;
    Drag ( gx, gy, gx, gy - 61 );
    int fewer = CountPrefix ( "linksscreen_link " );
    char got [96];
    snprintf ( got, sizeof ( got ), "%d rows, then %d", rows, fewer );
    if ( fewer != rows - 4 ) return Fail ( error, "a shorter link list should have 4 rows fewer (%s)", got );
    Button *row = EclGetButton ( (char *) "linksscreen_link 1" );
    Button *row0 = EclGetButton ( (char *) "linksscreen_link 0" );
    if ( !row || !row0 || row->y - row0->y != 15 ) return Fail ( error, "the rows of a resized link list are not 15 pixels apart" );
    ri->RunScreen ( index, comp );
    if ( CountPrefix ( "linksscreen_link " ) != fewer ) return Fail ( error, "the link list lost its size when opened again (%s)", got );
    WindowLayoutReset ();
    ri->RunScreen ( index, comp );
    if ( CountPrefix ( "linksscreen_link " ) != rows ) return Fail ( error, "Reset windows did not bring the rows back (%s)", got );

    // A strip kept clear at the top (a menu bar): the screen moves below it at once, is built
    // below it, and a drag stops at it
    Button *title = EclGetButton ( (char *) "linksscreen_maintitle" );
    if ( !title || title->y >= 100 ) return Fail ( error, "the link list title is not near the top" );
    WindowLayoutSetReservedTop ( 100 );
    title = EclGetButton ( (char *) "linksscreen_maintitle" );
    bool below = title && title->y >= 100;
    ri->RunScreen ( index, comp );
    title = EclGetButton ( (char *) "linksscreen_maintitle" );
    bool rebuilt = title && title->y >= 100;
    int tx = title ? title->x + 10 : 0, ty = title ? title->y + 5 : 0;
    if ( title ) Drag ( tx, ty, tx, ty - 80 );
    title = EclGetButton ( (char *) "linksscreen_maintitle" );
    bool stopped = title && title->y >= 100;
    WindowLayoutSetReservedTop ( 0 );
    WindowLayoutReset ();
    if ( !below ) return Fail ( error, "the remote screen did not move below the reserved top" );
    if ( !rebuilt ) return Fail ( error, "the remote screen was built under the reserved top" );
    if ( !stopped ) return Fail ( error, "a drag took the remote screen under the reserved top" );

    // Strips that go away (the ZephyrOS shell turned off, which clears the top strip first) put the window
    // back where its screen built it: with the bottom strip still set for a moment it used to be pushed up
    // under the classic HUD's top bar, and left where the shell had it, a tall window covered the classic
    // toolbar. The window is too tall for both strips here, so the top one holds it while they are set.
    int savedTop = WindowLayoutReservedTop (), savedBottom = WindowLayoutReservedBottom ();
    WindowLayoutSetReservedTop ( 0 );
    WindowLayoutSetReservedBottom ( 0 );
    ri->RunScreen ( index, comp );
    std::string pkey;
    int px = 0, py = 0, pw = 0, ph = 0;
    bool pnative = false;
    if ( !WindowLayoutPanelInfo ( 1, pkey, px, py, pw, ph, pnative ) ) return Fail ( error, "the remote screen is not a panel on show" );
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int strip = screenh - 22 - ph + 10;
    if ( strip > 0 && strip <= 200 ) {
        title = EclGetButton ( (char *) "linksscreen_maintitle" );
        int yHome = title ? title->y : -1;
        WindowLayoutSetReservedTop ( 22 );
        WindowLayoutSetReservedBottom ( strip );
        title = EclGetButton ( (char *) "linksscreen_maintitle" );
        int yOn = title ? title->y : -1;
        WindowLayoutSetReservedTop ( 0 );
        WindowLayoutSetReservedBottom ( 0 );
        title = EclGetButton ( (char *) "linksscreen_maintitle" );
        int yOff = title ? title->y : -1;
        WindowLayoutSetReservedTop ( savedTop );
        WindowLayoutSetReservedBottom ( savedBottom );
        WindowLayoutReset ();
        char moved [128];
        snprintf ( moved, sizeof ( moved ), "title y %d before the strips, %d with them, %d after", yHome, yOn, yOff );
        if ( yHome < 0 || yOn < 0 || yOff != yHome ) return Fail ( error, "turning the strips off did not put the remote screen back (%s)", moved );
    } else {
        WindowLayoutSetReservedTop ( savedTop );
        WindowLayoutSetReservedBottom ( savedBottom );
    }
    return true;
}

// The frosted glass behind a server menu stays whole when the window is dragged into the top-left corner: the
// window stops where its glass meets the screen edge and the menu bar strip, not where its buttons do (the title
// used to end up outside the glass, at the screen edge)
bool TestGlassEdge ( std::string &error )
{
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) IP_INTERNIC );
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( !comp ) return Fail ( error, "no InterNIC" );
    int index = -1;
    for ( int i = 0; i < comp->screens.Size () && index < 0; ++i )
        if ( comp->screens.ValidIndex ( i ) && comp->screens.GetData ( i )->GetOBJECTID () == OID_MENUSCREEN ) index = i;
    if ( index < 0 ) return Fail ( error, "InterNIC has no menu screen" );
    RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
    WindowLayoutReset ();
    ri->RunScreen ( index, comp );
    int x = 0, y = 0, w = 0, h = 0;
    if ( !WindowLayoutRemoteBox ( x, y, w, h ) ) return Fail ( error, "the InterNIC menu is not a window" );
    int gx = -1, gy = -1;
    for ( int py = y; py < y + 40 && gx < 0; py += 2 )
        for ( int px = x + 20; px < x + w - 20 && gx < 0; px += 4 )
            if ( WindowDragCursorAt ( px, py ) == GCI_CURSOR_MOVE ) { gx = px; gy = py; }
    if ( gx < 0 ) return Fail ( error, "no point on the InterNIC menu's top strip starts a move" );
    Drag ( gx, gy, gx - 800, gy - 800 );
    int l = 0, t = 0, r = 0, b = 0;
    bool glass = RiRemoteGlassRect ( l, t, r, b );
    if ( !glass && !WindowLayoutRemoteBox ( l, t, r, b ) ) return Fail ( error, "the InterNIC menu went away in the drag" );
    if ( !glass ) { r += l; b += t; }
    char got [128];
    snprintf ( got, sizeof ( got ), "%s (%d,%d)-(%d,%d), menu bar strip %d", glass ? "glass" : "window", l, t, r, b, WindowLayoutReservedTop () );
    int bx = 0, by = 0, bw = 0, bh = 0;
    WindowLayoutRemoteBox ( bx, by, bw, bh );
    WindowLayoutReset ();
    if ( l < 0 || by < WindowLayoutReservedTop () ) return Fail ( error, "a drag into the corner pushed the server window's glass off screen: %s", got );
    return true;
}

// Layout edit mode: Ops > Edit layout shows the bar, a click selects the status panel, the arrow
// keys nudge it a pixel at a time, and a preset brings the nudged layout back after a reset.
bool TestEdit ( std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( SCREEN_STATUS, -1 );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "no status panel for the edit mode test" );
    if ( !RiHudActivate ( "ri_ui_editlayout" ) || !WindowLayoutEditMode () || !EclGetButton ( (char *) "ri_layoutedit_bar" ) )
        return Fail ( error, "Edit layout did not show the layout bar" );
    int x0 = bg->x, y0 = bg->y;
    int px = bg->x + bg->width / 2, py = bg->y + bg->height / 2;
    char *top = EclGetButtonAtCoord ( px, py );
    RiSmokePassiveMouse ( px, py );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, px, py );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, px, py );
    std::string label; int sx, sy, sw, sh;
    if ( !WindowLayoutSelection ( label, sx, sy, sw, sh ) ) return Fail ( error, "a click on the status panel (%s) did not select it", top ? top : "nothing" );
    RiSmokeSpecialKey ( GCI_KEY_RIGHT ); RiSmokeSpecialKey ( GCI_KEY_RIGHT ); RiSmokeSpecialKey ( GCI_KEY_RIGHT );
    RiSmokeSpecialKey ( GCI_KEY_UP );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->x != x0 + 3 || bg->y != y0 - 1 ) return Fail ( error, "the arrow keys did not nudge the panel by single pixels" );
    if ( !WindowLayoutSavePreset ( 1 ) ) return Fail ( error, "saving preset 1 failed" );
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_STATUS, -1 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->x != x0 ) return Fail ( error, "Reset windows did not put the panel back" );
    if ( !WindowLayoutLoadPreset ( 1 ) ) return Fail ( error, "loading preset 1 failed" );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->x != x0 + 3 || bg->y != y0 - 1 ) {
        char got [96];
        snprintf ( got, sizeof ( got ), "%d,%d, wanted %d,%d", bg ? bg->x : -1, bg ? bg->y : -1, x0 + 3, y0 - 1 );
        return Fail ( error, "preset 1 did not bring the nudged panel back (%s)", got );
    }
    RiHudActivate ( "ri_ui_editlayout" );
    if ( WindowLayoutEditMode () || EclGetButton ( (char *) "ri_layoutedit_bar" ) ) return Fail ( error, "Edit layout did not turn the mode off" );
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_NONE, -1 );
    return true;
}

bool TestPanel ( std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( SCREEN_NONE, -1 );
    std::vector<std::string> before;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( m && m->name ) before.push_back ( m->name );
    }
    li->RunScreen ( SCREEN_STATUS, -1 );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "the status panel has no background" );

    // the buttons the status screen built, and where they are now
    std::vector<Pos> inside;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( !m || !m->name ) continue;
        bool old = false;
        for ( size_t k = 0; k < before.size () && !old; ++k ) old = before [k] == m->name;
        if ( old ) continue;
        Pos ps; ps.name = m->name; ps.x = m->x; ps.y = m->y;
        inside.push_back ( ps );
    }
    if ( inside.size () < 3 ) return Fail ( error, "the status panel has fewer than 3 buttons" );

    // a point where the background itself is on top, away from the edges (those resize it)
    int px = -1, py = -1;
    for ( int y = bg->y + 12; y < bg->y + bg->height - 12 && px < 0; y += 6 )
        for ( int x = bg->x + 12; x < bg->x + bg->width - 12; x += 6 ) {
            char *top = EclGetButtonAtCoord ( x, y );
            if ( top && strcmp ( top, "localint_background" ) == 0 ) { px = x; py = y; break; }
        }
    if ( px < 0 ) return Fail ( error, "no free spot on the status panel to drag from" );

    Drag ( px, py, px - 40, py + 30 );

    std::string why;
    // ReImagined: with the ZephyrOS menu bar on, the panel is kept clear of the bar and the dock, so the
    // vertical move may differ from the drag; every button of the panel must still move together.
    Button *first = EclGetButton ( (char *) inside [0].name.c_str () );
    int movedY = first ? first->y - inside [0].y : 30;
    if ( movedY < 0 || movedY > 30 ) movedY = 30;				// 0 when it already sits on the dock
    if ( !Moved ( inside, -40, movedY, why ) ) return Fail ( error, "dragging the status panel moved it partly: %s", why.c_str () );

    std::string text;
    FILE *f = fopen ( ( std::string ( app->userpath ) + "windowlayout.txt" ).c_str (), "rb" );
    if ( f ) { char buf [512]; size_t n; while ( ( n = fread ( buf, 1, sizeof ( buf ), f ) ) > 0 ) text.append ( buf, n ); fclose ( f ); }
    if ( text.find ( "panel_" ) == std::string::npos ) return Fail ( error, "the panel drag was not remembered" );

    // rebuilding the screen puts it back where it was left
    li->RunScreen ( SCREEN_STATUS, -1 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "the status panel did not come back" );
    for ( size_t i = 0; i < inside.size (); ++i ) {
        Button *m = EclGetButton ( (char *) inside [i].name.c_str () );
        if ( m && ( m->x != inside [i].x - 40 || m->y != inside [i].y + movedY ) ) return Fail ( error, "%s came back at the wrong place after a rebuild", inside [i].name.c_str () );
    }
    if ( !TestResize ( li, error ) ) return false;
    WindowLayoutReset ();
    // close it again: the save/load round trip that follows starts from a plain screen
    li->RunScreen ( SCREEN_NONE, -1 );
    return true;
}

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int ScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

// The centre of a button, if it is the one on top there (a grip under the dock cannot be used)
bool Centre ( const char *name, int &x, int &y )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b ) return false;
    x = b->x + b->width / 2; y = b->y + b->height / 2;
    char *top = EclGetButtonAtCoord ( x, y );
    return top && strcmp ( top, name ) == 0;
}

// Every button of the family 'prefix' that is on screen lies inside the box (2 px slack)
bool AllInside ( const char *prefix, int l, int t, int r, int b, std::string &why )
{
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( !m || !m->name || strncmp ( m->name, prefix, strlen ( prefix ) ) != 0 ) continue;
        if ( m->width <= 0 || m->height <= 0 || m->x < 0 || m->y < 0 ) continue;
        if ( m->x < l - 2 || m->y < t - 2 || m->x + m->width > r + 2 || m->y + m->height > b + 2 ) {
            char buf [200];
            snprintf ( buf, sizeof ( buf ), "%s at %d,%d %dx%d is outside %d,%d-%d,%d", m->name, m->x, m->y, m->width, m->height, l, t, r, b );
            why = buf;
            return false;
        }
    }
    return true;
}

// The Market Monitor inside its window: every part inside the background, every row above the status line
bool MarketInside ( std::string &why )
{
    Button *bg = EclGetButton ( (char *) "localint_background" );
    Button *status = EclGetButton ( (char *) "ri_b5_status" );
    if ( !bg || !status ) { why = "the market monitor has no background or status line"; return false; }
    if ( !AllInside ( "ri_b5_", bg->x, bg->y, bg->x + bg->width, bg->y + bg->height, why ) ) return false;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( !m || !m->name ) continue;
        bool row = strncmp ( m->name, "ri_b5_label ", 12 ) == 0 || strncmp ( m->name, "ri_b5_value ", 12 ) == 0 || strcmp ( m->name, "ri_b5_graph" ) == 0;
        if ( row && m->y + m->height > status->y ) { why = std::string ( m->name ) + " runs into the status line"; return false; }
    }
    return true;
}

int ShownRows () { return CountPrefix ( "ri_b5_label " ); }

// The Market Monitor lays itself out in the box it is given (it is never stretched): shrunk to its
// smallest and grown to the whole screen through its grip, every row stays inside the window above
// the status line, a page longer than the window scrolls, and the size is kept when it opens again.
bool TestMarket ( std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_RI_MARKET, -1 );
    std::string key, why;
    int x, y, w, h;
    bool native = false;
    if ( !WindowLayoutPanelInfo ( 0, key, x, y, w, h, native ) || !native ) return Fail ( error, "the market monitor does not lay itself out (%s)", key.c_str () );
    if ( !MarketInside ( why ) ) return Fail ( error, "market monitor at its default size: %s", why.c_str () );

    // a company's details: a page longer than the window will be once it is shrunk
    Button *company = NULL;
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *m = EclGetButtonAtIndex ( i );
        if ( m && m->name && strncmp ( m->name, "ri_b5_label ", 12 ) == 0 && m->HasMouseUpFunction () ) company = m;
    }
    int cx, cy;
    if ( !company || !Centre ( company->name, cx, cy ) ) return Fail ( error, "no clickable row on the market monitor" );
    RiSmokePassiveMouse ( cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );

    // smallest: the bottom-right grip dragged far up and left
    int gx, gy;
    if ( !Centre ( "riwin_grip_r", gx, gy ) ) return Fail ( error, "the market monitor's resize grip is missing or covered" );
    Drag ( gx, gy, gx - 2000, gy - 2000 );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "the market monitor closed while it was resized" );
    char got [96];
    snprintf ( got, sizeof ( got ), "%dx%d", bg->width, bg->height );
    if ( bg->width > 260 || bg->height > 160 ) return Fail ( error, "the market monitor did not shrink to its smallest size (%s)", got );
    if ( bg->width < 200 || bg->height < 100 ) return Fail ( error, "the market monitor shrank below its smallest size (%s)", got );
    if ( !MarketInside ( why ) ) return Fail ( error, "smallest market monitor: %s", why.c_str () );
    int small = ShownRows ();

    // the long page scrolls instead of running out of the window
    Button *down = EclGetButton ( (char *) "ri_b5_down" );
    if ( !down || strcmp ( down->caption, "v" ) != 0 ) return Fail ( error, "a page longer than the smallest window shows no way down" );
    Button *first = EclGetButton ( (char *) "ri_b5_label 0" );
    std::string before = first ? first->caption : "";
    if ( !Centre ( "ri_b5_down", cx, cy ) ) return Fail ( error, "the scroll arrow is covered" );
    RiSmokePassiveMouse ( cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );
    if ( EclGetButton ( (char *) "ri_b5_label 0" ) ) return Fail ( error, "scrolling down left the first row of the page on show (%s)", before.c_str () );
    if ( !MarketInside ( why ) ) return Fail ( error, "scrolled market monitor: %s", why.c_str () );
    if ( !Centre ( "ri_b5_page", cx, cy ) ) return Fail ( error, "no way back to the overview" );
    RiSmokePassiveMouse ( cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );

    // largest: dragged by its title into the top-left corner, then the grip to the bottom-right corner
    if ( !Centre ( "ri_b5_title", cx, cy ) ) return Fail ( error, "the market monitor's title is covered" );
    Drag ( cx, cy, cx - 2000, cy - 2000 );
    if ( !EclGetButton ( (char *) "ri_b5_title" ) ) return Fail ( error, "dragging the title closed the market monitor" );
    if ( !Centre ( "riwin_grip_r", gx, gy ) ) return Fail ( error, "the market monitor's resize grip is covered after the move" );
    Drag ( gx, gy, gx + 2000, gy + 2000 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "the market monitor closed while it was resized" );
    snprintf ( got, sizeof ( got ), "%d,%d %dx%d (screen %dx%d)", bg->x, bg->y, bg->width, bg->height, ScreenW (), ScreenH () );
    int top = WindowLayoutReservedTop ();
    if ( bg->x != 0 || bg->y != top || bg->x + bg->width != ScreenW () || bg->y + bg->height != ScreenH () - WindowLayoutReservedBottom () )
        return Fail ( error, "the market monitor did not grow to fill the screen: %s", got );
    if ( !MarketInside ( why ) ) return Fail ( error, "largest market monitor: %s", why.c_str () );
    if ( ShownRows () <= small ) return Fail ( error, "the largest market monitor shows no more rows than the smallest (%s)", got );

    // the size is kept
    int l = bg->x, t = bg->y, bw = bg->width, bh = bg->height;
    li->RunScreen ( SCREEN_NONE, -1 );
    if ( EclGetButton ( (char *) "localint_background" ) ) return Fail ( error, "closing the market monitor left its window background behind (%s)", got );
    li->RunScreen ( SCREEN_RI_MARKET, -1 );
    bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg || bg->x != l || bg->y != t || bg->width != bw || bg->height != bh ) return Fail ( error, "the market monitor came back at another size (%s)", got );
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_NONE, -1 );
    return true;
}

// A moved panel whose screen makes buttons later (a list refilled, a page changed) gets them where
// the panel is now: a new button of the status screen, and one it builds again, at its own place.
bool TestFollow ( std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_STATUS, -1 );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( !bg ) return Fail ( error, "no status panel for the follow test" );
    int ox = 0, oy = 0;                                     // kept clear of the dock, it may not be where it was built
    WindowLayoutPanelOffset ( 0, ox, oy );
    int bx = bg->x + 20 - ox, by = bg->y + 30 - oy;         // where the screen would put a button
    int px = -1, py = -1;
    for ( int y = bg->y + 12; y < bg->y + bg->height - 12 && px < 0; y += 6 )
        for ( int x = bg->x + 12; x < bg->x + bg->width - 12; x += 6 ) {
            char *top = EclGetButtonAtCoord ( x, y );
            if ( top && strcmp ( top, "localint_background" ) == 0 ) { px = x; py = y; break; }
        }
    if ( px < 0 ) return Fail ( error, "no free spot on the status panel to drag from" );
    int x0 = bg->x, y0 = bg->y;
    Drag ( px, py, px - 50, py + 20 );
    bg = EclGetButton ( (char *) "localint_background" );
    int dx = bg ? bg->x - x0 : 0, dy = bg ? bg->y - y0 : 0;
    if ( dx == 0 && dy == 0 ) return Fail ( error, "the status panel did not move for the follow test" );
    dx += ox; dy += oy;                                     // from where it was built

    EclRegisterButton ( bx, by, 40, 12, (char *) "", (char *) "", (char *) "status_ri_follow" );
    WindowLayoutToolsTick ();
    Button *late = EclGetButton ( (char *) "status_ri_follow" );
    bool followed = late && late->x == bx + dx && late->y == by + dy;
    if ( late ) { late->x = bx; late->y = by; }             // built again at the screen's own place
    WindowLayoutToolsTick ();
    late = EclGetButton ( (char *) "status_ri_follow" );
    bool again = late && late->x == bx + dx && late->y == by + dy;
    char got [96];
    snprintf ( got, sizeof ( got ), "panel moved by %d,%d; button at %d,%d", dx, dy, late ? late->x - bx : 0, late ? late->y - by : 0 );
    EclRemoveButton ( (char *) "status_ri_follow" );
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_NONE, -1 );
    if ( !followed ) return Fail ( error, "a button the status screen made after a move stayed behind (%s)", got );
    if ( !again ) return Fail ( error, "a button the status screen built again after a move stayed behind (%s)", got );
    return true;
}

// The pointer takes the shape of what a press would do: the move pointer on a title bar, resize
// arrows on an edge and on the grips, a hand on a button that clicks
bool TestCursors ( std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    WindowLayoutReset ();
    li->RunScreen ( SCREEN_RI_MARKET, -1 );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    Button *title = EclGetButton ( (char *) "ri_b5_title" );
    Button *grip = EclGetButton ( (char *) "riwin_grip_r" );
    Button *page = EclGetButton ( (char *) "ri_b5_page" );
    if ( !bg || !title || !grip || !page ) return Fail ( error, "the market monitor is missing parts for the cursor test" );
    struct { int x, y, want; const char *what; } k [] = {
        { title->x + title->width / 2, title->y + title->height / 2, GCI_CURSOR_MOVE, "its title bar" },
        { bg->x + 1, bg->y + bg->height / 2, GCI_CURSOR_RESIZE_EW, "its left edge" },
        { bg->x + bg->width / 2, bg->y + bg->height - 1, GCI_CURSOR_RESIZE_NS, "its bottom edge" },
        { grip->x + grip->width / 2, grip->y + grip->height / 2, GCI_CURSOR_RESIZE_NWSE, "its bottom-right grip" },
        { page->x + page->width / 2, page->y + page->height / 2, GCI_CURSOR_HAND, "its page button" },
    };
    for ( size_t i = 0; i < sizeof ( k ) / sizeof ( k [0] ); ++i ) {
        int got = WindowDragCursorAt ( k [i].x, k [i].y );
        if ( got != k [i].want ) {
            char buf [48];
            snprintf ( buf, sizeof ( buf ), "%d, wanted %d", got, k [i].want );
            li->RunScreen ( SCREEN_NONE, -1 );
            return Fail ( error, "wrong pointer over the market monitor's %s (%s)", k [i].what, buf );
        }
    }
    // and the pointer the system shows follows the hover
    RiSmokePassiveMouse ( title->x + title->width / 2, title->y + title->height / 2 );
    int shown = GciGetCursorShape ();
    li->RunScreen ( SCREEN_NONE, -1 );
    if ( shown != GCI_CURSOR_MOVE ) return Fail ( error, "hovering the title bar did not set the move pointer" );
    return true;
}

// The Tools menu closes on a press on another button (it stayed open over server screens and hid
// their buttons), and stays open for a press on one of its own rows.
bool TestToolsMenu ( std::string &error )
{
    if ( SWInterface::IsVisibleSoftwareMenu () ) SWInterface::ToggleSoftwareMenu ();
    SWInterface::ToggleSoftwareMenu ();
    if ( !SWInterface::IsVisibleSoftwareMenu () ) return Fail ( error, "the Tools menu did not open" );
    Button *row = EclGetButton ( (char *) "hud_swmenu 1" );
    if ( !row ) return Fail ( error, "the Tools menu has no File Utilities row" );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, row->x + 4, row->y + 4 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, row->x + 4, row->y + 4 );
    if ( !SWInterface::IsVisibleSoftwareMenu () ) return Fail ( error, "a press on the Tools menu's own row closed it" );
    int cx = ScreenW () / 2, cy = ScreenH () / 2;			// any other button, e.g. one on a server screen
    EclRegisterButton ( cx - 20, cy - 10, 40, 20, (char *) "", (char *) "", (char *) "ri_smoke_probe" );
    EclButtonBringToFront ( (char *) "ri_smoke_probe" );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, cx, cy );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, cx, cy );
    EclRemoveButton ( (char *) "ri_smoke_probe" );
    if ( SWInterface::IsVisibleSoftwareMenu () ) {
        SWInterface::ToggleSoftwareMenu ();
        return Fail ( error, "the Tools menu stayed open after a press on another button" );
    }
    return true;
}

const char *kTools [] = { "Password_Breaker", "Log_Deleter", "File_Copier", "Dictionary_Hacker", "Defrag", "Decrypter", "Trace_Tracker", NULL };

// Even stages start a tool (its buttons appear on the next tick), odd stages test it.
int Stage ( int stage, std::string &, std::string &error )
{
    int t = stage / 2;
    if ( kTools [t] == NULL ) {
        while ( SvbNumTasks () > 0 ) SvbRemoveTask ( SvbGetTaskWrapperAtIndex ( SvbNumTasks () - 1 )->pid );
        if ( !TestPanel ( error ) ) return -1;
        if ( !TestRemote ( error ) ) return -1;
        if ( !TestGlassEdge ( error ) ) return -1;
        if ( !TestEdit ( error ) ) return -1;
        if ( !TestMarket ( error ) ) return -1;
        if ( !TestFollow ( error ) ) return -1;
        if ( !TestCursors ( error ) ) return -1;
        if ( !TestToolsMenu ( error ) ) return -1;
        return 0;
    }
    if ( stage % 2 == 0 ) return LaunchTool ( kTools [t], error ) ? 500 : -1;
    return TestTool ( kTools [t], error ) ? 100 : -1;
}

const RiSmokeMode kMode = { "ui", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
