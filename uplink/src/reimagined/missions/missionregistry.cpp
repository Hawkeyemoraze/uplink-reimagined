// ReImagined (D2-c): mission-kind registry, data loading and the BBS contract
// picker. See missionregistry.h and missionhooks.h.

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "app/globals.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/worldgenerator.h"

#include "reimagined/data/gamedata.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/hubs.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/missions/missionreact.h"   // ReImagined: employer state
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"

#include "mmgr.h"

static_assert ( RI_MISSION_RATINGS == NUM_UPLINKRATINGS, "RI_MISSION_RATINGS must match NUM_UPLINKRATINGS" );

// How many candidate employers compete for each contract when market hooks
// are registered. Without hooks a single random employer is drawn (vanilla).
#define RI_MISSION_EMPLOYER_CANDIDATES   8

// ---- kind registry -----------------------------------------------------------

static std::vector<RiMissionKind> &Kinds ()
{
    static std::vector<RiMissionKind> kinds;
    return kinds;
}

bool RiRegisterMissionKind ( const RiMissionKind &kind )
{
    if ( !kind.key || !kind.key [0] || !kind.generate ) {
        RiRegistryReportProblem ( "mission kind", "kind without a key or generator" );
        return false;
    }
    if ( RiFindMissionKind ( kind.key ) ) {
        RiRegistryReportProblem ( "mission kind", "duplicate kind '%s'", kind.key );
        return false;
    }
    if ( kind.TYPE >= RI_MISSIONTYPE_BASE ) {
        if ( !kind.complete ) {
            RiRegistryReportProblem ( "mission kind", "kind '%s' has its own TYPE %d but no completion check", kind.key, kind.TYPE );
            return false;
        }
        if ( kind.TYPE > RI_MISSIONTYPE_LAST ( RI_SLOT_COUNT - 1 ) ) {
            RiRegistryReportProblem ( "mission kind", "kind '%s': TYPE %d is outside the reserved ranges", kind.key, kind.TYPE );
            return false;
        }
        const RiMissionKind *other = RiFindMissionKindByType ( kind.TYPE );
        if ( other && other->complete != kind.complete ) {
            RiRegistryReportProblem ( "mission kind", "kind '%s': TYPE %d already belongs to '%s'", kind.key, kind.TYPE, other->key );
            return false;
        }
    }
    Kinds ().push_back ( kind );
    return true;
}

const RiMissionKind *RiFindMissionKind ( const char *key )
{
    if ( !key ) return NULL;
    std::vector<RiMissionKind> &k = Kinds ();
    for ( size_t i = 0; i < k.size (); ++i ) if ( strcmp ( k [i].key, key ) == 0 ) return &k [i];
    return NULL;
}

const RiMissionKind *RiFindMissionKindByType ( int TYPE )
{
    if ( TYPE < RI_MISSIONTYPE_BASE ) return NULL;
    std::vector<RiMissionKind> &k = Kinds ();
    for ( size_t i = 0; i < k.size (); ++i ) if ( k [i].TYPE == TYPE ) return &k [i];
    return NULL;
}

int RiMissionKindCount () { return (int) Kinds ().size (); }

const RiMissionKind *RiGetMissionKind ( int index )
{
    if ( index < 0 || index >= RiMissionKindCount () ) return NULL;
    return &Kinds () [index];
}

// ---- hooks -------------------------------------------------------------------

struct OfferHook { std::string name; RiMissionWeightHook weight; RiMissionPaymentHook payment; void *context; };
struct Observer  { std::string name; RiMissionObserver fn; void *context; };

static std::vector<OfferHook> &OfferHooks () { static std::vector<OfferHook> v; return v; }
static std::vector<Observer>  &Observers  () { static std::vector<Observer> v; return v; }

bool RiAddMissionOfferHook ( const char *name, RiMissionWeightHook weight, RiMissionPaymentHook payment, void *context )
{
    if ( !name || !name [0] || ( !weight && !payment ) ) {
        RiRegistryReportProblem ( "mission hook", "hook without a name or functions" );
        return false;
    }
    std::vector<OfferHook> &v = OfferHooks ();
    for ( size_t i = 0; i < v.size (); ++i )
        if ( v [i].name == name ) { RiRegistryReportProblem ( "mission hook", "duplicate hook '%s'", name ); return false; }
    OfferHook h = { name, weight, payment, context };
    v.push_back ( h );
    return true;
}

int RiMissionOfferHookCount () { return (int) OfferHooks ().size (); }

bool RiAddMissionObserver ( const char *name, RiMissionObserver fn, void *context )
{
    if ( !name || !name [0] || !fn ) {
        RiRegistryReportProblem ( "mission observer", "observer without a name or function" );
        return false;
    }
    std::vector<Observer> &v = Observers ();
    for ( size_t i = 0; i < v.size (); ++i )
        if ( v [i].name == name ) { RiRegistryReportProblem ( "mission observer", "duplicate observer '%s'", name ); return false; }
    Observer o = { name, fn, context };
    v.push_back ( o );
    return true;
}

double RiMissionOfferWeight ( const RiMissionOffer &offer )
{
    double w = 1.0;
    std::vector<OfferHook> &v = OfferHooks ();
    for ( size_t i = 0; i < v.size () && w > 0.0; ++i ) {
        if ( !v [i].weight ) continue;
        double f = v [i].weight ( offer, v [i].context );
        w *= ( f > 0.0 ) ? f : 0.0;
    }
    return w;
}

double RiMissionOfferPayment ( const RiMissionOffer &offer, Mission *mission )
{
    double s = 1.0;
    std::vector<OfferHook> &v = OfferHooks ();
    for ( size_t i = 0; i < v.size (); ++i ) {
        if ( !v [i].payment ) continue;
        double f = v [i].payment ( offer, mission, v [i].context );
        s *= ( f > 0.0 ) ? f : 0.0;
    }
    return s;
}

void RiMissionNotify ( const RiMissionEventInfo &info )
{
    std::vector<Observer> &v = Observers ();
    for ( size_t i = 0; i < v.size (); ++i ) v [i].fn ( info, v [i].context );
}

// ---- data --------------------------------------------------------------------

static RiMissionTables g_tables;
static bool            g_loaded = false;

const RiMissionTables &RiMissionGetTables () { return g_tables; }

static void MissionFileFn ( const RiJson &root, const std::string &source, int /*layer*/, void * )
{
    RiMissionTablesApplyFile ( g_tables, root, source );
}

int RiMissionDataLoad ()
{
    if ( g_loaded ) return (int) g_tables.entries.size ();
    g_loaded = true;
    g_tables.Clear ();
    RiForEachDataFile ( "data/missions/", MissionFileFn, NULL );

    // Check references against the kinds compiled into this build.
    for ( size_t i = 0; i < g_tables.entries.size (); ++i )
        if ( !RiFindMissionKind ( g_tables.entries [i].kind.c_str () ) )
            printf ( "DATA : %s: mission '%s' uses unknown kind '%s' (never offered)\n", g_tables.entries [i].source.c_str (),
                     g_tables.entries [i].id.c_str (), g_tables.entries [i].kind.c_str () );
    for ( size_t i = 0; i < g_tables.chains.size (); ++i ) {
        const RiMissionChainDef &c = g_tables.chains [i];
        for ( size_t s = 0; s < c.stages.size (); ++s ) {
            const RiMissionKind *k = RiFindMissionKind ( c.stages [s].c_str () );
            if ( !k ) printf ( "DATA : %s: chain '%s' uses unknown kind '%s' (never offered)\n", c.source.c_str (), c.id.c_str (), c.stages [s].c_str () );
            else if ( !k->targetMask ) printf ( "DATA : %s: chain '%s': kind '%s' can't share a target (never offered)\n", c.source.c_str (), c.id.c_str (), c.stages [s].c_str () );
        }
    }

    printf ( "ReImagined missions: %d contract types, %d twists, %d chains, %d kinds in code\n",
             (int) g_tables.entries.size (), (int) g_tables.twists.size (), (int) g_tables.chains.size (), RiMissionKindCount () );
    return (int) g_tables.entries.size ();
}

// ---- picking -----------------------------------------------------------------

struct Offer
{
    const RiMissionEntryDef *entry;     // one of these two
    const RiMissionChainDef *chain;
    const RiMissionKind     *kind;      // (first) kind
    std::string              id;
    double                   base;
    unsigned                 flags;
    const RiMissionWhen     *when;      // ReImagined: employers allowed to post it
    const std::vector<RiMissionReact> *react;   // ReImagined: weight reactions to the employer's state
};

static bool ChainUsable ( const RiMissionChainDef &c )
{
    for ( size_t s = 0; s < c.stages.size (); ++s ) {
        const RiMissionKind *k = RiFindMissionKind ( c.stages [s].c_str () );
        if ( !k || !k->targetMask ) return false;
    }
    return true;
}

static void BuildOffers ( int rating, std::vector<Offer> &offers )
{
    bool b6 = RiMissionTwistsEnabled ();
    for ( size_t i = 0; i < g_tables.entries.size (); ++i ) {
        const RiMissionEntryDef &e = g_tables.entries [i];
        if ( !e.enabled || e.weight [rating] <= 0.0 ) continue;
        const RiMissionKind *k = RiFindMissionKind ( e.kind.c_str () );
        if ( !k ) continue;
        if ( !b6 && !k->vanilla ) continue;
        Offer o = { &e, NULL, k, e.id, e.weight [rating], k->flags, &e.when, &e.react };
        offers.push_back ( o );
    }
    if ( !b6 ) return;
    for ( size_t i = 0; i < g_tables.chains.size (); ++i ) {
        const RiMissionChainDef &c = g_tables.chains [i];
        if ( !c.enabled || c.weight [rating] <= 0.0 || !ChainUsable ( c ) ) continue;
        Offer o = { NULL, &c, RiFindMissionKind ( c.stages [0].c_str () ), "chain:" + c.id, c.weight [rating], RI_OFFER_MULTISTAGE, &c.when, &c.react };
        offers.push_back ( o );
    }
}

static double Random01 ()
{
    double r = NumberGenerator::RandomUniformNumber ();
    return r >= 1.0 ? 0.999999 : r;
}

static Mission *GenerateFromEntry ( const RiMissionEntryDef &e, const RiMissionKind *k, Company *employer,
                                    const RiMissionOffer &offer, bool rolltwists )
{
    RiMissionGenContext ctx = { employer, NULL, &e.params, 0, 1 };
    Mission *m = k->generate ( ctx );
    if ( !m ) return NULL;

    unsigned flags = k->flags;
    double scale = e.paymentScale * RiMissionOfferPayment ( offer, m );
    if ( scale != 1.0 ) RiMissionScalePayment ( m, scale );

    // An entry can always be timed: "params": { "hours": [12, 48] }
    int hlo = 0, hhi = 0;
    if ( const RiJson *h = e.params.Get ( "hours" ) ) {
        if ( h->IsNumber () ) hlo = hhi = (int) h->number;
        else if ( h->IsArray () && h->items.size () == 2 && h->items [0].IsNumber () && h->items [1].IsNumber () ) {
            hlo = (int) h->items [0].number; hhi = (int) h->items [1].number;
        }
    }

    if ( hhi > 0 && hhi >= hlo && RiMissionTwistsEnabled () ) {
        int hours = hlo + NumberGenerator::RandomNumber ( hhi - hlo + 1 );
        RiMissionMakeTimed ( m, e.id.c_str (), hours < 1 ? 1 : hours, 1.0 );
        flags |= RI_OFFER_TIMED;
    }
    else if ( rolltwists && RiMissionTwistsEnabled () ) {
        // Twists compose: each one rolls on its own, at most one per group (default group = its kind),
        // and only for employers in the state its "when" asks for.
        int rating = offer.rating;
        RiMissionWorldView view = RiMissionViewOf ( employer );
        std::vector<std::string> groups;
        for ( size_t i = 0; i < g_tables.twists.size (); ++i ) {
            const RiMissionTwistDef &w = g_tables.twists [i];
            if ( !w.enabled || w.chance [rating] <= 0.0 ) continue;
            if ( !w.appliesTo.empty () ) {
                bool match = false;
                for ( size_t a = 0; a < w.appliesTo.size () && !match; ++a ) match = ( w.appliesTo [a] == e.id );
                if ( !match ) continue;
            }
            std::string group = w.group.empty () ? w.kind : w.group;
            bool taken = false;
            for ( size_t g = 0; g < groups.size (); ++g ) if ( groups [g] == group ) taken = true;
            if ( taken || !RiMissionWhenMatch ( w.when, view ) ) continue;
            if ( Random01 () * 100.0 >= w.chance [rating] ) continue;
            if ( w.kind == "premium" ) {
                RiMissionScalePayment ( m, w.paymentScale );
                RiMissionPrefixDescription ( m, UT ( "missions.b6.premium.prefix", "BONUS: " ) );
                RiMissionAddNote ( m, UT ( "missions.b6.premium.note", "BONUS RATE: the client is paying above the usual rate for this job." ),
                                   UT ( "missions.b6.premium.fullnote", "BONUS RATE: the client is paying above the usual rate for this job." ) );
                flags |= RI_OFFER_PREMIUM;
            }
            else {
                int hours = w.hoursMin + NumberGenerator::RandomNumber ( w.hoursMax - w.hoursMin + 1 );
                RiMissionMakeTimed ( m, e.id.c_str (), hours, w.paymentScale );
                flags |= RI_OFFER_TIMED;
            }
            groups.push_back ( group );
        }
    }

    RiMissionTrack ( m, e.id.c_str (), flags );
    RiMissionSetHub ( m, RiHubFromName ( e.hub.empty () ? NULL : e.hub.c_str (), RiMissionHubForKind ( k->key ) ) );   // HUBS
    return m;
}

Mission *RiMissionGenerateRandom ( bool &handled )
{
    handled = false;
    RiMissionDataLoad ();
    if ( g_tables.entries.empty () ) return NULL;
    handled = true;

    int rating = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    if ( rating < 0 ) rating = 0;
    if ( rating >= RI_MISSION_RATINGS ) rating = RI_MISSION_RATINGS - 1;

    std::vector<Offer> offers;
    BuildOffers ( rating, offers );
    if ( offers.empty () ) return NULL;

    // Candidate employers. Without weight hooks one random company, as before.
    bool hooks = false;
    for ( size_t i = 0; i < OfferHooks ().size (); ++i ) if ( OfferHooks () [i].weight ) hooks = true;
    bool steered = hooks;                               // ReImagined: data conditions also compete employers
    for ( size_t i = 0; i < offers.size () && !steered; ++i ) steered = !offers [i].when->IsEmpty () || !offers [i].react->empty ();
    int ncand = steered ? RI_MISSION_EMPLOYER_CANDIDATES : 1;

    std::vector<Company *> cands;
    std::vector<double> candtotal;
    std::vector< std::vector<double> > weights;
    for ( int c = 0; c < ncand; ++c ) {
        Company *employer = WorldGenerator::GetRandomCompany ();
        if ( !employer ) continue;
        std::vector<double> w ( offers.size () );
        double total = 0.0;
        RiMissionWorldView view = RiMissionViewOf ( employer );     // ReImagined: budgets, lifestyle and news steer the offers
        for ( size_t i = 0; i < offers.size (); ++i ) {
            if ( !RiMissionWhenMatch ( *offers [i].when, view ) ) { w [i] = 0.0; continue; }
            RiMissionOffer ro = { offers [i].id.c_str (), offers [i].kind->key, offers [i].kind->TYPE, rating, employer, offers [i].flags };
            w [i] = offers [i].base * RiMissionReactFactor ( *offers [i].react, view ) * ( hooks ? RiMissionOfferWeight ( ro ) : 1.0 );
            if ( w [i] > 0.0 ) total += w [i];
        }
        cands.push_back ( employer );
        candtotal.push_back ( total );
        weights.push_back ( w );
    }

    int ci = RiWeightedPick ( candtotal, Random01 () );
    if ( ci < 0 ) return NULL;
    int oi = RiWeightedPick ( weights [ci], Random01 () );
    if ( oi < 0 ) return NULL;

    const Offer &o = offers [oi];
    Company *employer = cands [ci];
    RiMissionOffer ro = { o.id.c_str (), o.kind->key, o.kind->TYPE, rating, employer, o.flags };

    if ( o.chain ) {
        Mission *first = RiMissionStartChain ( *o.chain, employer, RiMissionOfferPayment ( ro, NULL ) );
        int hub = RI_HUB_LEGAL;                         // HUBS: a chain with a dirty stage is a black market job
        for ( size_t s = 0; s < o.chain->stages.size (); ++s )
            if ( RiMissionHubForKind ( o.chain->stages [s].c_str () ) == RI_HUB_BLACK ) hub = RI_HUB_BLACK;
        RiMissionSetHub ( first, hub );
        return first;
    }
    return GenerateFromEntry ( *o.entry, o.kind, employer, ro, true );
}

Mission *RiMissionGenerateEntry ( const char *entryid, Company *employer )
{
    RiMissionDataLoad ();
    if ( !entryid || !employer ) return NULL;
    const RiMissionEntryDef *e = g_tables.FindEntry ( entryid );
    if ( !e ) return NULL;
    const RiMissionKind *k = RiFindMissionKind ( e->kind.c_str () );
    if ( !k ) return NULL;
    int rating = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    if ( rating < 0 ) rating = 0;
    if ( rating >= RI_MISSION_RATINGS ) rating = RI_MISSION_RATINGS - 1;
    RiMissionOffer ro = { e->id.c_str (), k->key, k->TYPE, rating, employer, k->flags };
    return GenerateFromEntry ( *e, k, employer, ro, false );
}
