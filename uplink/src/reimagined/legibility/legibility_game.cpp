// ReImagined (Batch 2, legibility): digest, receipts and radar inside the game. See legibility_game.h.

#include "stdafx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "eclipse.h"
#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"

#include "game/game.h"
#include "game/data/data.h"
#include "options/options.h"
#include "interface/localinterface/localinterface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/connection.h"
#include "world/generator/missiongenerator.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"

#include "reimagined/c7/extortgame.h"
#include "reimagined/core/gamestart.h"
#include "reimagined/core/hooks.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/saveext.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/defense_ids.h"
#include "reimagined/heat/heat.h"
#include "reimagined/legibility/legibility_game.h"
#include "reimagined/legibility/legibility_ids.h"
#include "reimagined/legibility/radar_interface.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_monitor.h"
#include "reimagined/market/trading.h"
#include "reimagined/world/worldstate.h"

#define RI_LEG_SENDER   "Uplink Wire Service"


// === Small helpers ==========================================================

static bool GameReady ()
{
    return game && game->GetWorld () && game->GetWorld ()->GetCompany ( "Uplink" ) != NULL;
}

static Player *ThePlayerOrNull ()
{
    return GameReady () ? game->GetWorld ()->GetPlayer () : NULL;
}

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL, const char *a4 = NULL )
{
    char buffer [1024];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3, a4 );
    return buffer;
}

static std::string Num ( int v )
{
    char b [24];
    snprintf ( b, sizeof ( b ), "%d", v );
    return b;
}

// tenths of a percent -> "3.4"
static std::string Tenths ( int v )
{
    char b [24];
    snprintf ( b, sizeof ( b ), "%.1f", fabs ( v / 10.0 ) );
    return b;
}

static std::string SignedTenths ( int v )
{
    char b [24];
    snprintf ( b, sizeof ( b ), "%+.1f", v / 10.0 );
    return b;
}

static void SendMail ( const char *from, const std::string &subject, const std::string &body )
{
    Message *msg = new Message ();
    msg->SetTo ( "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

static bool TutorialRunning ()
{
    return SvbCountTasks ( "Tutorial" ) > 0;
}

static const char *SectorLabel ( int sector )
{
    switch ( sector ) {
        case RI_SECTOR_TECH:        return UT ( "market.sector.tech", "Technology" );
        case RI_SECTOR_FINANCE:     return UT ( "market.sector.finance", "Finance" );
        case RI_SECTOR_BIOTECH:     return UT ( "market.sector.biotech", "Biotech" );
        case RI_SECTOR_INDUSTRIAL:  return UT ( "market.sector.industrial", "Industrial" );
        case RI_SECTOR_DEFENCE:     return UT ( "market.sector.defence", "Defence" );
        case RI_SECTOR_MEDIA:       return UT ( "market.sector.media", "Media" );
        case RI_SECTOR_ENERGY:      return UT ( "market.sector.energy", "Energy" );
        case RI_SECTOR_CONSUMER:    return UT ( "market.sector.consumer", "Consumer" );
    }
    return "";
}

// "after {what}" for each kind of shock; the same words the news stories use for the incident.
static const char *WhatHappened ( int kind )
{
    switch ( kind ) {
        case RI_SHOCK_BREACH:           return UT ( "reimagined.leg.what_breach", "a break-in" );
        case RI_SHOCK_DATA_STOLEN:      return UT ( "reimagined.leg.what_stolen", "the theft of its files" );
        case RI_SHOCK_DATA_DELETED:     return UT ( "reimagined.leg.what_deleted", "a data wipe" );
        case RI_SHOCK_SYSTEM_SHUTDOWN:  return UT ( "reimagined.leg.what_shutdown", "a system shutdown" );
        case RI_SHOCK_SYSTEM_DESTROYED: return UT ( "reimagined.leg.what_destroyed", "the destruction of a core system" );
        case RI_SHOCK_EXEC_ARRESTED:    return UT ( "reimagined.leg.what_arrest", "an executive's arrest" );
        case RI_SHOCK_BANK_FRAUD:       return UT ( "reimagined.leg.what_fraud", "a fraud report" );
    }
    return UT ( "reimagined.leg.what_records", "questions over its records" );
}


// === Settings ===============================================================

bool RiDigestEnabled ()
{
    int setting = RiLegGet ().digestSetting;
    if ( setting >= 0 ) return setting != 0;
    if ( app && app->GetOptions () && app->GetOptions ()->GetOption ( "game_world_digest" ) )
        return app->GetOptions ()->GetOptionValue ( "game_world_digest" ) != 0;
    return true;
}

void RiDigestSetEnabled ( bool on )
{
    RiLegGet ().digestSetting = on ? 1 : 0;
}


// === Consequence receipts ===================================================

// Called by the market for every outside event, before prices move.
static void OnShock ( const RiMktCompany &company, int kind, bool negative, bool byPlayer, const char *beneficiary )
{
    if ( !byPlayer || !negative || kind == RI_SHOCK_BAD_NEWS || kind == RI_SHOCK_GOOD_NEWS || !company.IsTrading () ) return;

    RiMarket &market = RiMarketGet ();
    RiReceipt r;
    r.company = company.name;
    r.kind = kind;
    r.sector = company.sector;
    r.sentiment1000 = (int) floor ( market.SectorSentiment ( company.sector ) * 1000.0 + 0.5 );
    r.hour = RiMarketHourNow ();
    if ( beneficiary && *beneficiary && company.name != beneficiary ) r.beneficiary = beneficiary;

    // The ones the simulation lets gain: whoever ordered it, then the victim's rivals.
    std::vector<std::string> names;
    if ( !r.beneficiary.empty () ) names.push_back ( r.beneficiary );
    for ( int i = 0; i < RI_MKT_MAX_RIVALS; ++i )
        if ( !company.rivals [i].empty () ) names.push_back ( company.rivals [i] );
    for ( size_t i = 0; i < names.size () && (int) r.rivals.size () < RI_RECEIPT_MAX_RIVALS + 1; ++i ) {
        const RiMktCompany *c = market.Find ( names [i].c_str () );
        if ( !c || !c->IsTrading () ) continue;
        RiRivalSnap s;
        s.company = c->name;
        s.price100 = (int) floor ( c->price * 100.0 + 0.5 );
        r.rivals.push_back ( s );
    }
    RiLegGet ().AddReceipt ( r );
}

int RiReceiptsPending ()
{
    return (int) RiLegGet ().receipts.size ();
}

// "{1} (+2.4%), {2} (+1.1%) and {3} (+0.8%)"
static std::string JoinGainers ( const std::vector<std::string> &names, const std::vector<int> &tenths )
{
    std::string out;
    for ( size_t i = 0; i < names.size (); ++i ) {
        if ( i > 0 ) out += i + 1 == names.size () ? std::string ( UT ( "reimagined.leg.and", " and " ) ) : std::string ( ", " );
        out += names [i] + " (" + SignedTenths ( tenths [i] ) + "%)";
    }
    return out;
}

// The mail after the market has answered a hack of the player's: what the numbers did.
static void SendReceipt ( const RiReceipt &r, const RiMarketEvent &e )
{
    RiMarket &market = RiMarketGet ();
    int tenths = (int) floor ( e.value * 10.0 + ( e.value < 0 ? -0.5 : 0.5 ) );
    std::string name = r.company;
    std::string what = WhatHappened ( r.kind );

    std::string body;
    if ( tenths <= -15 )
        body = F ( UT ( "reimagined.leg.receipt_down", "Shares in {1} closed {2}% lower in the hours after {3}." ), name.c_str (), Tenths ( tenths ).c_str (), what.c_str () );
    else if ( tenths < 0 )
        body = F ( UT ( "reimagined.leg.receipt_slip", "Shares in {1} slipped {2}% after {3}. Traders were not alarmed." ), name.c_str (), Tenths ( tenths ).c_str (), what.c_str () );
    else
        body = F ( UT ( "reimagined.leg.receipt_flat", "Shares in {1} shrugged off {3}: {2}% on the hours since." ), name.c_str (), SignedTenths ( tenths ).c_str (), what.c_str () );

    // The sector, if the whole group eased with it.
    int sentiment = (int) floor ( market.SectorSentiment ( r.sector ) * 1000.0 + 0.5 );
    if ( r.sector >= 0 && sentiment - r.sentiment1000 <= -5 )
        body += "\n\n" + F ( UT ( "reimagined.leg.receipt_sector", "{1} stocks were dragged down with it." ), SectorLabel ( r.sector ) );

    // Who gained.
    std::vector<std::string> gainers;
    std::vector<int> moves;
    for ( size_t i = 0; i < r.rivals.size (); ++i ) {
        const RiMktCompany *c = market.Find ( r.rivals [i].company.c_str () );
        if ( !c || !c->IsTrading () || r.rivals [i].price100 <= 0 ) continue;
        int gain = (int) floor ( ( c->price * 100.0 / r.rivals [i].price100 - 1.0 ) * 1000.0 + 0.5 );
        if ( gain >= 5 ) { gainers.push_back ( c->name ); moves.push_back ( gain ); }
    }
    if ( !gainers.empty () )
        body += "\n\n" + F ( UT ( "reimagined.leg.receipt_gain", "Rivals picked up the slack: {1}." ), JoinGainers ( gainers, moves ).c_str () );

    SendMail ( RI_LEG_SENDER,
               F ( UT ( "reimagined.leg.receipt_subject", "Market reaction: {1}" ), name.c_str () ),
               UT ( "reimagined.leg.receipt_head", "UPLINK WIRE SERVICE, MARKET DESK" ) + std::string ( "\n\n" ) + body );
}


// === World events ===========================================================

static void OnWorldEvent ( const RiMarketEvent &e )
{
    if ( !GameReady () ) return;
    RiLegState &st = RiLegGet ();
    RiDigestEvent d;
    d.hour = e.hour > 0 ? e.hour : RiMarketHourNow ();
    d.a = e.company;

    switch ( e.type ) {

        case RI_MEV_HACK_FOLLOWUP:
        {
            // The market has answered. If the player did it, say what the answer was.
            int at = st.FindReceipt ( e.company, e.kind );
            if ( at < 0 )
                for ( size_t i = 0; i < st.receipts.size (); ++i )
                    if ( st.receipts [i].company == e.company ) at = (int) i;
            bool yours = at >= 0;
            int tenths = (int) floor ( e.value * 10.0 + ( e.value < 0 ? -0.5 : 0.5 ) );
            if ( yours ) {
                RiReceipt r = st.receipts [at];
                st.receipts.erase ( st.receipts.begin () + at );
                // Balance playtest: an aggressive player got about 23 of these a month. Only a fall of 5% or
                // more is its own mail; a smaller answer is a line in the next digest (RiDigestNewsworthy).
                if ( ThePlayerOrNull () && tenths <= -RI_RECEIPT_MIN_FALL ) SendReceipt ( r, e );
            }
            if ( !yours && tenths > -15 ) break;            // nobody reports a shrug
            d.kind = RI_DG_FALLOUT;
            d.value = tenths;
            d.b = Num ( e.kind );
            d.yours = yours;
            break;
        }

        case RI_MEV_ADMINISTRATION:     d.kind = RI_DG_ADMIN; break;
        case RI_MEV_LIQUIDATED:         d.kind = RI_DG_LIQUIDATED; break;
        case RI_MEV_RESCUED:            d.kind = RI_DG_RESCUED; d.b = e.other; break;
        case RI_MEV_TAKEOVER_COMPLETED: d.kind = RI_DG_TAKEOVER; d.b = e.other; break;
        case RI_MEV_PANIC:              d.kind = RI_DG_PANIC; break;

        case RI_MEV_BIG_MOVE:
        {
            Player *player = ThePlayerOrNull ();
            bool holder = player && !e.company.empty () && player->NumSharesOwned ( (char *) e.company.c_str () ) > 0;
            if ( fabs ( e.value ) < ( holder ? 8.0 : 11.0 ) ) return;       // the news threshold; yours counts sooner
            d.kind = RI_DG_BIGMOVE;
            d.value = (int) floor ( e.value * 10.0 + ( e.value < 0 ? -0.5 : 0.5 ) );
            d.yours = holder;
            break;
        }

        case RI_MEV_MARKET_WRAP:
            d.kind = RI_DG_WRAP;
            d.a.clear ();
            d.value = (int) floor ( e.value * 10.0 + ( e.value < 0 ? -0.5 : 0.5 ) );
            break;

        default:
            return;
    }
    st.AddEvent ( d );
}

struct Subscribe
{
    Subscribe ()
    {
        RiWorldSubscribe ( OnWorldEvent );
        RiMarketGet ().AddShockObserver ( OnShock );
    }
};
static Subscribe s_subscribe;


// === The digest =============================================================

static const char *MoodLabel ( int mood )
{
    if ( mood <= -60 ) return UT ( "market.mood.panic", "Panic" );
    if ( mood <= -25 ) return UT ( "market.mood.fear", "Fearful" );
    if ( mood <   25 ) return UT ( "market.mood.calm", "Calm" );
    if ( mood <   60 ) return UT ( "market.mood.confident", "Confident" );
    return UT ( "market.mood.euphoria", "Euphoric" );
}

static const char *FedsWords ( int band )
{
    switch ( band ) {
        case 1:  return UT ( "reimagined.leg.feds1", "have noted your name" );
        case 2:  return UT ( "reimagined.leg.feds2", "are taking an interest in you" );
        case 3:  return UT ( "reimagined.leg.feds3", "are building a case against you" );
        case 4:  return UT ( "reimagined.leg.feds4", "regard you as a priority" );
    }
    return UT ( "reimagined.leg.feds0", "have no interest in you" );
}

std::string RiDigestLine ( const RiDigestEvent &e )
{
    const char *a = e.a.c_str ();
    const char *b = e.b.c_str ();

    switch ( e.kind ) {
        case RI_DG_FALLOUT:
        {
            const char *what = WhatHappened ( atoi ( b ) );
            if ( e.yours && e.value <= -15 )
                return F ( UT ( "reimagined.leg.dg_fallout_yours", "Your work at {1}: shares down {2}% after {3}." ), a, Tenths ( e.value ).c_str (), what );
            if ( e.yours )
                return F ( UT ( "reimagined.leg.dg_fallout_flat", "Your work at {1}: the market barely noticed {3} ({2}%)." ), a, SignedTenths ( e.value ).c_str (), what );
            return F ( UT ( "reimagined.leg.dg_fallout", "{1} shares fell {2}% after {3}." ), a, Tenths ( e.value ).c_str (), what );
        }
        case RI_DG_ADMIN:       return F ( UT ( "reimagined.leg.dg_admin", "{1} went into administration. Trading is suspended." ), a );
        case RI_DG_LIQUIDATED:  return F ( UT ( "reimagined.leg.dg_liquidated", "{1} was liquidated and delisted." ), a );
        case RI_DG_RESCUED:
            if ( e.b.empty () ) return F ( UT ( "reimagined.leg.dg_rescued", "{1} was rescued and trades again." ), a );
            return F ( UT ( "reimagined.leg.dg_rescued_by", "{1} was rescued by {2} and trades again." ), a, b );
        case RI_DG_TAKEOVER:    return F ( UT ( "reimagined.leg.dg_takeover", "{2} completed its takeover of {1}." ), a, b );
        case RI_DG_PANIC:       return UT ( "reimagined.leg.dg_panic", "Panic selling swept the exchange." );
        case RI_DG_BIGMOVE:
            if ( e.yours ) return F ( UT ( "reimagined.leg.dg_move_yours", "Your {1} shares moved {2}% on the day." ), a, SignedTenths ( e.value ).c_str () );
            return F ( UT ( "reimagined.leg.dg_move", "{1} moved {2}% on the day." ), a, SignedTenths ( e.value ).c_str () );
        case RI_DG_STANDING:
            if ( e.value > 0 ) return F ( UT ( "reimagined.leg.dg_standing_up", "{1} thinks better of you (standing {2})." ), a, ( "+" + Num ( e.value ) ).c_str () );
            return F ( UT ( "reimagined.leg.dg_standing_down", "{1} thinks worse of you (standing {2})." ), a, Num ( e.value ).c_str () );
        case RI_DG_SUSPICION:
            if ( e.value >= 25 ) return F ( UT ( "reimagined.leg.dg_suspicion_up", "{1} suspects you: its suspicion stands at {2}%." ), a, Num ( e.value ).c_str () );
            return F ( UT ( "reimagined.leg.dg_suspicion_down", "{1} has stopped suspecting you." ), a );
        case RI_DG_REGULATOR:
            if ( e.value == 2 ) return UT ( "reimagined.leg.dg_reg_ban", "The trading regulator suspended your account." );
            if ( e.value == 1 ) return UT ( "reimagined.leg.dg_reg_finding", "The trading regulator ruled against you on a trade." );
            return UT ( "reimagined.leg.dg_reg_file", "The trading regulator is reviewing one of your trades." );
        case RI_DG_FEDS:
            if ( e.b == "up" ) return F ( UT ( "reimagined.leg.dg_feds_up", "The federal police {1}." ), FedsWords ( e.value ) );
            return F ( UT ( "reimagined.leg.dg_feds_down", "The federal police ease off: they {1}." ), FedsWords ( e.value ) );
        case RI_DG_NOTORIETY:
            if ( e.b == "up" ) return UT ( "reimagined.leg.dg_noto_up", "Your name is getting around." );
            return UT ( "reimagined.leg.dg_noto_down", "Your name is fading from people's minds." );
        case RI_DG_THREAT:
            if ( e.value == 2 ) return UT ( "reimagined.leg.dg_threat_frame", "A conviction you did not earn appeared under your name at the GCD." );
            if ( e.value == 1 ) return UT ( "reimagined.leg.dg_threat_bounty", "A bounty was posted on your handle." );
            return UT ( "reimagined.leg.dg_threat_signs", "Your gateway logged signs of hostile interest." );
        case RI_DG_RANSOM:
            if ( e.value == 1 ) return UT ( "reimagined.leg.dg_ransom_marked", "Marked ransom money sits on your books until it is washed." );
            return UT ( "reimagined.leg.dg_ransom_feds", "A ransom case you opened drew the federal police." );
        case RI_DG_WRAP:
            return F ( e.value >= 0 ? UT ( "reimagined.leg.dg_wrap_up", "The UPLX index closed up {1}% on the day. Mood: {2}." )
                                    : UT ( "reimagined.leg.dg_wrap_down", "The UPLX index closed down {1}% on the day. Mood: {2}." ),
                       Tenths ( e.value ).c_str (), MoodLabel ( RiWorldMarketMood () ) );
    }
    return "";
}

std::string RiDigestBody ( const std::vector<RiDigestEvent> &events, const std::vector<int> &picked )
{
    std::string body = UT ( "reimagined.leg.digest_head", "UPLINK WIRE SERVICE: THE DAY IN BRIEF" );
    body += "\n";
    for ( size_t i = 0; i < picked.size (); ++i ) {
        if ( picked [i] < 0 || picked [i] >= (int) events.size () ) continue;
        std::string line = RiDigestLine ( events [picked [i]] );
        if ( !line.empty () ) body += "\n- " + line;
    }
    body += "\n\n";
    body += UT ( "reimagined.leg.digest_foot", "You can switch this summary off on the Threat Radar (toolbar button Radar), or in the game options." );
    return body;
}

// The player's relationships right now.
static void TakeSnapshot ( RiDigestSnap &snap )
{
    snap.Clear ();
    snap.valid = true;
    RiMarket &market = RiMarketGet ();
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c->IsListed () ) continue;
        int standing = (int) c->standing, heat = (int) c->heat;
        if ( standing == 0 && heat == 0 ) continue;
        RiDigestRel r;
        r.company = c->name; r.standing = standing; r.heat = heat;
        snap.rels.push_back ( r );
    }
    snap.feds = RiHeatGet ( "feds" );
    snap.notoriety = RiWorldNotoriety ();

    RiTrading &t = RiTradingGet ();
    snap.cases = t.NumCases ();
    snap.priors = t.Priors ();
    snap.banned = t.Banned ( RiMarketHourNow () );

    const RiDefState &d = RiDefStateGet ();
    snap.threatsSeen = d.threatsSeen;
    if ( d.threat.active && d.threat.signs == 0 && d.threat.stage == RI_STAGE_RECON && snap.threatsSeen > 0 ) --snap.threatsSeen;   // not noticed yet
    snap.bounty = d.bountyUntil >= 0;
    snap.frame = d.framePlantedAt >= 0;

    if ( RiExtEnabled () ) {
        const RiExtState &x = RiExtGet ();
        for ( size_t i = 0; i < x.cases.size (); ++i )
            if ( x.cases [i].feds && ( x.cases [i].state == RI_EXT_OPEN || ( x.cases [i].state == RI_EXT_PAID && !x.cases [i].settled ) ) ) ++snap.ransomFeds;
        snap.marked = RiExtMarkedCredits () > 0;
    }
}

bool RiDigestRun ( bool force )
{
    if ( !GameReady () || !ThePlayerOrNull () ) return false;
    if ( TutorialRunning () && !force ) return false;           // the tutorial teaches mail one message at a time

    RiLegState &st = RiLegGet ();
    long long hour = RiMarketHourNow ();
    st.Prune ( hour );

    RiDigestSnap cur;
    TakeSnapshot ( cur );
    std::vector<RiDigestEvent> found;
    RiDigestDiff ( st.snap, cur, hour, found );
    for ( size_t i = 0; i < found.size (); ++i ) st.AddEvent ( found [i] );
    st.snap = cur;

    if ( !force && RiBeforeGameStart () ) return false;        // balance playtest: no digest before the agent exists
    if ( !force && st.lastDigestHour >= 0 && hour - st.lastDigestHour < 20 ) return false;      // one a day
    st.lastDigestHour = hour;
    if ( !force && !RiDigestEnabled () ) return false;

    std::vector<int> picked;
    RiDigestPick ( st.events, hour, RI_DIGEST_MAX_LINES, picked );
    if ( picked.empty () ) return false;                        // a quiet day brings no mail

    std::string body = RiDigestBody ( st.events, picked );
    SendMail ( RI_LEG_SENDER, UT ( "reimagined.leg.digest_subject", "Yesterday in the world" ), body );
    ++st.digestsSent;

    // What was told is told.
    std::vector<RiDigestEvent> rest;
    for ( size_t i = 0; i < st.events.size (); ++i )
        if ( st.events [i].hour > hour ) rest.push_back ( st.events [i] );
    st.events.swap ( rest );
    return true;
}

static void DigestNotification ()
{
    RiDigestRun ( false );
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_LEG_DIGEST, "World digest", DigestNotification, 48 * 60 );


// === The radar ================================================================

RiRadarFacts::RiRadarFacts ()
    : traceActive ( false ), traced ( false ), trackerVersion ( 0 ), tracePercent ( 0 ), traceSeconds ( 0 ), traceImminent ( false ),
      threatActive ( false ), threatStage ( 0 ), threatStrike ( -1 ), threatSigns ( 0 ), intrusionProgress ( 0 ), intrusionEtaMinutes ( -1 ),
      backtraceHops ( 0 ), floodMinutesLeft ( -1 ), bountyMinutesLeft ( -1 ), framePlanted ( false ), feds ( 0 ),
      cases ( 0 ), priors ( 0 ), finesPaid ( 0 ), reviewMinutes ( -1 ), bannedMinutesLeft ( -1 ), finesDue ( 0 ), finesDueCredits ( 0 ), finesDueMinutes ( -1 ), ransomFeds ( 0 ), markedCredits ( 0 )
{
}

const char *RiRadarSeverityWord ( int severity )
{
    switch ( severity ) {
        case RI_SEV_CRITICAL:   return UT ( "reimagined.leg.sev_critical", "CRITICAL" );
        case RI_SEV_HIGH:       return UT ( "reimagined.leg.sev_high", "HIGH" );
        case RI_SEV_MEDIUM:     return UT ( "reimagined.leg.sev_medium", "MEDIUM" );
        case RI_SEV_LOW:        return UT ( "reimagined.leg.sev_low", "LOW" );
    }
    return UT ( "reimagined.leg.sev_info", "NOTE" );
}

std::string RiRadarEtaText ( long long minutes )
{
    RiDuration d = RiRadarDuration ( minutes );
    if ( d.unit == 0 ) return F ( UT ( "reimagined.leg.eta_min", "{1} min" ), Num ( d.amount ).c_str () );
    if ( d.unit == 1 ) return F ( UT ( "reimagined.leg.eta_hours", "about {1} h" ), Num ( d.amount ).c_str () );
    return F ( UT ( "reimagined.leg.eta_days", "about {1} days" ), Num ( d.amount ).c_str () );
}

static const char *HeatWords ( int heat )
{
    int band = RiDigestFedsBand ( heat );
    switch ( band ) {
        case 1:  return UT ( "reimagined.leg.fedlevel1", "noted your name" );
        case 2:  return UT ( "reimagined.leg.fedlevel2", "interested" );
        case 3:  return UT ( "reimagined.leg.fedlevel3", "building a case" );
        case 4:  return UT ( "reimagined.leg.fedlevel4", "priority target" );
    }
    return UT ( "reimagined.leg.fedlevel0", "quiet" );
}

static void AddRow ( std::vector<RiRadarRow> &rows, const char *key, int kind, int severity, const std::string &reason,
                     const std::string &eta, int etaMinutes, int screen, const char *where )
{
    RiRadarRow r;
    r.key = key; r.kind = kind; r.severity = severity; r.reason = reason; r.eta = eta; r.etaMinutes = etaMinutes;
    r.screen = screen; r.where = where;
    rows.push_back ( r );
}

void RiRadarBuild ( const RiRadarFacts &f, std::vector<RiRadarRow> &rows )
{
    rows.clear ();
    const char *whereMap = UT ( "reimagined.leg.where_map", "Map" );
    const char *whereStock = UT ( "reimagined.leg.where_stock", "Stock" );
    const char *whereGateway = UT ( "reimagined.leg.where_gateway", "Gateway" );

    // An active trace, as much as the Trace Tracker tells: the radar knows nothing the tracker would not.
    if ( f.traced )
        AddRow ( rows, "trace", RI_RADAR_TRACE, RI_SEV_CRITICAL, UT ( "reimagined.leg.trace_done", "You have been traced. They know where you are." ), "", -1, SCREEN_MAP, whereMap );
    else if ( f.traceActive && f.trackerVersion >= 3 ) {
        int s = f.traceSeconds < 0 ? 0 : f.traceSeconds;
        AddRow ( rows, "trace", RI_RADAR_TRACE, s <= 30 ? RI_SEV_CRITICAL : ( s <= 120 ? RI_SEV_HIGH : RI_SEV_MEDIUM ),
                 UT ( "reimagined.leg.trace_v3", "Trace in progress on your connection" ),
                 F ( UT ( "reimagined.leg.eta_secs", "{1} s" ), Num ( s ).c_str () ), ( s + 59 ) / 60, SCREEN_MAP, whereMap );
    }
    else if ( f.traceActive && f.trackerVersion == 2 )
        AddRow ( rows, "trace", RI_RADAR_TRACE, f.tracePercent >= 80 ? RI_SEV_CRITICAL : ( f.tracePercent >= 50 ? RI_SEV_HIGH : RI_SEV_MEDIUM ),
                 F ( UT ( "reimagined.leg.trace_v2", "Trace in progress: {1}% of the route" ), Num ( f.tracePercent ).c_str () ), "", -1, SCREEN_MAP, whereMap );
    else if ( f.traceActive && f.trackerVersion == 1 )
        AddRow ( rows, "trace", RI_RADAR_TRACE, f.traceImminent ? RI_SEV_CRITICAL : RI_SEV_HIGH,
                 f.traceImminent ? UT ( "reimagined.leg.trace_imminent", "Trace imminent" ) : UT ( "reimagined.leg.trace_v1", "Trace in progress" ), "", -1, SCREEN_MAP, whereMap );

    // Companies that suspect the player.
    for ( size_t i = 0; i < f.hot.size (); ++i ) {
        if ( f.hot [i].heat < 25 ) continue;
        std::string key = "corp:" + f.hot [i].name;
        AddRow ( rows, key.c_str (), RI_RADAR_SUSPICION, RiRadarSeverityForHeat ( f.hot [i].heat + 10 ),
                 F ( UT ( "reimagined.leg.corp", "{1} suspects you ({2}%)" ), f.hot [i].name.c_str (), Num ( f.hot [i].heat ).c_str () ),
                 "", -1, SCREEN_RI_MARKET, whereStock );
    }

    // C1: what the Gateway Monitor knows.
    bool raidKnown = f.threatActive && f.threatStrike == RI_STRIKE_RAID && ( ( f.threatSigns & RI_SIGN_PROXIMITY ) || f.threatStage == RI_STAGE_STRIKE );
    if ( raidKnown )
        AddRow ( rows, "c1:raid", RI_RADAR_RAID, RI_SEV_CRITICAL, UT ( "reimagined.leg.raid", "Federal agents are close to your gateway" ), "", -1, SCREEN_RI_C1_MONITOR, whereGateway );
    else if ( f.threatActive && f.threatStage == RI_STAGE_STRIKE && f.threatStrike == RI_STRIKE_INTRUSION )
        AddRow ( rows, "c1:attack", RI_RADAR_ATTACK, RI_SEV_CRITICAL,
                 F ( UT ( "reimagined.leg.intrusion", "INTRUSION by {1}: {2}%" ), f.threatLabel.c_str (), Num ( (int) ( f.intrusionProgress * 100.0 ) ).c_str () ),
                 f.intrusionEtaMinutes >= 0 ? RiRadarEtaText ( f.intrusionEtaMinutes ) : std::string (), f.intrusionEtaMinutes, SCREEN_RI_C1_MONITOR, whereGateway );
    else if ( f.threatActive && f.threatStage == RI_STAGE_STRIKE && f.threatStrike == RI_STRIKE_BACKTRACE )
        AddRow ( rows, "c1:attack", RI_RADAR_ATTACK, RI_SEV_CRITICAL,
                 F ( UT ( "reimagined.leg.backtrace", "BACKTRACE by {1}: {2} node(s) passed" ), f.threatLabel.c_str (), Num ( f.backtraceHops ).c_str () ),
                 "", -1, SCREEN_RI_C1_MONITOR, whereGateway );
    else if ( f.threatActive && f.threatStage == RI_STAGE_RECON && f.threatSigns != 0 )
        AddRow ( rows, "c1:attack", RI_RADAR_ATTACK, RiDefSignCount ( f.threatSigns ) >= 2 ? RI_SEV_HIGH : RI_SEV_MEDIUM,
                 F ( UT ( "reimagined.leg.recon", "Warning signs at your gateway: {1}. Source: {2}" ), Num ( RiDefSignCount ( f.threatSigns ) ).c_str (), f.threatLabel.c_str () ),
                 "", -1, SCREEN_RI_C1_MONITOR, whereGateway );

    if ( f.floodMinutesLeft >= 0 )
        AddRow ( rows, "c1:flood", RI_RADAR_FLOOD, RI_SEV_HIGH, UT ( "reimagined.leg.flood", "Flood: your bandwidth is choked" ),
                 RiRadarEtaText ( f.floodMinutesLeft ), f.floodMinutesLeft, SCREEN_RI_C1_MONITOR, whereGateway );
    if ( f.bountyMinutesLeft >= 0 )
        AddRow ( rows, "c1:bounty", RI_RADAR_BOUNTY, RI_SEV_HIGH, F ( UT ( "reimagined.leg.bounty", "Bounty on your handle from {1}" ), f.bountyBy.c_str () ),
                 RiRadarEtaText ( f.bountyMinutesLeft ), f.bountyMinutesLeft, SCREEN_RI_C1_MONITOR, whereGateway );
    if ( f.framePlanted )
        AddRow ( rows, "c1:frame", RI_RADAR_FRAME, RI_SEV_HIGH, UT ( "reimagined.leg.frame", "A planted conviction at the GCD" ),
                 "", -1, SCREEN_RI_C1_MONITOR, UT ( "reimagined.leg.where_gcd", "GCD" ) );

    // The federal police.
    if ( f.feds >= 20 )
        AddRow ( rows, "feds", RI_RADAR_FEDS, RiRadarSeverityForHeat ( f.feds ),
                 F ( UT ( "reimagined.leg.feds", "Federal police: {1} ({2}%)" ), HeatWords ( f.feds ), Num ( f.feds ).c_str () ),
                 "", -1, SCREEN_RI_C1_MONITOR, whereGateway );

    // The trading regulator. The portfolio says "within three days"; so does the radar.
    if ( f.cases > 0 ) {
        int days = f.reviewMinutes >= 0 ? ( f.reviewMinutes + 24 * 60 - 1 ) / ( 24 * 60 ) : 3;
        if ( days < 1 ) days = 1;
        AddRow ( rows, "fcc:review", RI_RADAR_REGULATOR, f.priors >= 2 ? RI_SEV_HIGH : RI_SEV_MEDIUM,
                 F ( UT ( "reimagined.leg.fcc_review", "{1} trade(s) under review by the regulator" ), Num ( f.cases ).c_str () ),
                 F ( UT ( "reimagined.leg.eta_within", "within {1} d" ), Num ( days ).c_str () ), days * 24 * 60, SCREEN_RI_MARKET, whereStock );
    }
    if ( f.priors > 0 )
        AddRow ( rows, "fcc:priors", RI_RADAR_REGULATOR, f.priors >= 2 ? RI_SEV_MEDIUM : RI_SEV_LOW,
                 F ( UT ( "reimagined.leg.fcc_priors2", "Regulator findings on file: {1} (fines levied {2}c)" ), Num ( f.priors ).c_str (), Num ( f.finesPaid ).c_str () ),
                 "", -1, SCREEN_RI_MARKET, whereStock );
    if ( f.bannedMinutesLeft >= 0 )
        AddRow ( rows, "fcc:ban", RI_RADAR_REGULATOR, RI_SEV_HIGH, UT ( "reimagined.leg.fcc_ban", "Trading account suspended" ),
                 RiRadarEtaText ( f.bannedMinutesLeft ), f.bannedMinutesLeft, SCREEN_RI_MARKET, whereStock );

    // Fines with a payment deadline. Unpaid, they end in legal action.
    if ( f.finesDue > 0 ) {
        bool soon = f.finesDueMinutes >= 0 && f.finesDueMinutes < 24 * 60;
        AddRow ( rows, "fine:due", RI_RADAR_REGULATOR, soon ? RI_SEV_HIGH : RI_SEV_MEDIUM,
                 F ( UT ( "reimagined.leg.fine_due", "{1} fine(s) to pay: {2}c" ), Num ( f.finesDue ).c_str (), Num ( f.finesDueCredits ).c_str () ),
                 f.finesDueMinutes >= 0 ? RiRadarEtaText ( f.finesDueMinutes ) : "", f.finesDueMinutes, SCREEN_FINANCE,
                 UT ( "reimagined.leg.where_finance", "Finance" ) );
    }

    // Ransomware.
    if ( f.ransomFeds > 0 )
        AddRow ( rows, "ransom:feds", RI_RADAR_RANSOM, RI_SEV_HIGH, F ( UT ( "reimagined.leg.ransom_feds", "The federal police are watching {1} ransom case(s)" ), Num ( f.ransomFeds ).c_str () ),
                 "", -1, SCREEN_RI_C1_MONITOR, whereGateway );
    if ( f.markedCredits > 0 )
        AddRow ( rows, "ransom:marked", RI_RADAR_RANSOM, RI_SEV_MEDIUM, F ( UT ( "reimagined.leg.ransom_marked", "Marked ransom money still on your books ({1}c)" ), Num ( f.markedCredits ).c_str () ),
                 "", -1, 0, UT ( "reimagined.leg.where_wash", "Tumbler" ) );

    RiRadarSort ( rows );
}

// The market's hour count (30-day months) for any date.
static long long HourStamp ( Date &d )
{
    long long days = ( (long long) d.GetYear () * 12 + ( d.GetMonth () - 1 ) ) * 30 + ( d.GetDay () - 1 );
    return days * 24 + d.GetHour ();
}

static float InstalledVersion ( const char *title )
{
    Player *player = ThePlayerOrNull ();
    if ( !player ) return 0;
    DataBank *db = &( player->gateway.databank );
    float best = 0;
    for ( int i = 0; i < db->GetDataSize (); ++i ) {
        Data *d = db->GetDataFile ( i );
        if ( d && d->TYPE == DATATYPE_PROGRAM && strcmp ( d->title, title ) == 0 && d->version > best ) best = d->version;
    }
    return best;
}

void RiRadarFactsFromGame ( RiRadarFacts &f )
{
    f = RiRadarFacts ();
    Player *player = ThePlayerOrNull ();
    if ( !player ) return;
    long long now = RiMarketHourNow ();

    // Trace: only what a running Trace Tracker would show.
    Connection *connection = player->GetConnection ();
    if ( connection && player->IsConnected () ) {
        f.traced = connection->Traced ();
        if ( connection->TraceInProgress () && SvbCountTasks ( "Trace_Tracker" ) > 0 ) {
            f.traceActive = true;
            f.trackerVersion = (int) InstalledVersion ( "Trace_Tracker" );
            if ( f.trackerVersion > 3 ) f.trackerVersion = 3;
            if ( f.trackerVersion < 1 ) f.trackerVersion = 1;
            int size = connection->GetSize ();
            f.tracePercent = size > 1 ? (int) ( 100.0 * connection->traceprogress / ( size - 1 ) ) : 0;
            f.traceImminent = connection->traceprogress >= size - 2;
            if ( f.trackerVersion >= 3 ) f.traceSeconds = player->TimeRemaining ();
        }
        else if ( f.traced && SvbCountTasks ( "Trace_Tracker" ) == 0 ) f.traced = false;
    }

    // Companies.
    RiMarket &market = RiMarketGet ();
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c->IsListed () || c->heat < 25 ) continue;
        RiRadarFacts::Hot h;
        h.name = c->name; h.heat = (int) c->heat;
        f.hot.push_back ( h );
    }
    for ( size_t i = 0; i < f.hot.size (); ++i )                // hottest first, five at most
        for ( size_t k = i + 1; k < f.hot.size (); ++k )
            if ( f.hot [k].heat > f.hot [i].heat ) { RiRadarFacts::Hot t = f.hot [i]; f.hot [i] = f.hot [k]; f.hot [k] = t; }
    if ( f.hot.size () > 5 ) f.hot.resize ( 5 );

    // C1.
    const RiDefState &d = RiDefStateGet ();
    long long defNow = RiDefenseNow ();
    f.threatActive = d.threat.active;
    f.threatStage = d.threat.stage;
    f.threatStrike = d.threat.strike;
    f.threatSigns = d.threat.signs;
    f.threatLabel = RiDefenseAttackerLabel ();
    f.intrusionProgress = d.threat.progress;
    f.backtraceHops = (int) d.threat.progress;
    if ( d.threat.active && d.threat.stage == RI_STAGE_STRIKE && d.threat.strike == RI_STRIKE_INTRUSION ) {
        double speed = RiDefIntrusionSpeed ( RiDefenseFirewallTier () );
        if ( speed > 0 ) f.intrusionEtaMinutes = (int) ( ( 1.0 - d.threat.progress ) * RiDefenseConfig ().intrusionMinutes / speed + 0.5 );
    }
    if ( d.floodUntil >= 0 && d.floodUntil > defNow ) f.floodMinutesLeft = (int) ( d.floodUntil - defNow );
    if ( d.bountyUntil >= 0 ) { f.bountyMinutesLeft = d.bountyUntil > defNow ? (int) ( d.bountyUntil - defNow ) : 0; f.bountyBy = RiHeatName ( d.bountyBy.c_str () ); }
    f.framePlanted = d.framePlantedAt >= 0;
    f.feds = RiHeatGet ( "feds" );

    // Regulator.
    RiTrading &t = RiTradingGet ();
    f.cases = t.NumCases ();
    f.priors = t.Priors ();
    f.finesPaid = (int) t.FinesPaid ();
    for ( int i = 0; i < t.NumCases (); ++i ) {
        int left = (int) ( ( t.GetCase ( i )->reviewHour - now ) * 60 );
        if ( left < 0 ) left = 0;
        if ( f.reviewMinutes < 0 || left < f.reviewMinutes ) f.reviewMinutes = left;
    }
    if ( t.Banned ( now ) ) f.bannedMinutesLeft = (int) ( ( t.BannedUntil () - now ) * 60 );

    // Fines to pay.
    Player *fineOwner = ThePlayerOrNull ();
    if ( fineOwner ) {
        Date &today = game->GetWorld ()->date;
        for ( int i = 0; i < fineOwner->missions.Size (); ++i ) {
            Mission *m = fineOwner->missions.ValidIndex ( i ) ? fineOwner->missions.GetData ( i ) : NULL;
            if ( !m || m->TYPE != MISSION_PAYFINE ) continue;
            int amount = 0;
            sscanf ( m->completionC, "%d", &amount );
            ++f.finesDue; f.finesDueCredits += amount;
            if ( m->GetDueDate () ) {
                Date *due = m->GetDueDate ();
                long long left = ( HourStamp ( *due ) - HourStamp ( today ) ) * 60 + ( due->GetMinute () - today.GetMinute () );
                if ( left < 0 ) left = 0;
                if ( f.finesDueMinutes < 0 || left < f.finesDueMinutes ) f.finesDueMinutes = (int) left;
            }
        }
    }

    // Ransom.
    if ( RiExtEnabled () ) {
        const RiExtState &x = RiExtGet ();
        for ( size_t i = 0; i < x.cases.size (); ++i )
            if ( x.cases [i].feds && ( x.cases [i].state == RI_EXT_OPEN || ( x.cases [i].state == RI_EXT_PAID && !x.cases [i].settled ) ) ) ++f.ransomFeds;
        f.markedCredits = RiExtMarkedCredits ();
    }
}

void RiRadarCollect ( std::vector<RiRadarRow> &rows )
{
    RiRadarFacts facts;
    RiRadarFactsFromGame ( facts );
    RiRadarBuild ( facts, rows );
}


// === The Script Daemon notices new rows =======================================

static std::map<std::string, bool> g_seen;
static bool                        g_seenInit = false;
static double                      g_lastScan = 0;

static void ResetSeen ()
{
    g_seen.clear ();
    g_seenInit = false;
}

static void Radar_Tick ()
{
    if ( !game || !game->IsRunning () || !GameReady () || !ThePlayerOrNull () ) return;
    double t = EclGetAccurateTime ();
    if ( t - g_lastScan < 1500 ) return;
    g_lastScan = t;

    std::vector<RiRadarRow> rows;
    RiRadarCollect ( rows );

    std::map<std::string, bool> now;
    for ( size_t i = 0; i < rows.size (); ++i ) {
        now [rows [i].key] = true;
        // After a load or a new game the first look only learns what is already there.
        if ( g_seenInit && !g_seen.count ( rows [i].key ) && rows [i].severity >= RI_SEV_MEDIUM ) {
            std::string line = F ( UT ( "reimagined.leg.daemon_new", "new on the radar: {1}." ), rows [i].reason.c_str () );
            RiDaemonSay ( "leg.radar", line.c_str (), rows [i].severity >= RI_SEV_CRITICAL );
        }
    }
    g_seen.swap ( now );
    g_seenInit = true;
}
RI_REGISTER_TICK ( Radar_Tick );


// === Save block =====================================================================

static void Leg_Save ( FILE *f )         { RiLegGet ().Save ( f ); }
static bool Leg_Load ( FILE *f, int v )  { bool ok = RiLegGet ().Load ( f, v ); ResetSeen (); return ok; }
static void Leg_Reset ()                 { RiLegGet ().Reset (); ResetSeen (); RiNotifyRequestEnsure (); }

RI_REGISTER_SAVE_EXTENSION ( "LEG.state", RI_LEG_VERSION, Leg_Save, Leg_Load, Leg_Reset );


// === Self test ====================================================================

#define CHECKT(cond, ...) do { if ( !(cond) ) { char m [256]; snprintf ( m, sizeof ( m ), __VA_ARGS__ ); report += m; report += ". "; ok = false; } } while (0)

static bool HasRow ( const std::vector<RiRadarRow> &rows, const char *key, int severity = -1 )
{
    for ( size_t i = 0; i < rows.size (); ++i )
        if ( rows [i].key == key && ( severity < 0 || rows [i].severity == severity ) ) return true;
    return false;
}

static bool Contains ( const std::string &text, const char *part )
{
    return text.find ( part ) != std::string::npos;
}

// A populated world: every row state the radar has.
static void SyntheticFacts ( int variant, RiRadarFacts &f )
{
    f = RiRadarFacts ();
    RiRadarFacts::Hot h1 = { "Zeta Corp", 82 }, h2 = { "Kappa Ltd", 47 }, h3 = { "Omega Systems", 26 };
    f.hot.push_back ( h1 ); f.hot.push_back ( h2 ); f.hot.push_back ( h3 );
    f.feds = 66;
    f.finesDue = 1; f.finesDueCredits = 3000; f.finesDueMinutes = 2 * 24 * 60;
    f.cases = 2; f.priors = 2; f.finesPaid = 4100; f.reviewMinutes = 30 * 60;
    f.bannedMinutesLeft = 5 * 24 * 60;
    f.ransomFeds = 1; f.markedCredits = 12000;
    f.bountyMinutesLeft = 6 * 24 * 60; f.bountyBy = "Delta Biotech";
    f.framePlanted = true;
    f.floodMinutesLeft = 200;
    f.threatLabel = "an unknown party";
    switch ( variant ) {
        case 0: f.traced = true; break;
        case 1: f.traceActive = true; f.trackerVersion = 3; f.traceSeconds = 24; break;
        case 2: f.traceActive = true; f.trackerVersion = 2; f.tracePercent = 55; break;
        case 3: f.traceActive = true; f.trackerVersion = 1; f.traceImminent = true; break;
        case 4: f.threatActive = true; f.threatStage = RI_STAGE_RECON; f.threatSigns = RI_SIGN_PROBE | RI_SIGN_MAIL; break;
        case 5: f.threatActive = true; f.threatStage = RI_STAGE_STRIKE; f.threatStrike = RI_STRIKE_INTRUSION; f.intrusionProgress = 0.4; f.intrusionEtaMinutes = 25; break;
        case 6: f.threatActive = true; f.threatStage = RI_STAGE_STRIKE; f.threatStrike = RI_STRIKE_BACKTRACE; f.backtraceHops = 2; break;
        case 7: f.threatActive = true; f.threatStage = RI_STAGE_RECON; f.threatStrike = RI_STRIKE_RAID; f.threatSigns = RI_SIGN_PROXIMITY | RI_SIGN_PROBE; break;
    }
}

// For the screenshot: a busy radar. The variant mixes a trace, an intrusion and everything else.
void RiRadarShowcaseRows ( std::vector<RiRadarRow> &rows )
{
    RiRadarFacts f;
    SyntheticFacts ( 5, f );
    f.traceActive = true; f.trackerVersion = 3; f.traceSeconds = 95;
    RiRadarBuild ( f, rows );
}

static void DropMail ( Player *player, int keep )
{
    while ( player->messages.Size () > keep ) {
        int last = player->messages.Size () - 1;
        delete player->messages.GetData ( last );
        player->messages.RemoveData ( last );
    }
}

bool RiLegibilitySelfTest ( std::string &report )
{
    bool ok = true;
    Player *player = ThePlayerOrNull ();
    if ( !player ) { report += "no player. "; return false; }
    RiLegState saved = RiLegGet ();
    int mails = player->messages.Size ();
    long long hour = RiMarketHourNow ();

    // --- digest: one event of every kind, the printed lines, the leak rules ------------------
    RiLegState &st = RiLegGet ();
    st.Reset ();
    struct { int kind; const char *a, *b; int value; bool yours; const char *expect; } kinds [] = {
        { RI_DG_FALLOUT, "Zeta Corp", "4", -143, true, "Your work at Zeta Corp" },
        { RI_DG_FALLOUT, "Kappa Ltd", "0", -52, false, "Kappa Ltd shares fell 5.2%" },
        { RI_DG_ADMIN, "Omega Systems", "", 0, false, "administration" },
        { RI_DG_LIQUIDATED, "Delta Biotech", "", 0, false, "liquidated" },
        { RI_DG_RESCUED, "Sigma Media", "Gamma Fund", 0, false, "rescued by Gamma Fund" },
        { RI_DG_TAKEOVER, "Rho Energy", "Pi Energy", 0, false, "takeover of Rho Energy" },
        { RI_DG_PANIC, "", "", 0, false, "Panic" },
        { RI_DG_BIGMOVE, "Tau Foods", "", 123, true, "Your Tau Foods shares" },
        { RI_DG_STANDING, "Eta Group", "", -22, false, "thinks worse of you" },
        { RI_DG_SUSPICION, "Nu Defence", "", 61, false, "suspects you" },
        { RI_DG_REGULATOR, "", "", 1, false, "ruled against you" },
        { RI_DG_FEDS, "", "up", 3, false, "building a case" },
        { RI_DG_NOTORIETY, "", "up", 3, false, "getting around" },
        { RI_DG_THREAT, "", "", 1, false, "bounty" },
        { RI_DG_RANSOM, "", "", 0, false, "ransom case" },
        { RI_DG_WRAP, "", "", -18, false, "UPLX index closed down 1.8%" },
    };
    for ( size_t i = 0; i < sizeof ( kinds ) / sizeof ( kinds [0] ); ++i ) {
        RiDigestEvent e;
        e.hour = hour; e.kind = kinds [i].kind; e.a = kinds [i].a; e.b = kinds [i].b; e.value = kinds [i].value; e.yours = kinds [i].yours;
        std::string line = RiDigestLine ( e );
        CHECKT ( Contains ( line, kinds [i].expect ), "digest line for kind %d is '%s', expected '%s'", e.kind, line.c_str (), kinds [i].expect );
        if ( !e.yours && e.kind == RI_DG_FALLOUT ) CHECKT ( !Contains ( line, "Your" ) && !Contains ( line, "you" ), "a hack the world does not attribute names the player: '%s'", line.c_str () );
        st.AddEvent ( e );
    }
    std::vector<int> picked;
    RiDigestPick ( st.events, hour, RI_DIGEST_MAX_LINES, picked );
    CHECKT ( (int) picked.size () == RI_DIGEST_MAX_LINES, "digest picked %d lines of 16 events", (int) picked.size () );
    CHECKT ( !picked.empty () && st.events [picked [0]].kind == RI_DG_LIQUIDATED, "the digest does not lead with the most important event" );
    std::string body = RiDigestBody ( st.events, picked );
    CHECKT ( Contains ( body, "THE DAY IN BRIEF" ) && Contains ( body, "switch this summary off" ), "digest body lacks its header or footer" );
    CHECKT ( RiDigestRun ( true ) && player->messages.Size () == mails + 1, "forcing the digest sent %d mails", player->messages.Size () - mails );

    // A quiet day: nothing but the closing wrap sends nothing.
    st.Reset ();
    RiDigestEvent wrap; wrap.hour = hour; wrap.kind = RI_DG_WRAP; wrap.value = 4;
    st.AddEvent ( wrap );
    CHECKT ( !RiDigestRun ( true ), "a day with only the market wrap sent a mail" );

    // The setting round-trips and the option is the default.
    RiDigestSetEnabled ( false );
    CHECKT ( !RiDigestEnabled (), "digest did not switch off" );
    st.lastDigestHour = -1;
    RiDigestEvent panic; panic.hour = hour; panic.kind = RI_DG_PANIC;
    st.AddEvent ( panic );
    int before = player->messages.Size ();
    CHECKT ( !RiDigestRun ( false ) && player->messages.Size () == before, "the digest was sent while switched off" );
    RiDigestSetEnabled ( true );

    // --- receipts: a hack of the player's, then the market's answer ---------------------------
    st.Reset ();
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *victim = NULL;
    for ( int i = 0; i < market.NumCompanies () && !victim; ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c->IsTrading () && !c->isProtected && !c->rivals [0].empty () ) victim = c;
    }
    if ( !victim ) { report += "no company with rivals to test receipts. "; ok = false; }
    else {
        std::string name = victim->name;
        OnShock ( *victim, RI_SHOCK_SYSTEM_DESTROYED, true, false, NULL );
        CHECKT ( RiReceiptsPending () == 0, "a hack the player did not do left a receipt" );
        OnShock ( *victim, RI_SHOCK_SYSTEM_DESTROYED, true, true, NULL );
        CHECKT ( RiReceiptsPending () == 1, "the player's hack left %d receipts", RiReceiptsPending () );
        int beforeReceipt = player->messages.Size ();
        RiMarketEvent ev;
        ev.type = RI_MEV_HACK_FOLLOWUP; ev.company = name; ev.kind = RI_SHOCK_SYSTEM_DESTROYED; ev.value = -23.4; ev.hour = hour;
        OnWorldEvent ( ev );
        CHECKT ( RiReceiptsPending () == 0 && player->messages.Size () == beforeReceipt + 1, "the market's answer sent %d mails", player->messages.Size () - beforeReceipt );
        CHECKT ( !st.events.empty () && st.events.back ().kind == RI_DG_FALLOUT && st.events.back ().yours, "the digest did not note the player's hack" );
        // The same answer for a hack nobody connects to the player: a digest line, no receipt mail.
        ev.value = -9.9;
        int beforeNpc = player->messages.Size ();
        OnWorldEvent ( ev );
        CHECKT ( player->messages.Size () == beforeNpc && st.events.back ().kind == RI_DG_FALLOUT && !st.events.back ().yours, "an unattributed hack was reported as the player's" );
        ev.value = -0.4;                                    // a shrug is not news
        size_t count = st.events.size ();
        OnWorldEvent ( ev );
        CHECKT ( st.events.size () == count, "a shrug reached the digest" );
    }

    // --- radar: every row state on a populated world ----------------------------------------------
    std::vector<RiRadarRow> rows, all;
    for ( int v = 0; v < 8; ++v ) {
        RiRadarFacts f;
        SyntheticFacts ( v, f );
        RiRadarBuild ( f, rows );
        for ( size_t i = 0; i < rows.size (); ++i ) {
            CHECKT ( !rows [i].reason.empty () && !rows [i].key.empty (), "radar row %d of variant %d is empty", (int) i, v );
            if ( i > 0 ) CHECKT ( rows [i - 1].severity >= rows [i].severity, "radar rows are not sorted by severity" );
        }
        if ( v == 0 ) CHECKT ( HasRow ( rows, "trace", RI_SEV_CRITICAL ), "no 'traced' row" );
        if ( v == 1 ) CHECKT ( HasRow ( rows, "trace", RI_SEV_CRITICAL ), "no v3 trace row" );
        if ( v == 2 ) CHECKT ( HasRow ( rows, "trace", RI_SEV_HIGH ), "no v2 trace row" );
        if ( v == 3 ) CHECKT ( HasRow ( rows, "trace", RI_SEV_CRITICAL ), "no v1 trace row" );
        if ( v == 4 ) CHECKT ( HasRow ( rows, "c1:attack", RI_SEV_HIGH ) && !HasRow ( rows, "c1:raid" ), "no warning-signs row" );
        if ( v == 5 ) CHECKT ( HasRow ( rows, "c1:attack", RI_SEV_CRITICAL ), "no intrusion row" );
        if ( v == 6 ) CHECKT ( HasRow ( rows, "c1:attack", RI_SEV_CRITICAL ), "no backtrace row" );
        if ( v == 7 ) CHECKT ( HasRow ( rows, "c1:raid", RI_SEV_CRITICAL ) && !HasRow ( rows, "c1:attack" ), "no raid row" );
        for ( size_t i = 0; i < rows.size (); ++i ) all.push_back ( rows [i] );
    }
    RiRadarFacts f;
    SyntheticFacts ( 1, f );
    RiRadarBuild ( f, rows );
    const char *keys [] = { "corp:Zeta Corp", "corp:Kappa Ltd", "corp:Omega Systems", "c1:flood", "c1:bounty", "c1:frame", "feds",
                            "fcc:review", "fcc:priors", "fcc:ban", "fine:due", "ransom:feds", "ransom:marked" };
    for ( size_t i = 0; i < sizeof ( keys ) / sizeof ( keys [0] ); ++i ) CHECKT ( HasRow ( rows, keys [i] ), "radar has no row '%s'", keys [i] );
    for ( size_t i = 0; i < rows.size (); ++i )
        if ( rows [i].key == "fcc:review" ) CHECKT ( Contains ( rows [i].eta, "2 d" ), "the regulator review ETA reads '%s'", rows [i].eta.c_str ()  );
    SyntheticFacts ( 0, f );                                    // no tracker: the radar must not know about the trace
    f.traced = false; f.traceActive = true; f.trackerVersion = 0;
    RiRadarBuild ( f, rows );
    CHECKT ( !HasRow ( rows, "trace" ), "the radar reports a trace nobody can see" );
    SyntheticFacts ( 0, f );
    f.threatActive = true; f.threatStage = RI_STAGE_RECON; f.threatStrike = RI_STRIKE_RAID; f.threatSigns = RI_SIGN_PROBE;
    RiRadarBuild ( f, rows );
    CHECKT ( !HasRow ( rows, "c1:raid" ), "a raid was announced before any sign of it" );

    // The same facts through the screen, every row clickable, and the real game state.
    SyntheticFacts ( 5, f );
    RiRadarBuild ( f, rows );
    ok = RiRadarScreenSelfTest ( rows, report ) && ok;
    std::vector<RiRadarRow> real;
    RiRadarCollect ( real );

    // --- save and load -----------------------------------------------------------------------------
    st.Reset ();
    for ( int i = 0; i < 5; ++i ) { RiDigestEvent e; e.hour = hour - i; e.kind = RI_DG_ADMIN + i; e.a = "Company"; e.value = i; st.AddEvent ( e ); }
    RiReceipt r; r.company = "Zeta Corp"; r.kind = 2; r.hour = hour; RiRivalSnap rv; rv.company = "Kappa Ltd"; rv.price100 = 1234; r.rivals.push_back ( rv );
    st.AddReceipt ( r );
    st.digestSetting = 0; st.lastDigestHour = hour - 5;
    TakeSnapshot ( st.snap );
    FILE *tmp = tmpfile ();
    if ( !tmp ) { report += "no temp file. "; ok = false; }
    else {
        st.Save ( tmp );
        rewind ( tmp );
        RiLegState back;
        CHECKT ( back.Load ( tmp, RI_LEG_VERSION ), "the saved digest buffer did not load" );
        CHECKT ( back.events.size () == st.events.size () && back.receipts.size () == 1 && back.receipts [0].rivals.size () == 1 &&
                 back.digestSetting == 0 && back.lastDigestHour == st.lastDigestHour && back.snap.valid, "the digest buffer changed in the round trip" );
        fclose ( tmp );
    }

    RiLegGet () = saved;
    DropMail ( player, mails );
    if ( ok ) report += "legibility OK. ";
    (void) hour;
    return ok;
}
