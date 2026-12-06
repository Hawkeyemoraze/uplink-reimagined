// ReImagined: data buy-back rules (reserve, negotiation, sting odds, ask parsing, save round trip).
#include <stdio.h>
#include <string.h>
#include <string>

#include "reimagined/buyback/buybackrules.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { fprintf ( stderr, "FAIL line %d: %s\n", __LINE__, #x ); ++failures; } } while (0)

static RiBbLot Lot ( uint32_t seed )
{
    RiBbLot l;
    l.company = "Acme"; l.employer = "Rival Co"; l.file = "Data_1"; l.payment = 4000; l.sizeGq = 5; l.valuation = 1.0; l.seed = seed;
    return l;
}

int main ()
{
    CHECK ( RiBbParseAsk ( "I want 5000 for it" ) == 5000 );
    CHECK ( RiBbParseAsk ( "make an offer" ) == 0 );
    CHECK ( RiBbParseAsk ( "ask 12,500 credits" ) == 12500 );
    CHECK ( RiBbParseAsk ( "about 8k" ) == 8000 );
    CHECK ( RiBbParseAsk ( "99999999999999" ) <= 10000000 );

    RiBbLot l = Lot ( 1 );
    int reserve = RiBbReserve ( l );
    CHECK ( reserve > l.payment );
    RiBbLot rich = Lot ( 1 ); rich.valuation = 2.0;
    CHECK ( RiBbReserve ( rich ) > reserve );

    // sting odds grow with greed, heat and rounds, and are capped
    double base = RiBbStingChance ( l, reserve, 0, 0, false );
    CHECK ( RiBbStingChance ( l, reserve * 3, 0, 0, false ) > base );
    CHECK ( RiBbStingChance ( l, reserve, 3, 0, false ) > base );
    CHECK ( RiBbStingChance ( l, reserve, 0, 3, false ) > base );
    CHECK ( RiBbStingChance ( l, reserve, 5, 5, false ) <= RiBbTune ().stingMax );
    CHECK ( RiBbStingChance ( l, reserve, 2, 2, true ) < RiBbStingChance ( l, reserve, 2, 2, false ) );

    // a modest ask is accepted outright (over many seeds, only stings differ)
    int accepted = 0, stung = 0;
    for ( uint32_t s = 1; s <= 200; ++s ) {
        RiBbLot x = Lot ( s );
        RiBbReply r = RiBbRespond ( x, (int) ( reserve * 0.5 ), 0, 0 );
        if ( r.outcome == RI_BB_OUT_ACCEPT ) { ++accepted; CHECK ( x.state == RI_BB_DEAL && x.price == (int) ( reserve * 0.5 ) ); }
        else if ( r.outcome == RI_BB_OUT_STING ) ++stung;
        else CHECK ( false );
    }
    CHECK ( accepted > 150 && stung > 0 );

    // "make me an offer" gets a counter below the reserve
    RiBbLot c = Lot ( 7 );
    RiBbReply r = RiBbRespond ( c, 0, 0, 0 );
    CHECK ( r.outcome == RI_BB_OUT_COUNTER || r.outcome == RI_BB_OUT_STING );
    if ( r.outcome == RI_BB_OUT_COUNTER ) CHECK ( r.price > 0 && r.price < reserve && c.state == RI_BB_COUNTER );

    // a greedy ask is never paid in full: a deal never exceeds the reserve by much, and rounds are bounded
    for ( uint32_t s = 1; s <= 200; ++s ) {
        RiBbLot x = Lot ( s );
        int ask = reserve * 3 / 2;
        for ( int round = 0; round < 6 && ( x.state == RI_BB_HELD || x.state == RI_BB_COUNTER ); ++round ) RiBbRespond ( x, ask, 0, 0 );
        CHECK ( x.state != RI_BB_HELD && x.state != RI_BB_COUNTER );
        CHECK ( x.rounds <= RiBbTune ().maxRounds );
        if ( x.state == RI_BB_DEAL ) CHECK ( x.price <= ask && x.price >= (int) ( ask * 0.5 ) );
    }

    // hand-over
    RiBbLot d = Lot ( 3 ); d.state = RI_BB_DEAL; d.price = 1000;
    int out = RiBbHandOver ( d, 0, 0 );
    CHECK ( ( out == RI_BB_OUT_ACCEPT && d.state == RI_BB_PAYING ) || ( out == RI_BB_OUT_STING && d.state == RI_BB_STUNG ) );

    // save round trip
    RiBbState &st = RiBbStateGet ();
    st.Clear ();
    RiBbLot s1 = Lot ( 99 ); s1.state = RI_BB_PAYING; s1.price = 1234; s1.dueHour = 777; s1.valuation = 1.25;
    st.lots.push_back ( s1 ); st.sold = 2; st.earned = 5000; st.introMailed = true;
    FILE *f = tmpfile ();
    RiBbSave ( f ); rewind ( f );
    st.Clear ();
    CHECK ( RiBbLoad ( f ) );
    CHECK ( st.lots.size () == 1 && st.lots [0].price == 1234 && st.lots [0].dueHour == 777 && st.lots [0].company == "Acme" );
    CHECK ( st.sold == 2 && st.earned == 5000 && st.introMailed && st.lots [0].valuation > 1.24 && st.lots [0].valuation < 1.26 );
    CHECK ( st.FindByCompany ( "Acme" ) != NULL );
    fclose ( f );

    // truncated data is rejected and leaves a clean state
    f = tmpfile ();
    RiBbSave ( f );
    fseek ( f, 0, SEEK_END ); long n = ftell ( f ); rewind ( f );
    FILE *g = tmpfile (); char buf [512]; size_t got = fread ( buf, 1, (size_t) n - 3, f ); fwrite ( buf, 1, got, g ); rewind ( g );
    CHECK ( !RiBbLoad ( g ) && st.lots.empty () );
    fclose ( f ); fclose ( g );

    if ( failures ) { fprintf ( stderr, "%d failure(s)\n", failures ); return 1; }
    printf ( "buyback tests passed\n" );
    return 0;
}
