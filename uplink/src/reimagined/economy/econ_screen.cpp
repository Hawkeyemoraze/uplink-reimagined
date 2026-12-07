// ReImagined (Batch 4): the Accounts screen (toolbar button "Accounts"). A local screen in the
// right-hand panel, laid out like the market monitor:
//
//   ACCOUNTS
//   Overview (click: fronts)
//   Balance / dirty money / this week's bills
//   Line plan          Fibre      (click to change)        1,800c
//   Redundant uplinks  1          (click to change)          900c
//   Bill in the post   2,700c due 12:00, 14:3:2010
//   Fixer: ...         (click: phone)
//   Employer: ...
//   FRONTS
//   Acme Corp          +600c a week   (click: front page)
//   Set up a shell company                                120,000c
//
// The front page: health, income, launder 10,000 / launder all, give it up.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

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
#include "interface/localinterface/localinterfacescreen.h"

#include "world/world.h"
#include "world/player.h"

#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/corresp/corresp_game.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/economy/econ_ids.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"

#include "mmgr.h"

#define ROW_H       17
#define MAX_ROWS    32
#define LAUNDER_STEP 10000

enum { PAGE_MAIN = 0, PAGE_FRONT };
enum { ACT_NONE = 0, ACT_PLAN, ACT_UPLINKS, ACT_PHONE, ACT_FRONT, ACT_SHELL, ACT_LAUNDER, ACT_LAUNDER_ALL, ACT_GIVEUP };

static int         g_page = PAGE_MAIN;
static int         g_front = 0;
static int         g_x0, g_y0, g_w, g_h, g_rows = 8;
static int         g_rowAct [MAX_ROWS];
static int         g_rowArg [MAX_ROWS];
static std::string g_message;
static long long   g_shownHour = -1;
static int         g_confirmGiveUp = -1;

static void Rebuild ();

static void RowName ( char *out, size_t size, const char *kind, int i ) { UplinkSnprintf ( out, size, "ri_econ_%s %d", kind, i ); }

static void RemoveRows ()
{
    for ( int i = 0; i < MAX_ROWS; ++i ) {
        char n [32];
        RowName ( n, sizeof ( n ), "label", i ); EclRemoveButton ( n );
        RowName ( n, sizeof ( n ), "value", i ); EclRemoveButton ( n );
        g_rowAct [i] = ACT_NONE;
        g_rowArg [i] = 0;
    }
}

static void DoAction ( int act, int arg )
{
    const RiEconTuning &t = RiEconGetTuning ();
    std::string msg;
    if ( act != ACT_GIVEUP ) g_confirmGiveUp = -1;
    switch ( act ) {
        case ACT_PLAN:    RiEconSetService ( ( RiEconPlan () + 1 ) % (int) t.plans.size (), RiEconUplinks (), &msg ); break;
        case ACT_UPLINKS: RiEconSetService ( RiEconPlan (), ( RiEconUplinks () + 1 ) % (int) t.uplinks.size (), &msg ); break;
        case ACT_PHONE:   RiCorrespOpenPhone ( "" ); return;
        case ACT_FRONT:   g_front = arg; g_page = PAGE_FRONT; break;
        case ACT_SHELL:   RiFrontCreateShell ( &msg ); break;
        case ACT_LAUNDER: RiFrontLaunder ( g_front, LAUNDER_STEP, &msg ); break;
        case ACT_LAUNDER_ALL: RiFrontLaunder ( g_front, RiDirtyBalance (), &msg ); break;
        case ACT_GIVEUP:
            if ( g_confirmGiveUp != g_front ) { g_confirmGiveUp = g_front; msg = UT ( "reimagined.econ.giveup_confirm", "Click again to give it up." ); break; }
            g_confirmGiveUp = -1;
            RiFrontGiveUp ( g_front, &msg );
            g_page = PAGE_MAIN;
            break;
        default: return;
    }
    g_message = msg;
    Rebuild ();
}

static void RowClick ( Button *button )
{
    const char *space = strrchr ( button->name, ' ' );
    int i = space ? atoi ( space + 1 ) : -1;
    if ( i < 0 || i >= MAX_ROWS || g_rowAct [i] == ACT_NONE ) return;
    DoAction ( g_rowAct [i], g_rowArg [i] );
}

static int Row ( int i, int yoff, const char *label, const char *tip, const char *value, int act = ACT_NONE, int arg = 0 )
{
    if ( i >= g_rows ) return i;
    char l [32], v [32];
    RowName ( l, sizeof ( l ), "label", i );
    RowName ( v, sizeof ( v ), "value", i );
    int y = g_y0 + 44 + yoff + i * ROW_H;
    int valuew = value && *value ? 90 : 0;
    EclRegisterButton ( g_x0, y, g_w - valuew - ( valuew ? 4 : 0 ), 15, (char *) label, (char *) tip, l );
    if ( valuew ) EclRegisterButton ( g_x0 + g_w - valuew, y, valuew, 15, (char *) value, (char *) tip, v );
    g_rowAct [i] = act;
    g_rowArg [i] = arg;
    if ( act != ACT_NONE ) {
        EclRegisterButtonCallbacks ( l, textbutton_draw, RowClick, button_click, button_highlight );
        if ( valuew ) EclRegisterButtonCallbacks ( v, textbutton_draw, RowClick, button_click, button_highlight );
    }
    else {
        EclRegisterButtonCallbacks ( l, textbutton_draw, NULL, NULL, NULL );
        if ( valuew ) EclRegisterButtonCallbacks ( v, textbutton_draw, NULL, NULL, NULL );
    }
    return i + 1;
}

static void SetCaption ( const char *name, const char *text )
{
    if ( EclGetButton ( (char *) name ) ) EclGetButton ( (char *) name )->SetCaption ( (char *) text );
}

static void BuildMain ( std::string &status )
{
    const RiEconTuning &t = RiEconGetTuning ();
    const RiEconBillState &b = RiEconBills ();
    SetCaption ( "ri_econ_page", UT ( "reimagined.econ.page_main", "Your money" ) );
    char l [200], v [64];
    int i = 0;

    i = Row ( i, 0, UT ( "reimagined.econ.balance", "Balance" ), "", RiEconMoney ( RiEconPlayerBalance () ).c_str () );
    if ( RiDirtyBalance () > 0 )
        i = Row ( i, 0, UT ( "reimagined.econ.dirty", "  of which dirty" ), UT ( "reimagined.econ.dirty_tip", "Unlaundered money raises fed heat every day. Fronts and the Crypto_Tumbler launder it." ),
                 RiEconMoney ( RiDirtyBalance () ).c_str () );

    int plan = RiEconPlan (), up = RiEconUplinks ();
    const RiLinePlan &lp = t.plans [plan];
    UtFormat ( l, sizeof ( l ), UT ( "reimagined.econ.plan_row", "Line plan: {1}" ), RiEconPlanName ( lp ).c_str () );
    char tip [300];
    UtFormat ( tip, sizeof ( tip ), UT ( "reimagined.econ.plan_tip", "Click for the next plan. Remote copies x{1} faster, floods soften by {2}%, bounce latency costs {3}% as much." ),
               UtArg ( lp.speed, 1 ), UtArg ( (int) ( lp.floodShield * 100 + 0.5 ) ), UtArg ( (int) ( lp.latency * 100 + 0.5 ) ) );
    i = Row ( i, 6, l, tip, ( RiEconMoney ( lp.weekly ) + UT ( "reimagined.econ.per_week", "/wk" ) ).c_str (), ACT_PLAN );
    UtFormat ( l, sizeof ( l ), UT ( "reimagined.econ.uplinks_row", "Redundant uplinks: {1}" ), UtArg ( up ) );
    UtFormat ( tip, sizeof ( tip ), UT ( "reimagined.econ.uplinks_tip", "Click to change. Floods soften by {1}%, and you get x{2} the time to reroute a dropped bounce." ),
               UtArg ( (int) ( t.uplinks [up].floodShield * 100 + 0.5 ) ), UtArg ( t.uplinks [up].reroute, 1 ) );
    i = Row ( i, 6, l, tip, ( RiEconMoney ( t.uplinks [up].weekly ) + UT ( "reimagined.econ.per_week", "/wk" ) ).c_str (), ACT_UPLINKS );
    i = Row ( i, 6, UT ( "reimagined.econ.week_total", "Weekly line bill" ), "", RiEconMoney ( RiEconWeeklyCostNow () ).c_str () );
    if ( b.billAmount > 0 ) {
        UtFormat ( l, sizeof ( l ), UT ( "reimagined.econ.bill_due", "Bill due {1}" ), RiEconDateIn ( b.billDueHour - RiEconHourNow () ).c_str () );
        i = Row ( i, 6, l, UT ( "reimagined.econ.bill_due_tip", "Taken from your account on that date. If it cannot be covered, the service drops a step." ), RiEconMoney ( b.billAmount ).c_str () );
    }
    if ( b.arrears > 0 )
        i = Row ( i, 6, UT ( "reimagined.econ.arrears_row", "Unpaid bills" ), UT ( "reimagined.econ.arrears_tip", "Settled from your account when you next raise the service." ),
                 RiEconMoney ( b.arrears ).c_str () );

    i = Row ( i, 12, UT ( "reimagined.econ.fixer_head", "FIXER (click to phone)" ), "", "", ACT_PHONE );
    i = Row ( i, 12, RiFixerStatusLine ().c_str (), "", "", ACT_PHONE );
    i = Row ( i, 12, RiChainStatusLine ().c_str (), "", "" );

    i = Row ( i, 18, UT ( "reimagined.econ.fronts_head", "FRONT COMPANIES (click for details)" ), "", "" );
    const RiFrontsState &fs = RiFronts ();
    for ( size_t k = 0; k < fs.fronts.size () && i < g_rows - 2; ++k ) {
        double health = 0;
        int weekly = RiFrontWeeklyNow ( (int) k, &health );
        UplinkSnprintf ( v, sizeof ( v ), "%s%s", RiEconMoney ( weekly ).c_str (), UT ( "reimagined.econ.per_week", "/wk" ) );
        i = Row ( i, 18, fs.fronts [k].company.c_str (), UT ( "reimagined.econ.front_tip", "Click for its health, income and laundering" ), v, ACT_FRONT, (int) k );
    }
    if ( fs.fronts.empty () )
        i = Row ( i, 18, UT ( "reimagined.econ.no_fronts", "  None. Buy a stake from the Stock screen's Trade page." ), "", "" );
    if ( (int) fs.fronts.size () < t.fronts.maxFronts )
        i = Row ( i, 18, UT ( "reimagined.econ.shell_row", "Set up a shell company" ),
                  UT ( "reimagined.econ.shell_tip", "Not listed, so no market risk: a fixed weekly income and the cheapest laundering" ),
                  RiEconMoney ( t.fronts.shellCost ).c_str (), ACT_SHELL );
    status = UT ( "reimagined.econ.status_main", "Bills are posted weekly by Uplink" );
}

static void BuildFront ( std::string &status )
{
    const RiEconTuning &t = RiEconGetTuning ();
    const RiFrontsState &fs = RiFronts ();
    if ( g_front < 0 || g_front >= (int) fs.fronts.size () ) { g_page = PAGE_MAIN; Rebuild (); return; }
    const RiFront &f = fs.fronts [g_front];
    SetCaption ( "ri_econ_page", f.company.c_str () );
    char v [64];
    int i = 0;
    double health = 0;
    int weekly = RiFrontWeeklyNow ( g_front, &health );
    const RiMktCompany *c = f.shell ? NULL : RiMarketGet ().Find ( f.company.c_str () );

    i = Row ( i, 0, f.shell ? UT ( "reimagined.econ.kind_shell", "Shell company (not listed)" ) : UT ( "reimagined.econ.kind_listed", "Controlling stake" ), "",
              f.shell ? "" : ( std::string ( RiMarket::LifestyleName ( c ? c->life : 0 ) ) ).c_str () );
    if ( !f.shell ) {
        UplinkSnprintf ( v, sizeof ( v ), "%d", f.stakeShares );
        i = Row ( i, 0, UT ( "reimagined.econ.stake", "Shares in the stake" ), UT ( "reimagined.econ.stake_tip", "Sell below half of these and it stops being your front" ), v );
        UplinkSnprintf ( v, sizeof ( v ), "%d%%", (int) ( health * 100 + 0.5 ) );
        i = Row ( i, 0, UT ( "reimagined.econ.health", "Health" ), UT ( "reimagined.econ.health_tip", "Its behaviour on the market times its price against the 30-day average" ), v );
    }
    i = Row ( i, 0, UT ( "reimagined.econ.this_week", "Pays this week" ), weekly < 0 ? UT ( "reimagined.econ.liability_tip", "In trouble: you cover its losses" ) : "",
              RiEconMoney ( weekly ).c_str () );
    i = Row ( i, 0, UT ( "reimagined.econ.income_total", "Paid so far" ), "", RiEconMoney ( f.incomeTotal ).c_str () );
    i = Row ( i, 0, UT ( "reimagined.econ.laundered_total", "Laundered so far" ), "", RiEconMoney ( f.launderedTotal ).c_str () );

    long long cap = f.shell ? t.fronts.shellLaunderDailyCap : t.fronts.launderDailyCap;
    long long today = f.launderDay == RiEconHourNow () / 24 ? f.launderedToday : 0;
    UplinkSnprintf ( v, sizeof ( v ), "%s", RiEconMoney ( cap - today > 0 ? cap - today : 0 ).c_str () );
    i = Row ( i, 6, UT ( "reimagined.econ.launder_left", "Can launder today" ), "", v );
    char l [96], tip [200];
    UtFormat ( tip, sizeof ( tip ), UT ( "reimagined.econ.launder_tip", "Fee {1}%, clean after {2} hours" ),
               UtArg ( (int) ( ( f.shell ? t.fronts.shellLaunderFee : t.fronts.launderFee ) * 100 + 0.5 ) ), UtArg ( t.fronts.launderSettleHours ) );
    UtFormat ( l, sizeof ( l ), UT ( "reimagined.econ.launder_step", "Launder {1}" ), RiEconMoney ( LAUNDER_STEP ).c_str () );
    i = Row ( i, 6, l, tip, "", ACT_LAUNDER );
    i = Row ( i, 6, UT ( "reimagined.econ.launder_all", "Launder all you can" ), tip, "", ACT_LAUNDER_ALL );
    i = Row ( i, 12, f.shell ? UT ( "reimagined.econ.shell_close", "Wind it up (no refund)" ) : UT ( "reimagined.econ.front_drop", "Stop using it as a front (keep the shares)" ), "", "", ACT_GIVEUP );
    status = UT ( "reimagined.econ.status_front", "Click the company name to go back" );
}

static void Rebuild ()
{
    RemoveRows ();
    g_shownHour = RiEconHourNow ();
    std::string status;
    int page = g_page;
    if ( page == PAGE_MAIN ) BuildMain ( status ); else BuildFront ( status );
    if ( page == g_page ) {
        SetCaption ( "ri_econ_status", g_message.empty () ? status.c_str () : g_message.c_str () );
        g_message.clear ();
    }
}

static void TitleClick ( Button * ) { game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE ); }
static void PageClick ( Button * ) { g_page = PAGE_MAIN; g_confirmGiveUp = -1; Rebuild (); }

class RiEconScreen : public LocalInterfaceScreen
{
public:
    void Create ()
    {
        if ( IsVisible () ) return;
        int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
        int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
        int paneltop = (int) ( 100.0 * ( ( screenw * PANELSIZE ) / 188.0 ) + 30 );
        int panelwidth = (int) ( screenw * PANELSIZE );
        g_h = screenh - paneltop - 70;
        g_x0 = screenw - panelwidth;
        g_y0 = paneltop + 3;
        g_w = panelwidth - 7;
        g_rows = ( g_h - 44 - 26 - 18 ) / ROW_H;
        if ( g_rows < 3 ) g_rows = 3;
        if ( g_rows > MAX_ROWS ) g_rows = MAX_ROWS;
        LocalInterfaceScreen::CreateHeight ( g_h );
        EclRegisterButton ( g_x0, g_y0, g_w, 15, UT ( "reimagined.econ.title", "ACCOUNTS" ), UT ( "reimagined.econ.title_tip", "Close the accounts screen" ), "ri_econ_title" );
        EclRegisterButtonCallback ( "ri_econ_title", TitleClick );
        EclRegisterButton ( g_x0, g_y0 + 20, g_w, 15, "", UT ( "reimagined.econ.page_tip", "Back to the overview" ), "ri_econ_page" );
        EclRegisterButtonCallbacks ( "ri_econ_page", textbutton_draw, PageClick, button_click, button_highlight );
        EclRegisterButton ( g_x0, g_y0 + g_h - 22, g_w, 15, "", "", "ri_econ_status" );
        EclRegisterButtonCallbacks ( "ri_econ_status", textbutton_draw, NULL, NULL, NULL );
        Rebuild ();
    }
    void Remove ()
    {
        if ( !IsVisible () ) return;
        RemoveRows ();
        LocalInterfaceScreen::Remove ();            // ReImagined: before the title goes, or IsVisible () is false and the panel is left behind as a ghost box
        EclRemoveButton ( "ri_econ_title" );
        EclRemoveButton ( "ri_econ_page" );
        EclRemoveButton ( "ri_econ_status" );
    }
    void Update ()
    {
        if ( IsVisible () && RiEconHourNow () != g_shownHour ) Rebuild ();
    }
    bool IsVisible () { return EclGetButton ( "ri_econ_title" ) != NULL; }
    int  ScreenID ()  { return SCREEN_RI_ECON; }
};

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_ECON, RiEconScreen );

static const RiHudButton kEconButton = {
    "ri_econ_accounts", "Accounts", "Accounts: line plan, bills, the fixer and your front companies",
    NULL, NULL, NULL, SCREEN_RI_ECON, NULL, NULL, 46
};
RI_REGISTER_HUD_BUTTON ( kEconButton );

// For the smoke test: open both pages, press the plan row, and check the buttons exist.
bool RiEconScreenSelfTest ( std::string &report )
{
    g_page = PAGE_MAIN; Rebuild ();
    if ( !EclGetButton ( "ri_econ_label 3" ) ) { report += "accounts main page is empty. "; return false; }
    if ( !RiFronts ().fronts.empty () ) {
        DoAction ( ACT_FRONT, 0 );
        if ( g_page != PAGE_FRONT || !EclGetButton ( "ri_econ_label 4" ) ) { report += "front page is empty. "; return false; }
        g_page = PAGE_MAIN; Rebuild ();
    }
    return true;
}

void RiEconScreenShowFront ( int index ) { g_front = index; g_page = index >= 0 ? PAGE_FRONT : PAGE_MAIN; if ( EclGetButton ( "ri_econ_title" ) ) Rebuild (); }
