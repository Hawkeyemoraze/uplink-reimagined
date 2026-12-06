// ReImagined (C1): defensive gameplay, engine side. See defense_game.h.

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/serialise.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/person.h"
#include "world/agent.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/computer/recordbank.h"
#include "world/computer/computerscreen/passwordscreen.h"
#include "world/computer/computerscreen/menuscreen.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "world/computer/computerscreen/logscreen.h"
#include "world/generator/worldgenerator.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/scheduler/eventscheduler.h"
#include "world/scheduler/seizegatewayevent.h"

#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/core/hooks.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/saveext.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/heat/heat_game.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/routes/routes.h"
#include "reimagined/rivals/rivals_game.h"       // ReImagined: named-roster exposure rules shared by every C1 UI
#include "reimagined/stats/lifestats.h"
#include "reimagined/world/worldstate.h"
#include "reimagined/defense/defense_ids.h"
#include "reimagined/defense/defenserules.h"
#include "reimagined/defense/threats.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/bountymission.h"
#include "reimagined/economy/econ_game.h"      // ReImagined (Batch 4): line plans and uplinks

#include "mmgr.h"

#define HW_FIREWALL_PREFIX  "Gateway Firewall"
#define HW_MONITOR          "Intrusion Monitor"
#define HW_BACKUP           "Backup Array"

#define RIVAL_FILE_TOOLKIT  "intrusion_toolkit"
#define RIVAL_FILE_TRACER   "trace_engine"
#define PLANTED_FILE        "sys_cache_77"
#define FRAME_CONVICTION    "Unauthorised systems access"

#define INBOUND_MINUTES     10
#define JUMP_MINUTES        30

// ---- small helpers --------------------------------------------------------------

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL, const char *a4 = NULL )
{
    char buffer [1024];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3, a4 );
    return buffer;
}

static bool GameReady ()
{
    return game && game->IsRunning () && game->GetWorld () && game->GetWorld ()->GetPlayer ();
}

static Player  *ThePlayer ()  { return game->GetWorld ()->GetPlayer (); }
static Gateway &TheGateway () { return game->GetWorld ()->GetPlayer ()->gateway; }

static int Rand ( int range )
{
    return range <= 1 ? 0 : NumberGenerator::RandomNumber ( range );
}

static Computer *ComputerAt ( const char *ip )
{
    VLocation *vl = ip && ip [0] ? game->GetWorld ()->GetVLocation ( (char *) ip ) : NULL;
    return vl ? game->GetWorld ()->GetComputer ( vl->computer ) : NULL;
}

static void SendMail ( const char *from, const std::string &subject, const std::string &body )
{
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

static const char *Informant ()
{
    return UT ( "reimagined.c1.informant", "An informant" );
}

long long RiDefenseNow ()
{
    Date &d = game->GetWorld ()->date;
    long long days = ( (long long) d.GetYear () * 12 + ( d.GetMonth () - 1 ) ) * 30 + ( d.GetDay () - 1 );
    return ( days * 24 + d.GetHour () ) * 60 + d.GetMinute ();
}

// ---- configuration -----------------------------------------------------------------

static RiDefConfig g_config;
static bool        g_configLoaded = false;

static void ConfigFile ( const RiJson &root, const std::string &, int, void * )
{
    g_config.Apply ( root );
}

const RiDefConfig &RiDefenseConfig ()
{
    if ( !g_configLoaded ) {
        g_configLoaded = true;
        g_config = RiDefConfig ();
        RiForEachDataFile ( "data/defense/", ConfigFile, NULL );
    }
    return g_config;
}

// ---- the gateway's hardening ---------------------------------------------------------

int RiDefenseFirewallTier ()
{
    if ( !GameReady () ) return 0;
    int tier = 0;
    LList <char *> &hw = TheGateway ().hardware;
    for ( int i = 0; i < hw.Size (); ++i ) {
        char *name = hw.GetData ( i );
        if ( !name || strncmp ( name, HW_FIREWALL_PREFIX, strlen ( HW_FIREWALL_PREFIX ) ) != 0 ) continue;
        const ComputerUpgrade *cu = GetHardwareUpgrade ( name );
        if ( cu && cu->data > tier ) tier = cu->data;
    }
    return tier > 3 ? 3 : tier;
}

bool RiDefenseOwnsHardware ( const char *name )
{
    return GameReady () && name && TheGateway ().IsHWInstalled ( (char *) name );
}

bool RiDefenseHasIntrusionMonitor () { return RiDefenseOwnsHardware ( HW_MONITOR ); }
bool RiDefenseHasBackupArray ()      { return RiDefenseOwnsHardware ( HW_BACKUP ); }

static bool OwnsAnyDefenseHardware ()
{
    return RiDefenseFirewallTier () > 0 || RiDefenseHasIntrusionMonitor () || RiDefenseHasBackupArray ();
}

bool RiDefenseMonitorUnlocked ()
{
    if ( !GameReady () ) return false;
    const RiDefState &st = RiDefStateGet ();
    return st.threatsSeen > 0 || st.threat.active || !st.log.empty () || OwnsAnyDefenseHardware ();
}

bool RiDefenseBuyHardware ( const char *name, std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    if ( !GameReady () || !name ) return false;
    const ComputerUpgrade *cu = GetHardwareUpgrade ( (char *) name );
    if ( !cu || cu->TYPE != RI_HW_TYPE_DEFENSE ) { *why = UT ( "reimagined.c1.buy_unknown", "That is not on sale." ); return false; }
    if ( RiDefenseOwnsHardware ( name ) ) { *why = UT ( "reimagined.c1.buy_owned", "Already installed." ); return false; }
    if ( strncmp ( name, HW_FIREWALL_PREFIX, strlen ( HW_FIREWALL_PREFIX ) ) == 0 && RiDefenseFirewallTier () >= cu->data ) {
        *why = UT ( "reimagined.c1.buy_not_upgrade", "Your firewall is already this good or better." );
        return false;
    }
    if ( ThePlayer ()->GetBalance () < cu->cost ) { *why = UT ( "reimagined.c1.buy_poor", "You cannot afford that." ); return false; }

    char desc [128];
    UtFormat ( desc, sizeof ( desc ), UT ( "reimagined.c1.buy_statement", "Gateway hardening: {1}" ), name );
    ThePlayer ()->ChangeBalance ( -cu->cost, desc );
    TheGateway ().GiveHardware ( cu->name );
    RiDefStateGet ().AddLog ( RiDefenseNow (), RI_DEFLOG_HARDWARE, name );
    RiStatAdd ( "c1.hardware_bought" );
    return true;
}

// ---- hooks in the original code ------------------------------------------------------

static float g_filterVersion = 0.0f;
static int   g_filterFrames = 0;         // frames since Traffic_Filter last reported in

void RiDefenseNoteFilterRunning ( float version )
{
    g_filterVersion = version;
    g_filterFrames = 0;
}

double RiDefenseBandwidthFactor ()
{
    if ( !GameReady () ) return 1.0;
    const RiDefState &st = RiDefStateGet ();
    if ( st.floodUntil < 0 ) return 1.0;
    int filter = g_filterFrames < 120 ? (int) g_filterVersion : 0;
    return RiEconFloodFactorNow ( RiDefFloodFactor ( RiDefenseFirewallTier (), filter ) );     // ReImagined (Batch 4): line plan and uplinks soften floods
}

bool RiDefenseRefuseRun ( const char *name, float version )
{
    if ( !GameReady () || !name ) return false;
    if ( RiDefStateGet ().FindDamage ( RI_DAMAGE_CORRUPTED, name, version ) < 0 ) return false;
    create_msgbox ( UT ( "reimagined.c1.monitor_title", "GATEWAY MONITOR" ),
                    (char *) F ( UT ( "reimagined.c1.refuse_corrupted", "{1} was corrupted in an attack on your gateway and will not run. Repair it from the Gateway Monitor." ), name ).c_str () );
    return true;
}

// ---- text ----------------------------------------------------------------------------

std::string RiDefenseStrikeName ( int strike )
{
    switch ( strike ) {
        case RI_STRIKE_INTRUSION:   return UT ( "reimagined.c1.strike_intrusion", "Intrusion" );
        case RI_STRIKE_BACKTRACE:   return UT ( "reimagined.c1.strike_backtrace", "Backtrace" );
        case RI_STRIKE_FLOOD:       return UT ( "reimagined.c1.strike_flood", "Flood" );
        case RI_STRIKE_FRAME:       return UT ( "reimagined.c1.strike_frame", "Frame" );
        case RI_STRIKE_BOUNTY:      return UT ( "reimagined.c1.strike_bounty", "Bounty" );
        case RI_STRIKE_RAID:        return UT ( "reimagined.c1.strike_raid", "Raid" );
        default:                    return "";
    }
}

static std::string AttackerKindName ( const char *key )
{
    switch ( RiDefAttackerClass ( key ) ) {
        case RI_ATTACKER_AGENT: return UT ( "reimagined.c1.kind_agent", "a rival agent" );
        case RI_ATTACKER_CORP:  return UT ( "reimagined.c1.kind_corp", "corporate security" );
        case RI_ATTACKER_FEDS:  return UT ( "reimagined.c1.kind_feds", "federal investigators" );
        default:                return UT ( "reimagined.c1.kind_unknown", "an unknown party" );
    }
}

std::string RiDefenseAttackerLabel ()
{
    const RiThreat &t = RiDefStateGet ().threat;
    if ( !t.active ) return "";
    // Companies and the feds sign their work; a rival agent has to be traced.
    bool named = RiDefAttackerClass ( t.attacker.c_str () ) != RI_ATTACKER_AGENT || t.traceLevel >= 2;
    if ( named ) return t.alias;
    if ( t.traceLevel >= 1 || RiDefenseHasIntrusionMonitor () ) return AttackerKindName ( t.attacker.c_str () );
    return UT ( "reimagined.c1.kind_unknown", "an unknown party" );
}

std::string RiDefenseLogText ( const RiDefLog &e )
{
    const char *a = e.arg.c_str ();
    switch ( e.type ) {
        case RI_DEFLOG_PROBE:               return F ( UT ( "reimagined.c1.log_probe", "Port scan from {1}" ), a );
        case RI_DEFLOG_INFORMANT:           return UT ( "reimagined.c1.log_informant", "Warning received from an informant" );
        case RI_DEFLOG_INBOUND:             return UT ( "reimagined.c1.log_inbound", "Inbound trace detected" );
        case RI_DEFLOG_INTRUSION_START:     return F ( UT ( "reimagined.c1.log_intrusion_start", "INTRUSION: inbound connection from {1}" ), a );
        case RI_DEFLOG_INTRUSION_BLOCKED:   return UT ( "reimagined.c1.log_intrusion_blocked", "Intruder disconnected" );
        case RI_DEFLOG_INTRUSION_LANDED:    return UT ( "reimagined.c1.log_intrusion_landed", "Intruder finished and left" );
        case RI_DEFLOG_FILE_LOST:           return F ( UT ( "reimagined.c1.log_file_lost", "File taken: {1}" ), a );
        case RI_DEFLOG_CORRUPTED:           return F ( UT ( "reimagined.c1.log_corrupted", "Software corrupted: {1}" ), a );
        case RI_DEFLOG_FLOOD_START:         return UT ( "reimagined.c1.log_flood", "FLOOD: junk traffic is choking the modem" );
        case RI_DEFLOG_FLOOD_END:           return UT ( "reimagined.c1.log_flood_end", "Flood over, bandwidth restored" );
        case RI_DEFLOG_BACKTRACE_START:     return UT ( "reimagined.c1.log_backtrace_start", "BACKTRACE: someone is walking your last route" );
        case RI_DEFLOG_BACKTRACE_HOP:       return F ( UT ( "reimagined.c1.log_backtrace_hop", "Backtrace passed {1}" ), a );
        case RI_DEFLOG_BACKTRACE_STOPPED:   return F ( UT ( "reimagined.c1.log_backtrace_stopped", "Backtrace lost the trail at {1}" ), a );
        case RI_DEFLOG_BACKTRACE_LANDED:    return UT ( "reimagined.c1.log_backtrace_landed", "Backtrace reached your gateway" );
        case RI_DEFLOG_FRAME_PLANTED:       return UT ( "reimagined.c1.log_frame_planted", "FRAME: a record was planted in your name" );
        case RI_DEFLOG_FRAME_CLEARED:       return UT ( "reimagined.c1.log_frame_cleared", "Planted record is gone" );
        case RI_DEFLOG_FRAME_STUCK:         return UT ( "reimagined.c1.log_frame_stuck", "Planted record was picked up by the authorities" );
        case RI_DEFLOG_BOUNTY_POSTED:       return F ( UT ( "reimagined.c1.log_bounty_posted", "BOUNTY: {1} is paying for your identity" ), a );
        case RI_DEFLOG_BOUNTY_TAKEN:        return F ( UT ( "reimagined.c1.log_bounty_taken", "Bounty taken by {1}" ), a );
        case RI_DEFLOG_BOUNTY_GONE:         return UT ( "reimagined.c1.log_bounty_gone", "Bounty withdrawn" );
        case RI_DEFLOG_REPAIR_START:        return F ( UT ( "reimagined.c1.log_repair_start", "Repair started: {1}" ), a );
        case RI_DEFLOG_REPAIR_DONE:         return F ( UT ( "reimagined.c1.log_repair", "Repaired: {1}" ), a );
        case RI_DEFLOG_RESTORED:            return F ( UT ( "reimagined.c1.log_restored", "Restored from backup: {1}" ), a );
        case RI_DEFLOG_BACKUP:              return UT ( "reimagined.c1.log_backup", "Nightly backup taken" );
        case RI_DEFLOG_TRACED:              return F ( UT ( "reimagined.c1.log_traced", "Counter-trace: {1}" ), a );
        case RI_DEFLOG_FEUD_OVER:           return F ( UT ( "reimagined.c1.log_feud_over", "{1} has lost their tools and given up" ), a );
        case RI_DEFLOG_RIVAL_JAILED:        return F ( UT ( "reimagined.c1.log_rival_jailed", "{1} was arrested" ), a );
        case RI_DEFLOG_SCAN_CLEAN:          return UT ( "reimagined.c1.log_scan_clean", "Gateway scan: clean" );
        case RI_DEFLOG_SCAN_FOUND:          return F ( UT ( "reimagined.c1.log_scan_found", "Gateway scan: {1}" ), a );
        case RI_DEFLOG_HARDWARE:            return F ( UT ( "reimagined.c1.log_hardware", "Installed: {1}" ), a );
        case RI_DEFLOG_PROXIMITY:           return UT ( "reimagined.c1.log_proximity", "Motion near your gateway" );
        case RI_DEFLOG_RAID:                return UT ( "reimagined.c1.log_raid", "RAID: federal agents are on their way to your gateway" );
        case RI_DEFLOG_RAID_OFF:            return UT ( "reimagined.c1.log_raid_off", "The federal raid was called off" );
        case RI_DEFLOG_BOUNTY_SELF:         return F ( UT ( "reimagined.c1.log_bounty_self", "{1} noticed who took their bounty" ), a );
        default:                            return a;
    }
}

// ---- state queries -----------------------------------------------------------------

bool RiDefenseUnderAttack ()
{
    const RiThreat &t = RiDefStateGet ().threat;
    return t.active && t.stage == RI_STAGE_STRIKE;
}

bool RiDefenseInboundTrace ()
{
    if ( !GameReady () ) return false;
    const RiDefState &st = RiDefStateGet ();
    if ( st.threat.active && st.threat.stage == RI_STAGE_STRIKE &&
         ( st.threat.strike == RI_STRIKE_INTRUSION || st.threat.strike == RI_STRIKE_BACKTRACE ) ) return true;
    return st.inboundUntil >= 0 && RiDefenseNow () < st.inboundUntil;
}

int RiDefenseThreatLevel ()
{
    const RiDefState &st = RiDefStateGet ();
    int level = RiDefThreatLevel ( RiHeatNotoriety () );
    if ( st.threat.active && level < RI_THREATLEVEL_INTEREST ) level = RI_THREATLEVEL_INTEREST;
    if ( st.threat.active && st.threat.stage == RI_STAGE_STRIKE ) level = RI_THREATLEVEL_HOSTILE;
    return level;
}

// ---- starting and ending a threat ----------------------------------------------------

static std::string AliasFor ( const char *key )
{
    std::string name = RiHeatName ( key );
    switch ( RiDefAttackerClass ( key ) ) {
        case RI_ATTACKER_AGENT: {
            Person *p = game->GetWorld ()->GetPerson ( (char *) name.c_str () );
            if ( p && p->GetOBJECTID () == OID_AGENT && ( (Agent *) p )->handle [0] ) return ( (Agent *) p )->handle;
            return name;
        }
        case RI_ATTACKER_CORP:  return F ( UT ( "reimagined.c1.alias_corp", "{1} security" ), name.c_str () );
        case RI_ATTACKER_FEDS:  return UT ( "reimagined.c1.alias_feds", "Federal investigators" );
        default:                return name;
    }
}

static bool GatewayHasLoot ()
{
    DataBank &db = TheGateway ().databank;
    for ( int i = 0; i < db.GetDataSize (); ++i ) if ( db.GetDataFile ( i ) ) return true;
    return false;
}

bool RiDefenseStartThreat ( const char *heatkey, int strike, bool shortWarning )
{
    if ( !GameReady () || !heatkey ) return false;
    RiDefState &st = RiDefStateGet ();
    if ( st.threat.active ) return false;
    int cls = RiDefAttackerClass ( heatkey );
    if ( cls < 0 ) return false;
    const RiDefConfig &cfg = RiDefenseConfig ();

    if ( strike == RI_STRIKE_NONE ) {
        RiDefGatewayFacts facts;
        facts.modemSlowest = TheGateway ().GetBandwidth () <= 1;
        facts.hasLoot = GatewayHasLoot ();
        facts.hasRoute = RiRouteLast ().size () >= 2;
        facts.attackerHeat = RiHeatGet ( heatkey );
        strike = RiDefPickStrike ( cfg, cls, facts, Rand ( 10000 ) );
        if ( strike == RI_STRIKE_BOUNTY && st.bountyUntil >= 0 ) strike = RI_STRIKE_BACKTRACE;
        if ( strike == RI_STRIKE_FRAME && st.framePlantedAt >= 0 ) strike = RI_STRIKE_FLOOD;
    }
    if ( strike < 0 || strike >= RI_STRIKE_COUNT ) return false;

    long long now = RiDefenseNow ();
    RiThreat &t = st.threat;
    t.Clear ();
    t.active = true;
    t.attacker = heatkey;
    t.alias = AliasFor ( heatkey );
    t.strike = strike;
    t.stage = RI_STAGE_RECON;
    t.reconStart = now;
    // A known gateway address or a bounty hunter with the route in hand means
    // the shortest warning the rules allow, never none.
    double roll = ( shortWarning || st.gatewayKnown ) ? 0.0 : Rand ( 1000 ) / 1000.0;
    t.warningMinutes = RiDefWarningMinutes ( cfg, roll, RiDiff ( "c1_warning" ), RiDefenseHasIntrusionMonitor () );
    if ( strike == RI_STRIKE_RAID ) t.warningMinutes = RiDefRaidWarningMinutes ( cfg, t.warningMinutes, RiDiff ( "c1_warning" ) );
    t.strikeAt = now + t.warningMinutes;
    st.gatewayKnown = false;

    char ip [32];
    UplinkSnprintf ( ip, sizeof ( ip ), "%d.%d.%d.%d", Rand ( 1000 ), Rand ( 1000 ), Rand ( 1000 ), Rand ( 1000 ) );
    t.probeAddress = ip;

    if ( cls == RI_ATTACKER_AGENT ) st.TouchRival ( heatkey, t.alias.c_str () )->encounters++;
    st.threatsSeen++;
    RiStatAdd ( "c1.threats" );
    printf ( "ReImagined: C1 threat started by %s (%s), strike in %d game minutes\n", heatkey, RiDefenseStrikeName ( strike ).c_str (), t.warningMinutes );
    return true;
}

static void EndThreat ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    st.threat.Clear ();
    st.lastThreatEnd = now;
}

// ---- warning signs -------------------------------------------------------------------

static void ShowSign ( int sign, long long now )
{
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    if ( !sign || ( t.signs & sign ) ) return;

    switch ( sign ) {

        case RI_SIGN_PROBE:
            st.AddLog ( now, RI_DEFLOG_PROBE, t.probeAddress.c_str () );
            RiDaemonSay ( "c1.probe", UT ( "reimagined.c1.daemon_probe", "someone just rattled the gateway's ports. that was not us." ) );
            break;

        case RI_SIGN_PROXIMITY:
            TheGateway ().IncrementProximity ( 1 );
            st.AddLog ( now, RI_DEFLOG_PROXIMITY );
            RiDaemonSay ( "c1.proximity", UT ( "reimagined.c1.daemon_proximity", "someone is standing outside the building that holds our gateway. just standing." ), true );
            break;

        case RI_SIGN_MAIL:
            if ( t.strike == RI_STRIKE_RAID )
                SendMail ( Informant (), UT ( "reimagined.c1.mail_raid_subject", "They are coming for your gateway" ),
                           F ( UT ( "reimagined.c1.mail_raid_body", "The federal task force has a warrant with your handle on it, {1}, and a street address to go with it. They will be at your gateway within hours.\n\nIf they take it with your files on it, you are finished. Destroy it before they get there (Gateway Self Destruct) or move to a new one, and they will find nothing.\n\nI will not be writing again." ), ThePlayer ()->handle ) );
            else if ( t.strike == RI_STRIKE_FRAME )
                SendMail ( Informant (), UT ( "reimagined.c1.mail_frame_subject", "Your name came up at the GCD" ),
                           F ( UT ( "reimagined.c1.mail_frame_body", "Somebody with access to the Global Criminal Database is preparing an entry under your name, {1}.\n\nIf it appears, remove it before the authorities read it. You have a few days at most." ), ThePlayer ()->handle ) );
            else if ( t.strike == RI_STRIKE_BOUNTY )
                SendMail ( Informant (), UT ( "reimagined.c1.mail_bounty_subject", "There is a price on your handle" ),
                           F ( UT ( "reimagined.c1.mail_bounty_body", "{1} is about to pay for the identity of the agent who hit them. That is you, {2}.\n\nAgents will take that contract. Clean the logs on your last route and keep your head down until they lose interest." ), RiHeatName ( t.attacker.c_str () ).c_str (), ThePlayer ()->handle ) );
            else
                SendMail ( Informant (), UT ( "reimagined.c1.mail_informant_subject", "Someone is asking about you" ),
                           F ( UT ( "reimagined.c1.mail_informant_body", "Someone is asking around about an agent with your handle, {1}. They were told where you have been working.\n\nExpect a visit to your gateway. Check the Gateway Monitor, clean up your last route and be ready." ), ThePlayer ()->handle ) );
            st.AddLog ( now, RI_DEFLOG_INFORMANT );
            break;

        case RI_SIGN_INBOUND:
            st.inboundUntil = now + INBOUND_MINUTES;
            st.AddLog ( now, RI_DEFLOG_INBOUND );
            RiDaemonSay ( "c1.inbound", UT ( "reimagined.c1.daemon_inbound", "inbound trace on our gateway. they are close." ), true );
            break;

        case RI_SIGN_NOTICE:
            st.AddLog ( now, RI_DEFLOG_BOUNTY_POSTED, RiHeatName ( t.attacker.c_str () ).c_str () );
            RiDaemonSay ( "c1.bounty", UT ( "reimagined.c1.daemon_bounty", "a company is shopping for your name. flattering, in a way." ) );
            break;
    }

    t.signs |= sign;
    RiStatAdd ( "c1.signs_seen" );
}

// ---- damage --------------------------------------------------------------------------

static RiDefFile FileOf ( Data *d )
{
    RiDefFile f;
    f.title = d->title;
    f.type = d->TYPE;
    f.size = d->size;
    f.encrypted = d->encrypted;
    f.compressed = d->compressed;
    f.softwareType = d->softwareTYPE;
    f.version = d->version;
    return f;
}

static bool IsDefenseTool ( const char *title )
{
    return strcmp ( title, "Counter_Trace" ) == 0 || strcmp ( title, "Traffic_Filter" ) == 0 || strcmp ( title, "Gateway_Scan" ) == 0;
}

// Takes one data file (never a program) from the gateway. False if there is none.
static bool TakeFile ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    DataBank &db = TheGateway ().databank;
    std::vector<int> candidates;
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && d->TYPE != DATATYPE_PROGRAM && strcmp ( d->title, PLANTED_FILE ) != 0 ) candidates.push_back ( i );
    }
    if ( candidates.empty () ) return false;
    int index = candidates [ Rand ( (int) candidates.size () ) ];
    Data *d = db.GetDataFile ( index );
    RiDefDamage dmg;
    dmg.type = RI_DAMAGE_LOST;
    dmg.file = FileOf ( d );
    st.damage.push_back ( dmg );
    st.AddLog ( now, RI_DEFLOG_FILE_LOST, d->title );
    db.RemoveDataFile ( index );
    RiStatAdd ( "c1.files_lost" );
    return true;
}

static bool CorruptSoftware ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    DataBank &db = TheGateway ().databank;
    std::vector<int> candidates;
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( !d || d->TYPE != DATATYPE_PROGRAM || IsDefenseTool ( d->title ) ) continue;
        if ( st.FindDamage ( RI_DAMAGE_CORRUPTED, d->title, d->version ) >= 0 ) continue;
        candidates.push_back ( i );
    }
    if ( candidates.empty () ) return false;
    Data *d = db.GetDataFile ( candidates [ Rand ( (int) candidates.size () ) ] );
    RiDefDamage dmg;
    dmg.type = RI_DAMAGE_CORRUPTED;
    dmg.file = FileOf ( d );
    st.damage.push_back ( dmg );
    st.AddLog ( now, RI_DEFLOG_CORRUPTED, d->title );
    return true;
}

static void PlantFile ()
{
    RiDefState &st = RiDefStateGet ();
    DataBank &db = TheGateway ().databank;
    if ( st.plantedFile || db.ContainsData ( (char *) PLANTED_FILE ) ) return;
    Data *d = new Data ();
    d->SetTitle ( (char *) PLANTED_FILE );
    d->SetDetails ( DATATYPE_DATA, 1, 0, 0 );
    if ( db.PutData ( d ) ) st.plantedFile = true;
    else delete d;
}

static int ShopPrice ( const char *title, float version )
{
    int n = RiGameDataSoftwareCount ();
    const ComputerUpgrade *table = RiGameDataSoftware ();
    int fallback = 0;
    for ( int i = 0; i < n; ++i ) {
        if ( strcmp ( table [i].name, title ) != 0 ) continue;
        if ( (float) table [i].data == version ) return table [i].cost;
        fallback = table [i].cost;
    }
    return fallback;
}

int RiDefenseRepairCost ( int index )
{
    const RiDefState &st = RiDefStateGet ();
    if ( !GameReady () || index < 0 || index >= (int) st.damage.size () ) return -1;
    const RiDefDamage &d = st.damage [index];
    if ( d.repairDoneAt >= 0 ) return -1;
    if ( d.type == RI_DAMAGE_LOST ) return RiDefenseHasBackupArray () ? 0 : -1;
    return RiDefRepairCost ( RiDefenseConfig (), ShopPrice ( d.file.title.c_str (), d.file.version ), RiDefenseHasBackupArray () );
}

bool RiDefenseRepair ( int index, std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    RiDefState &st = RiDefStateGet ();
    if ( !GameReady () || index < 0 || index >= (int) st.damage.size () ) return false;
    RiDefDamage &d = st.damage [index];
    long long now = RiDefenseNow ();

    if ( d.repairDoneAt >= 0 ) { *why = UT ( "reimagined.c1.repair_running", "That repair is already running." ); return false; }

    if ( d.type == RI_DAMAGE_LOST ) {
        if ( !RiDefenseHasBackupArray () ) { *why = UT ( "reimagined.c1.repair_no_backup", "Lost files can only be restored from a Backup Array." ); return false; }
        bool inBackup = false;
        for ( size_t i = 0; i < st.backup.size (); ++i ) if ( st.backup [i].title == d.file.title ) inBackup = true;
        if ( !inBackup ) { *why = UT ( "reimagined.c1.repair_not_in_backup", "That file is newer than the last nightly backup." ); return false; }
        Data *data = new Data ();
        data->SetTitle ( (char *) d.file.title.c_str () );
        data->SetDetails ( d.file.type, d.file.size, d.file.encrypted, d.file.compressed, d.file.version, d.file.softwareType );
        if ( !TheGateway ().databank.PutData ( data ) ) {
            delete data;
            *why = UT ( "reimagined.c1.repair_no_room", "There is no room in the memory banks for that file." );
            return false;
        }
        st.AddLog ( now, RI_DEFLOG_RESTORED, d.file.title.c_str () );
        st.damage.erase ( st.damage.begin () + index );
        RiStatAdd ( "c1.repairs" );
        return true;
    }

    int cost = RiDefenseRepairCost ( index );
    if ( cost > ThePlayer ()->GetBalance () ) { *why = UT ( "reimagined.c1.repair_poor", "You cannot afford that repair." ); return false; }
    if ( cost > 0 ) {
        char desc [128];
        UtFormat ( desc, sizeof ( desc ), UT ( "reimagined.c1.repair_statement", "Software repair: {1}" ), d.file.title.c_str () );
        ThePlayer ()->ChangeBalance ( -cost, desc );
    }
    d.repairDoneAt = now + RiDefenseConfig ().repairMinutes;
    st.AddLog ( now, RI_DEFLOG_REPAIR_START, d.file.title.c_str () );
    return true;
}

// ---- the rival's gateway (counter-hack) --------------------------------------------------

static std::string CaseNotesTitle ( const RiRival &r )
{
    std::string t = "casenotes_" + r.alias;
    for ( size_t i = 0; i < t.size (); ++i ) if ( t [i] == ' ' ) t [i] = '_';
    if ( t.size () > SIZE_DATA_TITLE - 1 ) t.resize ( SIZE_DATA_TITLE - 1 );
    return t;
}

static void AddFile ( Computer *comp, const char *title, int type, int size )
{
    Data *d = new Data ();
    d->SetTitle ( (char *) title );
    d->SetDetails ( type, size, 0, 0 );
    if ( !comp->databank.PutData ( d ) ) delete d;
}

// Creates "<alias>'s Gateway" and gives the player the link. Idempotent.
static void RevealRivalGateway ( RiRival &r )
{
    if ( !r.ip.empty () && ComputerAt ( r.ip.c_str () ) ) return;

    std::string name = F ( UT ( "reimagined.c1.rival_gateway_name", "{1}'s Gateway" ), r.alias.c_str () );
    if ( name.size () > 60 ) name.resize ( 60 );
    Computer *existing = game->GetWorld ()->GetComputer ( (char *) name.c_str () );
    if ( existing ) { r.ip = existing->ip; ThePlayer ()->GiveLink ( existing->ip ); return; }

    char owner [SIZE_PERSON_NAME];
    UplinkStrncpy ( owner, RiHeatName ( r.key.c_str () ).c_str (), sizeof ( owner ) );
    if ( !game->GetWorld ()->GetCompany ( owner ) ) game->GetWorld ()->CreateCompany ( owner );

    VLocation *vl = WorldGenerator::GenerateLocation ();
    vl->SetListed ( false );

    Computer *comp = new Computer ();
    comp->SetTYPE ( COMPUTER_TYPE_UNKNOWN );
    comp->SetName ( (char *) name.c_str () );
    comp->SetCompanyName ( owner );
    comp->SetTraceSpeed ( 5 );
    comp->SetTraceAction ( COMPUTER_TRACEACTION_DISCONNECT );
    comp->SetIsTargetable ( false );
    comp->SetIP ( vl->ip );
    comp->databank.SetSize ( 24 );

    PasswordScreen *ps = new PasswordScreen ();
    ps->SetMainTitle ( (char *) name.c_str () );
    ps->SetSubTitle ( UT ( "reimagined.c1.rival_login", "Private system. Enter password" ) );
    ps->SetPassword ( (char *) "ghostwalk" );
    ps->SetDifficulty ( 150 );
    ps->SetNextPage ( 1 );
    comp->AddComputerScreen ( ps, 0 );

    MenuScreen *ms = new MenuScreen ();
    ms->SetMainTitle ( (char *) name.c_str () );
    ms->SetSubTitle ( UT ( "reimagined.c1.rival_menu", "Main menu" ) );
    ms->AddOption ( UT ( "reimagined.c1.rival_files", "File Server" ), UT ( "reimagined.c1.rival_files_tip", "Access the file server" ), 2 );
    ms->AddOption ( UT ( "reimagined.c1.rival_logs", "View logs" ), UT ( "reimagined.c1.rival_logs_tip", "View the access logs on this system" ), 3 );
    comp->AddComputerScreen ( ms, 1 );

    GenericScreen *fs = new GenericScreen ();
    fs->SetScreenType ( SCREEN_FILESERVERSCREEN );
    fs->SetMainTitle ( (char *) name.c_str () );
    fs->SetSubTitle ( UT ( "reimagined.c1.rival_files", "File Server" ) );
    fs->SetNextPage ( 1 );
    comp->AddComputerScreen ( fs, 2 );

    LogScreen *ls = new LogScreen ();
    ls->SetTARGET ( LOGSCREEN_TARGET_ACCESSLOGS );
    ls->SetMainTitle ( (char *) name.c_str () );
    ls->SetSubTitle ( UT ( "reimagined.c1.rival_logs_title", "Access Logs" ) );
    ls->SetNextPage ( 1 );
    comp->AddComputerScreen ( ls, 3 );

    AddFile ( comp, RIVAL_FILE_TOOLKIT, DATATYPE_PROGRAM, 4 );
    AddFile ( comp, RIVAL_FILE_TRACER, DATATYPE_PROGRAM, 3 );
    AddFile ( comp, CaseNotesTitle ( r ).c_str (), DATATYPE_DATA, 2 );

    game->GetWorld ()->CreateComputer ( comp );

    r.ip = vl->ip;
    ThePlayer ()->GiveLink ( vl->ip );
}

bool RiDefenseHasCaseNotes ( int index )
{
    RiDefState &st = RiDefStateGet ();
    if ( !GameReady () || index < 0 || index >= (int) st.rivals.size () ) return false;
    return TheGateway ().databank.ContainsData ( (char *) CaseNotesTitle ( st.rivals [index] ).c_str () );
}

std::string RiDefenseLearnRivalIp ( const char *agentName )
{
    if ( !agentName || !GameReady () ) return "";
    RiRival *r = RiDefStateGet ().FindRival ( RiHeatKey ( RI_HEAT_KIND_AGENT, agentName ).c_str () );
    if ( !r || r->jailed || r->feudOver ) return "";
    RevealRivalGateway ( *r );
    return r->ip;
}

// ReImagined (COVERUP): the fall guy's gateway. Unlike LearnRivalIp this also works for an agent
// who never attacked the player: they become a known rival and their gateway is created.
std::string RiDefenseRivalGateway ( const char *agentName, const char *alias )
{
    if ( !agentName || !agentName [0] || !GameReady () ) return "";
    RiRival *r = RiDefStateGet ().TouchRival ( RiHeatKey ( RI_HEAT_KIND_AGENT, agentName ).c_str (), alias && alias [0] ? alias : agentName );
    if ( !r || r->jailed ) return "";
    RevealRivalGateway ( *r );
    return r->ip;
}

static void StandDown ( const RiRival &r, long long now )
{
    RiDefState &st = RiDefStateGet ();
    if ( st.threat.active && st.threat.attacker == r.key ) {
        if ( st.floodUntil >= 0 && st.threat.strike == RI_STRIKE_FLOOD ) { st.floodUntil = -1; st.AddLog ( now, RI_DEFLOG_FLOOD_END ); }
        EndThreat ( now );
    }
}

bool RiDefenseReportRival ( int index, std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    RiDefState &st = RiDefStateGet ();
    if ( !GameReady () || index < 0 || index >= (int) st.rivals.size () ) return false;
    RiRival &r = st.rivals [index];
    if ( !RiRivalsAllowDefenseReport ( r.key.c_str (), why ) ) return false; // ReImagined: only the designated named rival can be exposed
    if ( r.jailed ) { *why = UT ( "reimagined.c1.report_already", "They are already in jail." ); return false; }
    if ( !RiDefenseHasCaseNotes ( index ) ) { *why = UT ( "reimagined.c1.report_no_notes", "You need a copy of their case notes on your gateway first." ); return false; }

    long long now = RiDefenseNow ();
    Person *p = game->GetWorld ()->GetPerson ( (char *) RiHeatName ( r.key.c_str () ).c_str () );
    if ( p && p != (Person *) ThePlayer () ) p->SetStatus ( PERSON_STATUS_INJAIL );
    r.jailed = true;
    RiHeatSet ( r.key.c_str (), 0 );
    StandDown ( r, now );
    st.AddLog ( now, RI_DEFLOG_RIVAL_JAILED, r.alias.c_str () );
    RiMarketPostNews ( RI_NEWS_WORLD_EVENT, NULL,
                       F ( UT ( "reimagined.c1.news_jailed_headline", "Agent '{1}' arrested" ), r.alias.c_str () ),
                       F ( UT ( "reimagined.c1.news_jailed_body", "Federal agents have arrested the hacker known as '{1}' after an anonymous source handed over the suspect's own case notes.\n\nThe notes describe a string of attacks on the systems of other freelance agents." ), r.alias.c_str () ) );
    RiDaemonSay ( "c1.jailed", UT ( "reimagined.c1.daemon_jailed", "return to sender. they will not be bothering us from a cell." ) );
    RiStatAdd ( "c1.rivals_jailed" );
    return true;
}

static void CheckRivals ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    for ( size_t i = 0; i < st.rivals.size (); ++i ) {
        RiRival &r = st.rivals [i];
        if ( r.ip.empty () || r.jailed || r.feudOver ) continue;
        Computer *comp = ComputerAt ( r.ip.c_str () );
        if ( !comp ) continue;
        if ( comp->databank.ContainsData ( (char *) RIVAL_FILE_TOOLKIT ) || comp->databank.ContainsData ( (char *) RIVAL_FILE_TRACER ) ) continue;
        r.feudOver = true;
        RiHeatSet ( r.key.c_str (), RiHeatGet ( r.key.c_str () ) / 2 );
        StandDown ( r, now );
        st.AddLog ( now, RI_DEFLOG_FEUD_OVER, r.alias.c_str () );
        RiDaemonSay ( "c1.feud_over", UT ( "reimagined.c1.daemon_feud_over", "their toolkit is gone. hard to hunt anyone with empty hands." ) );
        RiStatAdd ( "c1.feuds_ended" );
    }
}

// ---- Counter_Trace, Gateway_Scan, Disconnect ---------------------------------------------

int RiDefenseCounterTrace ( float version, double work )
{
    if ( !GameReady () ) return -1;
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    bool traceable = t.active && ( t.stage == RI_STAGE_STRIKE || ( t.signs & RI_SIGN_INBOUND ) ) &&
                     ( t.strike == RI_STRIKE_INTRUSION || t.strike == RI_STRIKE_BACKTRACE );
    if ( !traceable ) return -1;
    int best = RiDefCounterTraceLevel ( version );
    if ( t.traceLevel >= best ) return t.traceLevel;

    t.traceProgress += work;
    if ( t.traceProgress < 1.0 ) return t.traceLevel;
    t.traceProgress = 0.0;
    t.traceLevel++;
    long long now = RiDefenseNow ();

    if ( t.traceLevel == 1 )
        st.AddLog ( now, RI_DEFLOG_TRACED, AttackerKindName ( t.attacker.c_str () ).c_str () );
    else if ( t.traceLevel == 2 )
        st.AddLog ( now, RI_DEFLOG_TRACED, t.alias.c_str () );
    else if ( t.traceLevel == 3 ) {
        if ( RiDefAttackerClass ( t.attacker.c_str () ) == RI_ATTACKER_AGENT ) {
            RiRival *r = st.TouchRival ( t.attacker.c_str (), t.alias.c_str () );
            RevealRivalGateway ( *r );
            st.AddLog ( now, RI_DEFLOG_TRACED, r->ip.c_str () );
            SendMail ( UT ( "reimagined.c1.tool_countertrace_from", "Counter Trace" ),
                       F ( UT ( "reimagined.c1.tool_countertrace_subject", "Attacker located: {1}" ), r->alias.c_str () ),
                       F ( UT ( "reimagined.c1.tool_countertrace_body", "The connection attacking your gateway ends at {1} ({2}).\n\nThe address was added to your links. Their tools are on that machine, and so are their notes on you. Delete the tools and they are finished; copy the notes and you can hand them to the authorities from the Gateway Monitor." ), r->ip.c_str (), r->alias.c_str () ) );
        }
        else
            st.AddLog ( now, RI_DEFLOG_TRACED, t.alias.c_str () );
    }
    RiStatAdd ( "c1.counter_traces" );
    return t.traceLevel;
}

bool RiDefenseFrameStanding ()
{
    return GameReady () && RiDefStateGet ().framePlantedAt >= 0;
}

int RiDefenseGatewayScan ()
{
    if ( !GameReady () ) return 0;
    RiDefState &st = RiDefStateGet ();
    long long now = RiDefenseNow ();
    int found = 0;
    for ( size_t i = 0; i < st.damage.size (); ++i ) if ( st.damage [i].type == RI_DAMAGE_CORRUPTED ) ++found;
    if ( found > 0 ) {
        char n [16];
        UplinkSnprintf ( n, sizeof ( n ), "%d", found );
        st.AddLog ( now, RI_DEFLOG_SCAN_FOUND, F ( UT ( "reimagined.c1.scan_corrupted", "{1} corrupted program(s)" ), n ).c_str () );
    }
    DataBank &db = TheGateway ().databank;
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && strcmp ( d->title, PLANTED_FILE ) == 0 ) {
            db.RemoveDataFile ( i );
            st.AddLog ( now, RI_DEFLOG_SCAN_FOUND, UT ( "reimagined.c1.scan_planted", "planted file removed" ) );
            ++found;
            break;
        }
    }
    st.plantedFile = false;
    if ( found == 0 ) st.AddLog ( now, RI_DEFLOG_SCAN_CLEAN );
    return found;
}

bool RiDefenseDisconnectIntruder ( std::string *why )
{
    std::string dummy;
    if ( !why ) why = &dummy;
    if ( !GameReady () ) return false;
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    if ( !t.active || t.stage != RI_STAGE_STRIKE || t.strike != RI_STRIKE_INTRUSION ) {
        *why = UT ( "reimagined.c1.disconnect_nobody", "Nobody is connected to your gateway." );
        return false;
    }
    if ( !RiDefCanDisconnect ( RiDefenseFirewallTier () ) ) {
        *why = UT ( "reimagined.c1.disconnect_no_firewall", "You need a Gateway Firewall to throw an intruder out." );
        return false;
    }
    long long now = RiDefenseNow ();
    st.AddLog ( now, RI_DEFLOG_INTRUSION_BLOCKED );
    RiDaemonSay ( "c1.blocked", UT ( "reimagined.c1.daemon_blocked", "door shut in their face. nicely done." ) );
    RiStatAdd ( "c1.intrusions_blocked" );
    EndThreat ( now );
    return true;
}

// ---- strikes -------------------------------------------------------------------------

static bool NodeHasPlayerLog ( const char *ip )
{
    Computer *comp = ComputerAt ( ip );
    if ( !comp ) return false;
    for ( int i = 0; i < comp->logbank.logs.Size (); ++i ) {
        if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *log = comp->logbank.logs.GetData ( i );
        if ( !log || log->TYPE == LOG_TYPE_DELETED || log->TYPE == LOG_TYPE_NONE ) continue;
        if ( strcmp ( log->fromname, "PLAYER" ) == 0 ) return true;
    }
    return false;
}

// The nodes a backtrace walks: the last route without the gateway itself, target end first.
static std::vector<std::string> BacktraceNodes ()
{
    std::vector<std::string> nodes;
    const std::vector<std::string> &route = RiRouteLast ();
    for ( int i = (int) route.size () - 1; i >= 1; --i ) nodes.push_back ( route [i] );
    return nodes;
}

static void BacktraceLanded ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    st.AddLog ( now, RI_DEFLOG_BACKTRACE_LANDED );
    st.gatewayKnown = true;
    RiStatAdd ( "c1.strikes_taken" );

    int cls = RiDefAttackerClass ( t.attacker.c_str () );
    Company *company = cls == RI_ATTACKER_CORP ? game->GetWorld ()->GetCompany ( (char *) RiHeatName ( t.attacker.c_str () ).c_str () )
                     : ( cls == RI_ATTACKER_FEDS ? game->GetWorld ()->GetCompany ( (char *) "Government" ) : NULL );
    if ( company ) {
        // Corporate and federal heat turns into the vanilla fine.
        int heat = RiHeatGet ( t.attacker.c_str () );
        int amount = 1000 + heat * 40;
        Date due;
        due.SetDate ( &( game->GetWorld ()->date ) );
        due.AdvanceMinute ( TIME_TOPAYLEGALFINE );
        due.SetDate ( 0, 0, 0, due.GetDay (), due.GetMonth (), due.GetYear () );
        char reason [200];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c1.fine_reason", "Your connection was traced back to your gateway after unauthorised access to systems of {1}." ), company->name );
        Mission *fine = MissionGenerator::Generate_PayFine ( ThePlayer (), company, amount, &due, reason );
        if ( fine ) ThePlayer ()->GiveMission ( fine );
        RiHeatSet ( t.attacker.c_str (), heat / 2 );
    }
    else {
        SendMail ( Informant (), UT ( "reimagined.c1.mail_found_subject", "They have your address" ),
                   UT ( "reimagined.c1.mail_found_body", "Whoever was following your route got all the way to your gateway. They know where you are now.\n\nNext time they will not need to look for you first. Harden the gateway." ) );
    }
    RiDaemonSay ( "c1.backtrace_landed", UT ( "reimagined.c1.daemon_backtrace_landed", "they followed the logs all the way home. we should have swept the route." ), true );
    EndThreat ( now );
}

// Simulation hook: every strike that begins, with what the player was shown first.
static void (*g_strikeObserver) ( const RiThreat &threat, long long now ) = NULL;

static void BeginStrike ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    const RiDefConfig &cfg = RiDefenseConfig ();
    if ( g_strikeObserver ) g_strikeObserver ( t, now );
    t.stage = RI_STAGE_STRIKE;
    t.strikeStart = now;
    t.progress = 0.0;
    t.lossesApplied = 0;

    switch ( t.strike ) {

        case RI_STRIKE_INTRUSION:
            st.AddLog ( now, RI_DEFLOG_INTRUSION_START, RiDefenseAttackerLabel ().c_str () );
            RiDaemonSay ( "c1.intrusion", UT ( "reimagined.c1.daemon_intrusion", "someone is inside the gateway. open the monitor and throw them out." ), true );
            break;

        case RI_STRIKE_BACKTRACE:
            st.AddLog ( now, RI_DEFLOG_BACKTRACE_START );
            RiDaemonSay ( "c1.backtrace", UT ( "reimagined.c1.daemon_backtrace", "they are walking our last route back. every log we left is a signpost." ), true );
            break;

        case RI_STRIKE_FLOOD: {
            int hours = cfg.floodHoursMin + Rand ( cfg.floodHoursMax - cfg.floodHoursMin + 1 );
            hours = RiDiffI ( "c1_damage", hours );                  // C6: Strike damage knob (1.0 on Agent)
            st.floodUntil = now + (long long) hours * 60;
            st.AddLog ( now, RI_DEFLOG_FLOOD_START );
            RiDaemonSay ( "c1.flood", UT ( "reimagined.c1.daemon_flood", "the modem is drowning in junk traffic. everything will crawl until it stops." ), true );
            if ( RiDefFloodFactor ( RiDefenseFirewallTier (), 0 ) < 1.0 ) RiStatAdd ( "c1.strikes_taken" );
            break;
        }

        case RI_STRIKE_FRAME: {
            Computer *gcd = game->GetWorld ()->GetComputer ( (char *) "Global Criminal Database" );
            Record *rec = gcd ? gcd->recordbank.GetRecordFromName ( ThePlayer ()->handle ) : NULL;
            if ( rec ) {
                char *old = rec->GetField ( (char *) "Convictions" );
                std::string value = ( old && strcmp ( old, "None" ) != 0 && old [0] ) ? std::string ( old ) + "\n" + FRAME_CONVICTION : std::string ( FRAME_CONVICTION );
                rec->ChangeField ( (char *) "Convictions", (char *) value.c_str () );
                st.framePlantedAt = now;
                st.frameBy = t.attacker;
                st.AddLog ( now, RI_DEFLOG_FRAME_PLANTED );
                RiDaemonSay ( "c1.frame", UT ( "reimagined.c1.daemon_frame", "there is a conviction under your name at the gcd that you did not earn. remove it." ), true );
            }
            EndThreat ( now );
            break;
        }

        case RI_STRIKE_RAID: {
            if ( t.signs & RI_SIGN_PROXIMITY ) TheGateway ().DecrementProximity ( 1 );      // the scout leaves; the vanilla event brings its own
            int heat = RiHeatGet ( "feds" );
            if ( !RiDefRaidGoesAhead ( cfg, heat ) ) {
                st.AddLog ( now, RI_DEFLOG_RAID_OFF );
                RiDaemonSay ( "c1.raid_off", UT ( "reimagined.c1.daemon_raid_off", "the feds stood down. somebody decided we were not worth the paperwork." ) );
                EndThreat ( now );
                break;
            }
            // The vanilla seizure: agents arrive in half a game hour, the Motion Sensor
            // sees them two minutes before. Blowing up or replacing the gateway beats it.
            Date due, warning;
            due.SetDate ( &( game->GetWorld ()->date ) );
            due.AdvanceMinute ( 30 );
            warning.SetDate ( &due );
            warning.AdvanceMinute ( -2 );
            SeizeGatewayEvent *event = new SeizeGatewayEvent ();
            event->SetName ( (char *) "PLAYER" );
            event->SetGatewayID ( TheGateway ().id );
            event->SetReason ( UT ( "reimagined.c1.raid_reason", "a long record of unauthorised access to computer systems.\n" ) );
            event->SetRunDate ( &due );
            game->GetWorld ()->scheduler.ScheduleWarning ( event, &warning );
            game->GetWorld ()->scheduler.ScheduleEvent ( event );
            RiHeatSet ( "feds", heat / 2 );
            st.AddLog ( now, RI_DEFLOG_RAID );
            RiDaemonSay ( "c1.raid", UT ( "reimagined.c1.daemon_raid", "federal agents are on their way to the gateway. burn it now or we are done." ), true );
            RiStatAdd ( "c1.raids" );
            EndThreat ( now );
            break;
        }

        case RI_STRIKE_BOUNTY:
            st.bountyUntil = now + (long long) cfg.bountyDays * 24 * 60;
            st.bountyBy = t.attacker;
            st.bountyHunted = false;
            RiDefenseBountyPost ( RiHeatName ( t.attacker.c_str () ).c_str () );
            if ( !( t.signs & RI_SIGN_NOTICE ) ) st.AddLog ( now, RI_DEFLOG_BOUNTY_POSTED, RiHeatName ( t.attacker.c_str () ).c_str () );
            EndThreat ( now );
            break;
    }
}

static void RunStrike ( long long now, long long dt )
{
    RiDefState &st = RiDefStateGet ();
    RiThreat &t = st.threat;
    const RiDefConfig &cfg = RiDefenseConfig ();

    if ( t.strike == RI_STRIKE_INTRUSION ) {
        t.progress += (double) dt / cfg.intrusionMinutes * RiDefIntrusionSpeed ( RiDefenseFirewallTier () );
        if ( t.progress > 1.0 ) t.progress = 1.0;
        int due = RiDefIntrusionLosses ( t.progress );
        { int cap = RiDiffI ( "c1_damage", 3 ); if ( due > cap ) due = cap; }       // C6: Strike damage knob: fewer files lost on easier levels
        while ( t.lossesApplied < due && t.lossesApplied < 3 ) {
            TakeFile ( now );
            t.lossesApplied++;
        }
        if ( t.progress >= 1.0 ) {
            CorruptSoftware ( now );
            PlantFile ();
            st.AddLog ( now, RI_DEFLOG_INTRUSION_LANDED );
            RiStatAdd ( "c1.strikes_taken" );
            RiMarketPostNews ( RI_NEWS_WORLD_EVENT, NULL,
                               UT ( "reimagined.c1.news_breach_headline", "Freelance agent's gateway breached" ),
                               UT ( "reimagined.c1.news_breach_body", "Sources on the Uplink network say the gateway of a working agent was broken into this week by another hacker. Files were taken and software was left damaged.\n\nUplink Corporation reminds its agents that gateway security is their own responsibility." ) );
            RiDaemonSay ( "c1.intrusion_landed", UT ( "reimagined.c1.daemon_intrusion_landed", "they are gone, and so are some of our files. check the damage list." ), true );
            EndThreat ( now );
        }
    }
    else if ( t.strike == RI_STRIKE_BACKTRACE ) {
        std::vector<std::string> nodes = BacktraceNodes ();
        int hopsDue = (int) ( ( now - t.strikeStart ) / cfg.backtraceHopMinutes );
        while ( t.active && (int) t.progress < hopsDue ) {
            int hop = (int) t.progress;
            if ( hop >= (int) nodes.size () ) { BacktraceLanded ( now ); break; }
            if ( !NodeHasPlayerLog ( nodes [hop].c_str () ) ) {
                st.AddLog ( now, RI_DEFLOG_BACKTRACE_STOPPED, nodes [hop].c_str () );
                RiDaemonSay ( "c1.backtrace_stopped", UT ( "reimagined.c1.daemon_backtrace_stopped", "the trail went cold on them. clean logs, clean hands." ) );
                RiStatAdd ( "c1.backtraces_survived" );
                EndThreat ( now );
                break;
            }
            st.AddLog ( now, RI_DEFLOG_BACKTRACE_HOP, nodes [hop].c_str () );
            t.progress += 1.0;
        }
    }
    // Flood ends on its clock; frame and bounty end in BeginStrike.
}

// ---- the state machine ---------------------------------------------------------------

static void OnWorldEvent ( const RiMarketEvent &event );

void RiDefenseUpdate ( long long now )
{
    if ( !GameReady () ) return;
    RiDefState &st = RiDefStateGet ();

    static bool subscribed = false;
    if ( !subscribed ) { subscribed = true; RiWorldSubscribe ( OnWorldEvent ); }

    if ( st.agentStart < 0 ) st.agentStart = now;
    long long previous = ( st.lastNow < 0 || st.lastNow > now ) ? now : st.lastNow;
    st.lastNow = now;
    long long dt = now - previous;
    bool jumped = dt > JUMP_MINUTES;
    if ( jumped ) dt = 2;                               // a time jump never fast-forwards a strike

    if ( g_filterFrames < 100000 ) ++g_filterFrames;

    // Repairs that are finished.
    for ( int i = (int) st.damage.size () - 1; i >= 0; --i ) {
        if ( st.damage [i].repairDoneAt >= 0 && now >= st.damage [i].repairDoneAt ) {
            st.AddLog ( now, RI_DEFLOG_REPAIR_DONE, st.damage [i].file.title.c_str () );
            st.damage.erase ( st.damage.begin () + i );
            RiStatAdd ( "c1.repairs" );
        }
    }

    // A flood that ran out.
    if ( st.floodUntil >= 0 && now >= st.floodUntil ) {
        st.floodUntil = -1;
        st.AddLog ( now, RI_DEFLOG_FLOOD_END );
        if ( st.threat.active && st.threat.strike == RI_STRIKE_FLOOD && st.threat.stage == RI_STAGE_STRIKE ) EndThreat ( now );
    }

    CheckRivals ( now );

    RiThreat &t = st.threat;
    if ( !t.active ) return;

    if ( t.stage == RI_STAGE_RECON ) {
        t.strikeAt = RiDefStrikeTimeAfterJump ( t.strikeAt, previous, now, JUMP_MINUTES );
        long long elapsed = now - t.reconStart;
        for ( int index = RiDefSignCount ( t.signs ); index < 3; ++index ) {
            if ( elapsed < RiDefSignDueMinute ( t.warningMinutes, index ) ) break;
            int sign = RiDefNextSign ( t.strike, t.signs );
            if ( !sign ) break;
            ShowSign ( sign, now );
        }
        if ( now >= t.strikeAt ) {
            if ( RiDefStrikeAllowed ( t.signs, now, t.reconStart, t.warningMinutes ) && !jumped )
                BeginStrike ( now );
            else if ( RiDefSignCount ( t.signs ) < 2 ) {
                ShowSign ( RiDefNextSign ( t.strike, t.signs ), now );       // never strike unannounced: show it now and wait
                t.strikeAt = now + 5;
            }
            else if ( jumped )
                t.strikeAt = now + 2;
        }
    }
    else if ( t.stage == RI_STAGE_STRIKE ) {
        RunStrike ( now, dt );
    }
}

static void Defense_Tick ()
{
    if ( !GameReady () ) return;
    RiDefenseUpdate ( RiDefenseNow () );
}
RI_REGISTER_TICK ( Defense_Tick );

// ---- the daily roll ------------------------------------------------------------------

static bool TutorialRunning ()
{
    return SvbCountTasks ( "Tutorial" ) > 0;
}

static void TakeBackup ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    DataBank &db = TheGateway ().databank;
    st.backup.clear ();
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && strcmp ( d->title, PLANTED_FILE ) != 0 ) st.backup.push_back ( FileOf ( d ) );
    }
    if ( st.backupMinute < 0 ) st.AddLog ( now, RI_DEFLOG_BACKUP );
    st.backupMinute = now;
}

static void CheckFrame ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    if ( st.framePlantedAt < 0 ) return;
    Computer *gcd = game->GetWorld ()->GetComputer ( (char *) "Global Criminal Database" );
    Record *rec = gcd ? gcd->recordbank.GetRecordFromName ( ThePlayer ()->handle ) : NULL;
    char *convictions = rec ? rec->GetField ( (char *) "Convictions" ) : NULL;
    if ( !convictions || !strstr ( convictions, FRAME_CONVICTION ) ) {
        st.framePlantedAt = -1;
        st.AddLog ( now, RI_DEFLOG_FRAME_CLEARED );
        RiStatAdd ( "c1.frames_cleared" );
        return;
    }
    if ( now - st.framePlantedAt >= (long long) RiDefenseConfig ().frameDays * 24 * 60 ) {
        st.framePlantedAt = -1;
        RiHeatAdd ( "feds", st.plantedFile ? 30 : 20, "planted record read by the authorities" );
        RiWorldAddNotoriety ( 5, "planted record" );
        st.AddLog ( now, RI_DEFLOG_FRAME_STUCK );
        RiStatAdd ( "c1.strikes_taken" );
        SendMail ( Informant (), UT ( "reimagined.c1.mail_frame_stuck_subject", "Too late" ),
                   UT ( "reimagined.c1.mail_frame_stuck_body", "The entry under your name at the Global Criminal Database has been read by the people it was written for. The authorities are a good deal more interested in you than they were." ) );
    }
}

static Agent *RandomRival ()
{
    for ( int tries = 0; tries < 12; ++tries ) {
        Agent *a = WorldGenerator::GetRandomAgent ();
        if ( !a || (Person *) a == (Person *) ThePlayer () || a->GetStatus () != PERSON_STATUS_NONE ) continue;
        RiRival *r = RiDefStateGet ().FindRival ( RiHeatKey ( RI_HEAT_KIND_AGENT, a->name ).c_str () );
        if ( r && ( r->jailed || r->feudOver ) ) continue;
        return a;
    }
    return NULL;
}

static void CheckBounty ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    if ( st.bountyUntil < 0 ) return;
    std::string company = RiHeatName ( st.bountyBy.c_str () );
    int state = RiDefenseBountyState ( company.c_str () );

    // The player took the contract on their own head. The company works it out.
    if ( state == RI_BOUNTY_PLAYER ) {
        RiDefenseBountyWithdraw ( company.c_str () );
        st.bountyUntil = -1;
        st.bountyHunted = false;
        st.AddLog ( now, RI_DEFLOG_BOUNTY_SELF, company.c_str () );
        RiHeatAdd ( st.bountyBy.c_str (), 10, "took the bounty on themselves" );
        Company *c = game->GetWorld ()->GetCompany ( (char *) company.c_str () );
        if ( c ) {
            Date due;
            due.SetDate ( &( game->GetWorld ()->date ) );
            due.AdvanceMinute ( TIME_TOPAYLEGALFINE );
            due.SetDate ( 0, 0, 0, due.GetDay (), due.GetMonth (), due.GetYear () );
            Mission *fine = MissionGenerator::Generate_PayFine ( ThePlayer (), c, 2000, &due,
                                UT ( "reimagined.c1.bounty_self_reason", "You accepted a contract to find the agent who attacked us. Our investigators found that agent first: it was you." ) );
            if ( fine ) ThePlayer ()->GiveMission ( fine );
        }
        RiDaemonSay ( "c1.bounty_self", UT ( "reimagined.c1.daemon_bounty_self", "you took the contract on yourself. bold. they have sent a bill." ) );
        return;
    }

    if ( now >= st.bountyUntil || RiHeatGet ( st.bountyBy.c_str () ) < 15 || RiWorldCompanyIsDefunct ( company.c_str () ) ) {
        RiDefenseBountyWithdraw ( company.c_str () );
        st.bountyUntil = -1;
        st.bountyHunted = false;
        st.AddLog ( now, RI_DEFLOG_BOUNTY_GONE );
        return;
    }

    // Off the board means an NPC agent accepted it (they take BBS contracts as in
    // the original game). Otherwise there is a daily chance that one does.
    if ( state == RI_BOUNTY_GONE ) st.bountyHunted = true;
    else if ( Rand ( 100 ) < 25 ) { RiDefenseBountyWithdraw ( company.c_str () ); st.bountyHunted = true; }
    if ( !st.bountyHunted || st.threat.active ) return;

    Agent *hunter = RandomRival ();
    if ( !hunter ) return;
    std::string key = RiHeatKey ( RI_HEAT_KIND_AGENT, hunter->name );
    // The hunter bought the route with the contract: the shortest warning, but still a warning.
    if ( RiDefenseStartThreat ( key.c_str (), RiRouteLast ().size () >= 2 ? RI_STRIKE_BACKTRACE : RI_STRIKE_INTRUSION, true ) ) {
        st.bountyUntil = -1;
        st.bountyHunted = false;
        st.AddLog ( now, RI_DEFLOG_BOUNTY_TAKEN, st.threat.alias.c_str () );
        RiHeatRaiseTo ( key.c_str (), 30 );
    }
}

static void PruneDamage ()
{
    RiDefState &st = RiDefStateGet ();
    DataBank &db = TheGateway ().databank;
    for ( int i = (int) st.damage.size () - 1; i >= 0; --i ) {
        const RiDefDamage &d = st.damage [i];
        if ( d.type == RI_DAMAGE_CORRUPTED && !db.ContainsData ( (char *) d.file.title.c_str (), d.file.version ) )
            st.damage.erase ( st.damage.begin () + i );
    }
}

static void RollThreat ( long long now )
{
    RiDefState &st = RiDefStateGet ();
    const RiDefConfig &cfg = RiDefenseConfig ();

    RiDefPacing p;
    p.nowMinute = now;
    p.agentStartMinute = st.agentStart < 0 ? now : st.agentStart;
    p.lastThreatEndMinute = st.lastThreatEnd;
    p.threatActive = st.threat.active;
    p.tutorialRunning = TutorialRunning ();
    p.revelationActive = game->GetWorld ()->plotgenerator.revelation_releaseuncontrolled;
    p.cooldownKnob = RiDiff ( "c1_cooldown" );
    if ( !RiDefMayStartThreat ( cfg, p ) ) return;

    int notoriety = RiHeatNotoriety ();
    double chance = RiDefThreatChance ( cfg, notoriety, RiDiff ( "c1_aggression" ) * RiNgAggressionScale () );     // ReImagined (C6): New Game+ level raises it too
    if ( chance <= 0.0 || Rand ( 100000 ) >= (int) ( chance * 100000.0 ) ) return;

    // The attacker is one of the three hottest factions that can act.
    std::vector<RiHeatEntry> all;
    RiHeatTop ( -1, all );
    std::vector<RiHeatEntry> able;
    for ( size_t i = 0; i < all.size () && able.size () < 3; ++i ) {
        int cls = RiDefAttackerClass ( all [i].key.c_str () );
        if ( cls < 0 ) continue;
        if ( cls == RI_ATTACKER_FEDS && all [i].heat < cfg.fedsMinHeat ) continue;
        if ( cls == RI_ATTACKER_AGENT ) {
            RiRival *r = st.FindRival ( all [i].key.c_str () );
            if ( r && r->jailed ) continue;
        }
        able.push_back ( all [i] );
    }
    if ( able.empty () ) {
        // Notorious, but nobody in particular is angry: a rival comes for the reputation.
        Agent *a = RandomRival ();
        if ( !a ) return;
        RiHeatEntry e;
        e.key = RiHeatKey ( RI_HEAT_KIND_AGENT, a->name );
        e.heat = 20;
        RiHeatRaiseTo ( e.key.c_str (), e.heat );
        able.push_back ( e );
    }
    std::vector<double> heats;
    for ( size_t i = 0; i < able.size (); ++i ) heats.push_back ( able [i].heat );
    int pick = RiDefPickAttacker ( heats, Rand ( 10000 ) );
    if ( pick >= 0 ) RiDefenseStartThreat ( able [pick].key.c_str () );
}

void RiDefenseDaily ()
{
    if ( !GameReady () ) return;
    RiDefState &st = RiDefStateGet ();
    const RiDefConfig &cfg = RiDefenseConfig ();
    long long now = RiDefenseNow ();
    if ( st.agentStart < 0 ) st.agentStart = now;

    RiHeatDaily ( cfg.heatDecayPerDay );

    // Rivalry: the better known the player, the likelier that another agent takes it personally.
    int rating = ThePlayer ()->rating.uplinkrating;
    if ( rating >= 3 && Rand ( 100 ) < rating * 2 ) {
        Agent *a = RandomRival ();
        if ( a ) RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_AGENT, a->name ).c_str (), 12, "professional jealousy" );
    }

    if ( RiDefenseHasBackupArray () ) TakeBackup ( now );
    PruneDamage ();
    CheckFrame ( now );
    CheckBounty ( now );
    RollThreat ( now );
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_C1_DAILY, "Gateway threat sweep", RiDefenseDaily, 24 * 60 );

// ---- B4/B5: the reactive world ---------------------------------------------------------

static void OnWorldEvent ( const RiMarketEvent &event )
{
    if ( !GameReady () || event.company.empty () ) return;
    std::string key = RiHeatKey ( RI_HEAT_KIND_CORP, event.company.c_str () );

    if ( event.type == RI_MEV_HACK_FOLLOWUP && event.value <= -15.0 && RiWorldCompanyHeat ( event.company.c_str () ) > 0 ) {
        // A share price the player's hack crashed is not forgotten.
        RiHeatAdd ( key.c_str (), 10, "share price crashed after a hack" );
    }
    else if ( event.type == RI_MEV_LIQUIDATED && RiHeatGet ( key.c_str () ) >= 30 ) {
        // Nothing left to lose: the directors hire a rival out of spite.
        Agent *a = RandomRival ();
        if ( a ) RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_AGENT, a->name ).c_str (), 30, "hired by a ruined company" );
        RiHeatSet ( key.c_str (), 0 );
    }
}

// ---- save block ------------------------------------------------------------------------

static void Defense_Save  ( FILE *f )               { RiDefStateGet ().Save ( f ); }
static bool Defense_Load  ( FILE *f, int version )  { return RiDefStateGet ().Load ( f, version ); }
static void Defense_Reset ()                        { RiDefStateGet ().Reset (); g_filterFrames = 100000; RiNotifyRequestEnsure (); }

RI_REGISTER_SAVE_EXTENSION ( "C1.defense", RI_DEFSTATE_VERSION, Defense_Save, Defense_Load, Defense_Reset );

// ---- self test (smoke tests) -------------------------------------------------------------

#define TFAIL(...) do { char b [256]; snprintf ( b, sizeof ( b ), __VA_ARGS__ ); report = b; ok = false; } while (0)

bool RiDefenseSelfTest ( std::string &report )
{
    if ( !GameReady () ) { report = "no game running"; return false; }
    bool ok = true;
    RiDefState &st = RiDefStateGet ();
    Player *player = ThePlayer ();
    DataBank &db = player->gateway.databank;
    const RiDefConfig &cfg = RiDefenseConfig ();

    // Snapshot everything the test touches.
    const char *snapshot = "ri_defense_selftest.tmp";
    FILE *f = fopen ( snapshot, "wb" );
    if ( !f ) { report = "cannot write the snapshot file"; return false; }
    st.Save ( f );
    RiHeatSave ( f );
    fclose ( f );
    int mailBefore = player->messages.Size ();
    int balanceBefore = player->GetBalance ();
    int hwBefore = player->gateway.hardware.Size ();
    int missionsBefore = player->missions.Size ();
    int proximityBefore = player->gateway.proximity;
    std::string lostTitle;

    st.Reset ();
    RiHeatClear ();
    long long now = RiDefenseNow ();
    st.agentStart = now - 30LL * 24 * 60;
    st.lastNow = now;

    // Something to steal and something to break.
    Data *loot = new Data ();
    loot->SetTitle ( (char *) "selftest_loot" );
    loot->SetDetails ( DATATYPE_DATA, 1, 0, 0 );
    bool lootPlaced = db.PutData ( loot );
    if ( !lootPlaced ) { delete loot; TFAIL ( "no room on the gateway for the test file" ); }

    // 1. Recon: no strike before two signs and the full warning.
    RiHeatSet ( "agent:Selftest Rival", 70 );
    if ( ok && !RiDefenseStartThreat ( "agent:Selftest Rival", RI_STRIKE_INTRUSION ) ) TFAIL ( "could not start an intrusion threat" );
    int warning = st.threat.warningMinutes;
    if ( ok && ( warning < cfg.warnMin || st.threat.stage != RI_STAGE_RECON ) ) TFAIL ( "threat did not start in recon (warning %d)", warning );
    if ( ok && RiDefenseStartThreat ( "agent:Someone Else", RI_STRIKE_FLOOD ) ) TFAIL ( "a second threat was allowed" );
    for ( long long m = 0; ok && m < warning; ++m ) {
        RiDefenseUpdate ( now + m );
        if ( st.threat.stage == RI_STAGE_STRIKE ) TFAIL ( "strike began after %d of %d warning minutes", (int) m, warning );
    }
    if ( ok && RiDefSignCount ( st.threat.signs ) < 2 ) TFAIL ( "only %d warning sign(s) shown during recon", RiDefSignCount ( st.threat.signs ) );
    if ( ok && player->messages.Size () <= mailBefore ) TFAIL ( "no informant mail arrived" );

    // 2. A time jump over the strike time postpones it instead of skipping the warning.
    long long t0 = now + warning - 1;
    if ( ok ) {
        RiDefenseUpdate ( t0 + 600 );
        if ( st.threat.stage != RI_STAGE_RECON || st.threat.strikeAt != t0 + 602 ) TFAIL ( "time jump was not rescheduled (stage %d)", st.threat.stage );
        RiDefenseUpdate ( t0 + 602 );
        if ( ok && st.threat.stage != RI_STAGE_STRIKE ) TFAIL ( "strike did not begin after the warning" );
    }
    long long ts = t0 + 602;

    // 3. Save and load mid-strike.
    if ( ok ) {
        RiDefenseUpdate ( ts + cfg.intrusionMinutes / 4 + 1 );
        double progress = st.threat.progress;
        FILE *g = fopen ( "ri_defense_selftest2.tmp", "wb" );
        if ( g ) { st.Save ( g ); fclose ( g ); }
        RiDefState copy;
        g = fopen ( "ri_defense_selftest2.tmp", "rb" );
        bool loaded = g && copy.Load ( g, RI_DEFSTATE_VERSION );
        if ( g ) fclose ( g );
        remove ( "ri_defense_selftest2.tmp" );
        if ( !loaded || copy.threat.stage != RI_STAGE_STRIKE || copy.threat.strike != RI_STRIKE_INTRUSION ||
             copy.threat.progress != progress || copy.log.size () != st.log.size () || copy.damage.size () != st.damage.size () )
            TFAIL ( "mid-strike save/load round trip changed the threat" );
        if ( ok && ( st.damage.empty () || st.damage [0].type != RI_DAMAGE_LOST ) ) TFAIL ( "the intruder took nothing at 25%%" );
        if ( ok ) lostTitle = st.damage [0].file.title;
        if ( ok && db.ContainsData ( (char *) lostTitle.c_str () ) ) TFAIL ( "the taken file is still on the gateway" );
    }

    // 4. No firewall: cannot disconnect. With one: blocked.
    if ( ok && RiDefenseDisconnectIntruder () ) TFAIL ( "intruder disconnected without a firewall" );
    if ( ok ) {
        player->ChangeBalance ( 100000, (char *) "selftest" );
        std::string why;
        if ( !RiDefenseBuyHardware ( "Gateway Firewall (Level 1)", &why ) ) TFAIL ( "could not buy the firewall: %s", why.c_str () );
        if ( ok && RiDefenseFirewallTier () != 1 ) TFAIL ( "firewall tier is %d after buying level 1", RiDefenseFirewallTier () );
        if ( ok && !RiDefenseBuyHardware ( "Backup Array", &why ) ) TFAIL ( "could not buy the backup array: %s", why.c_str () );
        if ( ok && !RiDefenseDisconnectIntruder ( &why ) ) TFAIL ( "disconnect refused with a firewall: %s", why.c_str () );
        if ( ok && st.threat.active ) TFAIL ( "threat still active after disconnecting the intruder" );
    }

    // 5. Restore from backup needs the file in the backup.
    if ( ok ) {
        int lost = st.FindDamage ( RI_DAMAGE_LOST, lostTitle.c_str () );
        if ( RiDefenseRepair ( lost ) ) TFAIL ( "restored a file that was never backed up" );
        if ( ok ) st.backup.push_back ( st.damage [lost].file );
        if ( ok && !RiDefenseRepair ( lost ) ) TFAIL ( "restore from backup failed" );
        if ( ok && !db.ContainsData ( (char *) lostTitle.c_str () ) ) TFAIL ( "restored file is not on the gateway" );
    }

    // 6. Flood halves the bandwidth, and ends.
    if ( ok ) {
        st.lastThreatEnd = -1;
        int before = player->gateway.GetBandwidth ();
        if ( !RiDefenseStartThreat ( "corp:Selftest Corp", RI_STRIKE_FLOOD ) ) TFAIL ( "could not start a flood" );
        // RiDefenseStartThreat reads the world clock; drive the threat from there.
        long long base = st.threat.reconStart;
        st.lastNow = base;
        for ( long long m = 0; ok && m <= st.threat.warningMinutes; ++m ) RiDefenseUpdate ( base + m );
        if ( ok && st.floodUntil < 0 ) TFAIL ( "flood did not begin" );
        int during = player->gateway.GetBandwidth ();
        if ( ok && before >= 2 && during >= before ) TFAIL ( "bandwidth %d did not drop during the flood (%d)", before, during );
        long long until = st.floodUntil;
        for ( long long m = base + st.threat.warningMinutes + 1; ok && m <= until; m += 20 ) RiDefenseUpdate ( m );
        if ( ok ) RiDefenseUpdate ( until );
        if ( ok && ( st.floodUntil >= 0 || st.threat.active ) ) TFAIL ( "flood did not end" );
        if ( ok && player->gateway.GetBandwidth () != before ) TFAIL ( "bandwidth was not restored after the flood" );
    }

    // 7. Corrupted software refuses to run until repaired.
    if ( ok ) {
        RiDefDamage d;
        d.type = RI_DAMAGE_CORRUPTED;
        d.file.title = "Selftest_Tool";
        d.file.version = 1.0f;
        st.damage.push_back ( d );
        if ( st.FindDamage ( RI_DAMAGE_CORRUPTED, "Selftest_Tool", 1.0f ) < 0 ) TFAIL ( "corrupted software not listed" );
        int idx = st.FindDamage ( RI_DAMAGE_CORRUPTED, "Selftest_Tool", 1.0f );
        if ( ok && !RiDefenseRepair ( idx ) ) TFAIL ( "repair refused" );
        long long done = ok ? st.damage [idx].repairDoneAt : 0;
        if ( ok ) { st.lastNow = done - 1; RiDefenseUpdate ( done ); }
        if ( ok && st.FindDamage ( RI_DAMAGE_CORRUPTED, "Selftest_Tool" ) >= 0 ) TFAIL ( "repair did not finish" );
    }

    // 8. Counter-trace to the rival's gateway, wipe their tools: the feud is over.
    if ( ok ) {
        st.threat.Clear ();
        if ( !RiDefenseStartThreat ( "agent:Selftest Rival", RI_STRIKE_INTRUSION, true ) ) TFAIL ( "could not start the second intrusion" );
        long long base = st.threat.reconStart;
        st.lastNow = base;
        for ( long long m = 0; ok && m <= st.threat.warningMinutes + 1 && st.threat.stage != RI_STAGE_STRIKE; ++m ) RiDefenseUpdate ( base + m );
        if ( ok && st.threat.stage != RI_STAGE_STRIKE ) TFAIL ( "second intrusion did not begin" );
        if ( ok && RiDefenseAttackerLabel () == st.threat.alias ) TFAIL ( "the rival was named before any counter-trace" );
        for ( int i = 0; ok && i < 3; ++i ) RiDefenseCounterTrace ( 3.0f, 1.0 );
        RiRival *rival = st.FindRival ( "agent:Selftest Rival" );
        Computer *lair = rival ? ComputerAt ( rival->ip.c_str () ) : NULL;
        if ( ok && ( st.threat.traceLevel != 3 || !lair ) ) TFAIL ( "Counter_Trace V3 did not find the rival's gateway (level %d)", st.threat.traceLevel );
        if ( ok && !player->HasLink ( lair->ip ) ) TFAIL ( "the rival's gateway was not added to the links" );
        if ( ok && RiDefenseReportRival ( 0 ) ) TFAIL ( "reported a rival without their case notes" );
        if ( ok ) {
            for ( int i = lair->databank.GetDataSize () - 1; i >= 0; --i ) {
                Data *d = lair->databank.GetDataFile ( i );
                if ( d && d->TYPE == DATATYPE_PROGRAM ) lair->databank.RemoveDataFile ( i );
            }
            RiDefenseUpdate ( st.lastNow + 1 );
            if ( !rival->feudOver || st.threat.active ) TFAIL ( "wiping the rival's tools did not end the feud" );
        }
    }

    // 9. Backtrace over the last route, a frame, and one daily roll: must all end cleanly.
    if ( ok ) {
        st.threat.Clear ();
        if ( RiDefenseStartThreat ( "agent:Selftest Hunter", RI_STRIKE_BACKTRACE, true ) ) {
            long long base = st.threat.reconStart;
            st.lastNow = base;
            for ( long long m = 0; m < 600 && st.threat.active; ++m ) RiDefenseUpdate ( base + m );
            if ( st.threat.active ) TFAIL ( "backtrace never finished" );
        }
        else TFAIL ( "could not start a backtrace" );
    }
    if ( ok ) {
        Computer *gcd = game->GetWorld ()->GetComputer ( (char *) "Global Criminal Database" );
        Record *rec = gcd ? gcd->recordbank.GetRecordFromName ( player->handle ) : NULL;
        std::string before = rec && rec->GetField ( (char *) "Convictions" ) ? rec->GetField ( (char *) "Convictions" ) : "";
        st.threat.Clear ();
        if ( !RiDefenseStartThreat ( "agent:Selftest Hunter", RI_STRIKE_FRAME, true ) ) TFAIL ( "could not start a frame" );
        long long base = st.threat.reconStart;
        st.lastNow = base;
        for ( long long m = 0; ok && m < 600 && st.threat.active; ++m ) RiDefenseUpdate ( base + m );
        if ( ok && rec && st.framePlantedAt < 0 ) TFAIL ( "frame did not plant a record" );
        if ( ok && rec && !strstr ( rec->GetField ( (char *) "Convictions" ), FRAME_CONVICTION ) ) TFAIL ( "planted conviction is not in the GCD record" );
        if ( rec ) rec->ChangeField ( (char *) "Convictions", (char *) before.c_str () );       // the player cleans it up
        RiHeatSet ( "agent:Selftest Hunter", 0 );
        RiHeatSet ( "agent:Selftest Rival", 0 );
        RiDefenseDaily ();
        if ( ok && st.framePlantedAt >= 0 ) TFAIL ( "a removed planted record was not noticed" );
    }

    // 10. Raid: a long warning with a mail and someone at the door; called off when the feds cool down.
    if ( ok ) {
        st.threat.Clear ();
        RiHeatSet ( "feds", 95 );
        RiDefGatewayFacts facts;
        facts.modemSlowest = false; facts.hasLoot = true; facts.hasRoute = false; facts.attackerHeat = 95;
        if ( RiDefPickStrike ( cfg, RI_ATTACKER_FEDS, facts, 0 ) != RI_STRIKE_RAID ) TFAIL ( "feds at 95 heat with no route to follow do not raid" );
        if ( ok && !RiDefenseStartThreat ( "feds", RI_STRIKE_RAID ) ) TFAIL ( "could not start a raid" );
        if ( ok && st.threat.warningMinutes < cfg.raidWarnMinutes ) TFAIL ( "raid warning is only %d minutes", st.threat.warningMinutes );
        long long base = st.threat.reconStart;
        st.lastNow = base;
        int warning = st.threat.warningMinutes;
        for ( long long m = 0; ok && m < warning; ++m ) RiDefenseUpdate ( base + m );
        if ( ok && ( !( st.threat.signs & RI_SIGN_MAIL ) || !( st.threat.signs & RI_SIGN_PROXIMITY ) ) ) TFAIL ( "raid did not show the mail and the proximity sign (%d)", st.threat.signs );
        if ( ok && player->gateway.proximity != proximityBefore + 1 ) TFAIL ( "nobody is near the gateway before a raid" );
        RiHeatSet ( "feds", 0 );                            // ReImagined: heat tiers hold a floor, so clear the tier first
        RiHeatSet ( "feds", 50 );
        if ( ok ) RiDefenseUpdate ( base + warning );
        if ( ok && ( st.threat.active || st.log.empty () || st.log.back ().type != RI_DEFLOG_RAID_OFF ) ) TFAIL ( "a raid by feds who cooled down was not called off" );
        if ( ok && player->gateway.proximity != proximityBefore ) TFAIL ( "the scout did not leave after the raid was called off" );
        RiHeatSet ( "feds", 0 );
    }

    // 11. Bounty: a real contract on the BBS; accepting it yourself gets you fined.
    if ( ok ) {
        Company *corp = WorldGenerator::GetRandomCompany ();
        std::string key = RiHeatKey ( RI_HEAT_KIND_CORP, corp->name );
        RiHeatSet ( key.c_str (), 70 );
        st.threat.Clear ();
        if ( !RiDefenseStartThreat ( key.c_str (), RI_STRIKE_BOUNTY, true ) ) TFAIL ( "could not start a bounty" );
        long long base = st.threat.reconStart;
        st.lastNow = base;
        for ( long long m = 0; ok && m < 600 && st.threat.active; ++m ) RiDefenseUpdate ( base + m );
        if ( ok && ( st.bountyUntil < 0 || RiDefenseBountyState ( corp->name ) != RI_BOUNTY_POSTED ) ) TFAIL ( "the bounty is not on the BBS" );
        if ( ok ) {
            CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
            for ( int i = cu->missions.Size () - 1; i >= 0; --i ) {
                Mission *m = cu->missions.GetData ( i );
                if ( m && m->TYPE == MISSION_RI_C1_BOUNTY ) {
                    if ( !strstr ( m->GetFullDetails (), player->handle ) ) TFAIL ( "the bounty does not name the player's handle" );
                    cu->missions.RemoveData ( i );
                    player->GiveMission ( m );
                    break;
                }
            }
            if ( ok && RiDefenseBountyState ( corp->name ) != RI_BOUNTY_PLAYER ) TFAIL ( "could not accept the bounty" );
            CheckBounty ( base + 700 );
            if ( ok && ( st.bountyUntil >= 0 || RiDefenseBountyState ( corp->name ) != RI_BOUNTY_GONE ) ) TFAIL ( "taking your own bounty did not end it" );
            if ( ok && player->missions.Size () != missionsBefore + 1 ) TFAIL ( "taking your own bounty did not bring a fine" );
        }
        RiDefenseBountyWithdraw ( corp->name );
    }

    // Put everything back (a file the test's intruder took and the test did not restore, too).
    for ( size_t i = 0; i < st.damage.size (); ++i ) {
        const RiDefDamage &d = st.damage [i];
        if ( d.type != RI_DAMAGE_LOST || db.ContainsData ( (char *) d.file.title.c_str () ) ) continue;
        Data *data = new Data ();
        data->SetTitle ( (char *) d.file.title.c_str () );
        data->SetDetails ( d.file.type, d.file.size, d.file.encrypted, d.file.compressed, d.file.version, d.file.softwareType );
        if ( !db.PutData ( data ) ) delete data;
    }
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && strcmp ( d->title, "selftest_loot" ) == 0 ) { db.RemoveDataFile ( i ); break; }
    }
    while ( player->gateway.hardware.Size () > hwBefore ) {
        int last = player->gateway.hardware.Size () - 1;
        delete [] player->gateway.hardware.GetData ( last );
        player->gateway.hardware.RemoveData ( last );
    }
    while ( player->messages.Size () > mailBefore ) {
        int last = player->messages.Size () - 1;
        delete player->messages.GetData ( last );
        player->messages.RemoveData ( last );
    }
    while ( player->missions.Size () > missionsBefore ) {
        int last = player->missions.Size () - 1;
        delete player->missions.GetData ( last );
        player->missions.RemoveData ( last );
    }
    player->gateway.proximity = proximityBefore;
    int delta = player->GetBalance () - balanceBefore;
    if ( delta != 0 ) player->ChangeBalance ( -delta, (char *) "selftest" );

    f = fopen ( snapshot, "rb" );
    bool restored = f && st.Load ( f, RI_DEFSTATE_VERSION ) && RiHeatLoad ( f );
    if ( f ) fclose ( f );
    remove ( snapshot );
    if ( !restored ) { st.Reset (); RiHeatClear (); if ( ok ) TFAIL ( "could not restore the snapshot" ); }
    st.lastNow = -1;

    return ok;
}

// ---- smoke-test helpers -------------------------------------------------------------------

void RiDefenseSmokeShowcase ( bool on )
{
    static RiDefState saved;
    RiDefState &st = RiDefStateGet ();
    if ( !on ) { st = saved; st.lastNow = -1; return; }

    saved = st;
    long long now = RiDefenseNow ();
    st.Reset ();
    st.agentStart = now - 30LL * 24 * 60;
    st.lastNow = now;
    st.threatsSeen = 1;
    RiThreat &t = st.threat;
    t.active = true;
    t.attacker = "agent:Smoke Test Rival";
    t.alias = "n1ghtjar";
    t.strike = RI_STRIKE_INTRUSION;
    t.stage = RI_STAGE_STRIKE;
    t.signs = RI_SIGN_PROBE | RI_SIGN_MAIL | RI_SIGN_INBOUND;
    t.reconStart = now - 40;
    t.warningMinutes = 35;
    t.strikeAt = now - 5;
    t.strikeStart = now - 5;
    t.progress = 0.30;
    t.lossesApplied = 1;
    t.traceLevel = 2;
    t.probeAddress = "312.44.81.9";
    st.TouchRival ( t.attacker.c_str (), t.alias.c_str () )->encounters = 1;
    st.AddLog ( now - 36, RI_DEFLOG_PROBE, t.probeAddress.c_str () );
    st.AddLog ( now - 24, RI_DEFLOG_INFORMANT );
    st.AddLog ( now - 12, RI_DEFLOG_INBOUND );
    st.AddLog ( now - 5, RI_DEFLOG_INTRUSION_START, t.alias.c_str () );
    st.AddLog ( now - 1, RI_DEFLOG_FILE_LOST, "client_ledger" );
    RiDefDamage lost;
    lost.type = RI_DAMAGE_LOST;
    lost.file.title = "client_ledger";
    st.damage.push_back ( lost );
    RiDefDamage broken;
    broken.type = RI_DAMAGE_CORRUPTED;
    broken.file.title = "Log_Deleter";
    broken.file.version = 2.0f;
    st.damage.push_back ( broken );
}

void RiDefenseSmokeLeaveThreat ()
{
    RiDefState &st = RiDefStateGet ();
    RiHeatSet ( "corp:Smoke Test Holdings", 42 );
    RiHeatSet ( "agent:Smoke Test Rival", 61 );
    st.threat.Clear ();
    if ( !RiDefenseStartThreat ( "agent:Smoke Test Rival", RI_STRIKE_FLOOD ) ) return;
    // Far enough away that nothing happens while the smoke test saves and loads.
    st.threat.warningMinutes = 6 * 60;
    st.threat.strikeAt = st.threat.reconStart + st.threat.warningMinutes;
    st.AddLog ( RiDefenseNow (), RI_DEFLOG_HARDWARE, "smoke test marker" );
}

int RiDefenseSmokeFacts ()
{
    const RiDefState &st = RiDefStateGet ();
    return st.threat.stage * 1000000 + ( st.threat.strike + 1 ) * 100000 + st.threat.warningMinutes * 100 +
           (int) st.log.size () + RiHeatGet ( "corp:Smoke Test Holdings" ) * 7 + RiHeatGet ( "agent:Smoke Test Rival" ) * 3;
}

// ---- headless simulation ------------------------------------------------------------------

static RiDefenseSimResult *g_sim = NULL;
static long long g_simStart = 0;
static long long g_simLastEnd = -1;

static void SimObserver ( const RiThreat &t, long long now )
{
    RiDefenseSimResult &r = *g_sim;
    const RiDefConfig &cfg = RiDefenseConfig ();
    int waited = (int) ( now - t.reconStart );
    int signs = RiDefSignCount ( t.signs );
    bool fair = signs >= 2 && waited >= t.warningMinutes && waited >= cfg.warnMin;
    // The cooldown is counted from the end of the previous threat to the first notice of this one.
    // (A bounty hunter is part of the bounty, not a new threat, so only rolled threats are held to it.)
    if ( !fair ) r.unfair++;
    if ( t.strike >= 0 && t.strike < RI_STRIKE_COUNT ) r.strikes [t.strike]++;
    if ( r.threats == 0 || waited < r.minWarning ) r.minWarning = waited;
    if ( waited > r.maxWarning ) r.maxWarning = waited;
    if ( r.threats == 0 || signs < r.minSigns ) r.minSigns = signs;
    if ( r.daysToFirst < 0 ) r.daysToFirst = (int) ( ( t.reconStart - g_simStart ) / ( 24 * 60 ) );
    r.threats++;
    printf ( "C1SIM day %3d  %-9s by %-28s notice->strike %3d min (promised %3d)  signs %d  %s\n",
             (int) ( ( now - g_simStart ) / ( 24 * 60 ) ), RiDefenseStrikeName ( t.strike ).c_str (), t.attacker.c_str (),
             waited, t.warningMinutes, signs, fair ? "fair" : "UNFAIR" );
}

bool RiDefenseSimulate ( int days, double aggression, RiDefenseSimResult &result, std::string &report )
{
    if ( !GameReady () ) { report = "no game running"; return false; }
    World *world = game->GetWorld ();
    Player *player = ThePlayer ();
    DataBank &db = player->gateway.databank;
    RiDefState &st = RiDefStateGet ();

    memset ( &result, 0, sizeof ( result ) );
    result.daysToFirst = -1;

    // Snapshot.
    RiDefState savedState = st;
    std::vector<RiHeatEntry> savedHeat;
    RiHeatTop ( -1, savedHeat );
    Date savedDate;
    savedDate.SetDate ( &world->date );
    int mailBefore = player->messages.Size ();
    int missionsBefore = player->missions.Size ();
    int balanceBefore = player->GetBalance ();
    float savedAggression = RiDiff ( "c1_aggression" );
    Computer *gcd = world->GetComputer ( (char *) "Global Criminal Database" );
    Record *rec = gcd ? gcd->recordbank.GetRecordFromName ( player->handle ) : NULL;
    std::string savedConvictions = rec && rec->GetField ( (char *) "Convictions" ) ? rec->GetField ( (char *) "Convictions" ) : "";
    std::vector<RiDefFile> savedFiles;
    for ( int i = 0; i < db.GetDataSize (); ++i ) if ( db.GetDataFile ( i ) ) savedFiles.push_back ( FileOf ( db.GetDataFile ( i ) ) );

    // A notorious agent a month into the job, with one angry company and one angry rival.
    Company *corp = WorldGenerator::GetRandomCompany ();
    Agent *rival = RandomRival ();
    std::string corpKey = RiHeatKey ( RI_HEAT_KIND_CORP, corp ? corp->name : "Simulated Holdings" );
    std::string rivalKey = RiHeatKey ( RI_HEAT_KIND_AGENT, rival ? rival->name : "Simulated Rival" );
    st.Reset ();
    RiHeatClear ();
    long long now = RiDefenseNow ();
    g_simStart = now;
    g_simLastEnd = -1;
    st.agentStart = now - 30LL * 24 * 60;
    st.lastNow = now;
    RiDiffSet ( "c1_aggression", (float) aggression );
    g_sim = &result;
    g_strikeObserver = SimObserver;

    bool wasActive = false;
    int overlapping = 0, cooldownBroken = 0;
    std::string lastAttacker;
    for ( int day = 0; day < days; ++day ) {
        // The agent keeps working: heat is topped up as fast as it decays.
        RiHeatRaiseTo ( corpKey.c_str (), 70 );
        RiHeatRaiseTo ( rivalKey.c_str (), 60 );
        RiHeatSet ( "feds", 40 );                       // below the raid threshold on purpose
        bool wasBounty = st.bountyUntil >= 0;
        RiDefenseDaily ();
        if ( st.threat.active && !wasActive && !wasBounty && g_simLastEnd >= 0 &&
             RiDefenseNow () - g_simLastEnd < (long long) ( RiDefenseConfig ().cooldownDays * 24 * 60 ) ) cooldownBroken++;

        int minute = 0;
        while ( minute < 24 * 60 ) {
            // Twice a week the agent "sleeps": eight game hours pass in one step.
            int step = 1;
            if ( ( day % 7 == 2 || day % 7 == 5 ) && minute == 9 * 60 ) { step = 8 * 60; result.jumps++; }
            world->date.AdvanceMinute ( step );
            minute += step;
            now = RiDefenseNow ();
            bool before = st.threat.active;
            std::string attackerBefore = st.threat.attacker;
            size_t logBefore = st.log.size ();
            int lastType = st.log.empty () ? 0 : st.log.back ().type;
            RiDefenseUpdate ( now );
            if ( before && st.threat.active && st.threat.attacker != attackerBefore ) overlapping++;
            if ( before && !st.threat.active ) g_simLastEnd = now;
            if ( st.log.size () != logBefore || ( !st.log.empty () && st.log.back ().type != lastType ) ) {
                int type = st.log.back ().type;
                if ( type == RI_DEFLOG_INTRUSION_LANDED || type == RI_DEFLOG_BACKTRACE_LANDED ) result.landed++;
                if ( type == RI_DEFLOG_BACKTRACE_STOPPED ) result.stopped++;
            }
            wasActive = st.threat.active;
        }
    }

    g_strikeObserver = NULL;
    g_sim = NULL;

    // Put the world back.
    if ( st.bountyUntil >= 0 ) RiDefenseBountyWithdraw ( RiHeatName ( st.bountyBy.c_str () ).c_str () );
    world->date.SetDate ( &savedDate );
    RiDiffSet ( "c1_aggression", savedAggression );
    if ( rec ) rec->ChangeField ( (char *) "Convictions", (char *) savedConvictions.c_str () );
    for ( int i = db.GetDataSize () - 1; i >= 0; --i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && strcmp ( d->title, PLANTED_FILE ) == 0 ) db.RemoveDataFile ( i );
    }
    for ( size_t i = 0; i < savedFiles.size (); ++i ) {
        const RiDefFile &sf = savedFiles [i];
        if ( db.ContainsData ( (char *) sf.title.c_str (), sf.version ) ) continue;
        Data *data = new Data ();
        data->SetTitle ( (char *) sf.title.c_str () );
        data->SetDetails ( sf.type, sf.size, sf.encrypted, sf.compressed, sf.version, sf.softwareType );
        if ( !db.PutData ( data ) ) delete data;
    }
    while ( player->messages.Size () > mailBefore ) {
        int last = player->messages.Size () - 1;
        delete player->messages.GetData ( last );
        player->messages.RemoveData ( last );
    }
    while ( player->missions.Size () > missionsBefore ) {
        int last = player->missions.Size () - 1;
        delete player->missions.GetData ( last );
        player->missions.RemoveData ( last );
    }
    int delta = player->GetBalance () - balanceBefore;
    if ( delta != 0 ) player->ChangeBalance ( -delta, (char *) "simulation" );
    RiHeatClear ();
    for ( size_t i = 0; i < savedHeat.size (); ++i ) RiHeatSet ( savedHeat [i].key.c_str (), savedHeat [i].heat );
    st = savedState;
    st.lastNow = -1;

    char line [512];
    snprintf ( line, sizeof ( line ),
               "%d game days at aggression x%.1f: %d threats (intrusion %d, backtrace %d, flood %d, frame %d, bounty %d), first on day %d; "
               "notice->strike %d..%d min, fewest signs %d; %d landed, %d lost the trail; %d time jumps; unfair %d, overlapping %d, cooldown broken %d",
               days, aggression, result.threats, result.strikes [RI_STRIKE_INTRUSION], result.strikes [RI_STRIKE_BACKTRACE],
               result.strikes [RI_STRIKE_FLOOD], result.strikes [RI_STRIKE_FRAME], result.strikes [RI_STRIKE_BOUNTY], result.daysToFirst,
               result.minWarning, result.maxWarning, result.minSigns, result.landed, result.stopped, result.jumps,
               result.unfair, overlapping, cooldownBroken );
    report = line;
    result.unfair += overlapping + cooldownBroken;
    return result.unfair == 0;
}
