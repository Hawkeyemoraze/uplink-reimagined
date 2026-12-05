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
#include "reimagined/stats/lifestats.h"
#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8rules.h"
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

// ---- profile switch, truth and recon ------------------------------------------------------

bool RiExtEnabled () { return g.enabled; }

void RiExtOnNewGame ()
{
    g = State ();
    g.enabled = true;
    for ( int i = 0; i < 4; ++i ) g.salt = ( g.salt << 8 ) | (unsigned int) NumberGenerator::RandomNumber ( 256 );
    if ( !g.salt ) g.salt = 0xC7E7u;
    g_alarmIp.clear ();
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
    Mail ( subject, body.c_str () );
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
}

// Applies the outcome of a case that just stopped being active.
static void Settle ( RiExtCase &c )
{
    c.settled = true;
    Computer *comp = RiC7ComputerAt ( c.ip.c_str () );
    if ( comp ) comp->SetIsRunning ( true );
    const char *sysname = comp ? comp->name : c.ip.c_str ();
    const char *company = c.company.c_str ();

    char subject [128], body [640], headline [128], story [512];
    if ( c.state == RI_EXT_PAID ) {
        char reason [96];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.ransom_pay_reason", "Settlement from {1}" ), company );
        RiC7Pay ( c.paid, reason, "ransom" );
        RiExtCredOnPaid ();
        RiStatAdd ( "c7.ransom_paid" );
        RiStatAdd ( "c7.ransom_credits", c.paid );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_paid_subject", "{1} paid" ), company );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.paid_body", "{1} credits from {2} have reached your account. {3} is running again." ), UtArg ( c.paid ), company, sysname );
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_paid_head", "{1} pays hackers to restore its systems" ), company );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_paid_body", "{1} has confirmed that it paid an undisclosed sum to the group that locked one of its computer systems. Analysts question whether its backups were adequate." ), company );
        RiMarketGet ().ApplyShock ( company, RI_SHOCK_BAD_NEWS, 0.2, true, false );
    }
    else {
        RiC7CorpHeat ( company, RiC7Tune ().ransomHeatFailed, "ransomware failed" );
        RiStatAdd ( "c7.ransom_restored" );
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
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_restored_head", "{1} recovers from attack without paying" ), company );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_restored_body", "{1} says its systems are back online after an attack that locked one of its computers. It refused the attackers' demands." ), company );
    }
    Mail ( subject, body );
    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, company, headline, story );
    TracedCheck ( c, comp );
}

static void ExtortHour ()
{
    if ( !g.enabled ) return;
    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i ) {
        RiExtCase &c = cases [i];
        if ( c.settled ) continue;
        bool wasOpen = c.state == RI_EXT_OPEN, hadIr = c.irArrived;
        int rounds = c.rounds;
        float before = c.progress;
        RiExtHour ( c );
        const char *company = c.company.c_str ();
        char subject [128], body [512];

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
        if ( wasOpen && c.state == RI_EXT_OPEN && c.rounds == 1 && rounds == 0 ) {
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.offer_subject", "{1} answers: {2} credits" ), company, UtArg ( c.offer ) );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.offer_body", "{1} offers {2} credits against your demand of {3}. They will answer again every {4} hours until the deadline in {5} hours." ),
                       company, UtArg ( c.offer ), UtArg ( c.demand ), UtArg ( RiExtTune ().roundHours ), UtArg ( c.deadline - c.hours ) );
            Mail ( subject, body );
        }
        if ( wasOpen && c.state == RI_EXT_PAID ) {
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7x.deal_subject", "Deal with {1}: {2} credits" ), company, UtArg ( c.paid ) );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7x.deal_body", "{1} has agreed to pay {2} credits. The money should arrive in about {3} hours." ),
                       company, UtArg ( c.paid ), UtArg ( c.payHour - c.hours ) );
            Mail ( subject, body );
        }
        if ( !RiExtActive ( c ) ) Settle ( c );
    }
    // closed cases stay only while their data can still be leaked or sold
    for ( int i = (int) cases.size () - 1; i >= 0; --i )
        if ( cases [i].settled && !RiExtCanLeak ( cases [i] ) ) cases.erase ( cases.begin () + i );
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
