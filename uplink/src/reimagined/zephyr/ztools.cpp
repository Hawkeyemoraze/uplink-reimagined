// ReImagined (ZephyrOS): the Tools window. See ztools.h.
#include "stdafx.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "eclipse.h"
#include "soundgarden.h"
#include "redshirt.h"
#include "gucci.h"
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"
#include "app/miscutils.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/taskmanager/taskmanager.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"
#include "world/computer/databank.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/ztools.h"

#define TL_X        20
#define TL_Y        56
#define TL_W        340
#define TL_H        340
#define TL_ACCENT   0xA855F7        // the Tools app's accent
#define TL_PAD      16
#define TL_ROW_H    22
#define TL_HEAD_H   24
#define TL_BTN_H    16
#define TL_PILL_W   46
#define TL_BG       "ri_tools_bg"

namespace {

const RiRGB kWhite = { 1.0f, 1.0f, 1.0f };
const RiRGB kBlack = { 0.0f, 0.0f, 0.0f };

bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }
LocalInterface *LI () { return game->GetInterface ()->GetLocalInterface (); }

struct Kind { int type; const char *key; const char *english; };
const Kind kKinds [] = {
    { 1,  "localint.sw.file_utilities",  "File Utilities" },
    { 2,  "localint.sw.hardware_drivers", "Hardware Drivers" },
    { 3,  "localint.sw.security",        "Security" },
    { 4,  "localint.sw.crackers",        "Crackers" },
    { 5,  "localint.sw.bypassers",       "Bypassers" },
    { 6,  "localint.sw.lan_tools",       "LAN tools" },
    { 10, "localint.sw.other",           "Other" },
};

// One line of the list: a kind heading (versions empty) or a program with every version in memory.
struct Row
{
    bool head;
    std::string label;
    int type;
    std::vector<float> versions;
};

void Collect ( std::vector<Row> &rows )
{
    rows.clear ();
    if ( !Ready () ) return;
    DataBank *db = &( game->GetWorld ()->GetPlayer ()->gateway.databank );
    for ( size_t k = 0; k < sizeof ( kKinds ) / sizeof ( kKinds [0] ); ++k ) {
        std::vector<Row> progs;
        for ( int i = 0; i < db->GetDataSize (); ++i ) {
            Data *d = db->GetDataFile ( i );
            if ( !d || d->TYPE != DATATYPE_PROGRAM || d->softwareTYPE != kKinds [k].type ) continue;
            size_t p = 0;
            while ( p < progs.size () && progs [p].label != d->title ) ++p;
            if ( p == progs.size () ) { Row r; r.head = false; r.label = d->title; r.type = kKinds [k].type; progs.push_back ( r ); }
            std::vector<float> &v = progs [p].versions;
            size_t at = 0;
            while ( at < v.size () && v [at] > d->version ) ++at;
            if ( at < v.size () && v [at] == d->version ) continue;
            v.insert ( v.begin () + at, d->version );
        }
        if ( progs.empty () ) continue;
        Row h; h.head = true; h.label = UT ( kKinds [k].key, kKinds [k].english ); h.type = kKinds [k].type;
        rows.push_back ( h );
        for ( size_t p = 0; p < progs.size (); ++p ) rows.push_back ( progs [p] );
    }
}

std::string g_status;
std::string g_sig;
int g_page = 0;
std::vector<std::string> g_dyn;
std::vector<Row> g_rows;

ZRect FrameRect ()
{
    Button *b = EclGetButton ( (char *) TL_BG );
    return b ? ZRectMake ( b->x, b->y, b->width, b->height ) : ZRectMake ( TL_X, TL_Y, TL_W, TL_H );
}

struct Layout
{
    ZChrome chrome;
    int x0, w, listY, statusY, perPage;
};

Layout Compute ( const ZRect &frame )
{
    Layout l;
    ZChromeCompute ( l.chrome, frame );
    l.x0 = l.chrome.body.x + TL_PAD;
    l.w = l.chrome.body.w - 2 * TL_PAD;
    l.listY = l.chrome.body.y + 8;
    l.statusY = l.chrome.body.y + l.chrome.body.h - 12;
    int avail = l.statusY - 24 - l.listY;
    l.perPage = avail / TL_ROW_H;
    if ( l.perPage < 3 ) l.perPage = 3;
    return l;
}

// Rows on the current page, never starting a page on a program without its heading.
void PageRange ( const Layout &l, int &first, int &last )
{
    int n = (int) g_rows.size ();
    int start = g_page * l.perPage;
    if ( start > n ) start = n;
    first = start;
    last = start + l.perPage < n ? start + l.perPage : n;
}

std::string Version ( float v ) { char b [24]; snprintf ( b, sizeof ( b ), "v%.1f", v ); return b; }

void WindowDraw ( Button *button, bool highlighted, bool )
{
    if ( !Ready () ) return;
    Layout l = Compute ( ZRectMake ( button->x, button->y, button->width, button->height ) );
    int mx = highlighted ? get_mouseX () : -10000, my = highlighted ? get_mouseY () : -10000;
    ZDrawWindowChrome ( l.chrome, UT ( "reimagined.zephyr.tools.window", "Tools" ), TL_ACCENT, true, ZChromeHit ( l.chrome, mx, my ) );
    RiRGB dim = RiPal ( RI_PAL_DIM ), text = RiPal ( RI_PAL_TEXT );
    int first, last;
    PageRange ( l, first, last );
    for ( int i = first; i < last; ++i ) {
        const Row &r = g_rows [i];
        int y = l.listY + ( i - first ) * TL_ROW_H;
        if ( r.head ) {
            ZText ( l.x0, y + 15, r.label.c_str (), HELVETICA_10, dim, 0.85f );
            ZFillRound ( ZRectMake ( l.x0, y + TL_ROW_H - 3, l.w, 1 ), 0, kWhite, 0.08f, kWhite, 0.08f );
        } else {
            ZText ( l.x0 + 6, y + 15, r.label.c_str (), HELVETICA_10, text, 1.0f );
        }
    }
    if ( g_rows.empty () )
        ZText ( l.x0, l.listY + 15, UT ( "reimagined.zephyr.tools.empty", "No programs in memory. Buy some from the software shop." ), HELVETICA_10, dim, 1.0f );
    if ( !g_status.empty () ) ZText ( l.x0, l.statusY, g_status.c_str (), HELVETICA_10, kWhite, 1.0f );
    else ZText ( l.x0, l.statusY, UT ( "reimagined.zephyr.tools.hint", "Pick a version to run it. This window stays open." ), HELVETICA_10, dim, 0.8f );
}

void WindowClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = ZChromeHit ( c, get_mouseX (), get_mouseY () );
    if ( hit == ZOS_HIT_CLOSE || hit == ZOS_HIT_MINIMISE ) LI ()->RunScreen ( SCREEN_NONE );
}

void PillDraw ( Button *b, bool highlighted, bool clicked )
{
    ZRect r = ZRectMake ( b->x, b->y, b->width, b->height );
    RiRGB a = ZHex ( TL_ACCENT );
    float k = clicked ? 0.75f : highlighted ? 0.55f : 0.28f;
    ZFillRound ( r, r.h / 2, a, k, RiMix ( a, kBlack, 0.35f ), k );
    ZOutlineRound ( r, r.h / 2, RiMix ( a, kWhite, 0.35f ), highlighted ? 0.95f : 0.55f );
    const char *t = b->caption ? b->caption : "";
    int tw = ZTextWidth ( t, HELVETICA_10 );
    ZText ( r.x + ( r.w - tw ) / 2, r.y + r.h / 2 + 4, t, HELVETICA_10, kWhite, 1.0f );
}

// ReImagined: a window in front of the sidebar and server screens. Those rebuild their buttons now and
// then (a new link, a scroll), which puts the new ones in front of this window: the link icons showed
// through the Tools window. Whenever a button of a panel is in front of the window over its frame, the
// window and its buttons come to the front again.
void KeepAbovePanels ()
{
    Button *bg = EclGetButton ( (char *) TL_BG );
    if ( !bg ) return;
    std::vector<std::string> panel;
    for ( int p = 0; p < 2; ++p ) {
        std::vector<std::string> m;
        if ( WindowLayoutPanelMembers ( p, m ) ) panel.insert ( panel.end (), m.begin (), m.end () );
    }
    if ( panel.empty () ) return;
    bool covered = false;
    int n = EclGetNumButtons ();
    for ( int i = 0; i < n && !covered; ++i ) {
        Button *o = EclGetButtonAtIndex ( i );
        if ( !o || !o->name ) continue;
        if ( o == bg ) break;                          // everything before it is in front of it
        if ( o->width <= 0 || o->height <= 0 ) continue;
        if ( o->x >= bg->x + bg->width || o->x + o->width <= bg->x || o->y >= bg->y + bg->height || o->y + o->height <= bg->y ) continue;
        for ( size_t k = 0; k < panel.size () && !covered; ++k ) covered = panel [k] == o->name;
    }
    if ( !covered ) return;
    EclButtonBringToFront ( (char *) TL_BG );
    for ( size_t i = 0; i < g_dyn.size (); ++i ) {
        char nm [96];
        UplinkStrncpy ( nm, g_dyn [i].c_str (), sizeof ( nm ) );
        EclButtonBringToFront ( nm );
    }
}

void Rebuild ();
void RunClick ( Button *b )
{
    // name: "ri_tools_run <row> <version index>"
    int row = 0, vi = 0;
    sscanf ( b->name + strlen ( "ri_tools_run " ), "%d %d", &row, &vi );
    if ( row < 0 || row >= (int) g_rows.size () || vi < 0 || vi >= (int) g_rows [row].versions.size () ) return;
    std::string name = g_rows [row].label;
    float v = g_rows [row].versions [vi];
    if ( RiToolsLaunch ( name.c_str (), v ) )
        g_status = std::string ( UT ( "reimagined.zephyr.tools.started", "Started " ) ) + name + " " + Version ( v );
    else
        g_status = std::string ( name ) + " " + Version ( v ) + UT ( "reimagined.zephyr.tools.gone", " is no longer in memory" );
    g_sig.clear ();
}
void PageClick ( Button * ) { ++g_page; g_sig.clear (); }

void Add ( const std::string &name, const ZRect &r, const char *caption, const char *tip, void (*click) ( Button * ) )
{
    char n [96], c [128], t [128];
    UplinkStrncpy ( n, name.c_str (), sizeof ( n ) );
    UplinkStrncpy ( c, caption, sizeof ( c ) );
    UplinkStrncpy ( t, tip, sizeof ( t ) );
    EclRegisterButton ( r.x, r.y, r.w, r.h, c, t, n );
    EclRegisterButtonCallbacks ( n, PillDraw, click, button_click, button_highlight );
    g_dyn.push_back ( name );
}

void RemoveDynamic ()
{
    for ( size_t i = 0; i < g_dyn.size (); ++i ) {
        char n [96];
        UplinkStrncpy ( n, g_dyn [i].c_str (), sizeof ( n ) );
        if ( EclGetButton ( n ) ) EclRemoveButton ( n );
    }
    g_dyn.clear ();
}

std::string Signature ()
{
    std::vector<Row> rows;
    Collect ( rows );
    ZRect f = FrameRect ();
    char b [96];
    snprintf ( b, sizeof ( b ), "%d,%d,%d,%d|%d|", f.x, f.y, f.w, f.h, g_page );
    std::string s = b;
    for ( size_t i = 0; i < rows.size (); ++i ) {
        s += rows [i].label + ":";
        for ( size_t v = 0; v < rows [i].versions.size (); ++v ) s += Version ( rows [i].versions [v] ) + ",";
        s += ";";
    }
    return s;
}

void Rebuild ()
{
    RemoveDynamic ();
    if ( !Ready () ) return;
    Collect ( g_rows );
    Layout l = Compute ( FrameRect () );
    int pages = g_rows.empty () ? 1 : ( (int) g_rows.size () + l.perPage - 1 ) / l.perPage;
    if ( g_page >= pages || g_page < 0 ) g_page = 0;
    int first, last;
    PageRange ( l, first, last );
    for ( int i = first; i < last; ++i ) {
        const Row &r = g_rows [i];
        if ( r.head ) continue;
        int y = l.listY + ( i - first ) * TL_ROW_H + 3;
        int x = l.x0 + l.w;
        int shown = 0;
        for ( size_t v = 0; v < r.versions.size () && shown < 4; ++v, ++shown ) {
            x -= TL_PILL_W;
            char n [64];
            snprintf ( n, sizeof ( n ), "ri_tools_run %d %d", i, (int) v );
            Add ( n, ZRectMake ( x, y, TL_PILL_W - 4, TL_BTN_H ), Version ( r.versions [v] ).c_str (),
                  UT ( "reimagined.zephyr.tools.run_tip", "Run this program" ), RunClick );
        }
    }
    if ( pages > 1 ) {
        std::string cap = std::string ( UT ( "reimagined.zephyr.tools.more", "More" ) ) + " >";
        int pw = ZTextWidth ( cap.c_str (), HELVETICA_10 ) + 18;
        Add ( "ri_tools_page", ZRectMake ( l.x0 + l.w - pw, l.statusY - 14, pw, TL_BTN_H ), cap.c_str (),
              UT ( "reimagined.zephyr.tools.more_tip", "Next page of programs" ), PageClick );
    }
    g_sig = Signature ();
}

} // namespace

bool RiToolsLaunch ( const char *name, float version )
{
    if ( !Ready () || !name ) return false;
    DataBank *db = &( game->GetWorld ()->GetPlayer ()->gateway.databank );
    for ( int i = 0; i < db->GetDataSize (); ++i ) {
        Data *d = db->GetDataFile ( i );
        if ( d && strcmp ( d->title, name ) == 0 && d->version == version ) {
            game->GetInterface ()->GetTaskManager ()->RunSoftware ( (char *) name, version );
            SgPlaySound ( RsArchiveFileOpen ( "sounds/runsoftware.wav" ), "sounds/runsoftware.wav", false );
            return true;
        }
    }
    return false;
}

void ToolsInterface::Create ()
{
    if ( IsVisible () ) return;
    int sw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ), sh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int h = TL_H < sh - TL_Y - 80 ? TL_H : sh - TL_Y - 80;
    EclRegisterButton ( sw - TL_W - 8, TL_Y, TL_W, h, "", "", (char *) TL_BG );
    EclRegisterButtonCallbacks ( (char *) TL_BG, WindowDraw, WindowClick, button_click, button_highlight );
    g_sig.clear ();
    g_status.clear ();
    g_page = 0;
    Rebuild ();
}
void ToolsInterface::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveDynamic ();
    EclRemoveButton ( (char *) TL_BG );
    g_sig.clear ();
    LocalInterfaceScreen::Remove ();
}
void ToolsInterface::Update ()
{
    if ( !IsVisible () || !Ready () ) return;
    if ( Signature () != g_sig ) Rebuild ();
    KeepAbovePanels ();
}
bool ToolsInterface::IsVisible () { return EclGetButton ( (char *) TL_BG ) != NULL; }
int ToolsInterface::ScreenID () { return SCREEN_RI_TOOLS; }

std::string RiToolsScreenText ()
{
    if ( !Ready () ) return "error: no game running\n";
    std::vector<Row> rows;
    Collect ( rows );
    std::string out;
    char b [256];
    for ( size_t i = 0; i < rows.size (); ++i ) {
        if ( rows [i].head ) continue;
        std::string v;
        for ( size_t k = 0; k < rows [i].versions.size (); ++k ) v += ( k ? "," : "" ) + Version ( rows [i].versions [k] );
        snprintf ( b, sizeof ( b ), "prog|%d|%s|%s\n", rows [i].type, rows [i].label.c_str (), v.c_str () );
        out += b;
    }
    bool open = EclGetButton ( (char *) TL_BG ) != NULL;
    snprintf ( b, sizeof ( b ), "screen|open=%d|buttons=%d|status=%s\n", open ? 1 : 0, open ? (int) g_dyn.size () : 0, g_status.c_str () );
    out += b;
    return out;
}

void RiToolsScreenShow ( bool open )
{
    if ( !Ready () ) return;
    if ( open && LI ()->InScreen () != SCREEN_RI_TOOLS ) LI ()->RunScreen ( SCREEN_RI_TOOLS );
    if ( !open && LI ()->InScreen () == SCREEN_RI_TOOLS ) LI ()->RunScreen ( SCREEN_NONE );
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_TOOLS, ToolsInterface );
