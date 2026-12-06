// ReImagined: unit tests for the living economy backbone (docs/reimagined/WORLDECON.md).

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "reimagined/worldecon/worldecon.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static void Populate ( RiMarket &m )
{
    m.Reset ();
    m.Seed ( 777 );
    static const char *suffix [] = { "Systems", "Industries", "Biotech", "Media", "Energy", "Trading", "Dynamics", "Corporation" };
    for ( int i = 0; i < 24; ++i ) {
        char name [64];
        snprintf ( name, sizeof ( name ), "Company%02d %s", i, suffix [i % 8] );
        m.AddCompany ( name, -1, 100 + 17 * ( i % 13 ), 10, 8 + ( i * 5 ) % 40, ( i * 37 ) % 120 - 60, false, false );
    }
    m.AddCompany ( "ARC", -1, 300, 10, 40, -80, false, true );
    m.MarkSeeded ( 1000 );
}

static void TestPayout ()
{
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    e.Tick ( m, 1000 );
    RiMktCompany *c = m.Find ( "Company00 Systems" );
    CHECK ( c != NULL );
    double before = c->runway;
    int pay = e.Authorise ( m, c->name.c_str (), 10000, RI_ECO_PAY_RANSOM );
    CHECK ( pay == 10000 );
    CHECK ( c->runway < before );
    CHECK ( e.Totals ().flow [RI_ECO_PAY_RANSOM] == 10000 && e.Totals ().PlayerIn () == 10000 );
    CHECK ( e.Account ( c->name.c_str () ) && e.Account ( c->name.c_str () )->paidOut == 10000 );

    // A huge demand is cut to what the treasury can afford, and never drains it below the floor.
    int big = e.Authorise ( m, c->name.c_str (), 2000000000, RI_ECO_PAY_RANSOM );
    CHECK ( big > 0 && big < 2000000000 );
    CHECK ( c->runway >= e.tuning.floorMonths - 1e-9 );
    CHECK ( e.Totals ().refused > 0 );
    // Broke: pays nothing.
    c->runway = 0.5;
    CHECK ( e.Authorise ( m, c->name.c_str (), 5000, RI_ECO_PAY_CONTRACT ) == 0 );
    // Protected and unknown companies always pay in full.
    CHECK ( e.Authorise ( m, "ARC", 123456, RI_ECO_PAY_CONTRACT ) == 123456 );
    CHECK ( e.Authorise ( m, "Nobody Inc", 777, RI_ECO_PAY_BUYBACK ) == 777 );
    CHECK ( e.CanPay ( m, "Company01 Industries", 1000 ) == 1000 );
}

static void TestLoop ()
{
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    e.Tick ( m, 1000 );
    double cash0 = e.TotalCash ( m );
    // Player spends into a sector: treasuries of that sector grow by that amount.
    int sector = m.GetCompany ( 0 )->sector;
    e.PlayerSpent ( m, RI_ECO_SINK_BILL, 50000, NULL, sector );
    double cash1 = e.TotalCash ( m );
    CHECK ( fabs ( ( cash1 - cash0 ) - 50000 ) < 50 );
    CHECK ( e.Totals ().flow [RI_ECO_SINK_BILL] == 50000 && e.Totals ().PlayerOut () == 50000 );
    // Spending on a named company goes to it alone.
    RiMktCompany *c = m.Find ( "Company03 Media" );
    double r = c->runway;
    e.PlayerSpent ( m, RI_ECO_SINK_TRADE_FEE, 2000, c->name.c_str () );
    CHECK ( c->runway > r );
    // Payout leaves the treasury again.
    double cash2 = e.TotalCash ( m );
    int got = e.Authorise ( m, c->name.c_str (), 30000, RI_ECO_PAY_CONTRACT );
    CHECK ( fabs ( ( cash2 - e.TotalCash ( m ) ) - got ) < 50 );
}

static void TestBudget ()
{
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    m.hiringHook = RiWorldEconHiringHook;
    // The hiring hook reads the global economy; use it for this block.
    RiWorldEcon &g = RiWorldEconGet ();
    g.Reset ();
    g.Tick ( m, 1000 );
    RiMktCompany *c = m.Find ( "Company02 Biotech" );
    double cap = g.WeeklyBudgetCap ( *c );
    CHECK ( cap > 0 && fabs ( g.ContractBudget ( c->name.c_str () ) - cap ) < 1.0 );
    double fFull = g.HiringFactor ( *c );
    CHECK ( fFull > 0.9 );
    // Spend the budget: the company stops hiring until the weekly refill.
    for ( int i = 0; i < 100 && g.ContractBudget ( c->name.c_str () ) > 0; ++i ) g.EscrowContract ( c->name.c_str (), (int) ( cap / 8 ) + 1 );
    CHECK ( g.ContractBudget ( c->name.c_str () ) == 0 );
    CHECK ( g.HiringFactor ( *c ) < 0.15 );
    CHECK ( !g.EscrowContract ( c->name.c_str (), 100 ) );
    g.Tick ( m, 1000 + 168 );
    CHECK ( g.ContractBudget ( c->name.c_str () ) > 0 && g.HiringFactor ( *c ) > 0.5 );
    CHECK ( m.HiringWeight ( c ) > 0 );
    m.hiringHook = NULL;
    g.Reset ();
}

static void TestStressEvents ()
{
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    e.Tick ( m, 1000 );
    RiMktCompany *c = m.Find ( "Company05 Trading" );
    c->runway = 1.5;
    e.Tick ( m, 1000 + 24 );
    std::vector<RiEcoEvent> ev;
    e.PollEvents ( ev );
    bool crunch = false;
    for ( size_t i = 0; i < ev.size (); ++i ) if ( ev [i].type == RI_ECOEV_CRUNCH && ev [i].company == c->name ) crunch = true;
    CHECK ( crunch );
    CHECK ( e.Stress ( *c ) == RI_ECO_CRUNCH && e.PayFactor ( *c ) < 1.0 );
    c->runway = 10;
    e.Tick ( m, 1000 + 48 );
    ev.clear ();
    e.PollEvents ( ev );
    bool rec = false;
    for ( size_t i = 0; i < ev.size (); ++i ) if ( ev [i].type == RI_ECOEV_RECOVERED && ev [i].company == c->name ) rec = true;
    CHECK ( rec );
}

static void TestLongRun ()
{
    // A year of play: the player earns and spends; no treasury goes silly, totals add up.
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    int64_t h = 1000;
    e.Tick ( m, h );
    int64_t in = 0;
    for ( int day = 0; day < 365; ++day ) {
        for ( int k = 0; k < 24; ++k ) { ++h; m.Advance ( h ); }
        e.Tick ( m, h );
        e.PlayerSpent ( m, RI_ECO_SINK_BILL, 90, NULL, -1 );
        RiMktCompany *c = m.GetCompany ( day % m.NumCompanies () );
        in += e.Authorise ( m, c->name.c_str (), 4000, RI_ECO_PAY_CONTRACT );
        std::vector<RiEcoEvent> ev; e.PollEvents ( ev );
    }
    CHECK ( e.Totals ().PlayerIn () == in );
    CHECK ( e.Totals ().flow [RI_ECO_SINK_BILL] == 365 * 90 );
    CHECK ( e.TotalCash ( m ) > 0 );
    int counts [3]; e.StressCounts ( m, counts );
    CHECK ( counts [0] + counts [1] + counts [2] > 0 );
}

static void TestSave ()
{
    RiMarket m; RiWorldEcon e;
    Populate ( m );
    e.Tick ( m, 1000 );
    e.Authorise ( m, "Company01 Industries", 4000, RI_ECO_PAY_BUYBACK );
    e.PlayerSpent ( m, RI_ECO_SINK_OTHER, 900 );
    e.EscrowContract ( "Company01 Industries", 700 );
    e.Tick ( m, 1000 + 30 );

    const char *path = "worldecon_test.bin";
    FILE *f = fopen ( path, "wb" );
    CHECK ( f != NULL );
    if ( !f ) return;
    e.Save ( f );
    fclose ( f );
    f = fopen ( path, "rb" );
    RiWorldEcon r;
    CHECK ( r.Load ( f, 1 ) );
    long pos = ftell ( f ); fseek ( f, 0, SEEK_END );
    CHECK ( pos == ftell ( f ) );
    fclose ( f );
    remove ( path );
    CHECK ( r.LastHour () == e.LastHour () && r.NumAccounts () == e.NumAccounts () );
    CHECK ( r.Totals ().flow [RI_ECO_PAY_BUYBACK] == 4000 && r.Totals ().flow [RI_ECO_SINK_OTHER] == 900 );
    CHECK ( fabs ( r.ContractBudget ( "Company01 Industries" ) - e.ContractBudget ( "Company01 Industries" ) ) < 1 );

    // A truncated block fails and leaves the object as it was.
    f = fopen ( path, "wb" ); e.Save ( f ); fclose ( f );
    f = fopen ( path, "rb" ); fseek ( f, 0, SEEK_END ); long len = ftell ( f ); fclose ( f );
    unsigned char *buf = new unsigned char [len];
    f = fopen ( path, "rb" ); fread ( buf, 1, len, f ); fclose ( f );
    f = fopen ( path, "wb" ); fwrite ( buf, 1, len / 2, f ); fclose ( f );
    delete [] buf;
    f = fopen ( path, "rb" );
    RiWorldEcon t;
    CHECK ( !t.Load ( f, 1 ) && t.NumAccounts () == 0 );
    fclose ( f );
    remove ( path );
}

int main ()
{
    TestPayout ();
    TestLoop ();
    TestBudget ();
    TestStressEvents ();
    TestLongRun ();
    TestSave ();
    if ( g_failures ) { printf ( "%d failure(s)\n", g_failures ); return 1; }
    printf ( "ri_worldecon_tests: all passed\n" );
    return 0;
}
