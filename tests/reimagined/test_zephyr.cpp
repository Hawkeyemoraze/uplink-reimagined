// ReImagined: unit tests for the ZephyrOS shell layout and app registry (docs/reimagined/ZEPHYR.md).

#include <stdio.h>
#include <string.h>

#include "reimagined/core/registrar.h"
#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zlayout.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static void TestDockFlat ()
{
    ZDockLayout l;
    // mouse far away: every tile at rest, centred, no hover
    ZDockCompute ( l, 1024, 768, 10, 5, 5, 1.0f );
    CHECK ( l.count == 10 && l.hover == -1 );
    int restW = 10 * ZOS_DOCK_TILE + 9 * ZOS_DOCK_GAP;
    CHECK ( l.shelf.w == restW + 2 * ZOS_DOCK_PAD );
    CHECK ( l.shelf.x == ( 1024 - restW ) / 2 - ZOS_DOCK_PAD );
    CHECK ( l.shelf.y + l.shelf.h == 768 - ZOS_DOCK_MARGIN );
    for ( int i = 0; i < 10; ++i ) {
        CHECK ( l.tiles[i].w == ZOS_DOCK_TILE && l.tiles[i].h == ZOS_DOCK_TILE );
        CHECK ( l.tiles[i].y + l.tiles[i].h == l.shelf.y + l.shelf.h - ZOS_DOCK_PAD );
        if ( i > 0 ) CHECK ( l.tiles[i].x == l.tiles[i-1].x + ZOS_DOCK_TILE + ZOS_DOCK_GAP );
    }
    // left and right margins equal (centred to within a pixel)
    int left = l.shelf.x, right = 1024 - ( l.shelf.x + l.shelf.w );
    CHECK ( left - right <= 1 && right - left <= 1 );

    // magnify 0: hovering does nothing
    ZDockCompute ( l, 1024, 768, 10, l.tiles[3].x + 5, l.tiles[3].y + 5, 0.0f );
    CHECK ( l.hover == -1 && l.tiles[3].w == ZOS_DOCK_TILE );
}

static void TestDockMagnify ()
{
    ZDockLayout rest;
    ZDockCompute ( rest, 1024, 768, 10, -1, -1, 1.0f );
    int cx = rest.tiles[4].x + rest.tiles[4].w / 2;
    int cy = rest.tiles[4].y + rest.tiles[4].h / 2;

    ZDockLayout l;
    ZDockCompute ( l, 1024, 768, 10, cx, cy, 1.0f );
    CHECK ( l.hover == 4 );
    CHECK ( l.tiles[4].w == ZOS_DOCK_TILE_MAX );               // right under the mouse: full size
    CHECK ( l.tiles[3].w > ZOS_DOCK_TILE && l.tiles[3].w < ZOS_DOCK_TILE_MAX );   // neighbours grow less
    CHECK ( l.tiles[5].w > ZOS_DOCK_TILE && l.tiles[5].w < ZOS_DOCK_TILE_MAX );
    CHECK ( l.tiles[0].w == ZOS_DOCK_TILE && l.tiles[9].w == ZOS_DOCK_TILE );   // far tiles stay put
    // tiles grow upwards from the same baseline and never overlap
    for ( int i = 0; i < 10; ++i ) {
        CHECK ( l.tiles[i].y + l.tiles[i].h == rest.tiles[i].y + rest.tiles[i].h );
        if ( i > 0 ) CHECK ( l.tiles[i].x >= l.tiles[i-1].x + l.tiles[i-1].w );
    }
    // the shelf widens with the tiles; the zone covers the shelf and every tile
    CHECK ( l.shelf.w > rest.shelf.w );
    for ( int i = 0; i < 10; ++i ) {
        CHECK ( ZRectContains ( l.zone, l.tiles[i].x, l.tiles[i].y ) );
        CHECK ( ZRectContains ( l.zone, l.tiles[i].x + l.tiles[i].w - 1, l.tiles[i].y + l.tiles[i].h - 1 ) );
    }
    CHECK ( ZRectContains ( l.zone, l.shelf.x, l.shelf.y + l.shelf.h - 1 ) );

    // hit columns cover the shelf without gaps or overlaps
    for ( int i = 1; i < 10; ++i ) CHECK ( l.hits[i].x == l.hits[i-1].x + l.hits[i-1].w );
    CHECK ( l.hits[0].x == l.shelf.x && l.hits[9].x + l.hits[9].w == l.shelf.x + l.shelf.w );

    // the gap between two tiles still belongs to a tile
    int gx = rest.tiles[2].x + rest.tiles[2].w + ZOS_DOCK_GAP / 2;
    ZDockCompute ( l, 1024, 768, 10, gx, rest.tiles[2].y + 10, 1.0f );
    CHECK ( l.hover == 2 || l.hover == 3 );

    // half-strength magnification
    ZDockCompute ( l, 1024, 768, 10, cx, cy, 0.5f );
    CHECK ( l.tiles[4].w == ZOS_DOCK_TILE + ( ZOS_DOCK_TILE_MAX - ZOS_DOCK_TILE + 1 ) / 2 );
}

static void TestDockEdges ()
{
    ZDockLayout l;
    ZDockCompute ( l, 800, 600, 0, 400, 590, 1.0f );
    CHECK ( l.count == 0 && l.hover == -1 );
    ZDockCompute ( l, 800, 600, 99, 400, 590, 1.0f );
    CHECK ( l.count == ZOS_DOCK_MAX );
    ZDockCompute ( l, 800, 600, -3, 400, 590, 1.0f );
    CHECK ( l.count == 0 );
    // a single tile is centred
    ZDockCompute ( l, 800, 600, 1, -1, -1, 1.0f );
    CHECK ( l.tiles[0].x == ( 800 - ZOS_DOCK_TILE ) / 2 );
}

static void TestLabel ()
{
    ZRect tile = ZRectMake ( 500, 700, 40, 40 );
    ZRect r = ZDockLabelRect ( tile, 60, 10, 1024 );
    CHECK ( r.y + r.h < tile.y );                                    // above the tile
    CHECK ( r.x + r.w / 2 - ( tile.x + tile.w / 2 ) <= 1 );          // centred over it
    CHECK ( r.w > 60 && r.h > 10 );
    // kept on screen at both edges
    r = ZDockLabelRect ( ZRectMake ( 0, 700, 40, 40 ), 200, 10, 1024 );
    CHECK ( r.x >= 4 );
    r = ZDockLabelRect ( ZRectMake ( 1000, 700, 40, 40 ), 200, 10, 1024 );
    CHECK ( r.x + r.w <= 1020 );
}

static void TestMenuBar ()
{
    int widths [3] = { 50, 30, 40 };
    int xs [3];
    int left = ZMenuBarPackRight ( 1000, widths, 3, xs );
    CHECK ( xs[2] == 1000 - ZOS_MENUBAR_MARGIN - 40 );
    CHECK ( xs[1] == xs[2] - ZOS_MENUBAR_GAP - 30 );
    CHECK ( xs[0] == xs[1] - ZOS_MENUBAR_GAP - 50 );
    CHECK ( left == xs[0] );
    CHECK ( ZMenuBarPackRight ( 1000, NULL, 0, NULL ) == 1000 - ZOS_MENUBAR_MARGIN );
}

static void TestMenuBarAvoid ()
{
    int widths [4] = { 60, 50, 70, 80 };
    int xs [4];
    // nothing to avoid: same as ZMenuBarPackRight
    int plain [4];
    ZMenuBarPackRight ( 1000, widths, 4, plain );
    int left = ZMenuBarPackRightAvoid ( 1000, widths, 4, 0, 0, 0, xs );
    for ( int i = 0; i < 4; ++i ) CHECK ( xs[i] == plain[i] );
    CHECK ( left == xs[0] );

    // a meter at 700..850: the last item fits right of it, the rest go left of it
    ZMenuBarPackRightAvoid ( 1000, widths, 4, 700, 850, 0, xs );
    CHECK ( xs[3] == 1000 - ZOS_MENUBAR_MARGIN - 80 );                  // 910, right of the meter
    CHECK ( xs[2] + 70 <= 700 );                                       // would overlap: moved left
    CHECK ( xs[2] == 700 - 70 );
    CHECK ( xs[1] == xs[2] - ZOS_MENUBAR_GAP - 50 );
    for ( int i = 0; i < 4; ++i ) CHECK ( xs[i] + widths[i] <= 700 || xs[i] >= 850 );

    // a left limit drops the leftmost items, never the rightmost
    ZMenuBarPackRightAvoid ( 1000, widths, 4, 700, 850, 600, xs );
    CHECK ( xs[3] >= 0 && xs[2] >= 0 );
    CHECK ( xs[1] == -1 && xs[0] == -1 );
    ZMenuBarPackRightAvoid ( 100, widths, 4, 0, 0, 0, xs );
    CHECK ( xs[3] == 10 && xs[2] == -1 );
}

static void TestMenus ()
{
    // drop-downs
    ZRect m = ZMenuRect ( 20, 180, 3 );
    CHECK ( m.x == 20 && m.y == ZOS_MENUBAR_H + 2 && m.w == 180 );
    CHECK ( m.h == 3 * ZOS_MENU_ROW_H + 2 * ZOS_MENU_PAD );
    ZRect at = ZMenuRectAt ( 5, 300, 200, 2 );
    CHECK ( at.x == 5 && at.y == 300 && at.h == 2 * ZOS_MENU_ROW_H + 2 * ZOS_MENU_PAD );
    CHECK ( ZMenuRectAt ( 0, 0, 100, -3 ).h == 2 * ZOS_MENU_PAD );
    CHECK ( ZMenuRowAt ( m, 3, m.x + 10, m.y + ZOS_MENU_PAD + 1 ) == 0 );
    CHECK ( ZMenuRowAt ( m, 3, m.x + 10, m.y + ZOS_MENU_PAD + 2 * ZOS_MENU_ROW_H + 1 ) == 2 );
    CHECK ( ZMenuRowAt ( m, 3, m.x - 1, m.y + 10 ) == -1 );

    // dock menus open above the tile, centred, on screen
    ZRect tile = ZRectMake ( 400, 700, 40, 40 );
    ZRect p = ZPopupAbove ( tile, 690, 200, 4, 1024 );
    CHECK ( p.y + p.h == 690 - 8 );
    CHECK ( p.x + p.w / 2 == tile.x + tile.w / 2 );
    p = ZPopupAbove ( ZRectMake ( 2, 700, 40, 40 ), 690, 200, 4, 1024 );
    CHECK ( p.x == 4 );
    p = ZPopupAbove ( ZRectMake ( 1000, 700, 40, 40 ), 690, 200, 4, 1024 );
    CHECK ( p.x + p.w == 1024 - 4 );
    p = ZPopupAbove ( tile, 120, 200, 16, 1024 );                        // too tall: kept under the menu bar
    CHECK ( p.y == ZOS_MENUBAR_H + 2 );

    // widths
    CHECK ( ZMenuWidth ( 10 ) == ZOS_MENU_MIN_W );
    CHECK ( ZMenuWidth ( 2000 ) == ZOS_MENU_MAX_W );
    CHECK ( ZMenuWidth ( 200 ) == 228 );

    // titles from the left
    int widths [2] = { 80, 40 };
    int xs [2];
    int end = ZMenuBarPackLeft ( 6, widths, 2, 9, xs );
    CHECK ( xs[0] == 6 && xs[1] == 6 + 80 + 18 && end == xs[1] + 40 + 18 );
    CHECK ( ZMenuBarPackLeft ( 6, NULL, 0, 9, NULL ) == 6 );
}

static void TestEllipsize ()
{
    char out [64];
    ZEllipsize ( "Short", 20, out, sizeof ( out ) );                  CHECK ( strcmp ( out, "Short" ) == 0 );
    ZEllipsize ( "Exactly ten", 11, out, sizeof ( out ) );            CHECK ( strcmp ( out, "Exactly ten" ) == 0 );
    ZEllipsize ( "Crack the bank of Lisbon", 13, out, sizeof ( out ) );
    CHECK ( strcmp ( out, "Crack the..." ) == 0 );                     // trailing space trimmed before "..."
    CHECK ( strlen ( out ) <= 13 );
    // never splits a UTF-8 character: the cut lands inside the e-acute of "caf\xC3\xA9"
    ZEllipsize ( "caf\xC3\xA9 cr\xC3\xA8me", 7, out, sizeof ( out ) );
    CHECK ( strcmp ( out, "caf..." ) == 0 );
    ZEllipsize ( NULL, 10, out, sizeof ( out ) );                     CHECK ( out[0] == '\0' );
    ZEllipsize ( "Truncated by size", 40, out, 6 );                   CHECK ( strcmp ( out, "Trunc" ) == 0 );
}

static void TestChrome ()
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( 100, 50, 400, 300 ) );
    CHECK ( c.title.h == ZOS_TITLE_H && c.body.y == 50 + ZOS_TITLE_H && c.body.h == 300 - ZOS_TITLE_H );
    CHECK ( ZChromeHit ( c, c.lightX[0], c.lightY ) == ZOS_HIT_CLOSE );
    CHECK ( ZChromeHit ( c, c.lightX[1], c.lightY ) == ZOS_HIT_MINIMISE );
    CHECK ( ZChromeHit ( c, c.lightX[2] + 2, c.lightY - 2 ) == ZOS_HIT_ZOOM );
    CHECK ( ZChromeHit ( c, 300, 60 ) == ZOS_HIT_TITLE );
    CHECK ( ZChromeHit ( c, 300, 200 ) == ZOS_HIT_BODY );
    CHECK ( ZChromeHit ( c, 99, 60 ) == ZOS_HIT_NONE );
    CHECK ( ZChromeHit ( c, 500, 349 ) == ZOS_HIT_NONE );         // right edge is exclusive
    // controls do not overlap
    CHECK ( c.lightX[1] - c.lightX[0] > 2 * ZOS_LIGHT_R );
}

static void TestText ()
{
    char buf [32];
    ZFormatMoney ( 0, buf, sizeof ( buf ) );          CHECK ( strcmp ( buf, "$0" ) == 0 );
    ZFormatMoney ( 999, buf, sizeof ( buf ) );        CHECK ( strcmp ( buf, "$999" ) == 0 );
    ZFormatMoney ( 1000, buf, sizeof ( buf ) );       CHECK ( strcmp ( buf, "$1,000" ) == 0 );
    ZFormatMoney ( 1234567, buf, sizeof ( buf ) );    CHECK ( strcmp ( buf, "$1,234,567" ) == 0 );
    ZFormatMoney ( -50, buf, sizeof ( buf ) );        CHECK ( strcmp ( buf, "-$50" ) == 0 );
    ZFormatMoney ( -2147483647 - 1, buf, sizeof ( buf ) ); CHECK ( strcmp ( buf, "-$2,147,483,648" ) == 0 );
    ZFormatMoney ( 1234567, buf, 5 );                 CHECK ( strcmp ( buf, "$1,2" ) == 0 );
    ZFormatClock ( 9, 5, buf, sizeof ( buf ) );       CHECK ( strcmp ( buf, "09:05" ) == 0 );
    ZFormatClock ( 23, 59, buf, sizeof ( buf ) );     CHECK ( strcmp ( buf, "23:59" ) == 0 );

    float r, g, b;
    ZHexToRGB ( 0xFF8000, r, g, b );
    CHECK ( r == 1.0f && g > 0.50f && g < 0.51f && b == 0.0f );
}

static void TestRegistry ()
{
    CHECK ( ZAppCount () == 0 );
    ZApp b = { "b", "k.b", "B", 0x112233, ZOS_ICON_MAIL, 0, NULL, NULL, NULL, NULL, 20, NULL };
    ZApp a = { "a", "k.a", "A", 0x445566, ZOS_ICON_TOOLS, 0, NULL, NULL, NULL, NULL, 10, NULL };
    CHECK ( ZRegisterApp ( b ) && ZRegisterApp ( a ) );
    CHECK ( ZAppCount () == 2 );
    CHECK ( strcmp ( ZGetApp ( 0 )->id, "a" ) == 0 && strcmp ( ZGetApp ( 1 )->id, "b" ) == 0 );   // sorted by order
    CHECK ( ZFindApp ( "b" ) && ZFindApp ( "b" )->accent == 0x112233 );
    CHECK ( ZFindApp ( "zz" ) == NULL && ZGetApp ( 5 ) == NULL && ZGetApp ( -1 ) == NULL );

    int before = RiRegistryProblemCount ();
    CHECK ( !ZRegisterApp ( a ) );                                    // duplicate id
    ZApp bad = a; bad.id = "c"; bad.icon = ZOS_ICON_COUNT;
    CHECK ( !ZRegisterApp ( bad ) );                                  // unknown icon
    bad = a; bad.id = "d"; bad.accent = 0x1000000;
    CHECK ( !ZRegisterApp ( bad ) );                                  // not 0xRRGGBB
    bad = a; bad.id = "e"; bad.name = "";
    CHECK ( !ZRegisterApp ( bad ) );                                  // no name for the hover label
    bad = a; bad.id = "";
    CHECK ( !ZRegisterApp ( bad ) );
    CHECK ( RiRegistryProblemCount () == before + 5 );
    CHECK ( ZAppCount () == 2 );

    // the dock holds at most ZOS_DOCK_MAX apps
    char ids [ZOS_DOCK_MAX + 2][8];
    int added = 0;
    for ( int i = 0; i < ZOS_DOCK_MAX + 2; ++i ) {
        snprintf ( ids[i], sizeof ( ids[i] ), "x%d", i );
        ZApp x = a; x.id = ids[i];
        if ( ZRegisterApp ( x ) ) ++added;
    }
    CHECK ( ZAppCount () == ZOS_DOCK_MAX && added == ZOS_DOCK_MAX - 2 );
}

int main ()
{
    TestDockFlat ();
    TestDockMagnify ();
    TestDockEdges ();
    TestLabel ();
    TestMenuBar ();
    TestMenuBarAvoid ();
    TestMenus ();
    TestEllipsize ();
    TestChrome ();
    TestText ();
    TestRegistry ();
    if ( g_failures == 0 ) printf ( "ri_zephyr_tests: all passed\n" );
    return g_failures == 0 ? 0 : 1;
}
