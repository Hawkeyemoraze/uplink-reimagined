// ReImagined: unit tests for the world digest and the threat radar rules (reimagined/legibility/legrules.*).

#include <stdio.h>
#include <string.h>

#include "reimagined/legibility/legrules.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static RiDigestEvent Ev ( int kind, const char *a, int value, long long hour, bool yours = false )
{
    RiDigestEvent e;
    e.kind = kind; e.a = a; e.value = value; e.hour = hour; e.yours = yours;
    return e;
}

static void TestPick ()
{
    std::vector<RiDigestEvent> ev;
    std::vector<int> picked;

    // Nothing, or only the closing wrap: no mail.
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.empty () );
    ev.push_back ( Ev ( RI_DG_WRAP, "", 12, 99 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.empty () );

    // One real event brings the wrap along as filler.
    ev.push_back ( Ev ( RI_DG_ADMIN, "Zeta", 0, 98 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 2 && ev [picked [0]].kind == RI_DG_ADMIN && ev [picked [1]].kind == RI_DG_WRAP );

    // Three real events: the wrap stays out.
    ev.push_back ( Ev ( RI_DG_PANIC, "", 0, 97 ) );
    ev.push_back ( Ev ( RI_DG_LIQUIDATED, "Kappa", 0, 96 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 3 );
    CHECK ( ev [picked [0]].kind == RI_DG_LIQUIDATED && ev [picked [1]].kind == RI_DG_ADMIN && ev [picked [2]].kind == RI_DG_PANIC );

    // Older than the window is dropped, and the future is ignored.
    ev.clear ();
    ev.push_back ( Ev ( RI_DG_ADMIN, "Old", 0, 100 - RI_DIGEST_WINDOW_HOURS ) );
    ev.push_back ( Ev ( RI_DG_ADMIN, "Fresh", 0, 100 - RI_DIGEST_WINDOW_HOURS + 1 ) );
    ev.push_back ( Ev ( RI_DG_ADMIN, "Later", 0, 101 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 1 && ev [picked [0]].a == "Fresh" );

    // Merged by kind and company: the heavier wins, the same weight takes the later.
    ev.clear ();
    ev.push_back ( Ev ( RI_DG_FALLOUT, "Zeta", -30, 90 ) );
    ev.push_back ( Ev ( RI_DG_FALLOUT, "Zeta", -80, 95 ) );
    ev.push_back ( Ev ( RI_DG_FALLOUT, "Kappa", -30, 91, true ) );
    ev.push_back ( Ev ( RI_DG_NOTORIETY, "", 2, 92 ) );        // fallout alone is not worth a mail (balance playtest)
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 3 );
    CHECK ( ev [picked [0]].a == "Kappa" );                 // the player's own work ranks first
    CHECK ( ev [picked [1]].value == -80 );

    // Balance playtest: other people's news alone (a fall elsewhere, big moves, a takeover) sends no mail;
    // one thing about the player brings it along as context.
    ev.clear ();
    ev.push_back ( Ev ( RI_DG_FALLOUT, "Zeta", -250, 95 ) );
    ev.push_back ( Ev ( RI_DG_BIGMOVE, "Kappa", 150, 96 ) );
    ev.push_back ( Ev ( RI_DG_TAKEOVER, "Iota", 0, 97 ) );
    ev.push_back ( Ev ( RI_DG_WRAP, "", 12, 99 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.empty () );
    ev.push_back ( Ev ( RI_DG_SUSPICION, "Zeta", 50, 98 ) );
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 4 && ev [picked [0]].kind == RI_DG_FALLOUT );
    ev.clear ();
    ev.push_back ( Ev ( RI_DG_FALLOUT, "Kappa", -120, 96, true ) );    // the player's hack, already told by its receipt
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.empty () );
    ev [0].value = -20;                                                 // too small for a receipt: the digest tells it
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 1 );
    ev.clear ();
    ev.push_back ( Ev ( RI_DG_BIGMOVE, "Kappa", 150, 96, true ) );    // shares the player holds
    RiDigestPick ( ev, 100, 8, picked );
    CHECK ( picked.size () == 1 );

    // Never more than the cap, most important first.
    ev.clear ();
    for ( int i = 0; i < 30; ++i ) { char n [16]; snprintf ( n, sizeof ( n ), "C%02d", i ); ev.push_back ( Ev ( RI_DG_BIGMOVE, n, 120, 90 + i % 8 ) ); }
    ev.push_back ( Ev ( RI_DG_THREAT, "", 1, 91 ) );
    RiDigestPick ( ev, 100, RI_DIGEST_MAX_LINES, picked );
    CHECK ( (int) picked.size () == RI_DIGEST_MAX_LINES );
    CHECK ( ev [picked [0]].kind == RI_DG_THREAT );
    RiDigestPick ( ev, 100, 0, picked );
    CHECK ( picked.empty () );
}

static RiDigestSnap Snap ()
{
    RiDigestSnap s;
    s.valid = true;
    RiDigestRel a; a.company = "Zeta"; a.standing = 10; a.heat = 0;
    RiDigestRel b; b.company = "Kappa"; b.standing = 0; b.heat = 30;
    s.rels.push_back ( a ); s.rels.push_back ( b );
    return s;
}

static int Count ( const std::vector<RiDigestEvent> &v, int kind ) { int n = 0; for ( size_t i = 0; i < v.size (); ++i ) if ( v [i].kind == kind ) ++n; return n; }

static void TestDiff ()
{
    std::vector<RiDigestEvent> out;
    RiDigestSnap before = Snap (), after = Snap ();

    RiDigestDiff ( before, after, 50, out );
    CHECK ( out.empty () );                                 // nothing changed

    RiDigestSnap fresh;                                     // no earlier snapshot: nothing to compare
    RiDigestDiff ( fresh, after, 50, out );
    CHECK ( out.empty () );

    after.rels [0].standing = 24;                           // +14
    after.rels [1].heat = 55;                               // crosses 50
    after.feds = 45;                                        // band 2
    after.notoriety = 42;                                   // band 2
    after.cases = 1;
    after.threatsSeen = 1;
    after.ransomFeds = 1;
    RiDigestDiff ( before, after, 50, out );
    CHECK ( Count ( out, RI_DG_STANDING ) == 1 && Count ( out, RI_DG_SUSPICION ) == 1 && Count ( out, RI_DG_FEDS ) == 1 );
    CHECK ( Count ( out, RI_DG_NOTORIETY ) == 1 && Count ( out, RI_DG_REGULATOR ) == 1 && Count ( out, RI_DG_THREAT ) == 1 && Count ( out, RI_DG_RANSOM ) == 1 );
    for ( size_t i = 0; i < out.size (); ++i ) {
        CHECK ( out [i].hour == 50 );
        if ( out [i].kind == RI_DG_STANDING ) CHECK ( out [i].a == "Zeta" && out [i].value == 14 );
        if ( out [i].kind == RI_DG_FEDS ) CHECK ( out [i].b == "up" && out [i].value == 2 );
    }

    // Small drifts inside a band say nothing.
    out.clear ();
    after = Snap ();
    after.rels [0].standing = 18; after.rels [1].heat = 44; after.feds = 10; after.notoriety = 5;
    RiDigestDiff ( before, after, 50, out );
    CHECK ( out.empty () );

    // Cooling off below 25 is reported once; the regulator's strongest news wins; a frame beats a bounty.
    out.clear ();
    after = Snap ();
    after.rels [1].heat = 10;
    after.banned = true; after.priors = 3; after.cases = 2;
    after.bounty = true; after.frame = true;
    RiDigestDiff ( before, after, 50, out );
    CHECK ( Count ( out, RI_DG_SUSPICION ) == 1 && Count ( out, RI_DG_REGULATOR ) == 1 && Count ( out, RI_DG_THREAT ) == 1 );
    for ( size_t i = 0; i < out.size (); ++i ) {
        if ( out [i].kind == RI_DG_REGULATOR ) CHECK ( out [i].value == 2 );
        if ( out [i].kind == RI_DG_THREAT ) CHECK ( out [i].value == 2 );
    }

    // A company the snapshot did not know starts from zero.
    out.clear ();
    after = Snap ();
    RiDigestRel n; n.company = "Newco"; n.standing = -30; n.heat = 0;
    after.rels.push_back ( n );
    RiDigestDiff ( before, after, 50, out );
    CHECK ( out.size () == 1 && out [0].kind == RI_DG_STANDING && out [0].value == -30 );
}

static void TestState ()
{
    RiLegState st;
    CHECK ( st.lastDigestHour < 0 && st.digestSetting == -1 && st.events.empty () );

    for ( int i = 0; i < RI_DIGEST_MAX_EVENTS + 10; ++i ) st.AddEvent ( Ev ( RI_DG_PANIC, "", i, i ) );
    CHECK ( (int) st.events.size () == RI_DIGEST_MAX_EVENTS && st.events [0].value == 10 );
    st.AddEvent ( Ev ( 0, "bad", 0, 1 ) );
    st.AddEvent ( Ev ( RI_DG_COUNT, "bad", 0, 1 ) );
    CHECK ( (int) st.events.size () == RI_DIGEST_MAX_EVENTS );

    st.Prune ( 100 );
    for ( size_t i = 0; i < st.events.size (); ++i ) CHECK ( st.events [i].hour > 100 - RI_DIGEST_WINDOW_HOURS - 1 );

    RiReceipt r; r.company = "Zeta"; r.kind = 3; r.hour = 90;
    st.AddReceipt ( r );
    st.AddReceipt ( r );                                    // same hack twice: one receipt
    CHECK ( st.receipts.size () == 1 && st.FindReceipt ( "Zeta", 3 ) == 0 && st.FindReceipt ( "Zeta", 2 ) == -1 );
    for ( int i = 0; i < 20; ++i ) { char n [16]; snprintf ( n, sizeof ( n ), "C%d", i ); RiReceipt q; q.company = n; q.hour = 99; st.AddReceipt ( q ); }
    CHECK ( (int) st.receipts.size () == RI_RECEIPT_MAX );
    st.Prune ( 99 + RI_RECEIPT_LIFE_HOURS );
    CHECK ( st.receipts.empty () );
}

static void TestSaveLoad ()
{
    RiLegState st;
    st.lastDigestHour = 1234; st.digestSetting = 0; st.digestsSent = 7;
    st.AddEvent ( Ev ( RI_DG_FALLOUT, "Zeta Corp", -143, 1200, true ) );
    st.events.back ().b = "4";
    st.AddEvent ( Ev ( RI_DG_FEDS, "", 3, 1210 ) );
    st.events.back ().b = "up";
    st.snap = Snap ();
    st.snap.feds = 55; st.snap.notoriety = 61; st.snap.cases = 2; st.snap.priors = 1; st.snap.banned = true;
    st.snap.threatsSeen = 4; st.snap.bounty = true; st.snap.ransomFeds = 1; st.snap.marked = true;
    RiReceipt r; r.company = "Zeta Corp"; r.kind = 4; r.sector = 2; r.sentiment1000 = -35; r.hour = 1199; r.beneficiary = "Kappa Ltd";
    RiRivalSnap a; a.company = "Kappa Ltd"; a.price100 = 12345;
    RiRivalSnap b; b.company = "Pi Energy"; b.price100 = 999;
    r.rivals.push_back ( a ); r.rivals.push_back ( b );
    st.AddReceipt ( r );

    FILE *f = tmpfile ();
    CHECK ( f != NULL );
    if ( !f ) return;
    st.Save ( f );
    long size = ftell ( f );
    rewind ( f );

    RiLegState back;
    CHECK ( back.Load ( f, RI_LEG_VERSION ) );
    CHECK ( ftell ( f ) == size );                          // read exactly what was written
    CHECK ( back.lastDigestHour == 1234 && back.digestSetting == 0 && back.digestsSent == 7 );
    CHECK ( back.events.size () == 2 && back.events [0].a == "Zeta Corp" && back.events [0].value == -143 && back.events [0].yours && back.events [0].b == "4" );
    CHECK ( back.events [1].kind == RI_DG_FEDS && back.events [1].b == "up" );
    CHECK ( back.snap.valid && back.snap.rels.size () == 2 && back.snap.rels [1].heat == 30 && back.snap.feds == 55 && back.snap.notoriety == 61 );
    CHECK ( back.snap.cases == 2 && back.snap.priors == 1 && back.snap.banned && back.snap.threatsSeen == 4 && back.snap.bounty && !back.snap.frame );
    CHECK ( back.snap.ransomFeds == 1 && back.snap.marked );
    CHECK ( back.receipts.size () == 1 && back.receipts [0].beneficiary == "Kappa Ltd" && back.receipts [0].rivals.size () == 2 );
    CHECK ( back.receipts [0].rivals [0].price100 == 12345 && back.receipts [0].sentiment1000 == -35 && back.receipts [0].sector == 2 );

    // A truncated block fails instead of reading past the end.
    for ( long cut = 0; cut < size; cut += 7 ) {
        FILE *g = tmpfile ();
        st.Save ( g );
        rewind ( g );
        char *buf = new char [size];
        size_t got = fread ( buf, 1, size, g );
        fclose ( g );
        FILE *h = tmpfile ();
        fwrite ( buf, 1, got < (size_t) cut ? got : (size_t) cut, h );
        rewind ( h );
        RiLegState partial;
        CHECK ( !partial.Load ( h, RI_LEG_VERSION ) );
        fclose ( h );
        delete [] buf;
    }
    fclose ( f );

    // A default state saves and loads too.
    RiLegState empty, loaded;
    FILE *e = tmpfile ();
    empty.Save ( e );
    rewind ( e );
    CHECK ( loaded.Load ( e, RI_LEG_VERSION ) && loaded.events.empty () && loaded.digestSetting == -1 && loaded.lastDigestHour == -1 );
    fclose ( e );
}

static void TestRadar ()
{
    CHECK ( RiRadarSeverityForHeat ( 0 ) == RI_SEV_INFO && RiRadarSeverityForHeat ( 19 ) == RI_SEV_INFO );
    CHECK ( RiRadarSeverityForHeat ( 20 ) == RI_SEV_LOW && RiRadarSeverityForHeat ( 40 ) == RI_SEV_MEDIUM );
    CHECK ( RiRadarSeverityForHeat ( 60 ) == RI_SEV_HIGH && RiRadarSeverityForHeat ( 80 ) == RI_SEV_CRITICAL && RiRadarSeverityForHeat ( 100 ) == RI_SEV_CRITICAL );

    std::vector<RiRadarRow> rows;
    RiRadarRow r;
    r.key = "b"; r.severity = RI_SEV_HIGH; r.etaMinutes = -1; rows.push_back ( r );
    r.key = "a"; r.severity = RI_SEV_HIGH; r.etaMinutes = -1; rows.push_back ( r );
    r.key = "c"; r.severity = RI_SEV_HIGH; r.etaMinutes = 90; rows.push_back ( r );
    r.key = "d"; r.severity = RI_SEV_HIGH; r.etaMinutes = 30; rows.push_back ( r );
    r.key = "e"; r.severity = RI_SEV_CRITICAL; r.etaMinutes = -1; rows.push_back ( r );
    r.key = "f"; r.severity = RI_SEV_LOW; r.etaMinutes = 1; rows.push_back ( r );
    RiRadarSort ( rows );
    const char *order [] = { "e", "d", "c", "a", "b", "f" };
    for ( int i = 0; i < 6; ++i ) CHECK ( rows [i].key == order [i] );

    CHECK ( RiRadarDuration ( 0 ).unit == 0 && RiRadarDuration ( 45 ).amount == 45 );
    CHECK ( RiRadarDuration ( 89 ).unit == 0 && RiRadarDuration ( 90 ).unit == 1 && RiRadarDuration ( 90 ).amount == 2 );
    CHECK ( RiRadarDuration ( 5 * 60 ).unit == 1 && RiRadarDuration ( 5 * 60 ).amount == 5 );
    CHECK ( RiRadarDuration ( 48 * 60 ).unit == 2 && RiRadarDuration ( 48 * 60 ).amount == 2 && RiRadarDuration ( 6 * 24 * 60 ).amount == 6 );
    CHECK ( RiRadarDuration ( -5 ).amount == 0 );

    CHECK ( RiDigestFedsBand ( 19 ) == 0 && RiDigestFedsBand ( 20 ) == 1 && RiDigestFedsBand ( 79 ) == 3 && RiDigestFedsBand ( 100 ) == 4 );
    CHECK ( RiDigestNotorietyBand ( -4 ) == 0 && RiDigestNotorietyBand ( 59 ) == 2 && RiDigestNotorietyBand ( 100 ) == 5 );
}

int main ()
{
    TestPick ();
    TestDiff ();
    TestState ();
    TestSaveLoad ();
    TestRadar ();
    if ( g_failures ) { printf ( "%d failure(s)\n", g_failures ); return 1; }
    printf ( "ri_legibility_tests: all passed\n" );
    return 0;
}
