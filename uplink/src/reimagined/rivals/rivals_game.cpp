// ReImagined (Batch 3): persistent named rivals inside the real game.
#include "stdafx.h"

#include <map>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"

#include "reimagined/core/gamestart.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/rivals/rivalgoals_game.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/stats/lifestats.h"

struct PendingClaim { std::string fingerprint; long long due; int rival, payment; };
static std::map<std::string, PendingClaim> g_claims;
static bool g_dataLoaded = false;
static void LoadData ();
void RiRivalsEnsureData () { LoadData (); }

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL )
{
    char buffer [1536];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3 );
    return buffer;
}

static bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }
static CompanyUplink *Uplink () { return Ready () ? (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" ) : NULL; }
static std::string Key ( const Mission *m )
{
    char b [512];
    snprintf ( b, sizeof ( b ), "%s|%s|%s|%d|%d", m->employer, m->contact, m->description, m->TYPE, m->payment );
    return b;
}
static void Mail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( !Ready () || RiBeforeGameStart () ) return;       // balance playtest: no mail before the agent exists
    Message *m = new Message ();
    m->SetTo ( "PLAYER" ); m->SetFrom ( (char *) from ); m->SetSubject ( (char *) subject.c_str () ); m->SetBody ( (char *) body.c_str () ); m->Send ();
}

static void DataFile ( const RiJson &root, const std::string &source, int, void * )
{
    std::string error;
    if ( !RiRivals ().AddFromJson ( root, source, error ) && !error.empty () ) printf ( "DATA : %s\n", error.c_str () );
}
static void LoadData ()
{
    if ( g_dataLoaded ) return;
    g_dataLoaded = true;
    RiRivals ().ClearData ();
    RiForEachDataFile ( "data/rivals/", DataFile, NULL );
    RiRivals ().SeedMissing ();
    printf ( "DATA : %d persistent rivals\n", (int) RiRivals ().defs.size () );
}

static bool ProtectedMission ( const Mission *m )
{
    if ( !m || m->TYPE == MISSION_SPECIAL || m->TYPE == MISSION_PAYFINE ) return true;
    const RiMktCompany *c = RiMarketGet ().Find ( m->employer );
    return c && c->isProtected;
}
static int EligibleMissionCount ()
{
    CompanyUplink *cu = Uplink ();
    int count = 0;
    if ( cu ) for ( int i = 0; i < cu->missions.Size (); ++i ) if ( !ProtectedMission ( cu->missions.GetData ( i ) ) ) ++count;
    return count;
}
static bool TargetInSpecialty ( const RiRivalDef &d, const char *targetip )
{
    if ( !targetip || !*targetip || !Ready () ) return false;
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) targetip );
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( !comp ) return false;
    const RiMktCompany *c = RiMarketGet ().Find ( comp->companyname );
    if ( c && RiMarket::SectorName ( c->sector ) == d.sector ) return true;
    for ( size_t i = 0; i < d.turf.size (); ++i ) if ( d.turf [i] == comp->companyname ) return true;
    return false;
}

static void MissionEvent ( const RiMissionEventInfo &e, void * )
{
    LoadData ();
    RiRivalWorld &w = RiRivals ();
    if ( e.event == RI_MISSION_POSTED && e.mission && !ProtectedMission ( e.mission ) ) {
        w.RecordOffer ();
        int r = w.ChooseClaim ( e.TYPE, e.amount, e.mission->minuplinkrating, EligibleMissionCount (), (int) g_claims.size () );
        if ( r >= 0 ) {
            PendingClaim p;
            p.fingerprint = Key ( e.mission ); p.rival = r; p.payment = e.amount;
            p.due = RiDefenseNow () + w.ClaimWindowHours ( r, e.amount, Ready () ? game->GetWorld ()->GetPlayer ()->rating.uplinkrating : 0 ) * 60;
            g_claims [p.fingerprint] = p;
        }
    }
    if ( ( e.event == RI_MISSION_ACCEPTED || e.event == RI_MISSION_COMPLETED || e.event == RI_MISSION_FAILED ) && e.mission )
        g_claims.erase ( Key ( e.mission ) );
    if ( e.event == RI_MISSION_ACCEPTED ) {
        for ( size_t i = 0; i < w.defs.size (); ++i ) {
            int wanted = ( w.defs [i].specialty == "steal" && ( e.TYPE == 1 || e.TYPE == 3 ) ) ||
                         ( w.defs [i].specialty == "destroy" && ( e.TYPE == 2 || e.TYPE == 8 || e.TYPE == 9 ) ) ||
                         ( w.defs [i].specialty == "fraud" && ( e.TYPE == 4 || e.TYPE == 7 ) ) ||
                         ( w.defs [i].specialty == "trace" && ( e.TYPE == 5 || e.TYPE == 6 || e.TYPE == 10 ) );
            if ( wanted ) w.AddGrudge ( (int) i, 8 );
        }
    }
    if ( e.event == RI_MISSION_COMPLETED ) {
        for ( size_t i = 0; i < w.defs.size (); ++i ) if ( TargetInSpecialty ( w.defs [i], e.targetip ) ) w.AddGrudge ( (int) i, 12 );
    }
}
static RiMissionObserverRegistrar g_missionObserver ( "B3.rivals", MissionEvent, NULL );

static void ApplyRivalJob ( const RiRivalJob &job )
{
    if ( true ) return;      // ReImagined (rival goals): the canned market shocks are replaced by goal raids (rivalgoals_game.cpp)
    RiRivalWorld &w = RiRivals ();
    if ( job.rival < 0 || job.rival >= (int) w.defs.size () ) return;
    const RiRivalDef &d = w.defs [job.rival];
    RiRivalState &s = w.states [job.rival];
    if ( job.shockKind < 0 ) return;
    std::vector<int> candidates;
    RiMarket &market = RiMarketGet ();
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c->isProtected || !c->IsTrading () ) continue;
        bool turf = d.sector.empty () || d.sector == RiMarket::SectorName ( c->sector );
        for ( size_t k = 0; k < d.turf.size (); ++k ) if ( d.turf [k] == c->name ) turf = true;
        if ( turf ) candidates.push_back ( i );
    }
    if ( candidates.empty () ) { --s.shocks; return; }
    const RiMktCompany *victim = market.GetCompany ( candidates [w.RandInt ( (uint32_t) candidates.size () )] );
    market.ApplyShock ( victim->name.c_str (), job.shockKind, 0.15 + 0.25 * w.RandUnit (), false, false );
    if ( ( s.shocks % 3 ) == 0 ) {
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, victim->name.c_str (),
            F ( UT ( "rivals.news.crash_headline", "{1} linked to intrusion at {2}" ), d.handle.c_str (), victim->name.c_str () ),
            F ( UT ( "rivals.news.crash_body", "Investigators believe the freelancer known as {1} was behind the incident. {2} has refused to comment.\n\nThe {3} specialist's reputation in the underground continues to grow." ), d.handle.c_str (), victim->name.c_str (), d.specialty.c_str () ) );
    }
}

void RiRivalsDaily ()
{
    if ( !Ready () ) return;
    LoadData ();
    RiRivalWorld &w = RiRivals ();
    std::vector<RiRivalJob> jobs;
    w.AdvanceDay ( RiDiff ( "npc_agent_skill" ), RiDiff ( "c1_aggression" ), jobs );
    for ( size_t i = 0; i < jobs.size (); ++i ) ApplyRivalJob ( jobs [i] );
    RiRivalGoalsDaily ();                                   // ReImagined (rival goals)

    int attacker = w.ChooseCounterAttack ();
    if ( attacker >= 0 && w.RandInt ( 100 ) < (unsigned) ( 35 * RiDiff ( "c1_aggression" ) ) ) {
        RiRivalState &s = w.states [attacker];
        std::string key = RiHeatKey ( RI_HEAT_KIND_AGENT, w.defs [attacker].name.c_str () );
        RiHeatRaiseTo ( key.c_str (), s.grudge );
        if ( RiDefenseStartThreat ( key.c_str () ) ) {
            s.lastAttackDay = w.day;
            RiDaemonSay ( "rivals.counterattack", F ( UT ( "rivals.daemon.counterattack", "{1} has stopped bidding and started hunting." ), w.defs [attacker].handle.c_str () ).c_str () );
        }
    }

    for ( size_t i = 0; i < w.states.size () && i < w.defs.size (); ++i ) {
        RiRivalState &s = w.states [i];
        if ( s.exposed || w.day - s.lastContactDay < w.tuning.contactCooldownDays ) continue;
        bool hostile = s.grudge >= w.tuning.grudgeSnoopThreshold;
        bool friendly = s.allied;
        if ( !hostile && !friendly && w.RandInt ( 100 ) >= 3 ) continue;
        if ( !hostile && !friendly && game->GetWorld ()->GetPlayer ()->rating.uplinkrating < w.tuning.contactMinRating ) continue;     // nobody has seen any work yet
        if ( ( hostile || friendly ) && w.RandInt ( 100 ) >= 45 ) continue;
        const RiRivalDef &d = w.defs [i];
        const char *field = friendly ? "tip" : ( hostile ? "warning" : ( w.RandInt ( 2 ) ? "taunt" : "offer" ) );
        const std::string &english = friendly ? d.tip : ( hostile ? d.warning : ( field [0] == 't' ? d.taunt : d.offer ) );
        std::string body = english.empty () ? std::string () : std::string ( UT ( ( "rivals.data." + d.id + "." + field ).c_str (), english.c_str () ) );   // data text by rival id
        if ( body.empty () ) body = UT ( "rivals.mail.default", "I know your handle now. The board is not big enough for both of us." );
        Mail ( d.handle.c_str (), friendly ? UT ( "rivals.mail.tip_subject", "A target for my favourite partner" ) : UT ( "rivals.mail.seen_subject", "I have seen your work" ), body );
        s.lastContactDay = w.day;
    }
}

void RiRivalsTick ()
{
    if ( !Ready () ) return;
    LoadData ();
    long long nowDay = RiDefenseNow () / ( 24 * 60 );
    if ( RiRivals ().day == 0 ) RiRivals ().day = nowDay - 1;
    int guard = 0;
    while ( RiRivals ().day < nowDay && guard++ < 370 ) RiRivalsDaily ();

    CompanyUplink *cu = Uplink ();
    if ( !cu ) return;
    for ( int i = cu->missions.Size () - 1; i >= 0; --i ) {
        Mission *m = cu->missions.GetData ( i );
        if ( !m ) continue;
        std::string key = Key ( m );
        std::map<std::string, PendingClaim>::iterator it = g_claims.find ( key );
        if ( it == g_claims.end () ) continue;
        if ( RiDefenseNow () < it->second.due ) continue;
        if ( ProtectedMission ( m ) || EligibleMissionCount () <= RiRivals ().tuning.minContractsLeft ) { g_claims.erase ( it ); continue; }
        int r = it->second.rival;
        if ( r < 0 || r >= (int) RiRivals ().states.size () || !RiRivals ().states [r].Active () ) { g_claims.erase ( it ); continue; }
        std::string handle = RiRivals ().defs [r].handle;
        int payment = m->payment;
        cu->missions.RemoveData ( i );
        RiRivals ().RecordClaim ( r, payment );
        RiStatAdd ( "b3rivals.contracts_claimed" );
        // Balance playtest: a mail for every claim was about 12 a month, most of them for work the player could
        // not even accept. Only work within the player's rating is mailed, and at most once per claim_mail_hours.
        static long long lastMail = -1000000;
        Player *pl = game->GetWorld ()->GetPlayer ();
        bool eligible = pl && m->acceptrating >= 0 && m->acceptrating <= pl->rating.uplinkrating && m->minuplinkrating <= pl->rating.uplinkrating;
        long long nowMin = RiDefenseNow ();
        if ( nowMin < lastMail ) lastMail = -1000000;          // a load went back in time
        if ( eligible && nowMin - lastMail >= RiRivals ().tuning.claimMailHours * 60LL ) {
            lastMail = nowMin;
            Mail ( UT ( "rivals.bbs.sender", "Uplink Contract Exchange" ), UT ( "rivals.bbs.taken_subject", "Contract taken" ),
                   F ( UT ( "rivals.bbs.taken_body", "The contract '{1}' was taken by {2}. It is no longer available." ), m->description, handle.c_str () ) );
        }
        delete m;
        g_claims.erase ( it );
    }
}

double RiRivalsTraceRisk () { return RiRivals ().TraceRiskMultiplier (); }

int DefenseRivalIndex ( int index )
{
    if ( index < 0 || index >= (int) RiRivals ().defs.size () ) return -1;
    std::string key = RiHeatKey ( RI_HEAT_KIND_AGENT, RiRivals ().defs [index].name.c_str () );
    RiDefState &st = RiDefStateGet ();
    for ( size_t i = 0; i < st.rivals.size (); ++i ) if ( st.rivals [i].key == key ) return (int) i;
    return -1;
}
bool RiRivalsHasCaseNotes ( int index ) { int d = DefenseRivalIndex ( index ); return d >= 0 && RiDefenseHasCaseNotes ( d ); }
bool RiRivalsAllowDefenseReport ( const char *agentKey, std::string *why )
{
    int index = RiRivals ().Find ( agentKey );
    if ( index < 0 || RiRivals ().defs [index].exposable ) return true;
    if ( why ) *why = UT ( "rivals.expose.protected", "This rival covers their tracks too well. They remain a long-term presence." );
    return false;
}

void RiRivalsOnExposed ( const char *handle, const char *name, int notoriety )
{
    // Deliberately a small, engine-neutral integration point. An FCC database can
    // subscribe here without this feature including any trading implementation.
    (void) handle; (void) name; (void) notoriety;
}
bool RiRivalsExpose ( int index, std::string *why )
{
    std::string dummy; if ( !why ) why = &dummy;
    if ( index < 0 || index >= (int) RiRivals ().defs.size () ) return false;
    if ( !RiRivals ().defs [index].exposable ) { *why = UT ( "rivals.expose.protected", "This rival covers their tracks too well. They remain a long-term presence." ); return false; }
    int d = DefenseRivalIndex ( index );
    if ( d < 0 || !RiDefenseReportRival ( d, why ) ) return false;
    if ( !RiRivals ().Expose ( index ) ) return false;
    const RiRivalDef &r = RiRivals ().defs [index];
    RiHeatAdd ( "feds", 15, "rival exposed" );
    if ( Ready () ) game->GetWorld ()->GetPlayer ()->rating.neuromancerscore += 2000;
    RiStatAdd ( "b3rivals.exposed" );
    RiRivalsOnExposed ( r.handle.c_str (), r.name.c_str (), RiRivals ().states [index].notoriety );
    return true;
}
bool RiRivalsAlly ( int index, std::string *why )
{
    std::string dummy; if ( !why ) why = &dummy;
    if ( index < 0 || index >= (int) RiRivals ().defs.size () ) return false;
    if ( !RiRivalsHasCaseNotes ( index ) ) { *why = UT ( "rivals.ally.no_notes", "Counter-trace this rival, breach their home server and copy their case notes first." ); return false; }
    if ( !RiRivals ().Ally ( index ) ) { *why = UT ( "rivals.ally.unavailable", "An alliance is not possible." ); return false; }
    const RiRivalDef &r = RiRivals ().defs [index];
    RiHeatSet ( RiHeatKey ( RI_HEAT_KIND_AGENT, r.name.c_str () ).c_str (), 0 );
    RiStatAdd ( "b3rivals.allied" );
    RiDaemonSay ( "rivals.allied", F ( UT ( "rivals.daemon.allied", "{1} now shares targets instead of stealing ours." ), r.handle.c_str () ).c_str () );
    Mail ( r.handle.c_str (), UT ( "rivals.ally.subject", "We have an arrangement" ), r.offer );
    return true;
}
const char *RiRivalsStatus ( int index )
{
    if ( index < 0 || index >= (int) RiRivals ().states.size () ) return "";
    const RiRivalState &s = RiRivals ().states [index];
    if ( s.exposed ) return UT ( "rivals.status.exposed", "EXPOSED" );
    if ( s.allied ) return UT ( "rivals.status.allied", "ALLY" );
    if ( s.grudge >= 70 ) return UT ( "rivals.status.hostile", "HOSTILE" );
    if ( s.grudge >= 25 ) return UT ( "rivals.status.watching", "WATCHING" );
    return UT ( "rivals.status.active", "ACTIVE" );
}

static void Rivals_Save ( FILE *f ) { RiRivals ().Save ( f ); }
static bool Rivals_Load ( FILE *f, int version ) { LoadData (); return RiRivals ().Load ( f, version ); }
static void Rivals_Reset ()
{
    g_claims.clear ();
    g_dataLoaded = false;
    LoadData ();
    RiRivals ().Reset ();
    RiNotifyRequestEnsure ();
}
RI_REGISTER_SAVE_EXTENSION ( "B3.rivals", 1, Rivals_Save, Rivals_Load, Rivals_Reset );
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_RIVALS_TICK, "Persistent rival agents", RiRivalsTick, 60 );

void RiRivalsPacingDay () { RiRivalsDaily (); }
void RiRivalsPacingReport ( std::string &out )
{
    RiRivalWorld &w = RiRivals ();
    char b [512];
    snprintf ( b, sizeof ( b ), "rivals: %lld offers, %lld claims (%.1f%%, cap %.0f%%), trace risk x%.2f",
               w.offersSeen, w.claimsMade, w.offersSeen ? 100.0 * w.claimsMade / w.offersSeen : 0.0,
               100 * w.tuning.maxClaimShare, w.TraceRiskMultiplier () );
    out += b;
    for ( size_t i = 0; i < w.defs.size () && i < w.states.size (); ++i ) {
        const RiRivalState &s = w.states [i];
        snprintf ( b, sizeof ( b ), "\n  %s: income %lldc, score %lld, contracts %d, shocks %d, grudge %d%s%s",
                   w.defs [i].handle.c_str (), s.money, s.score, s.contracts, s.shocks, s.grudge,
                   s.exposed ? ", exposed" : "", s.allied ? ", allied" : "" );
        out += b;
    }
}
