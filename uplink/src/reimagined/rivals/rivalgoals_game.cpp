// ReImagined (rival goals): persistent goals for the named rivals inside the real game.
#include "stdafx.h"

#include <stdarg.h>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/logbank.h"

#include "reimagined/bot/bot.h"
#include "reimagined/core/gamestart.h"
#include "reimagined/core/saveext.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/rivals/rivalgoals.h"
#include "reimagined/rivals/rivalgoals_game.h"
#include "reimagined/rivals/rivalintel.h"
#include "reimagined/rivals/rivals_interface.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/worldecon/worldecon.h"
#include "reimagined/worldecon/worldecon_game.h"

#include "mmgr.h"

#define FRAME_LOG_TEXT "Remote administrator session"       // marker of a forged log; only the exact text counts

static bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }
static long long Today () { return RiDefenseNow () / ( 24 * 60 ); }
static std::string F ( const char *fmt, ... )
{
    char b [1536];
    va_list ap; va_start ( ap, fmt ); vsnprintf ( b, sizeof ( b ), fmt, ap ); va_end ( ap );
    return b;
}
static std::string T ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL )
{
    char b [1536];
    UtFormat ( b, sizeof ( b ), tmpl, a1, a2, a3 );
    return b;
}
static void Mail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( !Ready () || RiBeforeGameStart () ) return;
    Message *m = new Message ();
    m->SetTo ( "PLAYER" ); m->SetFrom ( (char *) from ); m->SetSubject ( (char *) subject.c_str () ); m->SetBody ( (char *) body.c_str () ); m->Send ();
}

static Computer *CompanyServer ( const std::string &company )
{
    std::string name = company + " Internal Services Machine";
    return game->GetWorld ()->GetComputer ( (char *) name.c_str () );
}
static std::string TargetCompany ( const char *ip )
{
    if ( !ip || !*ip ) return "";
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    Computer *c = vl ? vl->GetComputer () : NULL;
    return c ? std::string ( c->companyname ) : std::string ();
}

// ---- logs -------------------------------------------------------------------------------------

// A rival who is a citizen (the cover-up tick makes them one) leaves a real suspicious log under their own name: the
// original game then notices it, writes the news, moves the share price and may post a "trace the hacker" contract.
// Returns true when that happened. Otherwise the log is a plain note and the caller shocks the market itself.
static bool PlantRaidLog ( const std::string &company, const RiRivalDef &d )
{
    Computer *c = CompanyServer ( company );
    if ( !c ) return false;
    bool citizen = game->GetWorld ()->GetPerson ( (char *) d.name.c_str () ) != NULL;
    AccessLog *log = new AccessLog ();
    log->SetProperties ( &game->GetWorld ()->date, c->ip, (char *) ( citizen ? d.name.c_str () : d.handle.c_str () ),
                         citizen ? LOG_SUSPICIOUS : LOG_NOTSUSPICIOUS, LOG_TYPE_TEXT );
    log->SetData1 ( (char *) T ( UT ( "rivals.log.raid", "Unauthorised file transfer" ) ).c_str () );
    c->logbank.AddLog ( log );
    return citizen;
}
static void PlantFrameLog ( const std::string &company )
{
    Computer *c = CompanyServer ( company );
    if ( !c ) return;
    AccessLog *log = new AccessLog ();
    log->SetProperties ( &game->GetWorld ()->date, (char *) IP_LOCALHOST, (char *) "PLAYER", LOG_NOTSUSPICIOUS, LOG_TYPE_TEXT );    // never "suspicious": the original game would arrest the player over it
    log->SetData1 ( (char *) FRAME_LOG_TEXT );
    c->logbank.AddLog ( log );
}
static int FindFrameLog ( Computer *c )
{
    for ( int i = 0; c && i < c->logbank.logs.Size (); ++i ) {
        if ( !c->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *l = c->logbank.logs.GetData ( i );
        if ( l && l->TYPE == LOG_TYPE_TEXT && l->data1 && strcmp ( l->data1, FRAME_LOG_TEXT ) == 0 && strcmp ( l->fromname, "PLAYER" ) == 0 ) return i;
    }
    return -1;
}
bool RiRivalGoalsFrameLogPresent ( int trace )
{
    RiGoalBook &b = RiGoals ();
    if ( !Ready () || trace < 0 || trace >= (int) b.traces.size () ) return false;
    return FindFrameLog ( CompanyServer ( b.traces [trace].company ) ) >= 0;
}

// ---- following a trace --------------------------------------------------------------------------

static std::string Follow ( int trace )
{
    RiGoalBook &b = RiGoals ();
    RiRivalWorld &w = RiRivals ();
    if ( trace < 0 || trace >= (int) b.traces.size () ) return "";
    RiTraceLead &t = b.traces [trace];
    const RiRivalDef &d = w.defs [t.rival];
    std::string ip = RiDefenseRivalGateway ( d.name.c_str (), d.handle.c_str () );     // creates the gateway and adds it to the player's links
    if ( !ip.empty () ) t.followed = true;
    return ip;
}

std::string RiRivalGoalsFollow ( int trace, std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    RiGoalBook &b = RiGoals ();
    if ( !Ready () || trace < 0 || trace >= (int) b.traces.size () ) { *why = UT ( "rivals.trail.none", "That trail is no longer on record." ); return ""; }
    const RiTraceLead &t = b.traces [trace];
    if ( t.followed ) { *why = UT ( "rivals.trail.already", "You already followed that trail: the gateway is in your links." ); return ""; }
    if ( !RiTrailFollowable ( t, RiRivals () ) ) { *why = UT ( "rivals.trail.cold", "The trail is too cold to follow." ); return ""; }
    std::string ip = Follow ( trace );
    if ( ip.empty () ) *why = UT ( "rivals.trail.dead", "The trail leads nowhere now." );
    else RiStatAdd ( "b3rivals.trails_followed" );
    return ip;
}

std::string RiRivalGoalsFrameServer ( int trace, bool *linked )
{
    if ( linked ) *linked = false;
    RiGoalBook &b = RiGoals ();
    if ( !Ready () || trace < 0 || trace >= (int) b.traces.size () || !b.traces [trace].framed ) return "";
    Computer *c = CompanyServer ( b.traces [trace].company );
    if ( !c ) return "";
    if ( linked ) *linked = game->GetWorld ()->GetPlayer ()->HasLink ( c->ip );
    return c->ip;
}

std::string RiRivalGoalsLocateFrame ( int trace, std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    bool linked = false;
    std::string ip = RiRivalGoalsFrameServer ( trace, &linked );
    if ( ip.empty () ) { *why = UT ( "rivals.frame.noserver", "That server is gone." ); return ""; }
    if ( !linked ) game->GetWorld ()->GetPlayer ()->GiveLink ( (char *) ip.c_str () );
    return ip;
}

// ---- one day ---------------------------------------------------------------------------------------

static void SyncHunts ( long long day )
{
    RiGoalBook &b = RiGoals ();
    std::vector<RiHeatEntry> top;
    RiHeatTop ( 40, top );
    for ( size_t i = 0; i < top.size (); ++i )
        if ( RiHeatKind ( top [i].key.c_str () ) == RI_HEAT_KIND_CORP && top [i].heat >= 5 ) {
            std::string name = RiHeatName ( top [i].key.c_str () );
            if ( !b.Hunted ( name, day ) ) b.NoteHit ( name, day );
        }
}

static void BuildCandidates ( std::vector<RiGoalCandidate> &out )
{
    RiMarket &m = RiMarketGet ();
    RiRivalWorld &w = RiRivals ();
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        const RiMktCompany *c = m.GetCompany ( i );
        if ( c->isProtected || !c->IsTrading () || !CompanyServer ( c->name ) ) continue;
        RiGoalCandidate g;
        g.name = c->name; g.size = c->size; g.stress = RiWorldEconGet ().Stress ( *c );
        for ( size_t k = 0; k < w.defs.size () && k < 32; ++k ) {
            const RiRivalDef &d = w.defs [k];
            bool turf = d.sector.empty () || d.sector == RiMarket::SectorName ( c->sector );
            for ( size_t j = 0; j < d.turf.size (); ++j ) if ( d.turf [j] == c->name ) turf = true;
            if ( turf ) g.turfMask |= 1u << k;
        }
        out.push_back ( g );
    }
}

static int ShockFor ( const RiRivalDef &d )
{
    return d.specialty == "destroy" ? RI_SHOCK_DATA_DELETED : ( d.specialty == "steal" ? RI_SHOCK_DATA_STOLEN : ( d.specialty == "fraud" ? RI_SHOCK_BANK_FRAUD : RI_SHOCK_BREACH ) );
}

static void FinishRaid ( int rival, const std::string &company, int kind, int payout )
{
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &b = RiGoals ();
    const RiRivalDef &d = w.defs [rival];
    float npcSkill = RiDiff ( "npc_agent_skill" );
    int paid = payout > 0 ? RiWorldEconAuthorise ( company.c_str (), payout, RI_ECO_PAY_OTHER ) : 0;    // the victim pays through its treasury, not the player
    int idx = b.Complete ( w, rival, paid, npcSkill );
    if ( kind == RI_GOAL_EARN || idx < 0 ) return;
    RiTraceLead &t = b.traces [idx];
    RiStatAdd ( "b3rivals.raids" );

    if ( !PlantRaidLog ( company, d ) )
        RiMarketGet ().ApplyShock ( company.c_str (), ShockFor ( d ), 0.08 + 0.12 * w.RandUnit (), false, false );
    if ( t.strength >= 60 )
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company.c_str (),
            T ( UT ( "rivals.news.raid_headline", "{1} linked to intrusion at {2}" ), d.handle.c_str (), company.c_str () ),
            T ( UT ( "rivals.news.raid_body", "Investigators found a careless trail that points to the freelancer known as {1}. {2} has refused to comment." ), d.handle.c_str (), company.c_str () ) );
    else if ( w.RandInt ( 3 ) == 0 )
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company.c_str (),
            T ( UT ( "rivals.news.raid_anon_headline", "Unknown intruder at {1}" ), company.c_str () ),
            T ( UT ( "rivals.news.raid_anon_body", "{1} says an outsider copied data from its systems. The trail has gone cold." ), company.c_str () ) );

    if ( t.framed ) {
        PlantFrameLog ( company );
        RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, company.c_str () ).c_str (), t.heat, "framed by a rival" );
        if ( RiHeatTier ( "feds" ) >= 2 ) { t.fedsHeat = 3; RiHeatAdd ( "feds", 3, "framed by a rival" ); }
        RiStatAdd ( "b3rivals.frames" );
        Mail ( UT ( "rivals.informant", "An informant" ), UT ( "rivals.frame.subject", "Your name is in their logs" ),
               T ( UT ( "rivals.frame.body", "Somebody has been inside {1}'s Internal Services Machine and left an administrator session in the logs that points at your gateway. It was not you.\n\nDelete it with a Log Deleter before it hardens into a case: the company's heat on you and the feds' interest drop when the entry is gone." ), company.c_str () ) );
    }

    Player *pl = game->GetWorld ()->GetPlayer ();
    bool known = pl && pl->rating.uplinkrating >= w.tuning.contactMinRating;
    if ( t.strength >= 40 && known && w.RandInt ( 100 ) < 70 ) {
        std::string ip = Follow ( idx );
        if ( !ip.empty () )
            Mail ( UT ( "rivals.informant", "An informant" ), UT ( "rivals.lead.subject", "Trail from a break-in" ),
                   T ( UT ( "rivals.lead.body", "The session logged at {1} was bounced through one gateway too few. It leads to {2}'s box at {3}. It is in your links now.\n\nTrace speed there is short. Go in, take what proves it, and get out." ), company.c_str (), d.name.c_str (), ip.c_str () ) );
    }
}

static void CheckScrubs ( )
{
    RiGoalBook &b = RiGoals ();
    for ( size_t i = 0; i < b.traces.size (); ++i ) {
        RiTraceLead &t = b.traces [i];
        if ( !t.framed || t.scrubbed ) continue;
        if ( FindFrameLog ( CompanyServer ( t.company ) ) >= 0 ) continue;
        t.scrubbed = true;
        ++b.framesScrubbed;
        RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, t.company.c_str () ).c_str (), -t.heat, "frame scrubbed" );
        if ( t.fedsHeat ) RiHeatAdd ( "feds", -t.fedsHeat, "frame scrubbed" );
        RiStatAdd ( "b3rivals.frames_scrubbed" );
    }
}

void RiRivalGoalsDaily ()
{
    if ( !Ready () ) return;
    RiRivalsEnsureData ();
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &b = RiGoals ();
    b.Resize ( w.defs.size () );
    SyncHunts ( Today () );
    std::vector<RiGoalCandidate> cands;
    BuildCandidates ( cands );
    std::vector<RiGoalEvent> events;
    b.Step ( w, cands, RiDiff ( "npc_agent_skill" ), events );
    for ( size_t i = 0; i < events.size (); ++i )
        if ( events [i].type == RI_GOALEV_DONE ) FinishRaid ( events [i].rival, events [i].target, events [i].kind, events [i].payout );
    CheckScrubs ();
    b.ClaimBias ( w, w.claimBias );
}

// ---- hooks ------------------------------------------------------------------------------------------

static void MissionEvent ( const RiMissionEventInfo &e, void * )
{
    if ( e.event != RI_MISSION_COMPLETED || !Ready () ) return;
    std::string company = TargetCompany ( e.targetip );
    if ( !company.empty () ) RiGoals ().NoteHit ( company, Today () );
}
static RiMissionObserverRegistrar g_goalsObserver ( "B3.goals", MissionEvent, NULL );

static void Goals_Save ( FILE *f ) { RiRivalsEnsureData (); RiGoals ().Save ( f, RiRivals () ); }
static bool Goals_Load ( FILE *f, int version ) { RiRivalsEnsureData (); return RiGoals ().Load ( f, version, RiRivals () ); }
static void Goals_Reset () { RiGoals ().Reset (); RiRivals ().claimBias.clear (); }
static bool Goals_ShouldSave () { RiGoalBook &b = RiGoals (); if ( !b.hunts.empty () || !b.traces.empty () || b.completed > 0 ) return true; for ( size_t i = 0; i < b.goals.size (); ++i ) if ( b.goals [i].kind ) return true; return false; }
static RiSaveExtRegistrar g_goalsSave ( "B3.goals", 1, Goals_Save, Goals_Load, Goals_Reset, Goals_ShouldSave );

// ---- bot ----------------------------------------------------------------------------------------------

static std::vector<std::string> Words ( const std::string &s )
{
    std::vector<std::string> w;
    size_t i = 0;
    while ( i < s.size () ) {
        while ( i < s.size () && s [i] == ' ' ) ++i;
        size_t j = i;
        while ( j < s.size () && s [j] != ' ' ) ++j;
        if ( j > i ) w.push_back ( s.substr ( i, j - i ) );
        i = j;
    }
    return w;
}
static std::string Join ( const std::vector<std::string> &w, size_t from )
{
    std::string out;
    for ( size_t i = from; i < w.size (); ++i ) { if ( !out.empty () ) out += " "; out += w [i]; }
    return out;
}

std::string RiRivalGoalsBot ( const std::string &args )
{
    if ( !Ready () ) return "error: no game running";
    RiRivalsEnsureData ();
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &b = RiGoals ();
    b.Resize ( w.defs.size () );
    std::vector<std::string> a = Words ( args );
    std::string sub = a.empty () ? "list" : a [0];
    long long today = Today ();

    if ( sub == "list" ) {
        std::string out;
        for ( size_t i = 0; i < w.defs.size () && i < w.states.size (); ++i ) {
            const RiRivalState &s = w.states [i];
            const RiGoal &g = b.goals [i];
            out += F ( "%s|%s|status=%s|goal=%s|target=%s|progress=%d/%d|money=%lld|score=%lld|grudge=%d|notoriety=%d|contracts=%d|raids=%d\n",
                       w.defs [i].handle.c_str (), w.defs [i].name.c_str (), RiRivalsStatus ( (int) i ), RiGoalKindName ( g.kind ), g.target.c_str (),
                       g.progress, g.needed, s.money, s.score, s.grudge, s.notoriety, s.contracts, s.shocks );
        }
        out += F ( "completed=%lld abandoned=%lld frames=%lld scrubbed=%lld traces=%d hunts=%d day=%lld\n", b.completed, b.abandoned, b.framesPlanted, b.framesScrubbed, (int) b.traces.size (), (int) b.hunts.size (), today );
        return out;
    }
    if ( sub == "traces" ) {
        std::string out;
        for ( size_t i = 0; i < b.traces.size (); ++i ) {
            const RiTraceLead &t = b.traces [i];
            out += F ( "%d|%s|%s|day=%lld|strength=%d|framed=%d|logged=%d|followed=%d|scrubbed=%d\n", (int) i, w.defs [t.rival].handle.c_str (), t.company.c_str (), t.day, t.strength,
                       t.framed ? 1 : 0, t.framed && RiRivalGoalsFrameLogPresent ( (int) i ) ? 1 : 0, t.followed ? 1 : 0, t.scrubbed ? 1 : 0 );
        }
        return out.empty () ? "no traces\n" : out;
    }
    if ( sub == "hunts" ) {
        std::string out;
        for ( size_t i = 0; i < b.hunts.size (); ++i )
            out += F ( "%s|last_day=%lld|hits=%d|hunted=%d\n", b.hunts [i].company.c_str (), b.hunts [i].lastDay, b.hunts [i].hits, b.Hunted ( b.hunts [i].company, today ) ? 1 : 0 );
        return out.empty () ? "no hits recorded\n" : out;
    }
    if ( sub == "hit" && a.size () >= 2 ) {                     // rivals hit <company>: as if the player had just hacked it
        std::string company = Join ( a, 1 );
        const RiMktCompany *c = RiMarketGet ().Find ( company.c_str () );
        if ( !c ) return "error: unknown company";
        b.NoteHit ( c->name, today );
        RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, c->name.c_str () ).c_str (), 20, "bot test hit" );
        return F ( "noted hit on %s heat=%d\n", c->name.c_str (), RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, c->name.c_str () ).c_str () ) );
    }
    if ( sub == "goal" && a.size () >= 3 ) {                    // rivals goal <handle> earn|hit|shadow|frame [company]
        int r = w.Find ( a [1].c_str () );
        int kind = RiGoalKindFromName ( a [2].c_str () );
        if ( r < 0 || kind <= 0 ) return "error: rivals goal <handle> earn|hit|shadow|frame [company]";
        std::string target = Join ( a, 3 );
        const RiMktCompany *c = target.empty () ? NULL : RiMarketGet ().Find ( target.c_str () );
        if ( !target.empty () && !c ) return "error: unknown company";
        if ( !b.Force ( w, r, kind, c ? c->name : std::string () ) ) return "error: goal needs a company";
        return F ( "%s now: %s %s needed=%d\n", w.defs [r].handle.c_str (), RiGoalKindName ( kind ), b.goals [r].target.c_str (), b.goals [r].needed );
    }
    if ( sub == "step" ) {                                      // rivals step <days>: the real world, 10-minute steps
        int days = a.size () > 1 ? atoi ( a [1].c_str () ) : 1;
        if ( days < 1 || days > 60 ) return "error: days 1..60";
        return RiWorldEconBot ( "econ", F ( "step %d", days * 24 ) );
    }
    if ( sub == "follow" && a.size () >= 2 ) {
        int n = atoi ( a [1].c_str () );
        std::string ip = Follow ( n );
        return ip.empty () ? "error: no such trace" : F ( "gateway=%s followed=1\n", ip.c_str () );
    }
    if ( sub == "scrub" && a.size () >= 2 ) {                   // rivals scrub <trace>: delete the forged log like the Log Deleter does
        int n = atoi ( a [1].c_str () );
        if ( n < 0 || n >= (int) b.traces.size () ) return "error: no such trace";
        Computer *c = CompanyServer ( b.traces [n].company );
        int i = FindFrameLog ( c );
        if ( i < 0 ) return "error: no forged log there";
        Date when; when.SetDate ( &c->logbank.logs.GetData ( i )->date );
        delete c->logbank.logs.GetData ( i );
        c->logbank.logs.RemoveData ( i );
        AccessLog *marker = new AccessLog ();
        marker->SetProperties ( &when, (char *) "Unknown", (char *) " ", LOG_NOTSUSPICIOUS, LOG_TYPE_DELETED );
        c->logbank.logs.PutData ( marker, i );
        CheckScrubs ();
        return F ( "scrubbed=%d corp_heat=%d\n", b.traces [n].scrubbed ? 1 : 0, RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, b.traces [n].company.c_str () ).c_str () ) );
    }
    if ( sub == "trail" && a.size () >= 2 ) {                   // rivals trail <trace>: follow it like the Rivals screen does (leads only)
        std::string why, ip = RiRivalGoalsFollow ( atoi ( a [1].c_str () ), &why );
        return ip.empty () ? "error: " + why : F ( "gateway=%s followed=1\n", ip.c_str () );
    }
    if ( sub == "strength" && a.size () >= 3 ) {                // rivals strength <trace> <0..100>: test hook, make a trail cold, a lead or clear
        int n = atoi ( a [1].c_str () ), v = atoi ( a [2].c_str () );
        if ( n < 0 || n >= (int) b.traces.size () || v < 0 || v > 100 ) return "error: rivals strength <trace> <0..100>";
        b.traces [n].strength = v;
        return F ( "trace=%d strength=%d\n", n, v );
    }
    if ( sub == "locate" && a.size () >= 2 ) {                  // rivals locate <trace>: the frame's server into the links
        std::string why, ip = RiRivalGoalsLocateFrame ( atoi ( a [1].c_str () ), &why );
        return ip.empty () ? "error: " + why : F ( "server=%s linked=1\n", ip.c_str () );
    }
    if ( sub == "screen" ) {                                    // rivals screen [open|close]: what the Rivals screen shows
        if ( a.size () >= 2 && ( a [1] == "open" || a [1] == "close" ) ) RiRivalsScreenShow ( a [1] == "open" );
        return RiRivalsScreenText ();
    }
    if ( sub == "grudge" && a.size () >= 3 ) {
        int r = w.Find ( a [1].c_str () );
        if ( r < 0 ) return "error: unknown rival";
        w.AddGrudge ( r, atoi ( a [2].c_str () ) );
        return F ( "grudge=%d\n", w.states [r].grudge );
    }
    return "rivals list|traces|hunts|hit <company>|goal <handle> <earn|hit|shadow|frame> [company]|step <days>|follow <trace>|trail <trace>|locate <trace>|strength <trace> <n>|scrub <trace>|screen [open|close]|grudge <handle> <n>";
}

struct RivalGoalsBotRegistrar { RivalGoalsBotRegistrar () { RiBotRegisterCommand ( "rivals", RiRivalGoalsBot ); } };
static RivalGoalsBotRegistrar g_rivalGoalsBot;
