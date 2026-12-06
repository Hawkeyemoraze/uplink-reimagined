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
    ZApp b = { "b", "k.b", "B", 0x112233, ZOS_ICON_MAIL, 0, NULL, NULL, NULL, NULL, 20 };
    ZApp a = { "a", "k.a", "A", 0x445566, ZOS_ICON_TOOLS, 0, NULL, NULL, NULL, NULL, 10 };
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
    TestChrome ();
    TestText ();
    TestRegistry ();
    if ( g_failures == 0 ) printf ( "ri_zephyr_tests: all passed\n" );
    return g_failures == 0 ? 0 : 1;
}
