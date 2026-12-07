// ReImagined: visual and interaction QA engine, see uiqa.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "options/options.h"

#include "reimagined/uiqa/uiqa.h"
#include "reimagined/smoketest/smoketest.h"

namespace {

std::vector<RiUiQaFinding> g_findings;
std::set<std::string>      g_seen;
std::set<std::string>      g_moved;         // the window the harness just put somewhere (RiUiQaSetMovedWindow)

std::string Normalise ( const std::string &s )      // digits -> '#', so "link 3" and "link 7" are one finding
{
    std::string out;
    for ( size_t i = 0; i < s.size (); ++i ) out += ( s [i] >= '0' && s [i] <= '9' ) ? '#' : s [i];
    return out;
}

bool IsShell ( const char *name ) { return name && strncmp ( name, "ri_zos_", 7 ) == 0; }

struct Box { int l, t, r, b; };
Box BoxOf ( const Button *b ) { Box x = { b->x, b->y, b->x + b->width, b->y + b->height }; return x; }
long Area ( const Box &b ) { return b.r > b.l && b.b > b.t ? (long) ( b.r - b.l ) * ( b.b - b.t ) : 0; }
Box Cut ( const Box &a, const Box &b )
{
    Box x = { std::max ( a.l, b.l ), std::max ( a.t, b.t ), std::min ( a.r, b.r ), std::min ( a.b, b.b ) };
    return x;
}
bool Inside ( const Box &inner, const Box &outer, int tol = 1 )
{
    return inner.l >= outer.l - tol && inner.t >= outer.t - tol && inner.r <= outer.r + tol && inner.b <= outer.b + tol;
}

} // namespace

int RiUiQaScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int RiUiQaScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

std::string RiUiQaTopmostAt ( int x, int y )
{
    char *n = EclGetButtonAtCoord ( x, y );
    return n ? n : "";
}

bool RiUiQaClickable ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    return b && b->HasMouseUpFunction ();
}

void RiUiQaNote ( const char *view, const char *rule, const char *button, const char *detail, int severity )
{
    std::string key = std::string ( view ) + "|" + rule + "|" + Normalise ( button );
    if ( !g_seen.insert ( key ).second ) return;
    RiUiQaFinding f;
    f.view = view; f.rule = rule; f.button = button; f.detail = detail; f.severity = severity;
    g_findings.push_back ( f );
    RiSmokeLog ( "uiqa: [S%d] %s %s %s: %s", severity, view, rule, button, detail );
}

const std::vector<RiUiQaFinding> &RiUiQaFindings () { return g_findings; }
void RiUiQaSetMovedWindow ( const std::vector<std::string> &names ) { g_moved.clear (); g_moved.insert ( names.begin (), names.end () ); }
void RiUiQaClear () { g_findings.clear (); g_seen.clear (); }

int RiUiQaCheck ( const char *view )
{
    const size_t before = g_findings.size ();
    const int W = RiUiQaScreenW (), H = RiUiQaScreenH ();
    const int n = EclGetNumButtons ();
    const bool moving = strncmp ( view, "drag:", 5 ) == 0 || strncmp ( view, "resize:", 7 ) == 0;   // a dragged window may sit over the dock

    // The shell's own boxes
    Box dock = { 0, 0, 0, 0 }, bar = { 0, 0, 0, 0 };
    int dockIndex = -1;
    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        if ( strcmp ( b->name, "ri_zos_dock" ) == 0 ) { dock = BoxOf ( b ); dockIndex = i; }
        if ( strcmp ( b->name, "ri_zos_menubar" ) == 0 ) bar = BoxOf ( b );
    }

    // Frames: big, not full-screen, not clickable (panel backgrounds, window frames)
    std::vector<int> frames;
    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name || IsShell ( b->name ) || b->HasMouseUpFunction () ) continue;
        Box x = BoxOf ( b );
        if ( Area ( x ) < 30000 || ( b->width >= W - 4 && b->height >= H - 4 ) || b->width > W || b->height > H ) continue;
        frames.push_back ( i );
    }

    for ( int i = 0; i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || !b->name ) continue;
        const bool click = b->HasMouseUpFunction ();
        Box x = BoxOf ( b );
        char detail [300];

        if ( b->width <= 0 || b->height <= 0 ) continue;

        // offscreen
        const int tol = 2;
        if ( x.l < -tol || x.t < -tol || x.r > W + tol || x.b > H + tol ) {
            bool backdrop = b->width >= W - 4 && b->height >= H - 4;       // a full-screen backdrop may overshoot
            int ex = b->x, ey = b->y, ew = b->width, eh = b->height;       // a button still sliding in is judged where it stops
            bool arriving = EclAnimationTarget ( b->name, &ex, &ey, &ew, &eh ) && ex >= -tol && ey >= -tol && ex + ew <= W + tol && ey + eh <= H + tol;
            if ( !backdrop && !arriving ) {
                Box vis = Cut ( x, Box { 0, 0, W, H } );
                double shown = (double) Area ( vis ) / (double) Area ( x );
                snprintf ( detail, sizeof ( detail ), "box (%d,%d)-(%d,%d) on a %dx%d screen, %.0f%% visible", x.l, x.t, x.r, x.b, W, H, shown * 100 );
                RiUiQaNote ( view, "offscreen", b->name, detail, click ? ( shown < 0.5 ? 1 : 2 ) : 3 );
            }
        }
        if ( !click || IsShell ( b->name ) ) continue;
        if ( Area ( x ) < 64 ) continue;

        // under the shell
        if ( !moving && dockIndex >= 0 && Area ( Cut ( x, dock ) ) * 5 >= Area ( x ) ) {
            snprintf ( detail, sizeof ( detail ), "%ld%% of it is under the dock", 100 * Area ( Cut ( x, dock ) ) / Area ( x ) );
            RiUiQaNote ( view, "under-shell", b->name, detail, 2 );
        }
        if ( !moving && Area ( bar ) > 0 && Area ( Cut ( x, bar ) ) * 5 >= Area ( x ) ) {
            snprintf ( detail, sizeof ( detail ), "%ld%% of it is under the menu bar", 100 * Area ( Cut ( x, bar ) ) / Area ( x ) );
            RiUiQaNote ( view, "under-shell", b->name, detail, 2 );
        }

        // buried: nine sample points inside the button, a point is covered when the topmost button there is not
        // this one and not a child inside this one
        int covered = 0, samples = 0;
        std::string coverer;
        for ( int gy = 0; gy < 3; ++gy )
            for ( int gx = 0; gx < 3; ++gx ) {
                int px = x.l + ( x.r - x.l ) * ( 2 * gx + 1 ) / 6, py = x.t + ( x.b - x.t ) * ( 2 * gy + 1 ) / 6;
                if ( px < 0 || py < 0 || px >= W || py >= H ) continue;           // an offscreen point is no cover
                ++samples;
                char *top = EclGetButtonAtCoord ( px, py );
                if ( !top || strcmp ( top, b->name ) == 0 ) continue;
                Button *t = EclGetButton ( top );
                if ( !t || Inside ( BoxOf ( t ), x ) ) continue;
                if ( strncmp ( top, "msgbox_", 7 ) == 0 || strncmp ( top, "ri_c6_ask", 9 ) == 0 ) continue;      // a modal dialog covers what is behind it
                if ( g_moved.count ( top ) && !g_moved.count ( b->name ) ) continue;    // the window just dragged there covers it, as it would on any desktop
                ++covered;
                if ( coverer.empty () ) coverer = top;
            }
        if ( samples > 0 && covered == samples ) {
            snprintf ( detail, sizeof ( detail ), "all %d sample points are covered by '%s' (and others)", samples, coverer.c_str () );
            RiUiQaNote ( view, IsShell ( coverer.c_str () ) ? "under-shell" : "buried", b->name, detail, 1 );
        }

        // spill: straddles the edge of a frame
        for ( size_t f = 0; f < frames.size (); ++f ) {
            if ( frames [f] == i ) continue;
            Button *fb = EclGetButtonAtIndex ( frames [f] );
            Box fx = BoxOf ( fb );
            long cut = Area ( Cut ( x, fx ) );
            if ( cut > 0 && cut * 100 < Area ( x ) * 90 && frames [f] > i ) {      // the frame is behind the button
                snprintf ( detail, sizeof ( detail ), "box (%d,%d)-(%d,%d) crosses the edge of '%s' (%d,%d)-(%d,%d)", x.l, x.t, x.r, x.b,
                           fb->name, fx.l, fx.t, fx.r, fx.b );
                RiUiQaNote ( view, "spill", b->name, detail, 2 );
                break;
            }
        }
    }
    return (int) ( g_findings.size () - before );
}

namespace {

const char *SevName ( int s ) { return s == 1 ? "S1 blocker" : s == 2 ? "S2 major" : "S3 minor"; }

// Known file: lines "view|rule|button" with digits as '#', a trailing '*' in any part is a prefix match, '#' comments.
bool Known ( const RiUiQaFinding &f )
{
    const char *path = getenv ( "RI_UIQA_KNOWN" );
    if ( !path || !*path ) return false;
    FILE *fp = fopen ( path, "rt" );
    if ( !fp ) return false;
    std::string v = Normalise ( f.view ), r = f.rule, b = Normalise ( f.button );
    bool hit = false;
    char line [512];
    while ( !hit && fgets ( line, sizeof ( line ), fp ) ) {
        std::string s = line;
        while ( !s.empty () && ( s.back () == '\n' || s.back () == '\r' ) ) s.pop_back ();
        if ( s.empty () || s [0] == '#' ) continue;
        std::vector<std::string> part;
        size_t pos = 0;
        while ( part.size () < 3 ) {
            size_t bar = s.find ( '|', pos );
            if ( bar == std::string::npos || part.size () == 2 ) { part.push_back ( s.substr ( pos ) ); break; }
            part.push_back ( s.substr ( pos, bar - pos ) );
            pos = bar + 1;
        }
        if ( part.size () != 3 ) continue;
        const std::string have [3] = { v, r, b };
        bool all = true;
        for ( int k = 0; k < 3 && all; ++k ) {
            std::string pat = part [k];
            size_t sp = pat.find ( "  #" );               // trailing note
            if ( sp != std::string::npos ) pat = pat.substr ( 0, sp );
            while ( !pat.empty () && pat.back () == ' ' ) pat.pop_back ();
            if ( !pat.empty () && pat.back () == '*' ) all = have [k].compare ( 0, pat.size () - 1, pat, 0, pat.size () - 1 ) == 0;
            else all = ( pat == have [k] ) || pat == "*";
        }
        hit = all;
    }
    fclose ( fp );
    return hit;
}

std::string JsonEsc ( const std::string &s )
{
    std::string o;
    for ( size_t i = 0; i < s.size (); ++i ) {
        char c = s [i];
        if ( c == '"' || c == '\\' ) { o += '\\'; o += c; }
        else if ( (unsigned char) c < 32 ) o += ' ';
        else o += c;
    }
    return o;
}

} // namespace

int RiUiQaUnknownErrors ( std::string &list )
{
    int count = 0;
    for ( size_t i = 0; i < g_findings.size (); ++i ) {
        const RiUiQaFinding &f = g_findings [i];
        if ( f.severity > 2 || Known ( f ) ) continue;
        ++count;
        if ( count <= 12 ) list += "\n  [S" + std::string ( 1, (char) ( '0' + f.severity ) ) + "] " + f.view + " " + f.rule + " " + f.button + ": " + f.detail;
    }
    if ( count > 12 ) list += "\n  ... and more, see uiqa-findings.txt";
    return count;
}

bool RiUiQaWriteReport ( const std::string &path, const std::string &title )
{
    std::vector<RiUiQaFinding> sorted = g_findings;
    std::stable_sort ( sorted.begin (), sorted.end (), [] ( const RiUiQaFinding &a, const RiUiQaFinding &b ) { return a.severity < b.severity; } );
    FILE *fp = fopen ( path.c_str (), "wt" );
    if ( !fp ) return false;
    fprintf ( fp, "%s (%dx%d): %d finding(s)\n\n", title.c_str (), RiUiQaScreenW (), RiUiQaScreenH (), (int) sorted.size () );
    for ( size_t i = 0; i < sorted.size (); ++i )
        fprintf ( fp, "%s | %s | %s | %s | %s%s\n", SevName ( sorted [i].severity ), sorted [i].view.c_str (), sorted [i].rule.c_str (),
                  sorted [i].button.c_str (), sorted [i].detail.c_str (), Known ( sorted [i] ) ? " | known" : "" );
    fclose ( fp );
    fp = fopen ( ( path + ".json" ).c_str (), "wt" );
    if ( fp ) {
        fprintf ( fp, "[\n" );
        for ( size_t i = 0; i < sorted.size (); ++i )
            fprintf ( fp, "  {\"severity\":%d,\"view\":\"%s\",\"rule\":\"%s\",\"button\":\"%s\",\"detail\":\"%s\",\"known\":%s}%s\n", sorted [i].severity,
                      JsonEsc ( sorted [i].view ).c_str (), sorted [i].rule.c_str (), JsonEsc ( sorted [i].button ).c_str (),
                      JsonEsc ( sorted [i].detail ).c_str (), Known ( sorted [i] ) ? "true" : "false", i + 1 < sorted.size () ? "," : "" );
        fprintf ( fp, "]\n" );
        fclose ( fp );
    }
    return true;
}
