// ReImagined: persistent rival model and shipped roster tests.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/data/rijson.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { fprintf ( stderr, "FAIL line %d: %s\n", __LINE__, #x ); ++failures; } } while (0)

static bool LoadRoster ( RiRivalWorld &w )
{
    std::string text, error;
    if ( !RiReadWholeFile ( RI_CONTENT_DIR "/data/rivals/base.json", text ) ) return false;
    RiJson root;
    if ( !RiJsonParse ( text, root, error ) ) { fprintf ( stderr, "%s\n", error.c_str () ); return false; }
    w.ClearData ();
    return w.AddFromJson ( root, "base.json", error ) && error.empty ();
}

int main ()
{
    RiRivalWorld w;
    CHECK ( LoadRoster ( w ) );
    CHECK ( w.defs.size () == 4 );
    CHECK ( w.states.size () == 4 );
    int exposable = 0;
    for ( size_t i = 0; i < w.defs.size (); ++i ) {
        CHECK ( !w.defs [i].name.empty () && !w.defs [i].handle.empty () );
        CHECK ( !w.defs [i].specialty.empty () && !w.defs [i].homeServer.empty () );
        if ( w.defs [i].exposable ) ++exposable;
    }
    CHECK ( exposable == 1 );

    // A passive world for twelve 30-day months: everyone progresses, all
    // income is capped, and every damaging job goes through the adapter's API.
    long long totalIncome = 0;
    int shocks = 0;
    for ( int d = 0; d < 360; ++d ) {
        std::vector<RiRivalJob> jobs;
        w.AdvanceDay ( 1.0f, 1.0f, jobs );
        for ( size_t i = 0; i < jobs.size (); ++i ) {
            CHECK ( jobs [i].payment > 0 && jobs [i].payment <= w.tuning.incomeCapPerJob );
            totalIncome += jobs [i].payment;
            if ( jobs [i].shockKind >= 0 ) ++shocks;
        }
    }
    CHECK ( totalIncome > 100000 );
    CHECK ( shocks > 0 );
    for ( size_t i = 0; i < w.states.size (); ++i ) CHECK ( w.states [i].jobs > 20 && w.states [i].money > 0 );
    printf ( "12-month model: income %lldc, shocks %d\n", totalIncome, shocks );

    // Claims are bounded below 25% and always leave work on the board.
    RiRivalWorld claims;
    CHECK ( LoadRoster ( claims ) );
    int made = 0;
    for ( int i = 0; i < 1000; ++i ) {
        claims.RecordOffer ();
        int r = claims.ChooseClaim ( 1, 5000 + i * 10, 1, 12 );
        if ( r >= 0 ) { claims.RecordClaim ( r, 5000 + i * 10 ); ++made; }
        CHECK ( claims.ChooseClaim ( 1, 5000, 1, claims.tuning.minContractsLeft ) == -1 );
    }
    CHECK ( made > 100 && made <= 200 );
    CHECK ( claims.claimsMade * 5 <= claims.offersSeen );
    // Claims chosen but not yet taken count toward the cap (the pacing run saw 33% without this).
    RiRivalWorld pending;
    CHECK ( LoadRoster ( pending ) );
    for ( int i = 0; i < 100; ++i ) pending.RecordOffer ();
    CHECK ( pending.ChooseClaim ( 1, 5000, 1, 12, 0 ) >= 0 );
    CHECK ( pending.ChooseClaim ( 1, 5000, 1, 12, 20 ) == -1 );
    CHECK ( pending.tuning.claimMailHours == 72 && pending.tuning.contactMinRating == 3 );    // shipped data

    // Grudges create pressure, alliances stop competition, only one can be exposed.
    RiRivalWorld social;
    CHECK ( LoadRoster ( social ) );
    social.AddGrudge ( 0, 80 );
    CHECK ( social.Snooping ( 0 ) && social.TraceRiskMultiplier () > 1.0 );
    social.AddGrudge ( 1, 100 );
    CHECK ( social.ChooseCounterAttack () == 1 );
    CHECK ( social.Ally ( 0 ) );
    CHECK ( !social.Snooping ( 0 ) );
    CHECK ( social.ChooseClaim ( 1, 9000, 1, 12 ) != 0 );
    int exposed = 0;
    for ( int i = 0; i < 4; ++i ) if ( social.Expose ( i ) ) ++exposed;
    CHECK ( exposed == 1 );

    // Extension payload round trip, including progression and relationship state.
    const char *path = "rivals-test.tmp";
    FILE *f = fopen ( path, "wb" ); CHECK ( f != NULL );
    if ( f ) { w.Save ( f ); fclose ( f ); }
    RiRivalWorld loaded; CHECK ( LoadRoster ( loaded ) );
    f = fopen ( path, "rb" ); CHECK ( f != NULL );
    if ( f ) { CHECK ( loaded.Load ( f, 1 ) ); fclose ( f ); }
    remove ( path );
    CHECK ( loaded.day == w.day && loaded.states [0].money == w.states [0].money );
    CHECK ( loaded.states [0].jobs == w.states [0].jobs && loaded.rng == w.rng );

    if ( failures ) fprintf ( stderr, "%d rival test(s) failed\n", failures );
    else printf ( "ri_rivals_tests: all tests passed; BBS claims %d/1000\n", made );
    return failures ? 1 : 0;
}
