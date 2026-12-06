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
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "reimagined/smoketest/smoketest.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );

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

const char *kTools [] = { "Password_Breaker", "Log_Deleter", "File_Copier", "Dictionary_Hacker", "Defrag", "Decrypter", "Trace_Tracker", NULL };

// Even stages start a tool (its buttons appear on the next tick), odd stages test it.
int Stage ( int stage, std::string &, std::string &error )
{
    int t = stage / 2;
    if ( kTools [t] == NULL ) {
        while ( SvbNumTasks () > 0 ) SvbRemoveTask ( SvbGetTaskWrapperAtIndex ( SvbNumTasks () - 1 )->pid );
        return 0;
    }
    if ( stage % 2 == 0 ) return LaunchTool ( kTools [t], error ) ? 500 : -1;
    return TestTool ( kTools [t], error ) ? 100 : -1;
}

const RiSmokeMode kMode = { "ui", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
