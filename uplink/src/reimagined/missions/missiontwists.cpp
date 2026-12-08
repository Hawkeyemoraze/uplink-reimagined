// ReImagined (B6): mission twists runtime. See missiontwists.h and
// docs/reimagined/MISSIONS.md.
//
// Contracts are tracked by pointer, but a pointer is only trusted after it is
// found in the player's mission list or on the Uplink BBS and its description
// and employer still match, so missions deleted elsewhere (taken by an NPC,
// completed, removed by the story) are simply dropped.

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app/globals.h"
#include "app/serialise.h"

#include "game/game.h"

#include "world/world.h"
#include "world/vlocation.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/worldgenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/hubs.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/missions/missionreact.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

struct Tracked
{
    Mission    *m;
    std::string desc, employer;     // fingerprint
    std::string id;
    unsigned    flags;
    int         hours;              // time limit from acceptance, 0 = none
    int         chain;              // chain uid, 0 = none
    int         stage;
};

struct Chain
{
    int         uid;
    std::string chainid, employer, targetip;
    std::vector<std::string> kinds;
    int         stage;              // stage currently running (or to issue when pending)
    int         bonus;
    int         hoursperstage;
    int         scalepermille;      // payment scale for later stages
    int         paid;
    int         pending;            // 1: issue 'stage' at the next update
    int         retries;
};

static std::vector<Tracked> g_tracked;
static std::vector<Chain>   g_chains;
static int                  g_nextchain = 1;
static int                  g_enabled = -1;     // -1: decide from the profile's creation version
static std::vector<Mission *> g_seen;
static bool                 g_seeninit = false;

// ---- helpers ---------------------------------------------------------------------

bool RiMissionTwistsEnabled ()
{
    if ( g_enabled >= 0 ) return g_enabled == 1;
    // New-profiles-only rule: a profile created by a SAV63+ build without a
    // B6 block is a new game (blocks are written on every save from now on).
    return game && game->GetCreatedSavefileVer () && strcmp ( game->GetCreatedSavefileVer (), "SAV63" ) >= 0;
}

static Player *ThePlayer ()
{
    if ( !game || !game->GetWorld () ) return NULL;
    return game->GetWorld ()->GetPlayer ();
}

static LList <Mission *> *BBS ()
{
    if ( !game || !game->GetWorld () ) return NULL;
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
    return cu ? &cu->missions : NULL;
}

static int IndexIn ( LList <Mission *> *list, Mission *m )
{
    if ( !list ) return -1;
    for ( int i = 0; i < list->Size (); ++i ) if ( list->GetData ( i ) == m ) return i;
    return -1;
}

static Tracked *FindTracked ( Mission *m )
{
    for ( size_t i = 0; i < g_tracked.size (); ++i ) if ( g_tracked [i].m == m ) return &g_tracked [i];
    return NULL;
}

static Tracked &TrackedFor ( Mission *m )
{
    Tracked *t = FindTracked ( m );
    if ( t ) return *t;
    Tracked n;
    n.m = m; n.flags = 0; n.hours = 0; n.chain = 0; n.stage = 0;
    g_tracked.push_back ( n );
    return g_tracked.back ();
}

static void Fingerprint ( Tracked &t )
{
    t.desc = t.m->description;
    t.employer = t.m->employer;
}

static bool FingerprintOk ( const Tracked &t )
{
    return t.desc == t.m->description && t.employer == t.m->employer;
}

static Chain *FindChain ( int uid )
{
    for ( size_t i = 0; i < g_chains.size (); ++i ) if ( g_chains [i].uid == uid ) return &g_chains [i];
    return NULL;
}

static void RemoveChain ( int uid )
{
    for ( size_t i = 0; i < g_chains.size (); ++i ) if ( g_chains [i].uid == uid ) { g_chains.erase ( g_chains.begin () + i ); return; }
}

static void Forget ( Mission *m )
{
    for ( size_t i = 0; i < g_tracked.size (); ++i ) if ( g_tracked [i].m == m ) { g_tracked.erase ( g_tracked.begin () + i ); break; }
    g_seen.erase ( std::remove ( g_seen.begin (), g_seen.end (), m ), g_seen.end () );
}

static void Notify ( RiMissionEvent ev, Mission *m, const Tracked *t, const Chain *c, int amount )
{
    RiMissionEventInfo e;
    e.event    = ev;
    e.mission  = m;
    e.id       = t ? t->id.c_str () : ( c ? c->chainid.c_str () : "" );
    e.TYPE     = m ? m->TYPE : -1;
    e.flags    = t ? t->flags : ( c ? RI_OFFER_MULTISTAGE : 0 );
    e.employer = m ? m->employer : ( c ? c->employer.c_str () : "" );
    e.targetip = ( m && m->links.Size () > 0 ) ? m->links.GetData ( 0 ) : ( c ? c->targetip.c_str () : "" );
    e.stage    = c ? c->stage : 0;
    e.stages   = c ? (int) c->kinds.size () : 1;
    e.amount   = amount;
    RiMissionNotify ( e );
}

static void SendMail ( const char *from, const char *subject, const char *body )
{
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject );
    msg->SetBody ( (char *) body );
    msg->Send ();
}

// ---- text and payment ----------------------------------------------------------

void RiMissionSetDescription ( Mission *m, const char *text )
{
    if ( !m || !text ) return;
    std::string s = text;
    size_t max = SIZE_MISSION_DESCRIPTION - 1;
    if ( s.size () > max ) {
        size_t cut = max;
        while ( cut > 0 && ( (unsigned char) s [cut] & 0xC0 ) == 0x80 ) --cut;     // don't split a UTF-8 character
        s.resize ( cut );
    }
    m->SetDescription ( (char *) s.c_str () );
}

void RiMissionPrefixDescription ( Mission *m, const char *prefix )
{
    if ( !m || !prefix ) return;
    RiMissionSetDescription ( m, ( std::string ( prefix ) + m->description ).c_str () );
}

void RiMissionAddNote ( Mission *m, const char *bbsnote, const char *fullnote )
{
    if ( !m ) return;
    if ( bbsnote && bbsnote [0] ) {
        std::string d = m->GetDetails () ? m->GetDetails () : "";
        d += bbsnote;
        d += "\n\n";
        m->SetDetails ( (char *) d.c_str () );
    }
    if ( fullnote && fullnote [0] ) {
        std::string f = m->GetFullDetails () ? m->GetFullDetails () : "";
        std::string note = std::string ( fullnote ) + "\n\n";
        size_t end = f.rfind ( "END" );
        if ( end != std::string::npos && f.size () - end <= 4 ) f.insert ( end, note );     // before the closing "END"
        else f += "\n" + note;
        m->SetFullDetails ( (char *) f.c_str () );
    }
}

void RiMissionScalePayment ( Mission *m, double scale )
{
    if ( !m || scale == 1.0 || m->payment <= 0 ) return;
    int oldp = m->payment;
    int newp = RiMissionRoundPayment ( oldp * scale );
    if ( newp == oldp ) return;
    int newmax = m->maxpayment > 0 ? (int) ( (double) m->maxpayment * newp / oldp ) : -1;
    m->SetPayment ( newp, newmax );
    if ( m->GetDetails () ) {
        std::string d = RiMissionRewritePayment ( m->GetDetails (), oldp, newp );
        m->SetDetails ( (char *) d.c_str () );
    }
}

// ---- tracking ------------------------------------------------------------------

void RiMissionTrack ( Mission *m, const char *id, unsigned flags )
{
    if ( !m ) return;
    Tracked &t = TrackedFor ( m );
    t.id = id ? id : "";
    t.flags |= flags;
    Fingerprint ( t );
    Notify ( RI_MISSION_POSTED, m, &t, NULL, m->payment );
    // Observers may rewrite the description (the industry flavour text does): take the fingerprint again,
    // or a time limit or board reaction would lose track of the contract.
    Tracked *after = FindTracked ( m );
    if ( after ) Fingerprint ( *after );
}

void RiMissionMakeTimed ( Mission *m, const char *id, int hours, double paymentscale )
{
    if ( !m || hours < 1 ) return;
    RiMissionScalePayment ( m, paymentscale );
    RiMissionPrefixDescription ( m, UT ( "missions.b6.timed.prefix", "URGENT: " ) );
    char bbs [256], full [256];
    UtFormat ( bbs, sizeof ( bbs ), UT ( "missions.b6.timed.note", "TIME LIMIT: This job must be completed within {1} hours of acceptance." ), UtArg ( hours ) );
    UtFormat ( full, sizeof ( full ), UT ( "missions.b6.timed.fullnote",
               "TIME LIMIT: You have {1} hours from acceptance. If the deadline passes, the contract is cancelled." ), UtArg ( hours ) );
    RiMissionAddNote ( m, bbs, full );
    Tracked &t = TrackedFor ( m );
    if ( id ) t.id = id;
    t.hours = hours;
    t.flags |= RI_OFFER_TIMED;
    Fingerprint ( t );
}

// ---- chains --------------------------------------------------------------------

static int TargetMaskFor ( const std::string &target )
{
    if ( target == "internal" )  return COMPUTER_TYPE_INTERNALSERVICESMACHINE;
    if ( target == "mainframe" ) return COMPUTER_TYPE_CENTRALMAINFRAME;
    if ( target == "bank" )      return COMPUTER_TYPE_PUBLICBANKSERVER;
    return ~0;
}

static void DecorateStage ( Mission *m, const Chain &c, bool first )
{
    int n = (int) c.kinds.size ();
    char prefix [64];
    UtFormat ( prefix, sizeof ( prefix ), UT ( "missions.b6.chain.prefix", "Part {1} of {2}: " ), UtArg ( c.stage + 1 ), UtArg ( n ) );
    RiMissionPrefixDescription ( m, prefix );

    char bbs [512] = "", full [512];
    if ( first )
        UtFormat ( bbs, sizeof ( bbs ), UT ( "missions.b6.chain.note",
                   "MULTI-STAGE CONTRACT: This is the first of {1} jobs for {2} against the same target. "
                   "Each job pays as it is completed, and finishing all {1} pays a bonus of {3} credits." ),
                   UtArg ( n ), c.employer.c_str (), UtArg ( c.bonus ) );
    if ( c.stage + 1 < n )
        UtFormat ( full, sizeof ( full ), UT ( "missions.b6.chain.fullnote",
                   "MULTI-STAGE CONTRACT: Part {1} of {2}. When this part is done we will send you the next one." ),
                   UtArg ( c.stage + 1 ), UtArg ( n ) );
    else
        UtFormat ( full, sizeof ( full ), UT ( "missions.b6.chain.lastnote",
                   "MULTI-STAGE CONTRACT: This is the last part. Completing it pays the bonus of {1} credits." ),
                   UtArg ( c.bonus ) );
    if ( c.hoursperstage > 0 ) {
        char t [192];
        UtFormat ( t, sizeof ( t ), UT ( "missions.b6.chain.timenote", " Each part must be completed within {1} hours of being given to you." ),
                   UtArg ( c.hoursperstage ) );
        if ( first ) strncat ( bbs, t, sizeof ( bbs ) - strlen ( bbs ) - 1 );
        strncat ( full, t, sizeof ( full ) - strlen ( full ) - 1 );
    }
    RiMissionAddNote ( m, bbs, full );
}

Mission *RiMissionStartChain ( const RiMissionChainDef &def, Company *employer, double paymentscale )
{
    if ( !employer || def.stages.size () < 2 ) return NULL;
    int mask = TargetMaskFor ( def.target );
    for ( size_t s = 0; s < def.stages.size (); ++s ) {
        const RiMissionKind *k = RiFindMissionKind ( def.stages [s].c_str () );
        if ( !k ) return NULL;
        mask &= k->targetMask;
    }
    if ( !mask ) {
        printf ( "ReImagined missions: chain '%s' has no target type every stage accepts\n", def.id.c_str () );
        return NULL;
    }

    Computer *target = NULL;
    for ( int i = 0; i < 8 && !target; ++i ) {
        Computer *c = WorldGenerator::GetRandomComputer ( mask );
        if ( c && strcmp ( c->companyname, employer->name ) != 0 ) target = c;
    }
    if ( !target ) return NULL;

    const RiMissionKind *k0 = RiFindMissionKind ( def.stages [0].c_str () );
    RiJson empty; empty.type = RiJson::OBJECT;
    RiMissionGenContext ctx = { employer, target, &empty, 0, (int) def.stages.size () };
    Mission *m = k0->generate ( ctx );
    if ( !m ) return NULL;

    double scale = def.paymentScale * paymentscale;
    RiMissionScalePayment ( m, scale );

    Chain c;
    c.uid = g_nextchain++;
    c.chainid = def.id;
    c.employer = employer->name;
    c.targetip = target->ip;
    c.kinds = def.stages;
    c.stage = 0;
    c.bonus = def.bonus > 0.0 ? RiMissionRoundPayment ( def.bonus * m->payment * def.stages.size () ) : 0;
    c.hoursperstage = def.hoursPerStage;
    c.scalepermille = (int) ( scale * 1000.0 + 0.5 );
    c.paid = 0;
    c.pending = 0;
    c.retries = 0;
    DecorateStage ( m, c, true );
    g_chains.push_back ( c );

    Tracked &t = TrackedFor ( m );
    t.id = "chain:" + def.id;
    t.flags |= RI_OFFER_MULTISTAGE | k0->flags;
    t.chain = c.uid;
    t.stage = 0;
    if ( def.hoursPerStage > 0 ) { t.hours = def.hoursPerStage; t.flags |= RI_OFFER_TIMED; }
    Fingerprint ( t );
    Notify ( RI_MISSION_POSTED, m, &t, &c, m->payment );
    // ReImagined: observers may rewrite the description (the industry flavour text does) while the contract is announced.
    // Take the fingerprint again, as RiMissionTrack does, or the first update drops the tracking and silently kills the chain
    // (the second stage never arrives). Only worlds whose target has an industry theme were hit.
    Tracked *after = FindTracked ( m );
    if ( after ) Fingerprint ( *after );
    return m;
}

static void CancelChain ( Chain &c, const char *reason )
{
    char body [1024];
    UtFormat ( body, sizeof ( body ), UT ( "missions.b6.chain.cancelled",
               "{1}\n\nThe rest of this contract series has been cancelled. You keep everything you have been paid so far.\n\n"
               "THIS IS AN AUTOMATED RESPONSE.  PLEASE DO NOT REPLY." ), reason );
    SendMail ( c.employer.c_str (), UT ( "missions.b6.chain.cancelled_subject", "Contract series cancelled" ), body );
    Notify ( RI_MISSION_CHAIN_FAILED, NULL, NULL, &c, 0 );
    RemoveChain ( c.uid );
}

// Returns false when the chain was removed.
static bool IssueStage ( Chain &c )
{
    Player *player = ThePlayer ();
    Company *employer = game->GetWorld ()->GetCompany ( (char *) c.employer.c_str () );
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) c.targetip.c_str () );
    Computer *target = vl ? vl->GetComputer () : NULL;
    const RiMissionKind *k = ( c.stage < (int) c.kinds.size () ) ? RiFindMissionKind ( c.kinds [c.stage].c_str () ) : NULL;
    if ( !player || !employer || !target || !target->isrunning || !k ) {
        CancelChain ( c, UT ( "missions.b6.chain.gone", "Our target is no longer of interest to us." ) );
        return false;
    }

    RiJson empty; empty.type = RiJson::OBJECT;
    RiMissionGenContext ctx = { employer, target, &empty, c.stage, (int) c.kinds.size () };
    Mission *m = k->generate ( ctx );
    if ( !m ) {
        if ( ++c.retries >= 5 ) {
            CancelChain ( c, UT ( "missions.b6.chain.nojob", "We have not been able to put together the next job." ) );
            return false;
        }
        return true;                            // try again next update
    }

    // It was posted on the BBS; it goes straight to the player instead.
    LList <Mission *> *bbs = BBS ();
    int bi = IndexIn ( bbs, m );
    if ( bi >= 0 ) bbs->RemoveData ( bi );

    RiMissionScalePayment ( m, c.scalepermille / 1000.0 );
    DecorateStage ( m, c, false );

    Tracked &t = TrackedFor ( m );
    t.id = "chain:" + c.chainid;
    t.flags |= RI_OFFER_MULTISTAGE | k->flags;
    t.chain = c.uid;
    t.stage = c.stage;
    if ( c.hoursperstage > 0 ) { t.hours = c.hoursperstage; t.flags |= RI_OFFER_TIMED; }
    Fingerprint ( t );

    g_seen.push_back ( m );                     // no ACCEPTED event, STAGE_ISSUED instead
    player->GiveMission ( m );

    char subject [128], body [4096];
    UtFormat ( subject, sizeof ( subject ), UT ( "missions.b6.chain.next_subject", "Part {1} of {2}: your next job" ),
               UtArg ( c.stage + 1 ), UtArg ( (int) c.kinds.size () ) );
    UtFormat ( body, sizeof ( body ), UT ( "missions.b6.chain.next_body",
               "Good work on the last job. Here is the next part of the contract. "
               "It has been added to your list of missions as \"{1}\".\n\n{2}" ),
               m->description, m->GetFullDetails () ? m->GetFullDetails () : "" );
    SendMail ( c.employer.c_str (), subject, body );

    c.pending = 0;
    c.retries = 0;
    Notify ( RI_MISSION_STAGE_ISSUED, m, &t, &c, m->payment );
    return true;
}

// ---- game events ---------------------------------------------------------------

void RiMissionsOnCompleted ( Mission *m, Person * /*contact*/ )
{
    // MissionCompleted is only reached for the player's missions; 'person' is
    // the contact who received the completion mail.
    Player *player = ThePlayer ();
    if ( !m || !player ) return;

    Tracked *tp = FindTracked ( m );
    Tracked t;
    if ( tp ) t = *tp;
    Chain *c = tp && tp->chain ? FindChain ( tp->chain ) : NULL;
    Notify ( RI_MISSION_COMPLETED, m, tp, c, m->payment );

    if ( tp ) {
        if ( t.flags & RI_OFFER_TIMED )         RiStatAdd ( "b6.timed_completed" );
        if ( t.flags & RI_OFFER_INVESTIGATION ) RiStatAdd ( "b6.investigations_completed" );
    }

    if ( c && c->stage == t.stage ) {
        c->paid += m->payment;
        if ( c->stage + 1 < (int) c->kinds.size () ) {
            c->stage++;
            c->pending = 1;                     // issued at the next update, outside the mail loop
        }
        else {
            if ( c->bonus > 0 ) player->ChangeBalance ( c->bonus, (char *) "Anonymous benefactor" );
            char body [1024];
            UtFormat ( body, sizeof ( body ), UT ( "missions.b6.chain.done_body",
                       "All {1} parts of the contract are done. As agreed, a bonus of {2} credits has been transferred to your account.\n\n"
                       "Thankyou for working for {3}.\n\nTHIS IS AN AUTOMATED RESPONSE.  PLEASE DO NOT REPLY." ),
                       UtArg ( (int) c->kinds.size () ), UtArg ( c->bonus ), c->employer.c_str () );
            SendMail ( c->employer.c_str (), UT ( "missions.b6.chain.done_subject", "Contract series completed" ), body );
            RiStatAdd ( "b6.chains_completed" );
            Notify ( RI_MISSION_CHAIN_COMPLETED, NULL, NULL, c, c->bonus );
            RemoveChain ( c->uid );
        }
    }

    Forget ( m );
}

void RiMissionsOnFailed ( Mission *m, Person *person )
{
    Player *player = ThePlayer ();
    if ( !m || !player || ( person && person != (Person *) player ) ) return;
    Tracked *tp = FindTracked ( m );
    Chain *c = tp && tp->chain ? FindChain ( tp->chain ) : NULL;
    Notify ( RI_MISSION_FAILED, m, tp, c, m->payment );
}

static void Expire ( size_t ti, int playerindex )
{
    Player *player = ThePlayer ();
    Tracked t = g_tracked [ti];
    Mission *m = t.m;
    Chain *c = t.chain ? FindChain ( t.chain ) : NULL;

    char reason [512];
    if ( c )
        UtFormat ( reason, sizeof ( reason ), UT ( "missions.b6.timeout_chain",
                   "The time limit has run out. This was part {1} of {2}; we will not be offering you the rest of this work." ),
                   UtArg ( t.stage + 1 ), UtArg ( (int) c->kinds.size () ) );
    else
        UtFormat ( reason, sizeof ( reason ), UT ( "missions.b6.timeout", "The time limit for this contract has run out." ) );

    MissionGenerator::MissionFailed ( m, player, reason );      // mail, score, FAILED event
    RiStatAdd ( "b6.timed_failed" );

    if ( c ) {
        Notify ( RI_MISSION_CHAIN_FAILED, NULL, NULL, c, 0 );
        RemoveChain ( c->uid );
    }

    player->missions.RemoveData ( playerindex );
    Forget ( m );
    delete m;
}

void RiMissionsUpdate ()
{
    Player *player = ThePlayer ();
    if ( !player ) return;
    LList <Mission *> *pl = &player->missions;
    LList <Mission *> *bbs = BBS ();

    // ACCEPTED: missions that appeared in the player's list since the last update.
    std::vector<Mission *> now;
    for ( int i = 0; i < pl->Size (); ++i ) now.push_back ( pl->GetData ( i ) );
    if ( g_seeninit ) {
        for ( size_t i = 0; i < now.size (); ++i ) {
            if ( std::find ( g_seen.begin (), g_seen.end (), now [i] ) != g_seen.end () ) continue;
            Tracked *tp = FindTracked ( now [i] );
            if ( tp && !FingerprintOk ( *tp ) ) tp = NULL;
            Chain *c = tp && tp->chain ? FindChain ( tp->chain ) : NULL;
            Notify ( RI_MISSION_ACCEPTED, now [i], tp, c, now [i]->payment );
        }
    }
    g_seen = now;
    g_seeninit = true;

    // Tracked contracts: drop stale ones, start and check clocks.
    for ( size_t i = 0; i < g_tracked.size (); ) {
        Tracked &t = g_tracked [i];
        int pi = IndexIn ( pl, t.m );
        int bi = pi < 0 ? IndexIn ( bbs, t.m ) : -1;
        if ( ( pi < 0 && bi < 0 ) || !FingerprintOk ( t ) ) {
            Chain *c = t.chain ? FindChain ( t.chain ) : NULL;
            if ( c && !c->pending && c->stage == t.stage ) { Notify ( RI_MISSION_CHAIN_FAILED, NULL, NULL, c, 0 ); RemoveChain ( c->uid ); }
            g_tracked.erase ( g_tracked.begin () + i );
            continue;
        }
        if ( pi >= 0 ) {
            Mission *m = t.m;
            if ( t.hours > 0 && !m->GetDueDate () ) {
                Date due;
                due.SetDate ( &game->GetWorld ()->date );
                due.AdvanceHour ( t.hours );
                m->SetDueDate ( &due );
            }
            if ( m->GetDueDate () && game->GetWorld ()->date.After ( m->GetDueDate () ) ) {
                Expire ( i, pi );
                continue;                       // Expire erased entry i
            }
        }
        ++i;
    }

    RiMissionsReactBoard ( false );                     // contracts on the board follow their employer's finances

    // Chains waiting for their next stage.
    for ( size_t i = 0; i < g_chains.size (); ) {
        if ( g_chains [i].pending ) {
            int uid = g_chains [i].uid;
            IssueStage ( g_chains [i] );
            if ( i < g_chains.size () && g_chains [i].uid == uid ) ++i;
        }
        else ++i;
    }
}

// ---- the board reacts to the employer's state ------------------------------------
//
// Contracts waiting on the BBS follow their employer's finances, once each (a revised
// contract is left alone afterwards). Contracts the player accepted keep their terms.
//   cash crunch            fee cut by 15%, "REVISED:"
//   no cash left           the contract is withdrawn, with a line in the board log
//   breach, takeover fight fee up 20% and a 24 hour limit, "RAISED:"
//   boom (flush, sector)   fee up 10%, "RAISED:"

static std::vector<std::string> g_boardLog;         // newest last, not saved
static long g_reactKey = -1;

const std::vector<std::string> &RiMissionBoardLog () { return g_boardLog; }

bool RiMissionIsTracked ( Mission *m )
{
    Tracked *t = FindTracked ( m );
    return t && FingerprintOk ( *t );
}

bool RiMissionIsRevised ( const Mission *m )
{
    if ( !m || !m->description ) return false;
    return strstr ( m->description, "REVISED: " ) != NULL || strstr ( m->description, "RAISED: " ) != NULL;
}

static void BoardLog ( const char *employer, const std::string &id, const char *what, int oldpay, int newpay, const char *why )
{
    char b [256];
    snprintf ( b, sizeof ( b ), "%s|%s|%s|%d->%d|%s", employer, id.c_str (), what, oldpay, newpay, why );
    g_boardLog.push_back ( b );
    if ( g_boardLog.size () > 40 ) g_boardLog.erase ( g_boardLog.begin () );
}

int RiMissionsReactBoard ( bool force )
{
    World *w = game ? game->GetWorld () : NULL;
    LList <Mission *> *bbs = BBS ();
    if ( !w || !bbs || !RiMissionTwistsEnabled () ) return 0;
    Date &d = w->date;
    long key = ( ( d.GetYear () * 13L + d.GetMonth () ) * 32L + d.GetDay () ) * 24L + d.GetHour ();
    if ( !force && key == g_reactKey ) return 0;
    g_reactKey = key;

    int changed = 0;
    for ( size_t i = 0; i < g_tracked.size (); ) {
        Tracked &t = g_tracked [i];
        int bi = IndexIn ( bbs, t.m );
        if ( bi < 0 || !FingerprintOk ( t ) || t.chain || RiMissionIsRevised ( t.m ) ) { ++i; continue; }
        Mission *m = t.m;
        RiMissionWorldView v = RiMissionViewOfName ( m->employer );
        int oldpay = m->payment;
        int hub = RiMissionHub ( m );                   // the hub is keyed by the description: keep it through the rewrite
        RiMissionSetHub ( m, RI_HUB_LEGAL );

        if ( v.stress == RI_WSTRESS_CRUNCH && v.runway < 0.75 ) {
            BoardLog ( m->employer, t.id, "withdrawn", oldpay, 0, "no cash left" );
            bbs->RemoveData ( bi );
            delete m;                                   // hub entry was dropped above
            g_tracked.erase ( g_tracked.begin () + i );
            ++changed;
            continue;
        }
        if ( v.stress == RI_WSTRESS_CRUNCH ) {
            RiMissionScalePayment ( m, 0.85 );
            RiMissionPrefixDescription ( m, UT ( "missions.react.cut.prefix", "REVISED: " ) );
            RiMissionAddNote ( m, UT ( "missions.react.cut.note", "NOTICE: the client is short of cash and has cut the fee for this job." ),
                               UT ( "missions.react.cut.note", "NOTICE: the client is short of cash and has cut the fee for this job." ) );
            BoardLog ( m->employer, t.id, "fee cut", oldpay, m->payment, "cash crunch" );
        }
        else if ( v.state & ( RI_WSTATE_BREACH | RI_WSTATE_TAKEOVER ) ) {
            RiMissionScalePayment ( m, 1.2 );
            RiMissionPrefixDescription ( m, UT ( "missions.react.raise.prefix", "RAISED: " ) );
            RiMissionAddNote ( m, UT ( "missions.react.raise.note", "NOTICE: the client is in trouble and has raised the fee. It wants this done quickly." ),
                               UT ( "missions.react.raise.note", "NOTICE: the client is in trouble and has raised the fee. It wants this done quickly." ) );
            if ( !( t.flags & RI_OFFER_TIMED ) ) RiMissionMakeTimed ( m, t.id.c_str (), 24, 1.0 );
            BoardLog ( m->employer, t.id, "fee raised, urgent", oldpay, m->payment, ( v.state & RI_WSTATE_BREACH ) ? "breach" : "takeover" );
        }
        else if ( v.stress == RI_WSTRESS_FLUSH && v.mood == RI_WMOOD_BOOM ) {
            RiMissionScalePayment ( m, 1.1 );
            RiMissionPrefixDescription ( m, UT ( "missions.react.raise.prefix", "RAISED: " ) );
            RiMissionAddNote ( m, UT ( "missions.react.boom.note", "NOTICE: business is booming and the client has raised the fee." ),
                               UT ( "missions.react.boom.note", "NOTICE: business is booming and the client has raised the fee." ) );
            BoardLog ( m->employer, t.id, "fee raised", oldpay, m->payment, "boom" );
        }
        else { RiMissionSetHub ( m, hub ); ++i; continue; }
        RiMissionSetHub ( m, hub );
        Fingerprint ( t );
        ++changed;
        ++i;
    }
    return changed;
}

int RiMissionTrackedCount () { return (int) g_tracked.size (); }
int RiMissionChainCount ()   { return (int) g_chains.size (); }

// ---- save extension ------------------------------------------------------------

static void WInt ( FILE *f, int v ) { fwrite ( &v, sizeof ( v ), 1, f ); }
static void WStr ( FILE *f, const std::string &s ) { WInt ( f, (int) s.size () ); if ( !s.empty () ) fwrite ( s.data (), 1, s.size (), f ); }
static bool RInt ( FILE *f, int &v ) { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static bool RStr ( FILE *f, std::string &s )
{
    int n;
    if ( !RInt ( f, n ) || n < 0 || n > 65536 ) return false;
    s.resize ( n );
    return n == 0 || fread ( &s [0], 1, n, f ) == (size_t) n;
}

static void Twists_Save ( FILE *f )
{
    WInt ( f, RiMissionTwistsEnabled () ? 1 : 0 );
    WInt ( f, g_nextchain );

    WInt ( f, (int) g_chains.size () );
    for ( size_t i = 0; i < g_chains.size (); ++i ) {
        const Chain &c = g_chains [i];
        WInt ( f, c.uid ); WStr ( f, c.chainid ); WStr ( f, c.employer ); WStr ( f, c.targetip );
        WInt ( f, (int) c.kinds.size () );
        for ( size_t k = 0; k < c.kinds.size (); ++k ) WStr ( f, c.kinds [k] );
        WInt ( f, c.stage ); WInt ( f, c.bonus ); WInt ( f, c.hoursperstage ); WInt ( f, c.scalepermille );
        WInt ( f, c.paid ); WInt ( f, c.pending ); WInt ( f, c.retries );
    }

    // Tracked contracts by place: 0 = player's missions, 1 = BBS.
    Player *player = ThePlayer ();
    std::vector<const Tracked *> keep;
    std::vector<int> where, index;
    for ( size_t i = 0; i < g_tracked.size (); ++i ) {
        int pi = player ? IndexIn ( &player->missions, g_tracked [i].m ) : -1;
        int bi = pi < 0 ? IndexIn ( BBS (), g_tracked [i].m ) : -1;
        if ( pi < 0 && bi < 0 ) continue;
        if ( !FingerprintOk ( g_tracked [i] ) ) continue;
        keep.push_back ( &g_tracked [i] );
        where.push_back ( pi >= 0 ? 0 : 1 );
        index.push_back ( pi >= 0 ? pi : bi );
    }
    WInt ( f, (int) keep.size () );
    for ( size_t i = 0; i < keep.size (); ++i ) {
        const Tracked &t = *keep [i];
        WInt ( f, where [i] ); WInt ( f, index [i] );
        WStr ( f, t.desc ); WStr ( f, t.employer ); WStr ( f, t.id );
        WInt ( f, (int) t.flags ); WInt ( f, t.hours ); WInt ( f, t.chain ); WInt ( f, t.stage );
    }
}

static Mission *Resolve ( LList <Mission *> *list, int index, const std::string &desc, const std::string &employer )
{
    if ( !list ) return NULL;
    if ( index >= 0 && index < list->Size () ) {
        Mission *m = list->GetData ( index );
        if ( m && desc == m->description && employer == m->employer ) return m;
    }
    for ( int i = 0; i < list->Size (); ++i ) {
        Mission *m = list->GetData ( i );
        if ( m && desc == m->description && employer == m->employer ) return m;
    }
    return NULL;
}

static bool Twists_Load ( FILE *f, int /*version*/ )
{
    int enabled, next, nchains;
    if ( !RInt ( f, enabled ) || !RInt ( f, next ) || !RInt ( f, nchains ) || nchains < 0 || nchains > 10000 ) return false;
    g_enabled = enabled ? 1 : 0;
    g_nextchain = next > 0 ? next : 1;

    for ( int i = 0; i < nchains; ++i ) {
        Chain c;
        int nk;
        if ( !RInt ( f, c.uid ) || !RStr ( f, c.chainid ) || !RStr ( f, c.employer ) || !RStr ( f, c.targetip ) ) return false;
        if ( !RInt ( f, nk ) || nk < 0 || nk > RI_MISSION_CHAIN_MAX ) return false;
        c.kinds.resize ( nk );
        for ( int k = 0; k < nk; ++k ) if ( !RStr ( f, c.kinds [k] ) ) return false;
        if ( !RInt ( f, c.stage ) || !RInt ( f, c.bonus ) || !RInt ( f, c.hoursperstage ) || !RInt ( f, c.scalepermille ) ||
             !RInt ( f, c.paid ) || !RInt ( f, c.pending ) || !RInt ( f, c.retries ) ) return false;
        g_chains.push_back ( c );
    }

    int ntracked;
    if ( !RInt ( f, ntracked ) || ntracked < 0 || ntracked > 10000 ) return false;
    Player *player = ThePlayer ();
    for ( int i = 0; i < ntracked; ++i ) {
        int where, index, flags;
        Tracked t;
        if ( !RInt ( f, where ) || !RInt ( f, index ) || !RStr ( f, t.desc ) || !RStr ( f, t.employer ) || !RStr ( f, t.id ) ||
             !RInt ( f, flags ) || !RInt ( f, t.hours ) || !RInt ( f, t.chain ) || !RInt ( f, t.stage ) ) return false;
        t.flags = (unsigned) flags;
        t.m = Resolve ( where == 0 ? ( player ? &player->missions : NULL ) : BBS (), index, t.desc, t.employer );
        if ( t.m && !FindTracked ( t.m ) ) g_tracked.push_back ( t );
    }
    return true;
}

static void Twists_Reset ()
{
    g_tracked.clear ();
    g_chains.clear ();
    g_nextchain = 1;
    g_enabled = -1;
    g_seen.clear ();
    g_seeninit = false;
}

RI_REGISTER_SAVE_EXTENSION ( "B6.missions", 1, Twists_Save, Twists_Load, Twists_Reset );
