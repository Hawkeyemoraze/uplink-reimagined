// ReImagined (C7 extortion): the five-stage ransom case inside the game, see extortgame.h

#include <stdio.h>
#include <string.h>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/localization/localization.h"
#include "reimagined/heat/heat.h"
#include "reimagined/industry/industry.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8rules.h"
#include "reimagined/c8/exchange.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/defense/bountymission.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/extortion.h"
#include "reimagined/c7/extortgame.h"

#include "mmgr.h"

namespace {

struct State
{
    State () : enabled ( false ), salt ( 0 ) {}
    bool enabled;                               // profile made with this feature
    unsigned int salt;
    std::set<std::string> visited;              // computers already given their files
    std::map<std::string, int> known;           // company -> recon bits (1 backups, 2 insurance, 4 retainer)
};

State g;
std::string g_alarmIp;                          // transfer alarm on this system, until the player connects elsewhere

// Consequences of the responses (stage 4): marked money, traces found by response teams, bounties.
struct Resp
{
    Resp () : marked ( 0 ) {}
    int marked;                                 // marked ransom credits that may still be unlaundered
    std::set<std::string> traced;               // machines where a response team already found the player's log
    std::set<std::string> bountied;             // companies that already posted a bounty because of extortion
    std::set<std::string> boosted;              // machines whose restore the player sped up by taking the response contract
};
Resp g_resp;

Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

const char *kReconStem [3] = { "Backup_Schedule", "Insurance_Policy", "IR_Retainer" };

// generic valuable files, one per data kind, used beside the industry's own assets
const char *kGenericStem [RI_DATA_KINDS] = { "Customer_Records", "Product_Designs", "Ledger_Accounts", "Board_Mailbox", "Lab_Notebooks" };

std::string Tag ( unsigned int h )
{
    char tag [8];
    UplinkSnprintf ( tag, sizeof ( tag ), ".%03x", h & 0xFFFu );
    return tag;
}

bool Excluded ( Computer *comp )
{
    return !comp || RiC7ProtectedCompany ( comp->companyname ) ||
           ( comp->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE && comp->TYPE != COMPUTER_TYPE_CENTRALMAINFRAME );
}

int Pick ( unsigned int h, const int *odds, int n )
{
    int total = 0;
    for ( int i = 0; i < n; ++i ) total += odds [i];
    if ( total <= 0 ) return 0;
    int roll = (int) ( h % (unsigned int) total );
    for ( int i = 0; i < n; ++i ) { if ( roll < odds [i] ) return i; roll -= odds [i]; }
    return n - 1;
}

int LockType ( Computer *comp )
{
    if ( comp->TYPE == COMPUTER_TYPE_CENTRALMAINFRAME ) return RI_LOCK_MAINFRAME;
    if ( comp->TYPE == COMPUTER_TYPE_INTERNALSERVICESMACHINE ) return RI_LOCK_INTERNAL;
    return RI_LOCK_FILESERVER;
}

bool RansomTargetType ( Computer *comp )
{
    return ( comp->TYPE & ( COMPUTER_TYPE_INTERNALSERVICESMACHINE | COMPUTER_TYPE_CENTRALMAINFRAME | COMPUTER_TYPE_PUBLICACCESSSERVER ) ) != 0;
}

RiExtCase *FindCase ( const char *ip, bool activeOnly )
{
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i )
        if ( cases [i].ip == ip && ( !activeOnly || RiExtActive ( cases [i] ) ) ) return &cases [i];
    return NULL;
}

void Mail ( const char *subject, const char *body )
{
    RiC7Mail ( UT ( "reimagined.c7.ransom_from", "Ransomware" ), subject, body );
}

const char *BackupWord ( int b )
{
    switch ( b ) {
        case RI_BACKUP_NONE:    return UT ( "reimagined.c7x.backup_none", "none" );
        case RI_BACKUP_STALE:   return UT ( "reimagined.c7x.backup_stale", "stale (weeks old)" );
        case RI_BACKUP_NIGHTLY: return UT ( "reimagined.c7x.backup_nightly", "nightly" );
        case RI_BACKUP_OFFSITE: return UT ( "reimagined.c7x.backup_offsite", "offsite, tested" );
        default:                return UT ( "reimagined.c7x.unknown", "unknown" );
    }
}

const char *InsuranceWord ( int i )
{
    switch ( i ) {
        case RI_INSURE_NONE:     return UT ( "reimagined.c7x.insure_none", "none" );
        case RI_INSURE_CAPPED:   return UT ( "reimagined.c7x.insure_capped", "capped policy" );
        case RI_INSURE_GENEROUS: return UT ( "reimagined.c7x.insure_generous", "generous policy" );
        default:                 return UT ( "reimagined.c7x.unknown", "unknown" );
    }
}

const char *RetainerWord ( int r )
{
    if ( r < 0 ) return UT ( "reimagined.c7x.unknown", "unknown" );
    return r ? UT ( "reimagined.c7x.retainer_yes", "on retainer" ) : UT ( "reimagined.c7x.retainer_no", "none" );
}

} // namespace

static void Remark ( const char *topic, const char *text, const char *company );
static void MaybeBounty ( const char *company );
static void FedsCalled ( const RiExtCase &c );

// ---- profile switch, truth and recon ------------------------------------------------------

bool RiExtEnabled () { return g.enabled; }

void RiExtOnNewGame ()
{
    g = State ();
    g.enabled = true;
    for ( int i = 0; i < 4; ++i ) g.salt = ( g.salt << 8 ) | (unsigned int) NumberGenerator::RandomNumber ( 256 );
    if ( !g.salt ) g.salt = 0xC7E7u;
    g_alarmIp.clear ();
    g_resp = Resp ();
    RiExtNpcReset ();
    RiExtGet ().Clear ();
}

int RiExtTruthBackups ( const char *company )
{
    return Pick ( RiC8Hash ( g.salt, company, "backups", 0xB1u ), RiExtTune ().backupOdds, 4 );
}

int RiExtTruthInsurance ( const char *company )
{
    return Pick ( RiC8Hash ( g.salt, company, "insurance", 0xB2u ), RiExtTune ().insuranceOdds, 3 );
}

bool RiExtTruthRetainer ( const char *company )
{
    Company *c = game->GetWorld ()->GetCompany ( (char *) company );
    float chance = c && c->size >= 30 ? RiExtTune ().irChanceLarge : RiExtTune ().irChanceSmall;
    return ( RiC8Hash ( g.salt, company, "retainer", 0xB3u ) % 1000u ) < (unsigned int) ( chance * 1000.0f + 0.5f );
}

int RiExtKnown ( const char *company )
{
    std::map<std::string, int>::const_iterator it = g.known.find ( company ? company : "" );
    return it == g.known.end () ? 0 : it->second;
}

std::string RiExtReconTitle ( const char *company, int which )
{
    if ( which < 0 || which > 2 ) return "";
    return std::string ( kReconStem [which] ) + Tag ( RiC8Hash ( g.salt, company, "recon", 0xECu ) );
}

// ---- valuable files -------------------------------------------------------------------------

std::vector<RiExtFile> RiExtValuables ( Computer *comp )
{
    std::vector<RiExtFile> out;
    if ( Excluded ( comp ) ) return out;
    const RiExtTuning &t = RiExtTune ();
    unsigned int h0 = RiC8Hash ( g.salt, comp->ip, comp->companyname, 0xF0u );
    std::string tag = Tag ( h0 );
    int count = t.fileCountMin + (int) ( ( h0 >> 12 ) % (unsigned int) ( t.fileCountMax - t.fileCountMin + 1 ) );
    int assets = RiIndustryAssetCount ( comp->companyname );
    for ( int i = 0; i < count; ++i ) {
        unsigned int h = RiC8Hash ( g.salt, comp->ip, comp->companyname, 0xF1u + (unsigned int) i );
        RiExtFile f;
        if ( i < 2 && assets > 0 ) {
            // the industry's own crown jewels: its first two picks are worth half as much again
            f.name = RiIndustryAssetFile ( comp->companyname, (int) ( ( h0 / 7u + (unsigned int) i * ( assets > 1 ? assets - 1 : 1 ) ) % (unsigned int) assets ) );
            f.kind = ( h & 1u ) ? RI_DATA_SECRETS : RI_DATA_RESEARCH;
        }
        else {
            f.kind = (int) ( ( h0 / 13u + (unsigned int) i ) % RI_DATA_KINDS );
            f.name = kGenericStem [f.kind];
        }
        f.name += tag;
        f.value = t.fileValueMin + (int) ( ( h >> 4 ) % (unsigned int) ( t.fileValueMax - t.fileValueMin + 1 ) );
        if ( i < 2 && assets > 0 ) f.value += f.value / 2;
        f.sizeGq = t.fileSizeMin + (int) ( ( h >> 14 ) % (unsigned int) ( t.fileSizeMax - t.fileSizeMin + 1 ) );
        bool duplicate = false;
        for ( size_t k = 0; k < out.size (); ++k ) if ( out [k].name == f.name ) duplicate = true;
        if ( !duplicate && f.name.size () < SIZE_DATA_TITLE ) out.push_back ( f );
    }
    return out;
}

std::vector<RiExtFile> RiExtTaken ( Computer *comp )
{
    std::vector<RiExtFile> all = RiExtValuables ( comp ), out;
    DataBank &mem = ThePlayer ()->gateway.databank;
    for ( size_t i = 0; i < all.size (); ++i )
        if ( mem.GetData ( (char *) all [i].name.c_str () ) ) out.push_back ( all [i] );
    return out;
}

static bool PutFile ( DataBank &db, const std::string &title, int size )
{
    if ( db.GetData ( (char *) title.c_str () ) ) return false;
    Data *d = new Data ();
    d->SetTitle ( (char *) title.c_str () );
    d->SetDetails ( DATATYPE_DATA, size, 0, 0 );
    if ( db.FindValidPlacement ( d ) == -1 ) db.SetSize ( db.GetSize () + size );     // company storage grows to hold it
    if ( db.PutData ( d ) ) return true;
    delete d;
    return false;
}

int RiExtPlaceOn ( Computer *comp, bool force )
{
    if ( !comp || ( !force && !g.enabled ) || Excluded ( comp ) ) return 0;
    if ( !force && g.visited.count ( comp->ip ) ) return 0;
    g.visited.insert ( comp->ip );

    int placed = 0;
    std::vector<RiExtFile> files = RiExtValuables ( comp );
    for ( size_t i = 0; i < files.size (); ++i )
        if ( PutFile ( comp->databank, files [i].name, files [i].sizeGq ) ) ++placed;
    if ( comp->TYPE == COMPUTER_TYPE_INTERNALSERVICESMACHINE ) {
        for ( int k = 0; k < 3; ++k ) {
            if ( k == 2 && !RiExtTruthRetainer ( comp->companyname ) ) continue;       // no retainer, no contract on file
            if ( k == 1 && RiExtTruthInsurance ( comp->companyname ) == RI_INSURE_NONE ) continue;
            if ( PutFile ( comp->databank, RiExtReconTitle ( comp->companyname, k ), 1 ) ) ++placed;
        }
    }
    if ( placed ) printf ( "C7X: placed %d file(s) on %s\n", placed, comp->name );
    return placed;
}

void RiExtOnPlayerConnect ( Computer *comp )
{
    g_alarmIp.clear ();
    RiExtPlaceOn ( comp, false );
}

float RiExtAlarmTraceFactor ( const char *tracerIP )
{
    return tracerIP && !g_alarmIp.empty () && g_alarmIp == tracerIP ? RiExtTune ().alarmTraceSpeed : 1.0f;
}

void RiExtOnFileCopied ( Data *data, bool remote )
{
    if ( !g.enabled || !data || !remote || !ThePlayer ()->IsConnected () ) return;
    VLocation *vl = ThePlayer ()->GetRemoteHost ();
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( Excluded ( comp ) ) return;
    const char *company = comp->companyname;

    // a recon file: the player now knows what it says
    for ( int k = 0; k < 3; ++k ) {
        if ( RiExtReconTitle ( company, k ) != data->title ) continue;
        int bit = 1 << k;
        if ( g.known [company] & bit ) return;
        g.known [company] |= bit;
        if ( k != 2 && comp->TYPE == COMPUTER_TYPE_INTERNALSERVICESMACHINE ) {
            // reading their paperwork also shows what is missing from it
            if ( !RiExtTruthRetainer ( company ) ) g.known [company] |= 4;
            if ( RiExtTruthInsurance ( company ) == RI_INSURE_NONE ) g.known [company] |= 2;
        }
        char subject [128], body [512];
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.recon_subject", "Recon: {1}" ), company );
        int known = g.known [company];
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.recon_body",
                   "What the files copied from {1} say so far.\n\nBackups: {2}\nCyber insurance: {3}\nIncident-response team: {4}\n\n"
                   "Good backups mean a fast restore and a low offer. Insurance means they can afford more. A response team speeds the restore up and searches for your logs." ),
                   company,
                   BackupWord ( ( known & 1 ) ? RiExtTruthBackups ( company ) : -1 ),
                   InsuranceWord ( ( known & 2 ) ? RiExtTruthInsurance ( company ) : -1 ),
                   RetainerWord ( ( known & 4 ) ? ( RiExtTruthRetainer ( company ) ? 1 : 0 ) : -1 ) );
        Mail ( subject, body );
        RiStatAdd ( "c7x.recon_files" );
        return;
    }

    // a valuable file leaving a monitored system may be noticed
    std::vector<RiExtFile> files = RiExtValuables ( comp );
    for ( size_t i = 0; i < files.size (); ++i ) {
        if ( files [i].name != data->title ) continue;
        RiStatAdd ( "c7x.files_taken" );
        if ( g_alarmIp == comp->ip ) return;                                            // already noticed
        bool flood = RiC7TraceDivisor ( comp->ip ) < 1.0f;
        int perGq = RiExtTransferAlarm ( RiC7HighestSecurity ( comp ), comp->security.IsRunning_Monitor (), flood );
        bool noticed = false;
        for ( int q = 0; q < data->size && !noticed; ++q ) noticed = NumberGenerator::RandomNumber ( 1000 ) < perGq;
        if ( !noticed ) return;
        g_alarmIp = comp->ip;
        RiC7CorpHeat ( company, RiExtTune ().heatExfil, "data transfer noticed" );
        ThePlayer ()->GetConnection ()->BeginTrace ();
        RiStatAdd ( "c7x.transfer_alarms" );
        printf ( "C7X: transfer alarm on %s\n", comp->name );
        return;
    }
}

// ---- recon: the case file -------------------------------------------------------------------

static RiExtCaseSetup BuildSetup ( Computer *comp, int tier, bool truth )
{
    Company *company = game->GetWorld ()->GetCompany ( comp->companyname );
    const RiMktCompany *m = RiMarketGet ().Find ( comp->companyname );
    RiExtCaseSetup s;
    s.ip = comp->ip; s.company = comp->companyname; s.machine = comp->name;
    s.tier = tier;
    s.companySize = company ? company->size : 20;
    s.security = RiC7HighestSecurity ( comp );
    s.valuation = (float) RiUndergroundValuationFactor ( comp->companyname );
    s.payMod = RiC7LifestylePayMod ( comp->companyname );
    s.lockType = LockType ( comp );
    s.expanding = m && m->life == RI_LIFE_EXPANDING;
    s.payKnob = RiC7PayKnob ();
    s.credibility = RiExtCredibility ();
    s.deadlineHours = RiExtTune ().deadlineChoices [1];
    std::vector<RiExtFile> all = RiExtValuables ( comp );
    s.valueTotal = 0;
    for ( size_t i = 0; i < all.size (); ++i ) s.valueTotal += all [i].value;
    s.taken = RiExtTaken ( comp );
    if ( truth ) {
        s.backups = RiExtTruthBackups ( comp->companyname );
        s.insurance = RiExtTruthInsurance ( comp->companyname );
        s.retainer = RiExtTruthRetainer ( comp->companyname ) ? 1 : 0;
    }
    return s;
}

int RiExtCountActive ()
{
    int n = 0;
    const std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i ) if ( RiExtActive ( cases [i] ) ) ++n;
    return n;
}

int RiExtCheckTarget ( float version, RiExtCaseFile *out )
{
    RiC7LoadTuning ();
    Computer *comp;
    int r = RiC7ConnectedAdmin ( &comp );
    if ( out ) { out->ip = comp ? comp->ip : ""; out->machine = comp ? comp->name : ""; out->company = comp ? comp->companyname : ""; }
    if ( r != RI_C7_OK ) return r;
    if ( !RansomTargetType ( comp ) || RiC7ProtectedCompany ( comp->companyname ) || !comp->isrunning ) return RI_C7_BADTARGET;
    if ( FindCase ( comp->ip, true ) ) return RI_C7_EXISTS;
    int tier = RiC7Tier ( version, 3 );
    if ( RiExtCountActive () + RiRansomCountOpen () >= RiC7Tune ().ransomMaxCases [tier - 1] ) return RI_C7_LIMIT;
    if ( RiRansomOnCooldown ( comp->companyname, RiC7DayNow () ) ) return RI_C7_COOLDOWN;

    if ( out ) {
        int known = RiExtKnown ( comp->companyname );
        out->backups   = ( known & 1 ) ? RiExtTruthBackups ( comp->companyname ) : RI_BACKUP_UNKNOWN;
        out->insurance = ( known & 2 ) ? RiExtTruthInsurance ( comp->companyname ) : RI_INSURE_UNKNOWN;
        out->retainer  = ( known & 4 ) ? ( RiExtTruthRetainer ( comp->companyname ) ? 1 : 0 ) : -1;
        RiExtCaseSetup s = BuildSetup ( comp, tier, false );
        out->filesTotal = (int) RiExtValuables ( comp ).size ();
        out->filesTaken = (int) s.taken.size ();
        int taken = 0;
        for ( size_t i = 0; i < s.taken.size (); ++i ) taken += s.taken [i].value;
        out->leverage = RiExtLeverage ( taken, s.valueTotal );
        RiExtEstimateBand ( s, out->backups, out->insurance, &out->low, &out->high );
        out->demand = RiExtSuggestDemand ( s, out->backups, out->insurance );
    }
    return RI_C7_OK;
}

int RiExtEncryptTicks ( float version )
{
    Computer *comp;
    if ( RiC7ConnectedAdmin ( &comp ) != RI_C7_OK ) return 0;
    Company *company = game->GetWorld ()->GetCompany ( comp->companyname );
    int size = company ? company->size : 20;
    return (int) ( RiExtEncryptSeconds ( size >= 30 ? 2 : size >= 15 ? 1 : 0, RiC7Tier ( version, 3 ) ) * 60.0f );
}

int RiExtWipeTicks () { return (int) ( RiExtTune ().wipeSeconds * 60.0f ); }

// ---- stage 3: the lock ----------------------------------------------------------------------

int RiExtLock ( const char *ip, float version, bool partial )
{
    RiC7LoadTuning ();
    Computer *comp = ip ? RiC7ComputerAt ( ip ) : NULL;
    if ( !comp || !RansomTargetType ( comp ) || RiC7ProtectedCompany ( comp->companyname ) || !comp->isrunning ) return RI_C7_BADTARGET;
    if ( FindCase ( ip, true ) ) return RI_C7_EXISTS;
    int tier = RiC7Tier ( version, 3 );
    if ( RiExtCountActive () + RiRansomCountOpen () >= RiC7Tune ().ransomMaxCases [tier - 1] ) return RI_C7_LIMIT;
    if ( RiRansomOnCooldown ( comp->companyname, RiC7DayNow () ) ) return RI_C7_COOLDOWN;

    RiExtCaseSetup s = BuildSetup ( comp, tier, true );
    s.partialLock = partial;
    s.seed = (uint32_t) NumberGenerator::RandomNumber ( 0x7FFFFFF ) + 1u;
    int known = RiExtKnown ( comp->companyname );
    RiExtCase c = RiExtOpen ( s );
    // the opening demand comes from what the player knows, not from the truth
    c.demand = RiExtSuggestDemand ( s, ( known & 1 ) ? s.backups : RI_BACKUP_UNKNOWN, ( known & 2 ) ? s.insurance : RI_INSURE_UNKNOWN );

    // an earlier, closed case on this machine makes way for the new one
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( int i = (int) cases.size () - 1; i >= 0; --i ) if ( cases [i].ip == c.ip ) cases.erase ( cases.begin () + i );
    cases.push_back ( c );
    RiRansomSetCooldown ( comp->companyname, RiC7DayNow () );

    RiC7LeaveLog ( comp, RI_RANSOM_LOG_TEXT );
    comp->SetIsRunning ( false );
    const RiExtTuning &t = RiExtTune ();
    RiC7CorpHeat ( comp->companyname, (int) ( t.heatLock * t.machineHeat [c.lockType] + 0.5f ), "ransomware" );
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_SYSTEM_SHUTDOWN, 0.4, true, false );
    RiStatAdd ( "c7.ransom_locked" );
    if ( c.valueTaken > 0 ) RiStatAdd ( "c7x.cases_with_data" );
    RiC7AttackNoticed ( comp->companyname );

    char subject [128], part [400];
    std::string body;
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_open_subject", "Ransom case opened: {1}" ), c.company.c_str () );
    UtFormat ( part, sizeof ( part ), UT ( "reimagined.c7x.open_body_1", "{1} is locked{2} and {3} has your demand for {4} credits.\n\n" ),
               comp->name, partial ? UT ( "reimagined.c7x.open_partial", " (partly: the encryption was interrupted)" ) : "",
               c.company.c_str (), UtArg ( c.demand ) );
    body += part;
    UtFormat ( part, sizeof ( part ), UT ( "reimagined.c7x.open_body_2", "Data taken: {1} of {2} valuable files. Backups: {3}. Insurance: {4}. Response team: {5}.\n\n" ),
               UtArg ( (int) c.takenFiles.size () ), UtArg ( (int) RiExtValuables ( comp ).size () ),
               BackupWord ( ( known & 1 ) ? c.backups : -1 ), InsuranceWord ( ( known & 2 ) ? c.insurance : -1 ),
               RetainerWord ( ( known & 4 ) ? ( c.irHour >= 0 ? 1 : 0 ) : -1 ) );
    body += part;
    UtFormat ( part, sizeof ( part ), UT ( "reimagined.c7x.open_body_3",
               "They answer every {1} hours and the case closes after {2}. Their offers rise while their systems stay down, and fall as the backups come back.\n\n"
               "Delete the log on {3} before the case closes, or the attack is traced to you." ),
               UtArg ( t.roundHours ), UtArg ( c.deadline ), comp->name );
    body += part;
    // The Financial Conduct Commission reads the calendar: positions opened before this lock are
    // marked by the market shock above (market/trading_game.cpp), so say so.
    if ( RiTradingGet ().NotionalUsed ( comp->companyname ) > 0.0 || RiTradingGet ().LotShares ( comp->companyname ) > 0 ) {
        UtFormat ( part, sizeof ( part ), UT ( "reimagined.c7x.open_trading",
                   "\n\nWarning: you hold positions in {1}. The Financial Conduct Commission compares the dates of your trades with the dates of your attacks, and profit it ties to this one will be treated as dirty money." ),
                   c.company.c_str () );
        body += part;
    }
    Mail ( subject, body.c_str () );
    if ( c.feds ) FedsCalled ( c );
    return RI_C7_OK;
}

bool RiExtCanWipe ( const char *ip )
{
    RiExtCase *c = ip ? FindCase ( ip, true ) : NULL;
    if ( !c || !RiExtCanWipe ( *c ) ) return false;
    if ( !( RiExtKnown ( c->company.c_str () ) & 1 ) ) return false;                   // needs the backup schedule
    Computer *comp;
    return RiC7ConnectedAdmin ( &comp ) == RI_C7_OK && comp && c->ip == comp->ip;
}

bool RiExtWipe ( const char *ip )
{
    if ( !RiExtCanWipe ( ip ) ) return false;
    RiExtCase *c = FindCase ( ip, true );
    if ( !RiExtApplyWipe ( *c ) ) return false;
    RiC7CorpHeat ( c->company.c_str (), RiExtTune ().heatWipe, "backups wiped" );
    RiStatAdd ( "c7x.backups_wiped" );
    return true;
}

// ---- the hourly step ------------------------------------------------------------------------

static void TracedCheck ( const RiExtCase &c, Computer *comp )
{
    if ( !comp || !RiC7HasLog ( comp, RI_RANSOM_LOG_TEXT ) ) return;
    RiHeatAdd ( "feds", 5, "ransomware traced" );
    RiC7CorpHeat ( c.company.c_str (), 15, "ransomware traced" );
    char reason [160], subject [128], body [512];
    UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.ransom_fine_reason", "You locked our system {1} and demanded payment." ), comp->name );
    RiC7Fine ( c.company.c_str (), RiC7Tune ().ransomFinePerTier * c.tier, reason );
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_traced_subject", "Attack on {1} traced to you" ), c.company.c_str () );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.ransom_traced_body", "{1}'s investigators found the log you left on {2}. A fine has been issued." ), c.company.c_str (), comp->name );
    Mail ( subject, body );
    RiStatAdd ( "c7.ransom_traced" );
    g_resp.traced.insert ( c.ip );
    MaybeBounty ( c.company.c_str () );
}

// A response team arrives: it combs the company's systems for what the player left behind.
static void Sweep ( const RiExtCase &c )
{
    Computer *comp = RiC7ComputerAt ( c.ip.c_str () );
    bool log = comp && RiC7HasLog ( comp, RI_RANSOM_LOG_TEXT ) && !g_resp.traced.count ( c.ip );
    if ( log ) TracedCheck ( c, comp );
    RiC7AttackNoticed ( c.company.c_str () );                       // white hat backdoors left in this company may be found
    if ( NumberGenerator::RandomUniformNumber () < RiExtTune ().irOwnChance ) RiExtPostIrContract ( c.company.c_str (), true );
    int found = RiImplantSweep ( c.company.c_str () );
    Remark ( "c7x.ir", UT ( "reimagined.c7x.daemon_ir", "a response team just showed up at {1}. check the logs on that machine." ), c.company.c_str () );
    char subject [128], body [400];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.sweep_subject", "{1}'s response team found something" ), c.company.c_str () );
    if ( log )
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.sweep_log", "The response team found the log you left behind and traced it to you. A fine has been issued." ) );
    else if ( found > 0 )
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.sweep_implant", "The response team found {1} piece(s) of your code on {2}'s systems and removed them." ), UtArg ( found ), c.company.c_str () );
    else return;
    Mail ( subject, body );
    RiStatAdd ( "c7x.sweeps_found" );
}

// Applies the outcome of a case that just stopped being active.
static void Settle ( RiExtCase &c )
{
    bool again = c.settled || c.threatened;     // second close, after a leak threat reopened the case
    c.settled = true;
    RiExtWithdrawIrContract ( c.company.c_str () );
    Computer *comp = RiC7ComputerAt ( c.ip.c_str () );
    if ( comp ) comp->SetIsRunning ( true );
    const char *sysname = comp ? comp->name : c.ip.c_str ();
    const char *company = c.company.c_str ();

    char subject [128], body [640], headline [128], story [512];
    if ( c.state == RI_EXT_PAID ) {
        char reason [96];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.ransom_pay_reason", "Settlement from {1}" ), company );
        RiC7Pay ( RiWorldEconAuthorise ( company, c.paid, RI_ECO_PAY_RANSOM ), reason, "ransom" );     // ReImagined: living economy
        if ( c.marked ) {
            g_resp.marked += c.paid;
            RiStatAdd ( "c7x.marked_payments" );
            RiC7Mail ( UT ( "reimagined.c7x.marked_from", "Tumbler operator" ), UT ( "reimagined.c7x.marked_subject", "Careful with that payment" ),
                       UT ( "reimagined.c7x.marked_body", "The serial numbers on that payment were recorded by the police. Until it is washed it will keep drawing attention, and a mix that carries it is more likely to be traced." ) );
        }
        RiExtCredOnPaid ();
        Remark ( "c7x.paid", UT ( "reimagined.c7x.daemon_paid", "{1} paid up. wash it before somebody follows the money." ), company );
        RiStatAdd ( "c7.ransom_paid" );
        RiStatAdd ( "c7.ransom_credits", c.paid );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_paid_subject", "{1} paid" ), company );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.paid_body", "{1} credits from {2} have reached your account. {3} is running again." ), UtArg ( c.paid ), company, sysname );
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_paid_head", "{1} pays hackers to restore its systems" ), company );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_paid_body", "{1} has confirmed that it paid an undisclosed sum to the group that locked one of its computer systems. Analysts question whether its backups were adequate." ), company );
        RiMarketGet ().ApplyShock ( company, RI_SHOCK_BAD_NEWS, 0.2, true, false );
    }
    else {
        if ( !again ) {
            RiC7CorpHeat ( company, RiC7Tune ().ransomHeatFailed, "ransomware failed" );
            RiStatAdd ( "c7.ransom_restored" );
        }
        const char *why;
        switch ( c.state ) {
            case RI_EXT_RESTORED: why = UT ( "reimagined.c7x.end_restored", "restored its systems from backups and stopped answering" ); break;
            case RI_EXT_REFUSED:  why = UT ( "reimagined.c7x.end_refused", "refuses to deal with you" ); break;
            case RI_EXT_WALKED:   why = UT ( "reimagined.c7x.end_walked", "is no longer hearing from you" ); break;
            default:              why = UT ( "reimagined.c7x.end_expired", "let your deadline pass" ); break;
        }
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.end_subject", "No deal with {1}" ), company );
        if ( RiExtCanLeak ( c ) )
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.end_body_data", "{1} {2}. {3} is running again.\n\nYou still hold {4} of their files. Keep them in memory: stolen data is worth something to other people." ),
                       company, why, sysname, UtArg ( (int) c.takenFiles.size () ) );
        else
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.end_body", "{1} {2}. {3} is running again. The case is closed." ), company, why, sysname );
        if ( c.state == RI_EXT_REFUSED ) {
            // a public refusal: the company says it will never deal, and the market likes the stance
            UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7x.news_refuse_head", "{1}: we do not negotiate with criminals" ), company );
            UtFormat ( story, sizeof ( story ), c.payMod <= 0
                       ? UT ( "reimagined.c7x.news_refuse_policy", "{1} said today that, as a matter of policy, it will never pay or talk to the group that attacked one of its computer systems. Police are investigating." )
                       : UT ( "reimagined.c7x.news_refuse_body", "{1} has told reporters it will not pay the group that locked one of its systems, and has called in the police. Its share price edged up on the news." ), company );
            if ( !again ) RiMarketGet ().ApplyShock ( company, RI_SHOCK_GOOD_NEWS, 0.15, true, false );
        }
        else {
            UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_restored_head", "{1} recovers from attack without paying" ), company );
            UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_restored_body", "{1} says its systems are back online after an attack that locked one of its computers. It refused the attackers' demands." ), company );
        }
    }
    Mail ( subject, body );
    if ( !again || c.state == RI_EXT_PAID ) RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company, headline, story );
    if ( !again && !g_resp.traced.count ( c.ip ) ) TracedCheck ( c, comp );
}

// The Script Daemon, when installed, says a line about it. {1} is the company.
static void Remark ( const char *topic, const char *text, const char *company )
{
    char line [200];
    UtFormat ( line, sizeof ( line ), text, company );
    RiDaemonSay ( topic, line );
}

// A company that traced or was leaked on posts a bounty once its heat is high enough.
static void MaybeBounty ( const char *company )
{
    if ( !company || g_resp.bountied.count ( company ) ) return;
    if ( RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, company ).c_str () ) < RiExtTune ().bountyHeat ) return;
    if ( !RiDefenseBountyPost ( company ) ) return;
    g_resp.bountied.insert ( company );
    RiStatAdd ( "c7x.bounties" );
}

// The feds were called: heat now, and a heads-up so the player knows what to expect.
static void FedsCalled ( const RiExtCase &c )
{
    RiHeatAdd ( "feds", RiExtTune ().heatFeds, "ransomware reported" );
    char subject [128], body [400];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.feds_subject", "{1} has called the federal police" ), c.company.c_str () );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.feds_body",
               "Federal investigators are working with {1}. Expect them to pay less, and to watch where the money goes." ), c.company.c_str () );
    Mail ( subject, body );
    Remark ( "c7x.feds", UT ( "reimagined.c7x.daemon_feds", "{1} called the feds. they will be watching the money." ), c.company.c_str () );
    RiStatAdd ( "c7x.feds_called" );
}

// The company's answer after a negotiation round, in its own voice.
static void RoundMail ( const RiExtCase &c, int offerBefore )
{
    const char *company = c.company.c_str ();
    char subject [128], part [400], from [128];
    std::string body;
    UtFormat ( from, sizeof ( from ), UT ( "reimagined.c7x.voice_from", "{1} crisis desk" ), company );
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.offer_subject", "{1} answers: {2} credits" ), company, UtArg ( c.offer ) );
    const char *voice;
    if ( c.rounds == 1 )
        voice = UT ( "reimagined.c7x.voice_first", "We have read your message. We do not accept your figure. Our board has authorised {1} credits and no more for the return of our systems." );
    else if ( c.offer < offerBefore )
        voice = UT ( "reimagined.c7x.voice_falling", "Our engineers are making progress without you. Every hour you wait, your key is worth less to us. Our offer is now {1} credits." );
    else if ( c.offer == offerBefore )
        voice = UT ( "reimagined.c7x.voice_flat", "Our position has not changed. {1} credits. We suggest you take it." );
    else if ( c.threatened )
        voice = UT ( "reimagined.c7x.voice_threat", "Do not publish those files. We can go to {1} credits if this ends today." );
    else if ( c.proofSent )
        voice = UT ( "reimagined.c7x.voice_proof", "We have verified the sample you sent. Our lawyers are involved now. We can go to {1} credits." );
    else
        voice = UT ( "reimagined.c7x.voice_rising", "This is costing us more than we would like. We can raise our offer to {1} credits." );
    UtFormat ( part, sizeof ( part ), voice, UtArg ( c.offer ) );
    body += part;
    UtFormat ( part, sizeof ( part ), UT ( "reimagined.c7x.offer_tail", "\n\n(Your demand stands at {1} credits. They answer again in {2} hours; the case closes in {3}. Open the Ransom Desk from the Ransomware tool to respond.)" ),
               UtArg ( c.demand ), UtArg ( RiExtTune ().roundHours ), UtArg ( c.deadline - c.hours ) );
    body += part;
    RiC7Mail ( from, subject, body.c_str () );
}

static void DealMail ( const RiExtCase &c )
{
    char subject [128], body [512];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.deal_subject", "Deal with {1}: {2} credits" ), c.company.c_str (), UtArg ( c.paid ) );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.deal_body", "{1} has agreed to pay {2} credits. The money should arrive in about {3} hours." ),
               c.company.c_str (), UtArg ( c.paid ), UtArg ( c.payHour - c.hours ) );
    Mail ( subject, body );
}

// ---- the Ransom Desk ------------------------------------------------------------------------

int RiExtHeld ( const RiExtCase &c )
{
    DataBank &mem = ThePlayer ()->gateway.databank;
    int n = 0;
    for ( size_t i = 0; i < c.takenFiles.size (); ++i )
        if ( mem.GetData ( (char *) c.takenFiles [i].c_str () ) ) ++n;
    return n;
}

static void DropFiles ( const RiExtCase &c )
{
    DataBank &mem = ThePlayer ()->gateway.databank;
    for ( size_t i = 0; i < c.takenFiles.size (); ++i )
        for ( int d = mem.GetDataSize () - 1; d >= 0; --d ) {
            Data *data = mem.GetDataFile ( d );
            if ( data && c.takenFiles [i] == data->title ) mem.RemoveDataFile ( d );
        }
}

static RiExtCase *DeskCase ( size_t index )
{
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    return index < cases.size () ? &cases [index] : NULL;
}

bool RiExtDeskCanMove ( size_t index, int move )
{
    RiExtCase *c = DeskCase ( index );
    if ( !c ) return false;
    if ( move == RI_MOVE_THREATEN && RiExtHeld ( *c ) == 0 ) return false;
    if ( move == RI_MOVE_PROOF && RiExtHeld ( *c ) == 0 ) return false;
    RiExtCase trial = *c;
    return RiExtMove ( trial, move ) == RI_MOVE_OK;
}

bool RiExtDeskCanLeak ( size_t index )
{
    RiExtCase *c = DeskCase ( index );
    return c && !RiExtActive ( *c ) && RiExtCanLeak ( *c ) && RiExtHeld ( *c ) > 0;
}

int RiExtDeskHoursToAnswer ( const RiExtCase &c )
{
    int every = RiExtTune ().roundHours < 1 ? 1 : RiExtTune ().roundHours;
    return every - c.hours % every;
}

std::string RiExtDeskTitle ( size_t index )
{
    RiExtCase *c = DeskCase ( index );
    char text [160];
    if ( !c ) return UT ( "reimagined.c7x.desk_empty", "Ransom Desk: no cases" );
    UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_title", "Ransom Desk {1}/{2}: {3}" ),
               UtArg ( (int) index + 1 ), UtArg ( (int) RiExtGet ().cases.size () ), c->company.c_str () );
    return text;
}

std::string RiExtDeskText ( size_t index )
{
    RiExtCase *c = DeskCase ( index );
    if ( !c ) return UT ( "reimagined.c7x.desk_none", "Lock a system with the Ransomware tool to open a case." );
    char line [200];
    std::string text;
    switch ( c->state ) {
        case RI_EXT_OPEN:
            UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_open", "Talking. Answer in {1}h, case closes in {2}h" ),
                       UtArg ( RiExtDeskHoursToAnswer ( *c ) ), UtArg ( c->deadline - c->hours ) );
            break;
        case RI_EXT_PAID:
            if ( c->payLanded ) UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_paid", "Paid {1}c. Case closed" ), UtArg ( c->paid ) );
            else UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_paying", "Deal at {1}c, money arrives in {2}h" ), UtArg ( c->paid ), UtArg ( c->payHour - c->hours ) );
            break;
        case RI_EXT_RESTORED: UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_restored", "They restored from backups. No deal" ) ); break;
        case RI_EXT_REFUSED:  UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_refused", "They refuse to deal" ) ); break;
        case RI_EXT_WALKED:   UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_walked", "You walked away" ) ); break;
        default:              UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_expired", "Deadline passed. No deal" ) ); break;
    }
    text += line; text += "\n";
    UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_money", "Your demand {1}c   Their offer {2}c" ), UtArg ( c->demand ), UtArg ( c->offer ) );
    text += line; text += "\n";
    int known = RiExtKnown ( c->company.c_str () );
    UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_restore", "Restore {1}%   Backups: {2}{3}" ), UtArg ( (int) c->progress ),
               BackupWord ( ( known & 1 ) ? c->backups : -1 ), c->wipedBackups ? UT ( "reimagined.c7x.desk_wiped", " (wiped)" ) : "" );
    text += line; text += "\n";
    UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_data", "Files held {1}/{2}   Leverage {3}%   Credibility {4}" ),
               UtArg ( RiExtHeld ( *c ) ), UtArg ( (int) c->takenFiles.size () ), UtArg ( (int) ( c->leverage * 100.0f + 0.5f ) ), UtArg ( RiExtCredibility () ) );
    text += line; text += "\n";
    if ( RiExtDeskCanLeak ( index ) )
        UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_sale", "Data sells for {1}c to a rival, {2}c on the Exchange" ),
                   UtArg ( RiExtSalePrice ( *c, true ) ), UtArg ( RiExtSalePrice ( *c, false ) ) );
    else if ( c->leaked ) UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_leaked", "Their files are public" ) );
    else if ( c->sold )   UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_sold", "Their files are sold" ) );
    else if ( c->irArrived ) UtFormat ( line, sizeof ( line ), UT ( "reimagined.c7x.desk_ir", "A response team is on site" ) );
    else line [0] = '\0';
    text += line;
    return text;
}

std::string RiExtDeskMove ( size_t index, int move, bool *ok )
{
    if ( ok ) *ok = false;
    RiExtCase *c = DeskCase ( index );
    if ( !c || !RiExtDeskCanMove ( index, move ) ) return UT ( "reimagined.c7x.desk_cannot", "Not possible right now" );
    bool wasOpen = c->state == RI_EXT_OPEN, hadFeds = c->feds;
    RiExtMove ( *c, move );
    if ( ok ) *ok = true;
    if ( move == RI_MOVE_THREATEN && c->feds && !hadFeds ) FedsCalled ( *c );
    char text [200];
    if ( wasOpen && c->state == RI_EXT_PAID ) {
        DealMail ( *c );
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_deal", "Deal: {1}c" ), UtArg ( c->paid ) );
        return text;
    }
    switch ( move ) {
        case RI_MOVE_LOWER:
        case RI_MOVE_RAISE:  UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_demand", "Demand is now {1}c" ), UtArg ( c->demand ) ); break;
        case RI_MOVE_PROOF:  UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_proof", "Sample of their files sent" ) ); RiStatAdd ( "c7x.proofs_sent" ); break;
        case RI_MOVE_EXTEND: UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_extend", "Deadline extended by 24 hours" ) ); break;
        case RI_MOVE_WALK:   UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_walk", "You walked away" ) ); Settle ( *c ); break;
        case RI_MOVE_THREATEN:
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_threat", "Threat sent. They have {1} hours" ), UtArg ( c->deadline - c->hours ) );
            RiC7CorpHeat ( c->company.c_str (), RiExtTune ().heatExfil, "leak threat" );
            RiStatAdd ( "c7x.threats" );
            break;
        default:             UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_hold", "Holding" ) ); break;
    }
    return text;
}

// Marks the data of a closed case as gone, with the heat and the broken word that go with it.
static void LeakCommon ( RiExtCase &c, int corpHeat, const char *why )
{
    RiC7CorpHeat ( c.company.c_str (), corpHeat, why );
    if ( c.state == RI_EXT_PAID ) {
        RiExtCredOnBetray ();                   // they paid for silence
        RiStatAdd ( "c7x.betrayals" );
    }
    DropFiles ( c );
}

std::string RiExtDeskLeak ( size_t index, int outlet, bool *ok )
{
    if ( ok ) *ok = false;
    RiExtCase *c = DeskCase ( index );
    if ( !c || !RiExtDeskCanLeak ( index ) ) return UT ( "reimagined.c7x.desk_cannot", "Not possible right now" );
    const RiExtTuning &t = RiExtTune ();
    const char *company = c->company.c_str ();
    char text [200];
    if ( outlet == RI_LEAK_PUBLISH ) {
        float shock = RiExtLeakShock ( *c );
        bool paid = c->state == RI_EXT_PAID;
        LeakCommon ( *c, t.heatLeakCorp, "data leaked" );
        c->leaked = true;
        RiHeatAdd ( "feds", t.heatLeakFeds, "data leaked" );
        RiMarketGet ().ApplyShock ( company, RI_SHOCK_DATA_STOLEN, shock, true, false );
        char headline [128], story [512];
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7x.news_leak_head", "{1} files dumped online" ), company );
        UtFormat ( story, sizeof ( story ), paid
                   ? UT ( "reimagined.c7x.news_leak_paid", "Internal files stolen from {1} have been published, days after the company paid its attackers to keep them private. Other victims will take note." )
                   : UT ( "reimagined.c7x.news_leak_body", "Internal files stolen from {1} in a recent attack have been published after the company refused to pay. Customers and regulators are asking questions." ), company );
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company, headline, story );
        RiStatAdd ( "c7x.leaks_published" );
        MaybeBounty ( company );
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_publish", "{1}'s files are public" ), company );
    }
    else if ( outlet == RI_LEAK_RIVAL ) {
        int price = RiExtSalePrice ( *c, true );
        const RiMktCompany *mc = RiMarketGet ().Find ( company );
        std::string rival = mc ? mc->rivals [0] : "";
        if ( price <= 0 || rival.empty () ) return UT ( "reimagined.c7x.desk_no_rival", "No rival wants these files" );
        LeakCommon ( *c, t.heatSaleRival, "data sold to a rival" );
        c->sold = true;
        char reason [128];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7x.rival_reason", "{1}: market research" ), rival.c_str () );
        RiC7Pay ( RiWorldEconAuthorise ( rival.c_str (), price, RI_ECO_PAY_OTHER ), reason, "stolen data" );     // ReImagined: living economy
        RiMarketGet ().ApplyShock ( company, RI_SHOCK_DATA_STOLEN, 0.3, true, false, rival.c_str () );
        RiStatAdd ( "c7x.data_sold" );
        RiStatAdd ( "c7x.data_credits", price );
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_did_rival", "{1} paid {2}c for the files" ), rival.c_str (), UtArg ( price ) );
    }
    else return UT ( "reimagined.c7x.desk_use_exchange", "Sell these on the Exchange" );
    if ( ok ) *ok = true;
    return text;
}

// The Exchange outlet: stolen data of closed cases shows up among the goods the player can sell.
static void ExchangeList ( std::vector<RiExchangeGood> &out )
{
    if ( !g.enabled ) return;
    const std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i ) {
        if ( !RiExtDeskCanLeak ( i ) ) continue;
        int price = RiExtSalePrice ( cases [i], false );
        if ( price <= 0 ) continue;
        RiExchangeGood good;
        char label [160];
        UtFormat ( label, sizeof ( label ), UT ( "reimagined.c7x.exchange_label", "Stolen data: {1} ({2} files)" ), cases [i].company.c_str (), UtArg ( RiExtHeld ( cases [i] ) ) );
        good.id = cases [i].ip;
        good.label = label;
        good.price = price;
        out.push_back ( good );
    }
}

static bool ExchangeSell ( const std::string &id, int )
{
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i ) {
        if ( cases [i].ip != id || !RiExtDeskCanLeak ( i ) ) continue;
        LeakCommon ( cases [i], RiExtTune ().heatSaleExchange, "data sold" );
        cases [i].sold = true;
        RiStatAdd ( "c7x.data_sold" );
        return true;
    }
    return false;
}

RI_REGISTER_EXCHANGE_GOODS ( "C7.data", ExchangeList, ExchangeSell );

// Marked money is only marked while it is still on the books: washing it removes the mark.
static void TrimMarked ()
{
    if ( g_resp.marked <= 0 ) return;
    long long exposure = RiDirtyGetLedger ().Exposure ();
    if ( g_resp.marked > exposure ) g_resp.marked = (int) exposure;
}

int RiExtMarkedCredits () { return g_resp.marked; }

static float LeadBoost () { return g_resp.marked > 0 ? RiExtTune ().markedLeadMult : 1.0f; }

struct LeadBoostRegistrar { LeadBoostRegistrar () { RiDirtySetLeadBoost ( LeadBoost ); } };
static LeadBoostRegistrar g_leadBoostReg;

static void ExtortDaily ()
{
    if ( !g.enabled ) return;
    TrimMarked ();
    if ( g_resp.marked > 0 ) RiHeatAdd ( "feds", RiExtTune ().markedDailyHeat, "marked money" );
}

RI_C7_DAILY ( ExtortDaily );

static void ExtortHour ()
{
    if ( !g.enabled ) return;
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i ) {
        RiExtCase &c = cases [i];
        if ( c.settled && !RiExtActive ( c ) ) continue;
        bool wasOpen = c.state == RI_EXT_OPEN, hadIr = c.irArrived;
        int rounds = c.rounds;
        float before = c.progress;
        int offerBefore = c.offer;
        if ( c.state == RI_EXT_OPEN && !g_resp.boosted.count ( c.ip ) && RiExtIrHeld ( c.company.c_str () ) ) {
            g_resp.boosted.insert ( c.ip );             // the player took the job of restoring this very system
            c.restoreStep *= RiExtTune ().irRestore;
            RiStatAdd ( "c7x.ir_own_helped" );
        }
        RiExtHour ( c );
        const char *company = c.company.c_str ();
        char subject [128], body [512];

        if ( c.irArrived && !hadIr ) Sweep ( c );
        if ( c.irArrived && !hadIr && c.state == RI_EXT_OPEN ) {
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.ir_subject", "{1} has called in a response team" ), company );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.ir_body", "Specialists are now working on {1}'s systems. The restore will go half as fast again, and they are looking for traces of you." ), company );
            Mail ( subject, body );
        }
        if ( c.progress >= 100.0f && before < 100.0f && c.state == RI_EXT_OPEN ) {
            // backups are back but they still fear the leak: the system comes up, the talks go on
            Computer *comp = RiC7ComputerAt ( c.ip.c_str () );
            if ( comp ) comp->SetIsRunning ( true );
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.restored_subject", "{1} is back online" ), company );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.restored_body", "{1} has restored its system from backups. The lock no longer worries them, but the files you took still do: they are still talking." ), company );
            Mail ( subject, body );
        }
        if ( wasOpen && c.state == RI_EXT_OPEN && c.rounds > rounds ) RoundMail ( c, offerBefore );
        if ( wasOpen && c.state == RI_EXT_PAID ) DealMail ( c );
        if ( !RiExtActive ( c ) ) Settle ( c );
    }
    TrimMarked ();
    // closed cases stay only while their data can still be leaked or sold
    for ( int i = (int) cases.size () - 1; i >= 0; --i )
        if ( cases [i].settled && !RiExtActive ( cases [i] ) && ( !RiExtCanLeak ( cases [i] ) || RiExtHeld ( cases [i] ) == 0 ) )
            cases.erase ( cases.begin () + i );
}

RI_C7_HOURLY ( ExtortHour );

std::string RiExtSummary ()
{
    const std::vector<RiExtCase> &cases = RiExtGet ().cases;
    const RiExtCase *first = NULL;
    int active = 0;
    for ( size_t i = 0; i < cases.size (); ++i )
        if ( RiExtActive ( cases [i] ) ) { if ( !first ) first = &cases [i]; ++active; }
    if ( !first ) return "";
    char text [160];
    if ( first->state == RI_EXT_PAID )
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.summary_paid", "{1} case(s), {2} credits on the way" ), UtArg ( active ), UtArg ( first->paid ) );
    else
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.summary_open", "{1} case(s), offer {2} of {3}" ), UtArg ( active ), UtArg ( first->offer ), UtArg ( first->demand ) );
    return text;
}

// ---- save block "C7.extort" v1 --------------------------------------------------------------

static void Extort_Save ( FILE *f )
{
    RiWriteInt ( f, g.enabled ? 1 : 0 );
    RiWriteInt ( f, (int32_t) g.salt );
    RiWriteInt ( f, (int) g.visited.size () );
    for ( std::set<std::string>::const_iterator it = g.visited.begin (); it != g.visited.end (); ++it ) RiWriteStr ( f, *it );
    RiWriteInt ( f, (int) g.known.size () );
    for ( std::map<std::string, int>::const_iterator it = g.known.begin (); it != g.known.end (); ++it ) { RiWriteStr ( f, it->first ); RiWriteInt ( f, it->second ); }
    RiExtSave ( f );
}

static bool Extort_Load ( FILE *f, int version )
{
    State s;
    int32_t enabled, salt, n;
    if ( !RiReadInt ( f, enabled ) || !RiReadInt ( f, salt ) || !RiReadCount ( f, n, 100000 ) ) return false;
    s.enabled = enabled != 0;
    s.salt = (unsigned int) salt;
    for ( int i = 0; i < n; ++i ) { std::string ip; if ( !RiReadStr ( f, ip, 64 ) ) return false; s.visited.insert ( ip ); }
    if ( !RiReadCount ( f, n, 100000 ) ) return false;
    for ( int i = 0; i < n; ++i ) { std::string name; int32_t bits; if ( !RiReadStr ( f, name, 256 ) || !RiReadInt ( f, bits ) ) return false; s.known [name] = bits & 7; }
    if ( !RiExtLoad ( f, version ) ) return false;
    g = s;
    return true;
}

static void Extort_Reset ()
{
    g = State ();                       // saves from before this feature have no block: the old tool stays
    g_alarmIp.clear ();
    RiC7LoadTuning ();
    RiExtGet ().Clear ();
}

static RiSaveExtRegistrar g_extortReg ( "C7.extort", 1, Extort_Save, Extort_Load, Extort_Reset, NULL );

// ---- save block "C7.extort.resp" v1: marked money, traces found, bounties -------------------------

static void Resp_Save ( FILE *f )
{
    RiWriteInt ( f, g_resp.marked );
    RiWriteInt ( f, (int) g_resp.traced.size () );
    for ( std::set<std::string>::const_iterator it = g_resp.traced.begin (); it != g_resp.traced.end (); ++it ) RiWriteStr ( f, *it );
    RiWriteInt ( f, (int) g_resp.bountied.size () );
    for ( std::set<std::string>::const_iterator it = g_resp.bountied.begin (); it != g_resp.bountied.end (); ++it ) RiWriteStr ( f, *it );
    RiWriteInt ( f, (int) g_resp.boosted.size () );                 // v2
    for ( std::set<std::string>::const_iterator it = g_resp.boosted.begin (); it != g_resp.boosted.end (); ++it ) RiWriteStr ( f, *it );
}

static bool Resp_Load ( FILE *f, int version )
{
    Resp r;
    int32_t marked, n;
    if ( !RiReadInt ( f, marked ) || marked < 0 || !RiReadCount ( f, n, 100000 ) ) return false;
    r.marked = marked;
    for ( int i = 0; i < n; ++i ) { std::string ip; if ( !RiReadStr ( f, ip, 64 ) ) return false; r.traced.insert ( ip ); }
    if ( !RiReadCount ( f, n, 100000 ) ) return false;
    for ( int i = 0; i < n; ++i ) { std::string name; if ( !RiReadStr ( f, name, 256 ) ) return false; r.bountied.insert ( name ); }
    if ( version >= 2 ) {
        if ( !RiReadCount ( f, n, 100000 ) ) return false;
        for ( int i = 0; i < n; ++i ) { std::string ip; if ( !RiReadStr ( f, ip, 64 ) ) return false; r.boosted.insert ( ip ); }
    }
    g_resp = r;
    return true;
}

static void Resp_Reset () { g_resp = Resp (); }
static bool Resp_ShouldSave () { return g.enabled; }

static RiSaveExtRegistrar g_respReg ( "C7.extort.resp", 2, Resp_Save, Resp_Load, Resp_Reset, Resp_ShouldSave );
