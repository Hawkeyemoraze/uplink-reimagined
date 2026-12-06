// ReImagined: unit tests for the D2-c mission tables (merge rules, rating
// tables, weighted pick, payment text rewrite).

#include <stdio.h>
#include <string.h>

#include "reimagined/data/rijson.h"
#include "reimagined/missions/missiondata.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static void Apply ( RiMissionTables &t, const char *json, const char *source )
{
    RiJson root;
    std::string err;
    bool ok = RiJsonParse ( json, root, err );
    CHECK ( ok );
    if ( ok ) RiMissionTablesApplyFile ( t, root, source );
}

int main ()
{
    RiMissionTables t;
    Apply ( t, "{ \"missions\": ["
               "  { \"id\": \"stealfile\", \"kind\": \"stealfile\", \"weight\": [ 30, 40, 5 ] },"
               "  { \"id\": \"inv\", \"kind\": \"trace_investigation\", \"weight\": 4, \"params\": { \"hops\": [3,6], \"wipe\": 0.25 } },"
               "  { \"id\": \"BadId\", \"kind\": \"x\" },"
               "  { \"id\": \"nokind\" },"
               "], \"twists\": ["
               "  { \"id\": \"timed\", \"kind\": \"timed\", \"chance\": 10, \"hours\": [12, 48], \"payment_scale\": 1.4, \"applies_to\": [\"stealfile\"] },"
               "  { \"id\": \"weird\", \"kind\": \"backwards\" }"
               "], \"chains\": ["
               "  { \"id\": \"takedown\", \"target\": \"internal\", \"stages\": [\"steal_single\", \"destroy_all\"], \"weight\": [0,0,0,5], \"bonus\": 0.25 },"
               "  { \"id\": \"short\", \"stages\": [\"steal_single\"] }"
               "] }", "base.json" );

    CHECK ( t.entries.size () == 2 );
    const RiMissionEntryDef *s = t.FindEntry ( "stealfile" );
    CHECK ( s && s->weight [0] == 30 && s->weight [1] == 40 && s->weight [2] == 5 && s->weight [16] == 5 );
    const RiMissionEntryDef *inv = t.FindEntry ( "inv" );
    CHECK ( inv && inv->weight [0] == 4 && inv->weight [16] == 4 && inv->params.Get ( "hops" ) && inv->params.Get ( "wipe" ) );
    CHECK ( t.twists.size () == 1 && t.twists [0].hoursMin == 12 && t.twists [0].hoursMax == 48 && t.twists [0].appliesTo.size () == 1 );
    CHECK ( t.chains.size () == 1 && t.chains [0].stages.size () == 2 && t.chains [0].target == "internal" && t.chains [0].weight [16] == 5 );
    CHECK ( t.warnings.size () == 4 );                       // BadId, nokind, weird, short

    // A mod patches one field, merges params, removes a row, adds a row.
    size_t warnings = t.warnings.size ();
    Apply ( t, "{ \"missions\": ["
               "  { \"id\": \"inv\", \"params\": { \"hours\": 24 } },"
               "  { \"id\": \"stealfile\", \"remove\": true },"
               "  { \"id\": \"dns\", \"kind\": \"dns_redirect\", \"weight\": [0, 0, 7], \"payment_scale\": 1.2 },"
               "  { \"id\": \"inv\", \"weight\": \"lots\" }"
               "] }", "mod.json [mod]" );
    CHECK ( t.FindEntry ( "stealfile" ) == NULL );
    inv = t.FindEntry ( "inv" );
    CHECK ( inv && inv->params.Get ( "hops" ) && inv->params.Get ( "hours" ) && inv->weight [3] == 4 );   // bad weight kept the old one
    const RiMissionEntryDef *dns = t.FindEntry ( "dns" );
    CHECK ( dns && dns->weight [1] == 0 && dns->weight [2] == 7 && dns->weight [10] == 7 && dns->paymentScale == 1.2 );
    CHECK ( t.warnings.size () == warnings + 1 );

    // HUBS: the hub of an entry.
    warnings = t.warnings.size ();
    Apply ( t, "{ \"missions\": ["
               "  { \"id\": \"dns\", \"hub\": \"black_market\" },"
               "  { \"id\": \"inv\", \"hub\": \"legal\" },"
               "  { \"id\": \"inv\", \"hub\": \"darknet\" }"
               "] }", "hub.json" );
    dns = t.FindEntry ( "dns" );
    inv = t.FindEntry ( "inv" );
    CHECK ( dns && dns->hub == "black_market" && inv && inv->hub == "legal" );
    CHECK ( t.warnings.size () == warnings + 1 );

    // Weighted pick.
    std::vector<double> w;
    CHECK ( RiWeightedPick ( w, 0.5 ) == -1 );
    w.push_back ( 0 ); w.push_back ( 1 ); w.push_back ( -3 ); w.push_back ( 3 );
    CHECK ( RiWeightedPick ( w, 0.0 ) == 1 );
    CHECK ( RiWeightedPick ( w, 0.24 ) == 1 );
    CHECK ( RiWeightedPick ( w, 0.26 ) == 3 );
    CHECK ( RiWeightedPick ( w, 0.9999 ) == 3 );
    CHECK ( RiWeightedPick ( w, 1.0 ) == 3 );

    // Payment text.
    CHECK ( RiMissionRewritePayment ( "Payment for this job is 1500 credits.\n", 1500, 2100 ) == "Payment for this job is 2100 credits.\n" );
    CHECK ( RiMissionRewritePayment ( "Paid 11500 credits, then 1500 credits", 1500, 900 ) == "Paid 11500 credits, then 900 credits" );
    CHECK ( RiMissionRewritePayment ( "no payment here", 1500, 900 ) == "no payment here" );
    CHECK ( RiMissionRewritePayment ( "Bezahlung: 11500 / 1500 Kredite", 1500, 900 ) == "Bezahlung: 11500 / 900 Kredite" );
    CHECK ( RiMissionRoundPayment ( 1499.0 ) == 1400 && RiMissionRoundPayment ( 20.0 ) == 100 );

    // World-state conditions: "when", "react", the premium twist and twist groups.
    {
        RiMissionTables r;
        Apply ( r, "{ \"missions\": [ { \"id\": \"sab\", \"kind\": \"destroyfile\", \"weight\": 10,"
                   "   \"when\": { \"stress\": [\"flush\", \"tight\"], \"budget_min\": 100 },"
                   "   \"react\": [ { \"when\": { \"life\": [\"ruthless\"] }, \"weight\": 2 },"
                   "              { \"when\": { \"state\": [\"breach\"], \"sector\": \"slump\" }, \"weight\": 3 } ] },"
                   "  { \"id\": \"bad1\", \"kind\": \"x\", \"when\": { \"stress\": [\"soggy\"] } },"
                   "  { \"id\": \"bad2\", \"kind\": \"x\", \"react\": [ { \"weight\": 2 } ] } ],"
                   " \"twists\": [ { \"id\": \"rich\", \"kind\": \"premium\", \"group\": \"pay\", \"chance\": 20, \"payment_scale\": 1.2,"
                   "   \"when\": { \"life\": \"expanding\", \"runway_min\": 6 } } ] }", "react.json" );
        CHECK ( r.entries.size () == 1 && r.warnings.size () == 2 );
        const RiMissionEntryDef *e = r.FindEntry ( "sab" );
        CHECK ( e && e->react.size () == 2 && !e->when.IsEmpty () );
        CHECK ( r.twists.size () == 1 && r.twists [0].kind == "premium" && r.twists [0].group == "pay" && !r.twists [0].when.IsEmpty () );
        if ( e ) {
            RiMissionWorldView v;                           // flush, stable, steady, no news, 12 months
            v.budget = 500;
            CHECK ( RiMissionWhenMatch ( e->when, v ) );
            CHECK ( RiMissionReactFactor ( e->react, v ) == 1.0 );
            v.life = 3;                                     // ruthless
            CHECK ( RiMissionReactFactor ( e->react, v ) == 2.0 );
            v.state = RI_WSTATE_BREACH; v.mood = RI_WMOOD_SLUMP;
            CHECK ( RiMissionReactFactor ( e->react, v ) == 6.0 );
            v.stress = RI_WSTRESS_CRUNCH;
            CHECK ( !RiMissionWhenMatch ( e->when, v ) );
            v.stress = RI_WSTRESS_TIGHT; v.budget = 50;
            CHECK ( !RiMissionWhenMatch ( e->when, v ) );
        }
        RiMissionWorldView v2; v2.life = 1; v2.runway = 8;
        CHECK ( RiMissionWhenMatch ( r.twists [0].when, v2 ) );
        v2.runway = 3;
        CHECK ( !RiMissionWhenMatch ( r.twists [0].when, v2 ) );
        CHECK ( RiMissionWhenMatch ( RiMissionWhen (), RiMissionWorldView () ) );
    }

    if ( g_failures == 0 ) printf ( "ri_b6_tests: all passed\n" );
    return g_failures ? 1 : 0;
}
