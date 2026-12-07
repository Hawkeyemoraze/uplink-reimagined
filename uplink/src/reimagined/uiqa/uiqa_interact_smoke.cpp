// ReImagined: smoke mode "uiinteract" (docs/reimagined/UIQA.md).
//
//   uplink --smoketest=uiinteract
//
// Drives the real mouse handlers (the functions the window system calls) like a player: every window (local screens
// and the connected server's screen) is dragged by its top strip to the four corners of the screen, then resized to
// its smallest and largest size by its corner grip. After every move the geometry rules run (uiqa.h), and the window's
// own parts are checked: all of them moved by the same amount (no link buttons left behind), the window stays on the
// screen below the menu bar, children stay inside the frame after a resize. A screenshot is saved after each move.
// The dock is swept with the mouse: every app tile must report a hover.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/smoketest/smoketest.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/uiqa/uiqa.h"
#include "reimagined/uiqa/uiqa_views.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokeMouseMove ( int x, int y );
void RiSmokePassiveMouse ( int x, int y );

namespace {

struct Rect { int l, t, r, b; };

std::vector<RiUiQaView> g_windows;
size_t g_win = 0;
int    g_action = 0;
std::string g_index;

// what a window is made of, as found right after it opened
struct Win
{
    bool   ok;
    bool   remote;
    Rect   frame;
    std::string frameName, gripL, gripR;
    std::map<std::string, Rect> parts;     // buttons inside the frame before a move
};
Win g_w;

bool Box ( const char *name, Rect &r )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b || b->width <= 0 || b->height <= 0 ) return false;
    r.l = b->x; r.t = b->y; r.r = b->x + b->width; r.b = b->y + b->height;
    return true;
}

bool Skip ( const char *name )
{
    return !name || strncmp ( name, "ri_zos_", 7 ) == 0 || strncmp ( name, "hud_", 4 ) == 0 || strncmp ( name, "msgbox_", 7 ) == 0 ||
           strncmp ( name, "riwin_", 6 ) == 0 || strncmp ( name, "tooltip", 7 ) == 0;
}

// Finds the window: its resize grips give the bottom edge, the largest quiet button across them is the frame.
bool FindWindow ( Win &w )
{
    w.ok = false; w.parts.clear ();
    const char *sets [2][2] = { { "riwin_grip_l", "riwin_grip_r" }, { "riwin_rgrip_l", "riwin_rgrip_r" } };
    // The remote panel is on top when both exist; the local panel is tested through the local screens
    for ( int s = 0; s < 2; ++s ) {
        Rect gl, gr;
        if ( !Box ( sets [s][0], gl ) || !Box ( sets [s][1], gr ) ) continue;
        w.remote = s == 1;
        w.gripL = sets [s][0]; w.gripR = sets [s][1];
        int l = gl.l, r = gr.r, b = gl.b;
        long best = 0;
        for ( int i = 0; i < EclGetNumButtons (); ++i ) {
            Button *bt = EclGetButtonAtIndex ( i );
            if ( !bt || !bt->name || Skip ( bt->name ) || bt->HasMouseUpFunction () ) continue;
            if ( bt->x <= l + 6 && bt->x + bt->width >= r - 6 && bt->y + bt->height >= b - 6 && bt->y + bt->height <= b + 8 ) {
                long a = (long) bt->width * bt->height;
                if ( a > best ) { best = a; w.frameName = bt->name; w.frame.l = bt->x; w.frame.t = bt->y; w.frame.r = bt->x + bt->width; w.frame.b = bt->y + bt->height; }
            }
        }
        if ( !best ) {
            w.frameName.clear (); w.frame.l = l; w.frame.r = r; w.frame.b = b; w.frame.t = b - 200;
            std::string key; int fx, fy, fw, fh; bool native;              // no quiet frame button: the box the window layout knows
            if ( WindowLayoutPanelInfo ( s, key, fx, fy, fw, fh, native ) && fh > 0 && fy < b ) w.frame.t = fy;   // its real top (moves are measured on the grips)
        }
        std::vector<std::string> mine;                       // the window's own buttons: another window it overlaps is not a part
        std::set<std::string> own;
        if ( WindowLayoutPanelMembers ( w.remote ? 1 : 0, mine ) ) own.insert ( mine.begin (), mine.end () );
        for ( int i = 0; i < EclGetNumButtons (); ++i ) {
            Button *bt = EclGetButtonAtIndex ( i );
            if ( !bt || !bt->name || Skip ( bt->name ) || w.frameName == bt->name ) continue;
            if ( bt->width <= 0 || bt->height <= 0 ) continue;
            if ( !own.empty () && !own.count ( bt->name ) ) continue;
            if ( bt->x >= w.frame.l - 2 && bt->y >= w.frame.t - 2 && bt->x + bt->width <= w.frame.r + 2 && bt->y + bt->height <= w.frame.b + 2 ) {
                Rect p = { bt->x, bt->y, bt->x + bt->width, bt->y + bt->height };
                w.parts [bt->name] = p;
            }
        }
        w.ok = true;
        return true;
    }
    return false;
}

// Mouse path like a hand: press, 12 moves, release
void Drag ( int x0, int y0, int x1, int y1 )
{
    RiSmokePassiveMouse ( x0, y0 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x0, y0 );
    for ( int i = 1; i <= 12; ++i ) RiSmokeMouseMove ( x0 + ( x1 - x0 ) * i / 12, y0 + ( y1 - y0 ) * i / 12 );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x1, y1 );
}

// A point on the window's top strip that a drag can start from, where a person would grab it: the
// move pointer shows there (a title bar), else a quiet part that is not a control or a resize edge
bool GrabPoint ( const Win &w, int &x, int &y )
{
    bool fallback = false;
    for ( int dy = 4; dy <= 24; dy += 4 )
        for ( int k = 1; k <= 9; ++k ) {
            int px = w.frame.l + ( w.frame.r - w.frame.l ) * k / 10, py = w.frame.t + dy;
            if ( px < 0 || py < 0 || px >= RiUiQaScreenW () || py >= RiUiQaScreenH () ) continue;
            std::string top = RiUiQaTopmostAt ( px, py );
            if ( !top.empty () && Skip ( top.c_str () ) ) continue;
            int shape = WindowDragCursorAt ( px, py );
            if ( shape == GCI_CURSOR_MOVE ) { x = px; y = py; return true; }
            if ( fallback || top.empty () || shape != GCI_CURSOR_ARROW || RiUiQaClickable ( top.c_str () ) || EclIsButtonEditable ( (char *) top.c_str () ) ) continue;
            x = px; y = py;
            fallback = true;
        }
    return fallback;
}

// Run the static checks after the harness put a window somewhere: what that window now covers (because the
// player dragged or stretched it over another one) is not buried
void CheckPlaced ( const std::string &view, const Win &before )
{
    std::vector<std::string> moved;
    for ( std::map<std::string, Rect>::const_iterator it = before.parts.begin (); it != before.parts.end (); ++it ) moved.push_back ( it->first );
    if ( !before.frameName.empty () ) moved.push_back ( before.frameName );
    std::vector<std::string> now;                            // and what it holds now (a stretched window can add rows)
    if ( WindowLayoutPanelMembers ( before.remote ? 1 : 0, now ) ) moved.insert ( moved.end (), now.begin (), now.end () );
    RiUiQaSetMovedWindow ( moved );
    RiUiQaCheck ( view.c_str () );
    RiUiQaSetMovedWindow ( std::vector<std::string> () );
}

void CheckMove ( const std::string &view, const Win &before, int wantDx, int wantDy )
{
    const int W = RiUiQaScreenW (), H = RiUiQaScreenH ();
    Win after = before;
    Rect fr;
    bool have = !before.frameName.empty () ? Box ( before.frameName.c_str (), fr ) : Box ( before.gripL.c_str (), fr );
    if ( !have ) { RiUiQaNote ( view.c_str (), "drag-lost", before.frameName.empty () ? before.gripL.c_str () : before.frameName.c_str (), "the window vanished", 1 ); return; }
    int dx = fr.l - ( before.frameName.empty () ? before.gripL.size () ? before.frame.l : 0 : before.frame.l );
    int dy = fr.t - ( before.frameName.empty () ? before.frame.b - ( fr.b - fr.t ) : before.frame.t );
    if ( before.frameName.empty () ) { dx = fr.l - before.frame.l; dy = fr.b - before.frame.b; }
    char detail [300];

    if ( abs ( wantDx ) > 60 && abs ( dx ) < 4 && abs ( wantDy ) > 60 && abs ( dy ) < 4 ) {
        snprintf ( detail, sizeof ( detail ), "dragged by (%d,%d) but the window moved by (%d,%d)", wantDx, wantDy, dx, dy );
        RiUiQaNote ( view.c_str (), "drag-none", before.frameName.c_str (), detail, 1 );
    }

    int orphans = 0;
    for ( std::map<std::string, Rect>::const_iterator it = before.parts.begin (); it != before.parts.end () && orphans < 3; ++it ) {
        Rect now;
        if ( !Box ( it->first.c_str (), now ) ) continue;
        if ( now.l - it->second.l != dx || now.t - it->second.t != dy ) {
            snprintf ( detail, sizeof ( detail ), "window moved by (%d,%d), this part by (%d,%d)", dx, dy, now.l - it->second.l, now.t - it->second.t );
            RiUiQaNote ( view.c_str (), "drag-orphan", it->first.c_str (), detail, RiUiQaClickable ( it->first.c_str () ) ? 1 : 2 );
            ++orphans;
        }
    }

    // still on the screen, top strip reachable, below the menu bar
    Rect vis = { std::max ( fr.l, 0 ), std::max ( fr.t, 0 ), std::min ( fr.r, W ), std::min ( fr.b, H ) };
    long shown = vis.r > vis.l && vis.b > vis.t ? (long) ( vis.r - vis.l ) * ( vis.b - vis.t ) : 0;
    long total = (long) ( fr.r - fr.l ) * ( fr.b - fr.t );
    if ( total > 0 && shown * 100 < total * 40 ) {
        snprintf ( detail, sizeof ( detail ), "only %ld%% of the window is on the screen", shown * 100 / total );
        RiUiQaNote ( view.c_str (), "drag-lost", before.frameName.c_str (), detail, 1 );
    }
    if ( !before.frameName.empty () && fr.t < WindowLayoutReservedTop () - 1 ) {
        snprintf ( detail, sizeof ( detail ), "top edge at %d, above the reserved menu bar strip (%d)", fr.t, WindowLayoutReservedTop () );
        RiUiQaNote ( view.c_str (), "drag-lost", before.frameName.c_str (), detail, 2 );
    }
    CheckPlaced ( view, before );
}

void CheckResize ( const std::string &view, const Win &before, bool small )
{
    Win now;
    now = before;
    Rect fr, gr;
    if ( !Box ( before.gripR.c_str (), gr ) ) { RiUiQaNote ( view.c_str (), "resize-lost", before.gripR.c_str (), "the resize grip vanished", 2 ); return; }
    char detail [300];
    // parts must still be inside the window's frame (the frame is whatever now sits behind the grip)
    Win after;
    if ( FindWindow ( after ) && !after.frameName.empty () && after.frameName == before.frameName ) {     // a different frame is a detection change, not a verdict
        fr = after.frame;
        int shownSmall = ( fr.r - fr.l ) < 40 || ( fr.b - fr.t ) < 30;
        if ( shownSmall ) {
            snprintf ( detail, sizeof ( detail ), "window shrank to %dx%d", fr.r - fr.l, fr.b - fr.t );
            RiUiQaNote ( view.c_str (), "resize-collapsed", after.frameName.c_str (), detail, 2 );
        }
        int outside = 0;
        for ( std::map<std::string, Rect>::const_iterator it = before.parts.begin (); it != before.parts.end () && outside < 4; ++it ) {
            Rect p;
            if ( !Box ( it->first.c_str (), p ) ) continue;
            if ( p.l < fr.l - 3 || p.t < fr.t - 3 || p.r > fr.r + 3 || p.b > fr.b + 3 ) {
                snprintf ( detail, sizeof ( detail ), "part (%d,%d)-(%d,%d) is outside the %s window (%d,%d)-(%d,%d)", p.l, p.t, p.r, p.b,
                           small ? "smallest" : "largest", fr.l, fr.t, fr.r, fr.b );
                RiUiQaNote ( view.c_str (), small ? "resize-spill-min" : "resize-spill-max", it->first.c_str (), detail, RiUiQaClickable ( it->first.c_str () ) ? 2 : 3 );
                ++outside;
            }
        }
    }
    CheckPlaced ( view, before );
}

// Wait after each drag or resize: the harness redraws before the screenshot anyway, so this only has to cover a
// few game ticks (windows settle on the tick after the mouse goes up). Kept short: every window gets six of them.
const int kSettleMs = 200;

const char *kCorner [4] = { "top-left", "top-right", "bottom-left", "bottom-right" };

// Dock hover: the tile at rest position `index` must report a hover once the mouse is over it (the shell updates
// the hover on the next frame, so each tile gets its own stage)
int DockCount ()
{
    int visible = 0;
    for ( int i = 0; i < ZAppCount (); ++i ) if ( !ZGetApp ( i )->visible || ZGetApp ( i )->visible () ) ++visible;
    return visible;
}

bool RestTile ( int index, int &cx, int &cy )
{
    Button *dock = EclGetButton ( (char *) ZOS_BUTTON_DOCK );
    if ( !dock ) return false;
    ZDockLayout l;
    ZDockCompute ( l, RiUiQaScreenW (), dock->y + dock->height + ZOS_DOCK_MARGIN, DockCount (), -1, -1, 1.0f );
    cx = l.tiles [index].x + l.tiles [index].w / 2;
    cy = l.tiles [index].y + l.tiles [index].h / 2;
    return true;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) {
        ZosSetEnabled ( true );
        std::vector<RiUiQaView> all;
        RiUiQaBuildViews ( all );
        int servers = 0;
        for ( size_t i = 0; i < all.size (); ++i ) {
            if ( all [i].kind == RIUIQA_K_LOCAL ) g_windows.push_back ( all [i] );
            if ( all [i].kind == RIUIQA_K_DESKTOP ) { all [i].name = "gateway-links"; g_windows.push_back ( all [i] ); }
            if ( all [i].kind == RIUIQA_K_SERVER && servers < 8 ) { g_windows.push_back ( all [i] ); ++servers; }
        }
        RiSmokeLog ( "uiinteract: %d windows", (int) g_windows.size () );
        return 600;
    }
    const int tiles = DockCount ();
    if ( stage >= 1 && stage <= tiles + 1 ) {
        if ( stage >= 2 ) {        // the tile we moved to last stage must be hovered now
            int want = stage - 2;
            if ( ZosDockHover () != want ) {
                char buf [160], nm [64];
                snprintf ( buf, sizeof ( buf ), "mouse over dock tile %d reports hover %d", want, ZosDockHover () );
                snprintf ( nm, sizeof ( nm ), "dock tile %d", want );
                RiUiQaNote ( "interact:dock", "hit", nm, buf, 1 );
            }
            else RiUiQaCheck ( "interact:dock" );
        }
        if ( stage <= tiles ) {
            int cx, cy;
            if ( !RestTile ( stage - 1, cx, cy ) ) { error = "no dock"; return -1; }
            RiSmokePassiveMouse ( cx, cy );
            if ( stage == 3 ) shot = "uiint-dock-hover.bmp";
            return 450;
        }
        RiSmokePassiveMouse ( RiUiQaScreenW () / 2, 100 );
        return 200;
    }

    // one action per stage: open, 4 corner drags, resize min, resize max
    const int W = RiUiQaScreenW (), H = RiUiQaScreenH ();
    for ( ;; ) {
        if ( g_win >= g_windows.size () ) {
            RiUiQaWriteReport ( std::string ( RiSmokeOutDir () ) + "/uiqa-findings.txt", "uiinteract" );
            FILE *fp = fopen ( ( std::string ( RiSmokeOutDir () ) + "/interact-index.txt" ).c_str (), "wt" );
            if ( fp ) { fputs ( g_index.c_str (), fp ); fclose ( fp ); }
            std::string list;
            int n = RiUiQaUnknownErrors ( list );
            RiSmokeLog ( "uiinteract: %d window(s), %d finding(s), %d severe and not in the known list", (int) g_windows.size (), (int) RiUiQaFindings ().size (), n );
            if ( n && getenv ( "RI_UIQA_ADVISORY" ) ) { RiSmokeLog ( "uiinteract: advisory run, %d unknown severe finding(s) reported but not failing", n ); return 0; }
            if ( n ) { error = "UI findings of severity 1-2 that are not known:" + list; return -1; }
            return 0;
        }
        const RiUiQaView &v = g_windows [g_win];
        std::string tag = v.name;
        if ( g_action == 0 ) {
            RiUiQaCloseAll ();
            WindowLayoutReset ();
            RiUiQaOpenView ( v );
            ++g_action;
            return 500;
        }
        if ( g_action == 1 ) {
            if ( !FindWindow ( g_w ) ) {         // a screen without panel behaviour: nothing to drag
                RiSmokeLog ( "uiinteract: %s has no draggable panel", tag.c_str () );
                ++g_win; g_action = 0;
                continue;
            }
            RiUiQaCheck ( ( "interact:" + tag ).c_str () );
        }
        if ( g_action >= 1 && g_action <= 4 ) {
            int c = g_action - 1;
            if ( !FindWindow ( g_w ) ) { ++g_win; g_action = 0; continue; }
            int gx, gy;
            if ( !GrabPoint ( g_w, gx, gy ) ) {
                RiUiQaNote ( ( "drag:" + tag ).c_str (), "drag-none", g_w.frameName.c_str (), "no point on the window's top strip can start a drag", 2 );
                ++g_win; g_action = 0; continue;
            }
            int wl = g_w.frame.l, wt = g_w.frame.t, wr = g_w.frame.r, wb = g_w.frame.b;
            int tx = ( c % 2 == 0 ) ? -150 : W - ( wr - wl ) + 150;            // 150 px beyond the screen edge on purpose
            int ty = ( c < 2 ) ? -150 : H - ( wb - wt ) + 150;
            int dx = tx - wl, dy = ty - wt;
            Drag ( gx, gy, gx + dx, gy + dy );
            std::string view = std::string ( "drag:" ) + tag + "->" + kCorner [c];
            ++g_action;
            // checked on the next stage, after a frame was drawn
            g_index += view + " -> uiint-" + tag + "-" + kCorner [c] + ".bmp\n";
            shot = "uiint-" + tag + "-" + kCorner [c] + ".bmp";
            // the check needs the "before" state, which g_w still holds only until FindWindow runs again: do it now
            CheckMove ( view, g_w, dx, dy );
            return kSettleMs;
        }
        if ( g_action == 5 || g_action == 6 ) {
            bool small = g_action == 5;
            if ( !FindWindow ( g_w ) ) { ++g_win; g_action = 0; continue; }
            Rect gr;
            if ( !Box ( g_w.gripR.c_str (), gr ) ) { ++g_win; g_action = 0; continue; }
            // bring the window back on screen first so the grip can be reached
            int gx = gr.l + ( gr.r - gr.l ) / 2, gy = gr.t + ( gr.b - gr.t ) / 2;
            if ( gx < 0 || gx >= W || gy < 0 || gy >= H ) { WindowLayoutReset (); RiUiQaCloseAll (); RiUiQaOpenView ( v ); FindWindow ( g_w ); Box ( g_w.gripR.c_str (), gr ); gx = gr.l + 6; gy = gr.t + 6; }
            Win before = g_w;
            Drag ( gx, gy, gx + ( small ? -3000 : 3000 ), gy + ( small ? -3000 : 3000 ) );
            std::string view = std::string ( "resize:" ) + tag + ( small ? "->smallest" : "->largest" );
            CheckResize ( view, before, small );
            shot = std::string ( "uiint-" ) + tag + ( small ? "-smallest.bmp" : "-largest.bmp" );
            g_index += view + " -> " + shot + "\n";
            ++g_action;
            if ( g_action == 7 ) { ++g_win; g_action = 0; }
            return kSettleMs;
        }
        ++g_win; g_action = 0;
    }
}

const RiSmokeMode kMode = { "uiinteract", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
