// ReImagined (rival trails screen): smoke mode "rivalsui" (tools/ci/smoke-linux.sh ... rivalsui).
//
// With the ZephyrOS shell on, through the real mouse handlers:
//   0 forces a world with trails: GLASSWREN raids a company (a clear trail), MOTHLEDGER frames the player
//     elsewhere (kept cold, so the framer stays unknown), NULLSAINT shadows it (a lead), and one older trail
//     is followed already; every other trail the world left is made cold so the screen is the same each run
//   1 opens the Missions dock menu and picks "Rival hackers..."
//   2 the window opens below the menu bar and shows what the player knows (screenshot rivals-trails)
//   3 clicks Follow on GLASSWREN's trail: the gateway goes into the links, the button goes away
//   4 clicks Locate on the frame: the company's server goes into the links; the forged log is scrubbed and
//     the frame row says so (screenshot rivals-after)
//   5 closes the window with its close control
// After the real save / load round trip the followed trail is still followed and the screen builds again.

#include <stdio.h>
#include <string.h>
#include <string>

#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/rivals/rivalgoals.h"
#include "reimagined/rivals/rivalgoals_game.h"
#include "reimagined/rivals/rivalintel.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/rivals/rivals_interface.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/zephyr/zlayout.h"
#include "reimagined/zephyr/zshell.h"
#include "mmgr.h"

void RiSmokeMouse ( int button, int state, int x, int y );
void RiSmokePassiveMouse ( int x, int y );

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [700]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

namespace {

std::string Bot ( const std::string &args ) { return RiRivalGoalsBot ( args ); }

RiMktCompany *Pick ( int skip )
{
    RiMarket &m = RiMarketGet ();
    int seen = 0;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        RiMktCompany *c = m.GetCompany ( i );
        if ( !c->IsTrading () || c->isProtected || c->isBank || c->size < 3 ) continue;
        std::string server = c->name + " Internal Services Machine";
        if ( !game->GetWorld ()->GetComputer ( (char *) server.c_str () ) ) continue;
        if ( seen++ >= skip ) return c;
    }
    return NULL;
}

int FindTrace ( int rival, const std::string &company, bool framed )
{
    RiGoalBook &b = RiGoals ();
    for ( int i = (int) b.traces.size () - 1; i >= 0; --i )
        if ( b.traces [i].rival == rival && b.traces [i].company == company && b.traces [i].framed == framed ) return i;
    return -1;
}

void Click ( int x, int y )
{
    RiSmokePassiveMouse ( x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_DOWN, x, y );
    RiSmokeMouse ( GCI_LEFT_BUTTON, GCI_UP, x, y );
}

bool ClickButton ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b ) return false;
    Click ( b->x + b->width / 2, b->y + b->height / 2 );
    return true;
}

bool Has ( const std::string &text, const std::string &needle ) { return text.find ( needle ) != std::string::npos; }

std::string Line ( const std::string &text, const std::string &prefix )
{
    size_t p = text.find ( prefix );
    if ( p == std::string::npos ) return "";
    size_t e = text.find ( '\n', p );
    return text.substr ( p, e == std::string::npos ? std::string::npos : e - p );
}

std::string g_hitCo, g_frameCo, g_gateway;
int g_hit = -1, g_frame = -1, g_shadow = -1;

int Stage ( int stage, std::string &shot, std::string &error )
{
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &b = RiGoals ();
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    char name [64];

    switch ( stage ) {

    case 0: {
        ZosSetEnabled ( true );
        Bot ( "step 1" );
        RiMktCompany *a = Pick ( 0 ), *c = Pick ( 1 );
        FAILIF ( !a || !c, "no companies with servers" );
        g_hitCo = a->name; g_frameCo = c->name;
        Bot ( "goal GLASSWREN hit " + g_hitCo );
        Bot ( "step 14" );
        Bot ( "hit " + g_frameCo );
        Bot ( "goal MOTHLEDGER frame " + g_frameCo );
        Bot ( "goal NULLSAINT shadow " + g_frameCo );
        Bot ( "step 10" );
        g_hit = FindTrace ( w.Find ( "GLASSWREN" ), g_hitCo, false );
        g_frame = FindTrace ( w.Find ( "MOTHLEDGER" ), g_frameCo, true );
        g_shadow = FindTrace ( w.Find ( "NULLSAINT" ), g_frameCo, false );
        FAILIF ( g_hit < 0 || g_frame < 0 || g_shadow < 0, "missing traces (hit %d frame %d shadow %d): %s", g_hit, g_frame, g_shadow, Bot ( "traces" ).c_str () );
        FAILIF ( !RiRivalGoalsFrameLogPresent ( g_frame ), "the forged log is missing" );
        int older = -1;
        for ( int i = 0; i < (int) b.traces.size (); ++i ) {
            RiTraceLead &t = b.traces [i];
            if ( i == g_hit || i == g_frame || i == g_shadow ) continue;
            t.followed = false;
            if ( t.strength >= RI_TRAIL_LEAD_STRENGTH ) t.strength = 20 + t.strength % 15;      // cold, so the screen is the same each run
            if ( older < 0 && !t.framed && t.rival != w.Find ( "GLASSWREN" ) ) older = i;
        }
        b.traces [g_hit].strength = 72;    b.traces [g_hit].followed = false;      // clear: names GLASSWREN, can be followed
        b.traces [g_frame].strength = 30;  b.traces [g_frame].followed = false;    // cold: the framer stays unknown
        b.traces [g_shadow].strength = 48; b.traces [g_shadow].followed = false;   // a lead
        FAILIF ( older < 0, "no older trail to follow" );
        b.traces [older].strength = 55;
        std::string why, ip = RiRivalGoalsFollow ( older, &why );
        FAILIF ( ip.empty (), "following an older lead failed: %s", why.c_str () );
        FAILIF ( !RiRivalGoalsFollow ( g_frame, &why ).empty (), "a cold trail could be followed" );
        RiSmokeLog ( "rivalsui: %d trails (hit #%d on %s, frame #%d on %s, shadow #%d, followed #%d)", (int) b.traces.size (),
                     g_hit, g_hitCo.c_str (), g_frame, g_frameCo.c_str (), g_shadow, older );
        return 400;
    }

    case 1: {
        FAILIF ( !ZosClassicHudHidden (), "the ZephyrOS shell is not on" );
        FAILIF ( !ZosOpenAppMenu ( "missions" ), "the Missions dock menu did not open" );
        int rows = ZosMenuRowCount (), row = -1;
        for ( int i = 0; i < rows; ++i ) if ( ZosMenuRowLabel ( i ) == "Rival hackers..." ) row = i;
        FAILIF ( row < 0, "no \"Rival hackers...\" row in the Missions dock menu (%d rows)", rows );
        ZRect m = ZosMenuRect ();
        Click ( m.x + 30, m.y + ZOS_MENU_PAD + row * ZOS_MENU_ROW_H + ZOS_MENU_ROW_H / 2 );
        return 600;
    }

    case 2: {
        FAILIF ( li->InScreen () != SCREEN_RI_RIVALS, "the Rivals window did not open from the Missions dock menu (screen %d)", li->InScreen () );
        Button *bg = EclGetButton ( (char *) "ri_b3rivals_bg" );
        FAILIF ( !bg, "no window" );
        FAILIF ( bg->y < ZOS_MENUBAR_H, "the window starts under the menu bar (y %d)", bg->y );
        std::string s = RiRivalsScreenText ();
        FAILIF ( !Has ( s, "rival|GLASSWREN|" ) || !Has ( s, "rival|NULLSAINT|" ), "rivals missing: %s", s.c_str () );
        std::string gw = Line ( s, "rival|GLASSWREN|" );
        FAILIF ( !Has ( gw, "intel=target" ) && !Has ( gw, "intel=full" ), "a clear trail does not show GLASSWREN's target: %s", gw.c_str () );
        char key [64];
        snprintf ( key, sizeof ( key ), "trail|%d|", g_hit );
        std::string hit = Line ( s, key );
        FAILIF ( !Has ( hit, "|GLASSWREN|" ) || !Has ( hit, "follow=1" ) || !Has ( hit, g_hitCo ), "GLASSWREN's trail: %s", hit.c_str () );
        snprintf ( key, sizeof ( key ), "frame|%d|", g_frame );
        std::string fr = Line ( s, key );
        FAILIF ( !Has ( fr, "|Unknown|" ) || !Has ( fr, "Forged log live" ) || !Has ( fr, "locate=1" ), "the frame row: %s", fr.c_str () );
        snprintf ( name, sizeof ( name ), "ri_b3rivals_follow %d", g_hit );
        FAILIF ( !EclGetButton ( name ), "no Follow button for GLASSWREN's trail" );
        snprintf ( name, sizeof ( name ), "ri_b3rivals_follow %d", g_frame );
        FAILIF ( EclGetButton ( name ) != NULL, "a cold trail has a Follow button" );
        RiSmokePassiveMouse ( 900, 300 );
        shot = "rivals-trails.bmp";
        return 400;
    }

    case 3:
        snprintf ( name, sizeof ( name ), "ri_b3rivals_follow %d", g_hit );
        FAILIF ( !ClickButton ( name ), "Follow button gone" );
        return 400;

    case 4: {
        FAILIF ( !b.traces [g_hit].followed, "Follow did not follow the trail" );
        std::string s = RiRivalsScreenText ();
        FAILIF ( !Has ( Line ( s, "screen|" ), "Trail followed" ), "no confirmation: %s", Line ( s, "screen|" ).c_str () );
        snprintf ( name, sizeof ( name ), "ri_b3rivals_follow %d", g_hit );
        FAILIF ( EclGetButton ( name ) != NULL, "the Follow button is still there after following" );
        std::string st = Line ( s, "screen|" );
        size_t at = st.find ( "gateway at " ), end = st.find ( " is in your links" );
        FAILIF ( at == std::string::npos || end == std::string::npos || end < at, "no gateway in the confirmation: %s", st.c_str () );
        g_gateway = st.substr ( at + 11, end - at - 11 );
        FAILIF ( !game->GetWorld ()->GetPlayer ()->HasLink ( (char *) g_gateway.c_str () ), "gateway %s is not in the links", g_gateway.c_str () );
        snprintf ( name, sizeof ( name ), "ri_b3rivals_locate %d", g_frame );
        FAILIF ( !ClickButton ( name ), "no Locate button for the frame" );
        return 400;
    }

    case 5: {
        bool linked = false;
        std::string ip = RiRivalGoalsFrameServer ( g_frame, &linked );
        FAILIF ( ip.empty () || !linked, "Locate did not put %s's server in the links", g_frameCo.c_str () );
        char cmd [32];
        snprintf ( cmd, sizeof ( cmd ), "scrub %d", g_frame );
        std::string r = Bot ( cmd );
        FAILIF ( !Has ( r, "scrubbed=1" ), "scrub: %s", r.c_str () );
        char key [64];
        snprintf ( key, sizeof ( key ), "frame|%d|", g_frame );
        std::string fr = Line ( RiRivalsScreenText (), key );
        FAILIF ( !Has ( fr, "Scrubbed" ) || !Has ( fr, "locate=0" ), "frame row after scrubbing: %s", fr.c_str () );
        RiSmokePassiveMouse ( 900, 300 );
        shot = "rivals-after.bmp";
        return 400;
    }

    case 6: {
        Button *bg = EclGetButton ( (char *) "ri_b3rivals_bg" );
        FAILIF ( !bg, "window gone too early" );
        ZChrome c;
        ZChromeCompute ( c, ZRectMake ( bg->x, bg->y, bg->width, bg->height ) );
        Click ( c.lightX [0], c.lightY );
        return 400;
    }

    case 7: {
        FAILIF ( li->InScreen () == SCREEN_RI_RIVALS || EclGetButton ( (char *) "ri_b3rivals_bg" ), "the close control did not close the window" );
        FAILIF ( EclGetButton ( (char *) "ri_b3rivals_row 0" ) != NULL, "rows left behind after closing" );
        FAILIF ( !Has ( Bot ( "screen" ), "screen|open=0" ), "bot screen view" );
        FAILIF ( !Has ( Bot ( "nonsense" ), "screen [open|close]" ), "usage text" );
        return 0;
    }
    }
    return 0;
}

bool AfterLoad ( std::string &error )
{
#define NEED(c, ...) do { if ( !( c ) ) { char b_ [600]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return false; } } while (0)
    RiGoalBook &b = RiGoals ();
    NEED ( g_hit >= 0 && g_hit < (int) b.traces.size () && b.traces [g_hit].followed, "the followed trail was lost across save/load" );
    std::string s = RiRivalGoalsBot ( "screen open" );
    NEED ( Has ( s, "screen|open=1" ), "the Rivals screen did not open after load: %s", Line ( s, "screen|" ).c_str () );
    char key [64];
    snprintf ( key, sizeof ( key ), "trail|%d|", g_hit );
    NEED ( Has ( Line ( s, key ), "in your links" ), "followed trail after load: %s", Line ( s, key ).c_str () );
    RiRivalGoalsBot ( "screen close" );
    NEED ( !EclGetButton ( (char *) "ri_b3rivals_bg" ), "the screen did not close" );
    RiSmokeLog ( "rivalsui: after load the followed trail and the screen are intact" );
    return true;
#undef NEED
}

const RiSmokeMode kMode = { "rivalsui", Stage, AfterLoad, NULL, 0, NULL };

}

RI_REGISTER_SMOKE_MODE ( kMode );
