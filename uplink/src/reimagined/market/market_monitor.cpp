// ReImagined (B5): Market monitor. See market_monitor.h.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <algorithm>
#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "options/options.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/economy/econ_game.h"      // ReImagined (Batch 4): front companies

#include "world/world.h"
#include "world/player.h"
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "reimagined/ui/windowdrag.h"     // the monitor lays itself out in the box the player gives it

#define ROW_H       17
#define MAX_ROWS    48
#define GRAPH_H     60

enum { PAGE_OVERVIEW = 0, PAGE_LIST, PAGE_DETAIL, PAGE_TRADE, PAGE_PORTFOLIO, PAGE_POSITION };

// What a click on a row does (0 = open the company named in g_rowCompany).
enum { ACT_NONE = 0, ACT_OPEN_TRADE, ACT_OPEN_PORTFOLIO, ACT_BUY_SHARES, ACT_SELL_SHARES,
       ACT_CYCLE_KIND, ACT_CYCLE_STRIKE, ACT_CYCLE_EXPIRY, ACT_CYCLE_QTY, ACT_BUY_OPTION,
       ACT_OPEN_POSITION, ACT_SELL_OPTION, ACT_TOGGLE_WATCH, ACT_SHORT, ACT_COVER_SHORT,
       ACT_BUY_LIMIT, ACT_STOP_LOSS, ACT_OPTION_TARGET, ACT_MAKE_FRONT };      // ReImagined (Batch 4): ACT_MAKE_FRONT

static int          g_page = PAGE_OVERVIEW;
static int          g_back = PAGE_OVERVIEW;     // where "back" from the detail page goes
static int          g_top = 0;
static int          g_rows = 8;
static int          g_x0, g_y0, g_w, g_h;
static std::string  g_company;                  // detail page
static std::string  g_rowCompany [MAX_ROWS];    // what a click on row i opens ("" = nothing)
static long long    g_shownHour = -1;
static int          g_rowAct [MAX_ROWS];        // ACT_* for row i
static int          g_rowArg [MAX_ROWS];
static std::string  g_message;                  // result of the last order, shown in the status line
static int          g_skip = 0;                 // rows of the page scrolled away above the window (not the list page)
static std::string  g_skipFor;                  // the page g_skip belongs to
static int          g_bottom = 0;               // the page's height so far, in pixels below the first row

// The option ticket on the trade page.
static int          g_tKind = RI_TRADE_PUT;
static int          g_tStrike = 2;              // slot: at the price
static int          g_tExpiry = 0;
static int          g_tQty = 2;                 // index into kQty
static int          g_position = 0;             // option id on the position page
static const int    kQty [] = { 10, 25, 50, 100, 250, 500, 0 };     // 0 = as many as the limit allows
#define NUM_QTY     ( (int) ( sizeof ( kQty ) / sizeof ( kQty [0] ) ) )

static void Rebuild ();

// --- translated labels ----------------------------------------------------------

static const char *SectorLabel ( int sector )
{
    switch ( sector ) {
        case RI_SECTOR_TECH:        return UT ( "market.sector.tech", "Technology" );
        case RI_SECTOR_FINANCE:     return UT ( "market.sector.finance", "Finance" );
        case RI_SECTOR_BIOTECH:     return UT ( "market.sector.biotech", "Biotech" );
        case RI_SECTOR_INDUSTRIAL:  return UT ( "market.sector.industrial", "Industrial" );
        case RI_SECTOR_DEFENCE:     return UT ( "market.sector.defence", "Defence" );
        case RI_SECTOR_MEDIA:       return UT ( "market.sector.media", "Media" );
        case RI_SECTOR_ENERGY:      return UT ( "market.sector.energy", "Energy" );
        case RI_SECTOR_CONSUMER:    return UT ( "market.sector.consumer", "Consumer" );
    }
    return "";
}

static const char *LifeLabel ( int life )
{
    switch ( life ) {
        case RI_LIFE_STABLE:            return UT ( "market.life.stable", "Stable" );
        case RI_LIFE_EXPANDING:         return UT ( "market.life.expanding", "Expanding" );
        case RI_LIFE_DEFENSIVE:         return UT ( "market.life.defensive", "Defensive" );
        case RI_LIFE_RUTHLESS:          return UT ( "market.life.ruthless", "Ruthless" );
        case RI_LIFE_DISTRESSED:        return UT ( "market.life.distressed", "Distressed" );
        case RI_LIFE_INVESTIGATED:      return UT ( "market.life.investigated", "Investigated" );
        case RI_LIFE_ADMINISTRATION:    return UT ( "market.life.administration", "Suspended" );
        case RI_LIFE_DEFUNCT:           return UT ( "market.life.defunct", "Delisted" );
    }
    return "";
}

static const char *LifeTip ( int life )
{
    switch ( life ) {
        case RI_LIFE_STABLE:            return UT ( "market.lifetip.stable", "Business as usual. Ordinary contracts at ordinary pay." );
        case RI_LIFE_EXPANDING:         return UT ( "market.lifetip.expanding", "Growing fast and flush with cash. Hires often, pays well, wants rivals' research." );
        case RI_LIFE_DEFENSIVE:         return UT ( "market.lifetip.defensive", "Recently hurt. Wants attackers traced and its own records protected." );
        case RI_LIFE_RUTHLESS:          return UT ( "market.lifetip.ruthless", "Playing dirty. Sabotage and framing jobs, and it pays for silence." );
        case RI_LIFE_DISTRESSED:        return UT ( "market.lifetip.distressed", "Short of cash. Pays badly, except for the occasional desperate gamble." );
        case RI_LIFE_INVESTIGATED:      return UT ( "market.lifetip.investigated", "Under investigation. Pays over the odds to make records disappear." );
        case RI_LIFE_ADMINISTRATION:    return UT ( "market.lifetip.administration", "In administration. Trading suspended, no contracts until it is rescued." );
        case RI_LIFE_DEFUNCT:           return UT ( "market.lifetip.defunct", "Liquidated. Gone for good." );
    }
    return "";
}

static const char *KindLabel ( int kind )
{
    switch ( kind ) {
        case 1:  return UT ( "market.kind.steal", "Stealing files" );
        case 2:  return UT ( "market.kind.destroy", "Destroying files" );
        case 3:  return UT ( "market.kind.find", "Finding data" );
        case 4:  return UT ( "market.kind.change", "Changing records" );
        case 5:  return UT ( "market.kind.frame", "Framing people" );
        case 6:  return UT ( "market.kind.trace", "Tracing hackers" );
        case 7:  return UT ( "market.kind.account", "Moving money" );
        case 8:  return UT ( "market.kind.computer", "Destroying systems" );
        case 9:  return UT ( "market.kind.company", "Ruining a rival" );
        case 10: return UT ( "market.kind.user", "Removing people" );
    }
    return "";
}

static const char *MoodLabel ( int mood )
{
    if ( mood <= -60 ) return UT ( "market.mood.panic", "Panic" );
    if ( mood <= -25 ) return UT ( "market.mood.fear", "Fearful" );
    if ( mood <   25 ) return UT ( "market.mood.calm", "Calm" );
    if ( mood <   60 ) return UT ( "market.mood.confident", "Confident" );
    return UT ( "market.mood.euphoria", "Euphoric" );
}

static std::string Pct ( double v )
{
    char b [32];
    UplinkSnprintf ( b, sizeof ( b ), "%+.1f%%", v );
    return b;
}

// --- rows -----------------------------------------------------------------------

static void RowName ( char *out, size_t size, const char *kind, int i )
{
    UplinkSnprintf ( out, size, "ri_b5_%s %d", kind, i );
}

static void RemoveRows ()
{
    for ( int i = 0; i < MAX_ROWS; ++i ) {
        char n [32];
        RowName ( n, sizeof ( n ), "label", i ); EclRemoveButton ( n );
        RowName ( n, sizeof ( n ), "value", i ); EclRemoveButton ( n );
        g_rowCompany [i].clear ();
        g_rowAct [i] = ACT_NONE;
        g_rowArg [i] = 0;
    }
    EclRemoveButton ( "ri_b5_graph" );
}

static void OpenCompany ( const std::string &name )
{
    if ( name.empty () ) return;
    if ( g_page != PAGE_DETAIL ) g_back = g_page;
    g_company = name;
    g_page = PAGE_DETAIL;
    Rebuild ();
}

static void DoAction ( int act, int arg, const std::string &company );

static std::string Credits ( long long value );

// ReImagined (P7): selling at a loss asks first, naming the loss. Profitable sales stay one click.
static int         g_pendAct = 0, g_pendArg = 0;
static std::string g_pendCompany;

static void SellLossYes ( Button * )
{
    remove_msgbox ();
    DoAction ( g_pendAct, g_pendArg, g_pendCompany );
}

// True (and a message in 'msg') when this click would sell below what was paid.
static bool SaleAtLoss ( int act, int arg, char *msg, size_t size )
{
    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    if ( act == ACT_SELL_SHARES ) {
        const RiMktCompany *c = m.Find ( g_company.c_str () );
        int owned = RiTradeSharesOwned ( g_company.c_str () );
        int qty = arg > 0 && arg < owned ? arg : owned;
        long long held = 0; double paid = 0;
        for ( int k = 0; k < t.NumLots (); ++k )
            if ( t.GetLot ( k )->company == g_company ) { held += t.GetLot ( k )->qty; paid += t.GetLot ( k )->qty * t.GetLot ( k )->price; }
        if ( !c || held <= 0 || qty <= 0 ) return false;
        double avg = paid / held;
        long long loss = (long long) ( ( avg - (int) ( c->price + 0.5 ) ) * qty + 0.5 );
        if ( loss <= 0 ) return false;
        UtFormat ( msg, size, UT ( "trade.mon.loss_shares", "Sell {1} {2} shares at {3}c each?\nYou paid {4}c on average, so this locks in a loss of {5}c." ),
                   UtArg ( qty ), g_company.c_str (), Credits ( (int) ( c->price + 0.5 ) ).c_str (), Credits ( (long long) ( avg + 0.5 ) ).c_str (), Credits ( loss ).c_str () );
        return true;
    }
    if ( act == ACT_SELL_OPTION ) {
        for ( int k = 0; k < t.NumOptions (); ++k ) {
            const RiOptionPos *o = t.GetOption ( k );
            if ( o->id != arg ) continue;
            int worth = t.OptionWorth ( *o, m, RiMarketHourNow () );
            if ( worth >= o->premium ) return false;
            UtFormat ( msg, size, UT ( "trade.mon.loss_option", "Sell this option back for {1}c?\nYou paid {2}c, so this locks in a loss of {3}c." ),
                       Credits ( worth ).c_str (), Credits ( o->premium ).c_str (), Credits ( (long long) o->premium - worth ).c_str () );
            return true;
        }
    }
    return false;
}

static void RowClick ( Button *button )
{
    int i = -1;
    const char *space = strrchr ( button->name, ' ' );
    if ( space ) i = atoi ( space + 1 );
    if ( i < 0 || i >= MAX_ROWS ) return;
    if ( g_rowAct [i] != ACT_NONE ) {
        std::string company = g_rowCompany [i];
        char lossMsg [320];
        if ( SaleAtLoss ( g_rowAct [i], g_rowArg [i], lossMsg, sizeof ( lossMsg ) ) ) {         // ReImagined (P7)
            g_pendAct = g_rowAct [i]; g_pendArg = g_rowArg [i]; g_pendCompany = company;
            create_yesnomsgbox ( UT ( "trade.mon.loss_title", "Sell at a loss" ), lossMsg, SellLossYes );
            return;
        }
        DoAction ( g_rowAct [i], g_rowArg [i], company );
        return;
    }
    std::string name = g_rowCompany [i];        // copy: Rebuild clears the table
    OpenCompany ( name );
}

// Where something 'offset' pixels below the first row and 'height' tall goes on screen; false when it
// is scrolled out of the window (above it, or below the status line). Notes how tall the page is.
static bool Place ( int offset, int height, int &y )
{
    if ( offset + height > g_bottom ) g_bottom = offset + height;
    int top = offset - g_skip * ROW_H;
    y = g_y0 + 44 + top;
    return top >= 0 && top + height <= g_rows * ROW_H;
}

// y is relative to the first row; returns the next free row index
static int Row ( int i, int yoffset, const char *label, const char *tip, const char *value, const char *company = NULL )
{
    if ( i >= MAX_ROWS ) return i;
    char l [32], v [32];
    RowName ( l, sizeof ( l ), "label", i );
    RowName ( v, sizeof ( v ), "value", i );
    int y;
    if ( !Place ( yoffset + i * ROW_H, 15, y ) ) {          // scrolled away: no buttons, the click table stays clear
        g_rowCompany [i].clear ();
        return i + 1;
    }
    int valuew = value && *value ? 78 : 0;
    EclRegisterButton ( g_x0, y, g_w - valuew - ( valuew ? 4 : 0 ), 15, (char *) label, (char *) tip, l );
    if ( valuew ) EclRegisterButton ( g_x0 + g_w - valuew, y, valuew, 15, (char *) value, (char *) tip, v );
    if ( company && *company ) {
        g_rowCompany [i] = company;
        EclRegisterButtonCallbacks ( l, textbutton_draw, RowClick, button_click, button_highlight );
        if ( valuew ) EclRegisterButtonCallbacks ( v, textbutton_draw, RowClick, button_click, button_highlight );
    }
    else {
        EclRegisterButtonCallbacks ( l, textbutton_draw, NULL, NULL, NULL );
        if ( valuew ) EclRegisterButtonCallbacks ( v, textbutton_draw, NULL, NULL, NULL );
    }
    return i + 1;
}

// A row that does something when clicked.
static int ActRow ( int i, int yoffset, const char *label, const char *tip, const char *value, int act, int arg = 0, const char *company = NULL )
{
    if ( i >= MAX_ROWS ) return i;
    int next = Row ( i, yoffset, label, tip, value, company && *company ? company : " " );
    if ( g_rowCompany [i].empty () ) return next;           // scrolled away
    g_rowAct [i] = act;
    g_rowArg [i] = arg;
    if ( !company || !*company ) g_rowCompany [i].clear ();
    return next;
}

static void SetCaption ( const char *name, const char *text )
{
    if ( EclGetButton ( (char *) name ) ) EclGetButton ( (char *) name )->SetCaption ( (char *) text );
}

static std::string PriceAndChange ( const RiMktCompany &c )
{
    char b [48];
    if ( c.life == RI_LIFE_DEFUNCT )            return LifeLabel ( c.life );
    if ( c.life == RI_LIFE_ADMINISTRATION )     return LifeLabel ( c.life );
    UplinkSnprintf ( b, sizeof ( b ), "%d %+.1f%%", (int) ( c.price + 0.5 ), c.DayChangePct () );
    return b;
}

// --- price graph ------------------------------------------------------------------

static void GraphDraw ( Button *button, bool highlighted, bool clicked )
{
    clear_draw ( button->x, button->y, button->width, button->height );

    const RiMktCompany *c = RiMarketGet ().Find ( g_company.c_str () );
    const std::vector<float> *series = c ? &c->daily : &RiMarketGet ().IndexDaily ();
    float last = c ? (float) c->price : (float) RiMarketGet ().Index ();

    std::vector<float> points ( series->begin (), series->end () );
    points.push_back ( last );
    if ( points.size () > 60 ) points.erase ( points.begin (), points.end () - 60 );

    float lo = points [0], hi = points [0];
    for ( size_t i = 1; i < points.size (); ++i ) { lo = (std::min) ( lo, points [i] ); hi = (std::max) ( hi, points [i] ); }
    if ( hi - lo < 0.001f ) { hi += 1.0f; lo -= 1.0f; }

    int x0 = button->x + 2, x1 = button->x + button->width - 3;
    int y0 = button->y + 3, y1 = button->y + button->height - 4;

    RiPalColour ( RI_PAL_DEEP, 1.0f, 0.25f, 0.3f, 0.55f );
    glBegin ( GL_LINE_LOOP );
        glVertex2i ( button->x, button->y );
        glVertex2i ( button->x + button->width - 1, button->y );
        glVertex2i ( button->x + button->width - 1, button->y + button->height - 1 );
        glVertex2i ( button->x, button->y + button->height - 1 );
    glEnd ();

    if ( points.size () >= 2 ) {
        bool up = points.back () >= points.front ();
        if ( up ) glColor4f ( 0.3f, 0.9f, 0.4f, 1.0f );
        else      glColor4f ( 0.95f, 0.35f, 0.3f, 1.0f );
        glBegin ( GL_LINE_STRIP );
        for ( size_t i = 0; i < points.size (); ++i ) {
            double fx = (double) i / ( points.size () - 1 );
            double fy = ( points [i] - lo ) / ( hi - lo );
            glVertex2d ( x0 + fx * ( x1 - x0 ), y1 - fy * ( y1 - y0 ) );
        }
        glEnd ();
    }
}

// The graph below row 'rows' (the rows above it)
static void AddGraph ( int rows, const char *tip )
{
    int y;
    if ( !Place ( rows * ROW_H + 2, GRAPH_H, y ) ) return;
    EclRegisterButton ( g_x0, y, g_w, GRAPH_H, "", (char *) tip, "ri_b5_graph" );
    EclRegisterButtonCallbacks ( "ri_b5_graph", GraphDraw, NULL, NULL, NULL );
}

// --- trading helpers ------------------------------------------------------------------

// 1234567 -> "1,234,567"
static std::string Credits ( long long value )
{
    char digits [32];
    UplinkSnprintf ( digits, sizeof ( digits ), "%lld", value < 0 ? -value : value );
    std::string out;
    int n = (int) strlen ( digits );
    for ( int i = 0; i < n; ++i ) {
        if ( i > 0 && ( n - i ) % 3 == 0 ) out += ',';
        out += digits [i];
    }
    return value < 0 ? "-" + out : out;
}

static int PlayerBalance ()
{
    return game->GetWorld ()->GetPlayer ()->GetBalance ();
}

// Shares at today's prices plus what the options would fetch if sold back now.
static long long PortfolioValue ()
{
    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    long long total = 0;
    for ( int k = 0; k < m.NumCompanies (); ++k ) {
        const RiMktCompany *c = m.GetCompany ( k );
        if ( !c->IsListed () ) continue;
        int owned = RiTradeSharesOwned ( c->name.c_str () );
        if ( owned > 0 ) total += (long long) owned * (int) ( c->price + 0.5 );
    }
    for ( int k = 0; k < t.NumOptions (); ++k )
        total += t.OptionWorth ( *t.GetOption ( k ), m, RiMarketHourNow () );
    return total;
}

static int TicketQty ( const char *company )
{
    int qty = kQty [g_tQty];
    return qty > 0 ? qty : RiTradeOptionRoom ( company );
}

static std::string DaysLeft ( const RiOptionPos &o )
{
    char b [48];
    long long hours = o.expiryHour - RiMarketHourNow ();
    if ( hours < 0 ) hours = 0;
    if ( hours >= 48 ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.days_left", "{1} days" ), UtArg ( (int) ( hours / 24 ) ) );
    else               UtFormat ( b, sizeof ( b ), UT ( "trade.mon.hours_left", "{1} hours" ), UtArg ( (int) hours ) );
    return b;
}

static void DoAction ( int act, int arg, const std::string &company )
{
    char b [160];
    int result = RI_TRADE_OK, cost = 0;
    const char *name = g_company.c_str ();

    switch ( act ) {
        case ACT_OPEN_TRADE:
            if ( !company.empty () ) g_company = company;
            g_page = PAGE_TRADE;
            break;
        case ACT_OPEN_PORTFOLIO:
            g_page = PAGE_PORTFOLIO;
            break;
        case ACT_BUY_SHARES: {
            int qty = arg > 0 ? arg : RiTradeMaxSharesAffordable ( name );
            result = RiTradeShares ( name, qty > 0 ? qty : 1 );
            if ( result == RI_TRADE_OK ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.bought_shares", "Bought {1} shares." ), UtArg ( qty ) );
            break;
        }
        case ACT_SELL_SHARES: {
            int owned = RiTradeSharesOwned ( name );
            int qty = arg > 0 && arg < owned ? arg : owned;
            result = RiTradeShares ( name, -qty );
            if ( result == RI_TRADE_OK ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.sold_shares", "Sold {1} shares." ), UtArg ( qty ) );
            break;
        }
        case ACT_CYCLE_KIND:    g_tKind = g_tKind == RI_TRADE_PUT ? RI_TRADE_CALL : RI_TRADE_PUT;  break;
        case ACT_CYCLE_STRIKE:  g_tStrike = ( g_tStrike + 1 ) % RI_TRADE_NUM_STRIKES;              break;
        case ACT_CYCLE_EXPIRY:  g_tExpiry = ( g_tExpiry + 1 ) % RI_TRADE_NUM_EXPIRIES;             break;
        case ACT_CYCLE_QTY:     g_tQty = ( g_tQty + 1 ) % NUM_QTY;                                 break;
        case ACT_BUY_OPTION:
            result = RiTradeBuyOption ( name, g_tKind, g_tStrike, g_tExpiry, TicketQty ( name ), &cost );
            if ( result == RI_TRADE_OK ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.bought_option", "Option bought for {1}c." ), Credits ( cost ).c_str () );
            break;
        case ACT_OPEN_POSITION:
            g_position = arg;
            g_page = PAGE_POSITION;
            break;
        case ACT_SELL_OPTION:
            result = RiTradeCloseOption ( arg, &cost );
            if ( result == RI_TRADE_OK ) {
                UtFormat ( b, sizeof ( b ), UT ( "trade.mon.sold_option", "Option sold back for {1}c." ), Credits ( cost ).c_str () );
                g_page = PAGE_PORTFOLIO;
            }
            break;
        case ACT_MAKE_FRONT: {      // ReImagined (Batch 4): buy a controlling stake
            std::string msg;
            RiFrontBuyStake ( name, &msg );
            g_message = msg;
            Rebuild ();
            return;
        }
        case ACT_TOGGLE_WATCH:
            result = RiTradeToggleWatch ( name );
            UtFormat ( b, sizeof ( b ), "%s", RiTradingGet ().IsWatched ( name ) ? UT ( "trade.mon.watch_added", "Added to watchlist." ) : UT ( "trade.mon.watch_removed", "Removed from watchlist." ) );
            break;
        case ACT_SHORT:
            result = RiTradeOpenShort ( name, arg, &cost );
            if ( result == RI_TRADE_OK ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.shorted", "Short opened; {1}c margin reserved." ), Credits ( cost ).c_str () );
            break;
        case ACT_COVER_SHORT:
            result = RiTradeCoverShort ( arg, &cost );
            if ( result == RI_TRADE_OK ) UtFormat ( b, sizeof ( b ), UT ( "trade.mon.covered", "Short covered; {1}c returned." ), Credits ( cost ).c_str () );
            break;
        case ACT_BUY_LIMIT:
            result = RiTradeAddShareOrder ( name, RI_ORDER_BUY, arg, RiMarketGet ().Find ( name )->price * 0.9 );
            if ( result == RI_TRADE_OK ) snprintf ( b, sizeof ( b ), "%s", UT ( "trade.mon.limit_set", "Limit buy set at 90% of the current price." ) );
            break;
        case ACT_STOP_LOSS:
            result = RiTradeAddShareOrder ( name, RI_ORDER_STOP, arg, RiMarketGet ().Find ( name )->price * 0.9 );
            if ( result == RI_TRADE_OK ) snprintf ( b, sizeof ( b ), "%s", UT ( "trade.mon.stop_set", "Stop loss set at 90% of the current price." ) );
            break;
        case ACT_OPTION_TARGET: {
            const RiOptionPos *o = RiTradingGet ().FindOption ( arg );
            result = o ? RiTradeAddOptionTarget ( arg, o->premium * 2.0 ) : RI_TRADE_NOT_FOUND;
            if ( result == RI_TRADE_OK ) snprintf ( b, sizeof ( b ), "%s", UT ( "trade.mon.target_set", "Sell-back target set at twice the premium." ) );
            break;
        }
        default: return;
    }

    bool order = act >= ACT_BUY_SHARES && act != ACT_CYCLE_KIND && act != ACT_CYCLE_STRIKE && act != ACT_CYCLE_EXPIRY && act != ACT_CYCLE_QTY && act != ACT_OPEN_POSITION && act != ACT_OPEN_PORTFOLIO && act != ACT_OPEN_TRADE;
    if ( order ) g_message = result == RI_TRADE_OK ? b : RiTradeResultText ( result );
    Rebuild ();
}

// --- pages ------------------------------------------------------------------------

struct ByChange {
    bool operator () ( const RiMktCompany *a, const RiMktCompany *b ) const { return a->DayChangePct () > b->DayChangePct (); }
};
struct ByName {
    bool operator () ( const RiMktCompany *a, const RiMktCompany *b ) const { return a->name < b->name; }
};

static void BuildOverview ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    SetCaption ( "ri_b5_page", UT ( "market.mon.page_overview", "Overview (click for all companies)" ) );

    char v [64];
    int i = 0;
    UplinkSnprintf ( v, sizeof ( v ), "%.0f %+.1f%%", m.Index (), m.IndexDayChangePct () );
    i = Row ( i, 0, UT ( "market.mon.index", "Uplink Composite" ), UT ( "market.mon.index_tip", "Value of every listed company, 1000 at the start" ), v );
    i = Row ( i, 0, UT ( "market.mon.mood", "Market mood" ), UT ( "market.mon.mood_tip", "Frightened markets mean defensive companies and security work" ), MoodLabel ( m.Mood () ) );
    UplinkSnprintf ( v, sizeof ( v ), "%d / 100", (int) ( m.Notoriety () + 0.5 ) );
    i = Row ( i, 0, UT ( "market.mon.notoriety", "Your notoriety" ), UT ( "market.mon.notoriety_tip", "How well the corporate world knows what you do. Fades slowly." ), v );

    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( PortfolioValue () ).c_str () );
    i = ActRow ( i, 0, UT ( "trade.mon.portfolio", "Your portfolio" ), UT ( "trade.mon.portfolio_tip", "Your shares and options, and what the regulator has on you. Click to open." ), v, ACT_OPEN_PORTFOLIO );
    i = ActRow ( i, 0, UT ( "trade.mon.trade_index", "Trade UPLX index options" ), UT ( "trade.mon.trade_index_tip", "Calls and puts on the composite index. No single-company hack taint." ), UT ( "trade.mon.trade", "Trade" ), ACT_OPEN_TRADE, 0, RI_TRADE_INDEX );

    AddGraph ( i, UT ( "market.mon.graph_index", "The index over the last 60 days" ) );
    int yoff = GRAPH_H + 6;

    std::vector<const RiMktCompany *> list;
    for ( int k = 0; k < m.NumCompanies (); ++k )
        if ( m.GetCompany ( k )->IsTrading () ) list.push_back ( m.GetCompany ( k ) );
    std::sort ( list.begin (), list.end (), ByChange () );

    int room = g_rows - i - ( yoff + ROW_H - 1 ) / ROW_H;
    int each = ( room - 2 ) / 2;
    if ( each > 6 ) each = 6;
    if ( each < 1 ) each = 1;
    if ( each * 2 > (int) list.size () ) each = (int) list.size () / 2;

    i = Row ( i, yoff, UT ( "market.mon.gainers", "TODAY'S GAINERS" ), "", "" );
    for ( int k = 0; k < each; ++k )
        i = Row ( i, yoff, list [k]->name.c_str (), UT ( "market.mon.open_tip", "Click for the company's details" ), PriceAndChange ( *list [k] ).c_str (), list [k]->name.c_str () );
    i = Row ( i, yoff, UT ( "market.mon.losers", "TODAY'S LOSERS" ), "", "" );
    for ( int k = 0; k < each; ++k ) {
        const RiMktCompany *c = list [list.size () - 1 - k];
        i = Row ( i, yoff, c->name.c_str (), UT ( "market.mon.open_tip", "Click for the company's details" ), PriceAndChange ( *c ).c_str (), c->name.c_str () );
    }

    UtFormat ( status, statusSize, UT ( "market.mon.status_overview", "{1} companies trading" ), UtArg ( m.NumTrading () ) );
}

static void BuildList ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    SetCaption ( "ri_b5_page", UT ( "market.mon.page_list", "All companies (click for overview)" ) );

    std::vector<const RiMktCompany *> list;
    for ( int k = 0; k < m.NumCompanies (); ++k ) list.push_back ( m.GetCompany ( k ) );
    std::sort ( list.begin (), list.end (), ByName () );

    int n = (int) list.size ();
    if ( g_top >= n ) g_top = n > g_rows ? n - g_rows : 0;
    if ( g_top < 0 ) g_top = 0;
    for ( int i = 0; i < g_rows && g_top + i < n; ++i ) {
        const RiMktCompany *c = list [g_top + i];
        Row ( i, 0, c->name.c_str (), LifeTip ( c->life ), PriceAndChange ( *c ).c_str (), c->name.c_str () );
    }
    int last = g_top + g_rows < n ? g_top + g_rows : n;
    UtFormat ( status, statusSize, UT ( "market.mon.status_list", "{1} to {2} of {3}" ), UtArg ( n ? g_top + 1 : 0 ), UtArg ( last ), UtArg ( n ) );
}

static void BuildDetail ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    const RiMktCompany *c = m.Find ( g_company.c_str () );
    if ( !c ) { g_page = g_back; Rebuild (); return; }

    SetCaption ( "ri_b5_page", c->name.c_str () );

    char v [64];
    int i = 0;
    const char *none = "";

    if ( c->IsTrading () ) UplinkSnprintf ( v, sizeof ( v ), "%d %+.1f%%", (int) ( c->price + 0.5 ), c->DayChangePct () )
    else                   UplinkSnprintf ( v, sizeof ( v ), "%s", LifeLabel ( c->life ) )
    i = Row ( i, 0, UT ( "market.mon.price", "Share price" ), UT ( "market.mon.price_tip", "Latest price and the change since yesterday's close" ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%d", RiTradeSharesOwned ( c->name.c_str () ) );
    i = ActRow ( i, 0, UT ( "trade.mon.trade", "Trade (you hold)" ), UT ( "trade.mon.trade_tip", "Buy and sell shares, calls and puts in this company. Click to open." ), v, ACT_OPEN_TRADE );
    i = ActRow ( i, 0, RiTradingGet ().IsWatched ( c->name.c_str () ) ? UT ( "trade.mon.unwatch", "Remove from watchlist" ) : UT ( "trade.mon.watch", "Add to watchlist" ),
                 UT ( "trade.mon.watch_tip", "Alerts for daily moves and in-the-money or expiring options on watched companies" ), RiTradingGet ().IsWatched ( c->name.c_str () ) ? UT ( "trade.mon.watched", "Watching" ) : "", ACT_TOGGLE_WATCH );

    AddGraph ( i, UT ( "market.mon.graph_company", "Daily closing prices, up to 60 days" ) );
    int yoff = GRAPH_H + 6;

    i = Row ( i, yoff, UT ( "market.mon.month", "Last 30 days" ), none, Pct ( c->ChangePctOverDays ( 30 ) ).c_str () );
    UplinkSnprintf ( v, sizeof ( v ), "%d", (int) c->nextEarningsDay );
    i = Row ( i, yoff, UT ( "trade.mon.earnings", "Next earnings (day)" ), UT ( "trade.mon.earnings_tip", "The staggered 30-day earnings calendar" ), v );
    i = Row ( i, yoff, UT ( "market.mon.sector", "Sector" ), none, SectorLabel ( c->sector ) );
    i = Row ( i, yoff, UT ( "market.mon.behaviour", "Behaviour" ), LifeTip ( c->life ), LifeLabel ( c->life ) );
    i = Row ( i, yoff, UT ( "market.mon.analysts", "Analysts say" ), UT ( "market.mon.analysts_tip", "The consensus rating. Changes move the price." ),
              c->rating > 0 ? UT ( "market.rating.buy", "Buy" ) : ( c->rating < 0 ? UT ( "market.rating.sell", "Sell" ) : UT ( "market.rating.hold", "Hold" ) ) );

    if ( c->takeoverTimer > 0 && !c->takeoverBidder.empty () )
        i = Row ( i, yoff, UT ( "market.mon.bid", "Bid from" ), UT ( "market.mon.bid_tip", "A takeover battle. Both sides are hiring." ), c->takeoverBidder.c_str (), c->takeoverBidder.c_str () );

    UplinkSnprintf ( v, sizeof ( v ), "%+d", (int) c->standing );
    i = Row ( i, yoff, UT ( "market.mon.standing", "Your standing" ), UT ( "market.mon.standing_tip", "-100 to 100. Work for them to raise it; get caught attacking them to lose it." ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%d / 100", (int) c->heat );
    i = Row ( i, yoff, UT ( "market.mon.heat", "Suspicion of you" ), UT ( "market.mon.heat_tip", "How hard they are looking for whoever keeps attacking them" ), v );

    // What that means on the job board
    i = Row ( i, yoff, UT ( "market.mon.contracts", "CONTRACT OUTLOOK" ), none, none );
    double avg = 0; int trading = 0;
    for ( int k = 0; k < m.NumCompanies (); ++k )
        if ( m.GetCompany ( k )->IsTrading () ) { avg += m.HiringWeight ( m.GetCompany ( k ) ); ++trading; }
    if ( trading ) avg /= trading;
    double hiring = avg > 0 ? m.HiringWeight ( c ) / avg : 0;
    const char *hl = hiring <= 0.01 ? UT ( "market.hiring.none", "None" )
                   : hiring <  0.6  ? UT ( "market.hiring.rare", "Rarely" )
                   : hiring <  1.4  ? UT ( "market.hiring.normal", "Normal" )
                   :                  UT ( "market.hiring.often", "Often" );
    i = Row ( i, yoff, UT ( "market.mon.hiring", "Hires you" ), UT ( "market.mon.hiring_tip", "How often its contracts reach you, compared with the average company" ), hl );

    if ( c->IsTrading () ) {
        // kind 0: the base offer, without the per-contract gamble a distressed company may take
        UplinkSnprintf ( v, sizeof ( v ), "%d%%", (int) ( m.PriceOffer ( c, 0 ).multiplier * 100.0 + 0.5 ) );
        i = Row ( i, yoff, UT ( "market.mon.pay", "Pays" ), UT ( "market.mon.pay_tip", "Typical payment compared with the standard rate for the job" ), v );

        int best = 0, second = 0;
        for ( int kind = 1; kind <= 10; ++kind ) {
            double w = m.NeedWeight ( c, kind );
            if ( !best || w > m.NeedWeight ( c, best ) ) { second = best; best = kind; }
            else if ( !second || w > m.NeedWeight ( c, second ) ) second = kind;
        }
        if ( best && m.NeedWeight ( c, best ) > 1.05 ) {
            i = Row ( i, yoff, UT ( "market.mon.wants", "Wants most" ), none, none );
            i = Row ( i, yoff, ( std::string ( "  " ) + KindLabel ( best ) ).c_str (), none, none );
            if ( second && m.NeedWeight ( c, second ) > 1.05 )
                i = Row ( i, yoff, ( std::string ( "  " ) + KindLabel ( second ) ).c_str (), none, none );
        }
    }

    bool header = false;
    for ( int k = 0; k < RI_MKT_MAX_RIVALS; ++k ) {
        if ( c->rivals [k].empty () || !m.Find ( c->rivals [k].c_str () ) ) continue;
        if ( !header ) { i = Row ( i, yoff, UT ( "market.mon.rivals", "RIVALS" ), none, none ); header = true; }
        const RiMktCompany *r = m.Find ( c->rivals [k].c_str () );
        i = Row ( i, yoff, r->name.c_str (), UT ( "market.mon.open_tip", "Click for the company's details" ), PriceAndChange ( *r ).c_str (), r->name.c_str () );
    }

    snprintf ( status, statusSize, "%s", UT ( "market.mon.status_detail", "Click the name to go back" ) );
}


// Shares and the option ticket for one company.
static void BuildTrade ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    RiMktCompany synthetic;
    const RiMktCompany *c = g_company == RI_TRADE_INDEX ? ( t.Underlying ( m, RI_TRADE_INDEX, synthetic ) ? &synthetic : NULL ) : m.Find ( g_company.c_str () );
    if ( !c ) { g_page = PAGE_OVERVIEW; Rebuild (); return; }
    const char *name = c->name.c_str ();
    bool index = g_company == RI_TRADE_INDEX;

    char cap [160];
    UtFormat ( cap, sizeof ( cap ), UT ( "trade.mon.page_trade", "Trade {1}" ), name );
    SetCaption ( "ri_b5_page", cap );

    char v [64], l [96];
    int i = 0;
    const char *none = "";
    int price = (int) ( c->price + 0.5 );
    int owned = RiTradeSharesOwned ( name );

    i = Row ( i, 0, UT ( "market.mon.price", "Share price" ), none, PriceAndChange ( *c ).c_str () );
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( PlayerBalance () ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.cash", "Your balance" ), none, v );
    UplinkSnprintf ( v, sizeof ( v ), "%d", owned );
    i = Row ( i, 0, UT ( "trade.mon.held", "Shares you hold" ), none, v );

    if ( !c->IsTrading () ) {
        i = Row ( i, 0, UT ( "trade.mon.no_trading", "No trading while it is suspended." ), LifeTip ( c->life ), none );
        snprintf ( status, statusSize, "%s", UT ( "trade.mon.status_back", "Click the name to go back" ) );
        return;
    }

    if ( !index ) {
        const char *buyTip = UT ( "trade.mon.buy_tip", "Estimated fill includes square-root market impact and the 0.5% broker fee." );
        static const int lots [] = { 10, 100 };
        for ( int k = 0; k < 2; ++k ) {
            UtFormat ( l, sizeof ( l ), UT ( "trade.mon.buy_n", "Buy {1} shares" ), UtArg ( lots [k] ) );
            UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( (long long) ( lots [k] * RiTradeShareFill ( name, lots [k] ) + RiTradeShareFee ( name, lots [k] ) ) ).c_str () );
            i = ActRow ( i, 0, l, buyTip, v, ACT_BUY_SHARES, lots [k] );
        }
        int most = RiTradeMaxSharesAffordable ( name );
        if ( most > 100 ) {
            UtFormat ( l, sizeof ( l ), UT ( "trade.mon.buy_max", "Buy {1} (all you can)" ), UtArg ( most ) );
            i = ActRow ( i, 0, l, buyTip, UT ( "trade.mon.fill_tip", "Impact included at execution" ), ACT_BUY_SHARES, most );
        }
        if ( owned > 0 ) {
            const char *sellTip = UT ( "trade.mon.sell_tip", "Estimated fill includes market impact and broker fee" );
            if ( owned > 10 ) i = ActRow ( i, 0, UT ( "trade.mon.sell_10", "Sell 10 shares" ), sellTip, "", ACT_SELL_SHARES, 10 );
            UtFormat ( l, sizeof ( l ), UT ( "trade.mon.sell_all", "Sell all {1}" ), UtArg ( owned ) );
            i = ActRow ( i, 0, l, sellTip, "", ACT_SELL_SHARES, 0 );
            i = ActRow ( i, 0, UT ( "trade.mon.stop", "Set stop loss (all shares)" ), UT ( "trade.mon.stop_tip", "Sells all current shares if price falls to 90% of today's price" ), UT ( "trade.mon.set", "Set" ), ACT_STOP_LOSS, owned );
        }
        i = ActRow ( i, 0, UT ( "trade.mon.limit_buy", "Limit buy 10 at 90% price" ), UT ( "trade.mon.limit_buy_tip", "Standing buy order processed each market hour" ), UT ( "trade.mon.set", "Set" ), ACT_BUY_LIMIT, 10 );
        i = ActRow ( i, 0, UT ( "trade.mon.short", "Short 10 shares" ), UT ( "trade.mon.short_tip", "50% margin; daily borrow fee; bearish hacks taint shorts like puts" ), UT ( "trade.mon.sell_short", "Sell short" ), ACT_SHORT, 10 );
        for ( int k = 0; k < t.NumShorts (); ++k ) {
            const RiShortPos *s = t.GetShort ( k );
            if ( s->company != name ) continue;
            UtFormat ( l, sizeof ( l ), UT ( "trade.mon.cover", "Cover short {1}" ), UtArg ( s->qty ) );
            i = ActRow ( i, 0, l, UT ( "trade.mon.cover_tip", "Buy back the shares and release remaining margin" ), "", ACT_COVER_SHORT, s->id );
        }
        UplinkSnprintf ( v, sizeof ( v ), "%d", (int) c->nextEarningsDay );
        i = Row ( i, 0, UT ( "trade.mon.earnings", "Next earnings (day)" ), UT ( "trade.mon.earnings_tip", "The staggered 30-day earnings calendar" ), v );
    }

    // ReImagined (Batch 4): a controlling stake makes the company one of your fronts (ECONOMY.md).
    if ( RiFrontOwned ( name ) )
        i = Row ( i, 0, UT ( "reimagined.econ.trade_is_front", "Your front company (see Accounts)" ), UT ( "reimagined.econ.trade_is_front_tip", "The regulator looks harder at your trades in it" ), none );
    else {
        int stake = 0, frontCost = RiFrontStakeCost ( name, &stake );
        if ( frontCost >= 0 ) {
            UtFormat ( l, sizeof ( l ), UT ( "reimagined.econ.trade_make_front", "Make it a front ({1} shares + fees)" ), UtArg ( stake ) );
            UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( frontCost ).c_str () );
            i = ActRow ( i, 0, l, UT ( "reimagined.econ.trade_make_front_tip",
                         "Buy a controlling stake: weekly income by the company's health, laundering through its books, and a closer look from the regulator" ),
                         v, ACT_MAKE_FRONT );
        }
    }

    // The option ticket: click a line to change it.
    i = Row ( i, 6, UT ( "trade.mon.options", "OPTION (click a line to change it)" ), none, none );
    int yoff = 6;

    i = ActRow ( i, yoff, UT ( "trade.mon.kind", "Type" ),
                 g_tKind == RI_TRADE_PUT ? UT ( "trade.mon.put_tip", "A put pays when the price is below the strike at expiry. This is how to bet against a company." )
                                         : UT ( "trade.mon.call_tip", "A call pays when the price is above the strike at expiry." ),
                 g_tKind == RI_TRADE_PUT ? UT ( "trade.mon.put", "Put (falls)" ) : UT ( "trade.mon.call", "Call (rises)" ), ACT_CYCLE_KIND );

    double strike = t.StrikeFor ( *c, g_tStrike );
    int pct = t.tuning.strikePct [g_tStrike];
    if ( pct == 0 )     UplinkSnprintf ( l, sizeof ( l ), "%s", UT ( "trade.mon.strike_at", "Strike (at the price)" ) )
    else if ( pct < 0 ) UtFormat ( l, sizeof ( l ), UT ( "trade.mon.strike_below", "Strike ({1}% below)" ), UtArg ( -pct ) );
    else                UtFormat ( l, sizeof ( l ), UT ( "trade.mon.strike_above", "Strike ({1}% above)" ), UtArg ( pct ) );
    UplinkSnprintf ( v, sizeof ( v ), "%dc", (int) strike );
    i = ActRow ( i, yoff, l, UT ( "trade.mon.strike_tip", "The price the option is measured against" ), v, ACT_CYCLE_STRIKE );

    UtFormat ( v, sizeof ( v ), UT ( "trade.mon.days", "{1} days" ), UtArg ( t.tuning.expiryDays [g_tExpiry] ) );
    i = ActRow ( i, yoff, UT ( "trade.mon.expiry", "Expires in" ), UT ( "trade.mon.expiry_tip", "Settled in cash on that day. You can sell it back earlier." ), v, ACT_CYCLE_EXPIRY );

    int qty = TicketQty ( name );
    UplinkSnprintf ( v, sizeof ( v ), "%d", qty );
    i = ActRow ( i, yoff, kQty [g_tQty] > 0 ? UT ( "trade.mon.qty", "Shares covered" ) : UT ( "trade.mon.qty_max", "Shares covered (limit)" ),
                 UT ( "trade.mon.qty_tip", "How many shares the option is on" ), v, ACT_CYCLE_QTY );

    int cost = 0;
    int result = RiTradeQuoteOption ( name, g_tKind, g_tStrike, g_tExpiry, qty, &cost );
    if ( cost > 0 ) {
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( cost ).c_str () );
        i = Row ( i, yoff, UT ( "trade.mon.premium", "Estimated fill" ), UT ( "trade.mon.premium_tip", "Premium including large-order impact" ), v );
        i = Row ( i, yoff, UT ( "trade.mon.max_loss", "Maximum loss" ), UT ( "trade.mon.max_loss_tip", "A long option can never lose more than its premium" ), v );
        double warning = t.ProspectiveTaint ( name, g_tKind == RI_TRADE_CALL, RiMarketHourNow () );
        if ( !index && ( warning > 0 || c->breachTimer > 0 || c->scandalTimer > 0 ) )
            i = Row ( i, yoff, warning > 0.5 ? UT ( "trade.mon.taint_likely", "Regulator connection: likely" ) : UT ( "trade.mon.taint_possible", "Regulator connection: possible" ),
                      UT ( "trade.mon.taint_tip", "The regulator may connect this trade to recent events" ), "" );
        double perShare = qty > 0 ? (double) cost / qty : 0;
        UplinkSnprintf ( v, sizeof ( v ), "%dc", (int) ( ( g_tKind == RI_TRADE_PUT ? strike - perShare : strike + perShare ) + 0.5 ) );
        i = Row ( i, yoff, g_tKind == RI_TRADE_PUT ? UT ( "trade.mon.even_put", "Profit if price below" ) : UT ( "trade.mon.even_call", "Profit if price above" ),
                  UT ( "trade.mon.even_tip", "The share price at expiry where the option has paid for itself" ), v );
    }
    if ( result == RI_TRADE_OK )
        i = ActRow ( i, yoff, UT ( "trade.mon.buy_option", "Buy this option" ), UT ( "trade.mon.buy_option_tip", "Pays the premium now" ), UT ( "trade.mon.buy", "Buy" ), ACT_BUY_OPTION );
    else
        i = Row ( i, yoff, RiTradeResultText ( result ), none, none );

    double left = t.NotionalLimit ( RiTradeRatingLevel () ) - t.NotionalUsed ( name );
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( left > 0 ? (long long) left : 0 ).c_str () );
    i = Row ( i, yoff, UT ( "trade.mon.limit", "Limit left here" ), UT ( "trade.mon.limit_tip", "Shares x price your options on one company may cover. Rises with your Uplink rating." ), v );

    snprintf ( status, statusSize, "%s", UT ( "trade.mon.status_back", "Click the name to go back" ) );
}

// Everything the player holds, and the regulator's view.
static void BuildPortfolio ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    SetCaption ( "ri_b5_page", UT ( "trade.mon.page_portfolio", "Your portfolio (click for overview)" ) );

    char v [64], l [128];
    int i = 0;
    const char *none = "";
    long long now = RiMarketHourNow ();

    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( PlayerBalance () ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.cash", "Your balance" ), none, v );
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( PortfolioValue () ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.worth", "Shares and options" ), UT ( "trade.mon.worth_tip", "What it would all fetch if sold now" ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( t.RealisedProfit () ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.realised", "Profit taken so far" ), UT ( "trade.mon.realised_tip", "Gains and losses on everything you have closed; daily history is retained" ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%d%%", t.ClosedTrades () ? t.WinningTrades () * 100 / t.ClosedTrades () : 0 );
    i = Row ( i, 0, UT ( "trade.mon.win_rate", "Closed-trade win rate" ), UT ( "trade.mon.win_rate_tip", "Winning share, option and short closes" ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%d%%", t.ReviewedCases () ? t.Priors () * 100 / t.ReviewedCases () : 0 );
    i = Row ( i, 0, UT ( "trade.mon.finding_rate", "Regulator findings rate" ), UT ( "trade.mon.finding_rate_tip", "Current findings against lifetime reviews" ), v );
    double exposure = 0;
    for ( int k = 0; k < t.NumOptions (); ++k ) exposure += t.GetOption ( k )->notional;
    for ( int k = 0; k < t.NumShorts (); ++k ) exposure += t.GetShort ( k )->qty * t.GetShort ( k )->entry;
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( (long long) exposure ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.exposure", "Gross open exposure" ), UT ( "trade.mon.exposure_tip", "Option notional plus short position value; share exposure is shown below" ), v );

    if ( t.Banned ( now ) ) {
        UtFormat ( v, sizeof ( v ), UT ( "trade.mon.days", "{1} days" ), UtArg ( (int) ( ( t.BannedUntil () - now + 23 ) / 24 ) ) );
        i = Row ( i, 0, UT ( "trade.mon.banned", "Account suspended for" ), UT ( "trade.mon.banned_tip", "The regulator has suspended your account. You can close positions, not open them." ), v );
    }
    if ( t.Priors () > 0 || t.FinesPaid () > 0 ) {
        UplinkSnprintf ( v, sizeof ( v ), "%d", t.Priors () );
        i = Row ( i, 0, UT ( "trade.mon.priors", "Regulator findings on file" ), UT ( "trade.mon.priors_tip", "Each one raises the next fine and the odds of being caught. Three suspend the account. They lapse one a month." ), v );
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( t.FinesPaid () ).c_str () );
        i = Row ( i, 0, UT ( "trade.mon.fines", "Fines paid" ), none, v );
    }
    if ( t.NumCases () > 0 ) {
        UplinkSnprintf ( v, sizeof ( v ), "%d", t.NumCases () );
        i = Row ( i, 0, UT ( "trade.mon.cases", "Trades under review" ), UT ( "trade.mon.cases_tip", "Profits that lined up with your own hacks. The regulator decides within three days." ), v );
    }

    i = Row ( i, 6, UT ( "trade.mon.shares", "SHARES" ), none, none );
    int held = 0;
    for ( int k = 0; k < m.NumCompanies () && i < g_rows - 2; ++k ) {
        const RiMktCompany *c = m.GetCompany ( k );
        int owned = c->IsListed () ? RiTradeSharesOwned ( c->name.c_str () ) : 0;
        if ( owned <= 0 ) continue;
        ++held;
        UplinkSnprintf ( l, sizeof ( l ), "%d %s", owned, c->name.c_str () );
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( (long long) owned * (int) ( c->price + 0.5 ) ).c_str () );
        i = ActRow ( i, 6, l, UT ( "trade.mon.open_trade_tip", "Click to trade this company" ), v, ACT_OPEN_TRADE, 0, c->name.c_str () );
    }
    if ( !held ) i = Row ( i, 6, UT ( "trade.mon.no_shares", "  None" ), none, none );

    i = Row ( i, 12, UT ( "trade.mon.option_list", "OPTIONS (now worth)" ), none, none );
    for ( int k = 0; k < t.NumOptions () && i < g_rows - 1; ++k ) {
        const RiOptionPos *o = t.GetOption ( k );
        UplinkSnprintf ( l, sizeof ( l ), "%s %d %s", o->kind == RI_TRADE_PUT ? UT ( "trade.mon.put_short", "Put" ) : UT ( "trade.mon.call_short", "Call" ),
                         (int) o->strike, o->company.c_str () );
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( t.OptionWorth ( *o, m, now ) ).c_str () );
        i = ActRow ( i, 12, l, UT ( "trade.mon.open_position_tip", "Click for the details, and to sell it back" ), v, ACT_OPEN_POSITION, o->id );
    }
    if ( t.NumOptions () == 0 ) i = Row ( i, 12, UT ( "trade.mon.no_options", "  None" ), none, none );

    UtFormat ( status, statusSize, UT ( "trade.mon.status_portfolio", "{1} option(s) of {2} allowed" ), UtArg ( t.NumOptions () ), UtArg ( t.tuning.maxOptions ) );
}

// One open option.
static void BuildPosition ( char *status, size_t statusSize )
{
    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    const RiOptionPos *o = t.FindOption ( g_position );
    if ( !o ) { g_page = PAGE_PORTFOLIO; Rebuild (); return; }
    const RiMktCompany *c = m.Find ( o->company.c_str () );

    char v [64], l [160];
    int i = 0;
    const char *none = "";

    UplinkSnprintf ( l, sizeof ( l ), "%s: %s", o->kind == RI_TRADE_PUT ? UT ( "trade.mon.put_short", "Put" ) : UT ( "trade.mon.call_short", "Call" ), o->company.c_str () );
    SetCaption ( "ri_b5_page", l );

    if ( c ) i = Row ( i, 0, UT ( "market.mon.price", "Share price" ), none, PriceAndChange ( *c ).c_str () );
    UplinkSnprintf ( v, sizeof ( v ), "%dc", (int) o->strike );
    i = Row ( i, 0, UT ( "trade.mon.strike", "Strike" ), o->kind == RI_TRADE_PUT ? UT ( "trade.mon.put_tip", "A put pays when the price is below the strike at expiry. This is how to bet against a company." )
                                                                                 : UT ( "trade.mon.call_tip", "A call pays when the price is above the strike at expiry." ), v );
    UplinkSnprintf ( v, sizeof ( v ), "%d", o->qty );
    i = Row ( i, 0, UT ( "trade.mon.qty", "Shares covered" ), none, v );
    i = Row ( i, 0, UT ( "trade.mon.expiry", "Expires in" ), none, DaysLeft ( *o ).c_str () );
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( o->premium ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.paid", "You paid" ), none, v );

    double spot = c && c->IsListed () ? c->price : 0.0;
    UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( (long long) ( RiTrading::Intrinsic ( o->kind, spot, o->strike ) * o->qty ) ).c_str () );
    i = Row ( i, 0, UT ( "trade.mon.at_expiry", "If it expired now" ), UT ( "trade.mon.at_expiry_tip", "What it would pay at today's share price" ), v );

    int worth = t.OptionWorth ( *o, m, RiMarketHourNow () );
    if ( c && c->IsTrading () ) {
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( worth ).c_str () );
        i = ActRow ( i, 6, UT ( "trade.mon.sell_back", "Sell it back now" ), UT ( "trade.mon.sell_back_tip", "Closes the position at today's value, less the desk's cut" ), v, ACT_SELL_OPTION, o->id );
        UplinkSnprintf ( v, sizeof ( v ), "%sc", Credits ( (long long) worth - o->premium ).c_str () );
        i = Row ( i, 6, UT ( "trade.mon.gain", "Gain or loss if sold" ), none, v );
        i = ActRow ( i, 6, UT ( "trade.mon.profit_target", "Set sell-back target: 2x premium" ), UT ( "trade.mon.profit_target_tip", "Automatically sells back when the bid reaches twice the premium paid" ), UT ( "trade.mon.set", "Set" ), ACT_OPTION_TARGET, o->id );
    }
    else
        i = Row ( i, 6, UT ( "trade.mon.frozen", "Frozen while trading is suspended." ), none, none );

    snprintf ( status, statusSize, "%s", UT ( "trade.mon.status_back", "Click the name to go back" ) );
}

static void Rebuild ()
{
    RemoveRows ();
    g_shownHour = RiMarketHourNow ();
    g_bottom = 0;

    char shown [16];
    UplinkSnprintf ( shown, sizeof ( shown ), "%d:", g_page );
    if ( g_skipFor != shown + g_company ) { g_skipFor = shown + g_company; g_skip = 0; }     // a new page starts at its top
    if ( g_page == PAGE_LIST ) g_skip = 0;                                                   // the list scrolls by company

    char status [128];
    status [0] = '\0';

    if ( !RiMarketGet ().IsSeeded () || RiMarketGet ().NumCompanies () == 0 ) {
        SetCaption ( "ri_b5_page", UT ( "market.mon.closed", "The market is closed" ) );
        SetCaption ( "ri_b5_status", "" );
        return;
    }

    int page = g_page;
    if      ( page == PAGE_OVERVIEW )   BuildOverview ( status, sizeof ( status ) );
    else if ( page == PAGE_LIST )       BuildList ( status, sizeof ( status ) );
    else if ( page == PAGE_DETAIL )     BuildDetail ( status, sizeof ( status ) );
    else if ( page == PAGE_TRADE )      BuildTrade ( status, sizeof ( status ) );
    else if ( page == PAGE_PORTFOLIO )  BuildPortfolio ( status, sizeof ( status ) );
    else                                BuildPosition ( status, sizeof ( status ) );

    if ( page == g_page ) {                                             // a page may have fallen back
        // scrolled past the end (the page got shorter, or the window taller): show its last part
        int most = ( g_bottom - g_rows * ROW_H + ROW_H - 1 ) / ROW_H;
        if ( most < 0 ) most = 0;
        if ( g_page != PAGE_LIST && g_skip > most ) { g_skip = most; Rebuild (); return; }
        SetCaption ( "ri_b5_status", g_message.empty () ? status : g_message.c_str () );
        g_message.clear ();
        Button *up = EclGetButton ( (char *) "ri_b5_up" ), *down = EclGetButton ( (char *) "ri_b5_down" );
        if ( up && down && g_page != PAGE_LIST ) {                      // the arrows show which way there is more
            up->SetCaption ( (char *) ( g_skip > 0 ? "^" : "" ) );
            down->SetCaption ( (char *) ( g_skip < most ? "v" : "" ) );
            up->SetTooltip ( (char *) UT ( "market.mon.scroll_up", "Scroll up" ) );
            down->SetTooltip ( (char *) UT ( "market.mon.scroll_down", "Scroll down" ) );
        }
        else if ( up && down ) {
            up->SetCaption ( (char *) "^" );
            down->SetCaption ( (char *) "v" );
            up->SetTooltip ( (char *) UT ( "market.mon.up", "Earlier companies" ) );
            down->SetTooltip ( (char *) UT ( "market.mon.down", "Later companies" ) );
        }
    }
}

// --- buttons ------------------------------------------------------------------------

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }

static void PageClick ( Button * )
{
    if      ( g_page == PAGE_DETAIL )   g_page = g_back;
    else if ( g_page == PAGE_TRADE )    g_page = g_company == RI_TRADE_INDEX ? PAGE_OVERVIEW : PAGE_DETAIL;
    else if ( g_page == PAGE_POSITION ) g_page = PAGE_PORTFOLIO;
    else if ( g_page == PAGE_PORTFOLIO ) g_page = PAGE_OVERVIEW;
    else if ( g_page == PAGE_OVERVIEW ) g_page = PAGE_LIST;
    else                                g_page = PAGE_OVERVIEW;
    Rebuild ();
}

static void ScrollClick ( Button *button )
{
    bool up = strcmp ( button->name, "ri_b5_up" ) == 0;
    if ( g_page == PAGE_LIST ) {
        g_top += up ? -g_rows : g_rows;
        if ( g_top < 0 ) g_top = 0;
    }
    else {                                                              // any other page scrolls when it is taller than the window
        int step = g_rows > 2 ? g_rows - 1 : 1;
        g_skip += up ? -step : step;
        if ( g_skip < 0 ) g_skip = 0;
    }
    Rebuild ();
}

RiMarketMonitor::RiMarketMonitor () {}
RiMarketMonitor::~RiMarketMonitor () {}

void RiMarketMonitor::Create ()
{
    if ( IsVisible () ) return;

    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int paneltop = (int) ( 100.0 * ( ( screenw * PANELSIZE ) / 188.0 ) + 30 );
    int panelwidth = (int) ( screenw * PANELSIZE );

    // The window's box: the sidebar panel by default, or wherever and however big the player made it.
    // Everything below is laid out inside it, so it reflows instead of stretching.
    int bx = screenw - panelwidth - 3, by = paneltop, bw = panelwidth, bh = screenh - paneltop - 70;
    WindowLayoutPanelBox ( bx, by, bw, bh, 230, 44 + 3 * ROW_H + 30 );

    g_h = bh;
    g_x0 = bx + 3;
    g_y0 = by + 3;
    g_w = bw - 7;
    g_rows = ( g_h - 44 - 26 ) / ROW_H;
    if ( g_rows < 3 ) g_rows = 3;
    if ( g_rows > MAX_ROWS ) g_rows = MAX_ROWS;

    LocalInterfaceScreen::CreateHeight ( g_h );
    Button *bg = EclGetButton ( (char *) "localint_background" );
    if ( bg ) { bg->x = bx; bg->y = by; bg->width = bw; bg->height = bh; }

    EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "market.mon.title", "MARKET MONITOR" ), UT ( "market.mon.title_tip", "Close the market monitor" ), "ri_b5_title" );
    EclRegisterButtonCallback ( "ri_b5_title", TitleClick );

    EclRegisterButton ( g_x0, g_y0 + 20, g_w - 56, 15, "", UT ( "market.mon.page_tip", "Switch between the overview and the list, or go back" ), "ri_b5_page" );
    EclRegisterButtonCallbacks ( "ri_b5_page", textbutton_draw, PageClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 52, g_y0 + 20, 24, 15, "^", UT ( "market.mon.up", "Earlier companies" ), "ri_b5_up" );
    EclRegisterButtonCallbacks ( "ri_b5_up", textbutton_draw, ScrollClick, button_click, button_highlight );
    EclRegisterButton ( g_x0 + g_w - 26, g_y0 + 20, 24, 15, "v", UT ( "market.mon.down", "Later companies" ), "ri_b5_down" );
    EclRegisterButtonCallbacks ( "ri_b5_down", textbutton_draw, ScrollClick, button_click, button_highlight );

    EclRegisterButton ( g_x0, g_y0 + g_h - 22, g_w, 15, "", "", "ri_b5_status" );
    EclRegisterButtonCallbacks ( "ri_b5_status", textbutton_draw, NULL, NULL, NULL );

    Rebuild ();
}

void RiMarketMonitor::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveRows ();
    const char *names [] = { "ri_b5_title", "ri_b5_page", "ri_b5_up", "ri_b5_down", "ri_b5_status", NULL };
    for ( int i = 0; names [i]; ++i ) EclRemoveButton ( (char *) names [i] );
    LocalInterfaceScreen::Remove ();
}

// Prices move once a game hour; refresh when they have.
void RiMarketMonitor::Update ()
{
    if ( !IsVisible () ) return;
    if ( RiMarketHourNow () != g_shownHour ) Rebuild ();
}

bool RiMarketMonitor::IsVisible ()
{
    return EclGetButton ( "ri_b5_title" ) != NULL;
}

int RiMarketMonitor::ScreenID ()
{
    return SCREEN_RI_MARKET;
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_MARKET, RiMarketMonitor );

static const RiHudButton kMarketButton = {
    "ri_b5_market", "Stock", "Market monitor: prices, movers and contract outlook",
    NULL, NULL, NULL, SCREEN_RI_MARKET, NULL, NULL, 45
};
RI_REGISTER_HUD_BUTTON ( kMarketButton );

// ReImagined (Batch 6): one page of the monitor for the RI_DEMO scripts (smoketest/demo.h). The first call also
// gives the agent a few positions, so the portfolio and position pages have something to show.
// Pages: overview, list, detail, trade, portfolio, position.
bool RiMarketMonitorDemoPage ( const char *page, std::string &error )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( SCREEN_RI_MARKET );
    if ( !EclGetButton ( "ri_b5_title" ) ) { error = "market monitor did not open"; return false; }

    RiMarket &m = RiMarketGet ();
    RiTrading &t = RiTradingGet ();
    std::string target;
    for ( int k = 0; k < m.NumCompanies () && target.empty (); ++k ) {
        const RiMktCompany *c = m.GetCompany ( k );
        if ( c->IsTrading () && !c->isProtected && !c->isBank ) target = c->name;
    }
    if ( target.empty () ) { error = "no company to trade"; return false; }

    if ( t.NumOptions () == 0 ) {
        game->GetWorld ()->GetPlayer ()->ChangeBalance ( 200000, "demo" );
        DoAction ( ACT_OPEN_TRADE, 0, target );
        DoAction ( ACT_BUY_SHARES, 100, "" );
        g_tKind = RI_TRADE_PUT; g_tStrike = 2; g_tExpiry = 1; g_tQty = 0;
        Rebuild ();
        DoAction ( ACT_BUY_OPTION, 0, "" );
        g_tKind = RI_TRADE_CALL; g_tStrike = 3; g_tExpiry = 2;
        DoAction ( ACT_BUY_OPTION, 0, "" );
        g_tKind = RI_TRADE_PUT; g_tStrike = 2; g_tExpiry = 0; g_tQty = 2;
        if ( t.NumOptions () == 0 ) { error = "the demo positions could not be bought"; return false; }
    }

    g_message.clear ();
    g_top = 0;
    if      ( strcmp ( page, "overview" ) == 0 )  { g_page = PAGE_OVERVIEW; Rebuild (); }
    else if ( strcmp ( page, "list" ) == 0 )      { g_page = PAGE_LIST; Rebuild (); }
    else if ( strcmp ( page, "detail" ) == 0 )    OpenCompany ( target );
    else if ( strcmp ( page, "trade" ) == 0 )     DoAction ( ACT_OPEN_TRADE, 0, target );
    else if ( strcmp ( page, "portfolio" ) == 0 ) DoAction ( ACT_OPEN_PORTFOLIO, 0, "" );
    else if ( strcmp ( page, "position" ) == 0 )  DoAction ( ACT_OPEN_POSITION, t.GetOption ( 0 )->id, "" );
    else { error = std::string ( "unknown market monitor page '" ) + page + "'"; return false; }
    return true;
}

// For the smoke test: every page with every company, without a click.
bool RiMarketMonitorSelfTest ( std::string &report )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( SCREEN_RI_MARKET );
    if ( !EclGetButton ( "ri_b5_title" ) ) { report += "market monitor did not open. "; return false; }

    RiMarket &m = RiMarketGet ();
    g_page = PAGE_OVERVIEW; Rebuild ();
    if ( !EclGetButton ( "ri_b5_graph" ) || !EclGetButton ( "ri_b5_label 5" ) ) { report += "market monitor overview is empty. "; return false; }
    g_page = PAGE_LIST; g_top = 0; Rebuild ();
    if ( !EclGetButton ( "ri_b5_label 0" ) ) { report += "market monitor list is empty. "; return false; }
    for ( int k = 0; k < m.NumCompanies (); ++k ) {
        OpenCompany ( m.GetCompany ( k )->name );
        if ( g_page != PAGE_DETAIL || !EclGetButton ( "ri_b5_label 3" ) ) { report += "market monitor detail failed. "; return false; }
    }

    // Trading: every company's trade page, then real orders through the rows' own actions.
    Player *player = game->GetWorld ()->GetPlayer ();
    RiTrading &t = RiTradingGet ();
    int balance = player->GetBalance ();
    t.Reset ();
    player->ChangeBalance ( 200000, "self test" );
    std::string target;
    for ( int k = 0; k < m.NumCompanies (); ++k ) {
        const RiMktCompany *c = m.GetCompany ( k );
        DoAction ( ACT_OPEN_TRADE, 0, c->name );
        if ( g_page != PAGE_TRADE || !EclGetButton ( "ri_b5_label 3" ) ) { report += "trade page failed. "; return false; }
        if ( target.empty () && c->IsTrading () && !c->isProtected && !c->isBank ) target = c->name;
    }
    if ( target.empty () ) { report += "no company to trade. "; return false; }
    DoAction ( ACT_OPEN_TRADE, 0, target );
    DoAction ( ACT_BUY_SHARES, 100, "" );
    if ( RiTradeSharesOwned ( target.c_str () ) != 100 ) { report += "the Buy 100 row bought nothing. "; return false; }
    DoAction ( ACT_SELL_SHARES, 10, "" );
    if ( RiTradeSharesOwned ( target.c_str () ) != 90 ) { report += "the Sell 10 row sold nothing. "; return false; }
    for ( int k = 0; k < RI_TRADE_NUM_STRIKES * RI_TRADE_NUM_EXPIRIES * NUM_QTY * 2; ++k ) {      // every ticket there is
        DoAction ( ACT_CYCLE_KIND, 0, "" );
        if ( k % 2 == 1 ) DoAction ( ACT_CYCLE_STRIKE, 0, "" );
        if ( k % ( 2 * RI_TRADE_NUM_STRIKES ) == 2 * RI_TRADE_NUM_STRIKES - 1 ) DoAction ( ACT_CYCLE_EXPIRY, 0, "" );
        if ( k % ( 2 * RI_TRADE_NUM_STRIKES * RI_TRADE_NUM_EXPIRIES ) == 2 * RI_TRADE_NUM_STRIKES * RI_TRADE_NUM_EXPIRIES - 1 ) DoAction ( ACT_CYCLE_QTY, 0, "" );
        if ( g_page != PAGE_TRADE || !EclGetButton ( "ri_b5_label 8" ) ) { report += "the option ticket broke. "; return false; }
    }
    g_tKind = RI_TRADE_PUT; g_tStrike = 2; g_tExpiry = 1; g_tQty = 0;      // 10 shares: two of them fit any limit
    Rebuild ();
    DoAction ( ACT_BUY_OPTION, 0, "" );
    g_tKind = RI_TRADE_CALL; g_tStrike = 3; g_tExpiry = 2;
    DoAction ( ACT_BUY_OPTION, 0, "" );
    if ( t.NumOptions () != 2 ) { report += "the Buy this option row bought nothing. "; return false; }
    g_tKind = RI_TRADE_PUT; g_tStrike = 2; g_tExpiry = 0; g_tQty = 2;

    DoAction ( ACT_OPEN_PORTFOLIO, 0, "" );
    if ( g_page != PAGE_PORTFOLIO || !EclGetButton ( "ri_b5_label 7" ) ) { report += "portfolio page is empty. "; return false; }
    DoAction ( ACT_OPEN_POSITION, t.GetOption ( 0 )->id, "" );
    if ( g_page != PAGE_POSITION || !EclGetButton ( "ri_b5_label 6" ) ) { report += "position page is empty. "; return false; }

    if ( getenv ( "RI_TRADE_DEMO" ) ) {
        // For screenshots: leave the positions and stay on the named page.
        const char *demo = getenv ( "RI_TRADE_DEMO" );
        g_company = target;
        g_page = strcmp ( demo, "portfolio" ) == 0 ? PAGE_PORTFOLIO : ( strcmp ( demo, "position" ) == 0 ? PAGE_POSITION : PAGE_TRADE );
    }
    else {
        DoAction ( ACT_SELL_OPTION, t.GetOption ( 0 )->id, "" );
        if ( g_page != PAGE_PORTFOLIO || t.NumOptions () != 1 ) { report += "selling an option back failed. "; return false; }
        DoAction ( ACT_OPEN_TRADE, 0, target );
        DoAction ( ACT_SELL_SHARES, 0, "" );
        if ( RiTradeSharesOwned ( target.c_str () ) != 0 ) { report += "the Sell all row left shares behind. "; return false; }
        t.Reset ();
        player->ChangeBalance ( balance - player->GetBalance (), "self test" );
        g_page = PAGE_OVERVIEW; g_top = 0; g_company.clear ();
    }
    g_message.clear ();
    li->RunScreen ( SCREEN_NONE );
    if ( EclGetButton ( "ri_b5_title" ) || EclGetButton ( "ri_b5_label 0" ) || EclGetButton ( "ri_b5_graph" ) ) { report += "market monitor left buttons behind. "; return false; }
    report += "market monitor OK. ";
    return true;
}
