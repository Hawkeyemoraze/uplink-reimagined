// ReImagined (C7): engine side of Ransomware (this PR), Botnet_Controller and Update_Implant.
// See c7game.h, c7rules.h and docs/reimagined/design/C7_CYBERCRIME.md

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/computer/logbank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/stats/lifestats.h"
// C8 owns the dirty money ledger (feds heat until laundered). Until its header is on main, the
// same receipt heat is applied here: +1 feds per 4,000 credits, 1 to 8 per payment.
#if defined(__has_include)
#if __has_include("reimagined/c8/dirtymoney.h")
#include "reimagined/c8/dirtymoney.h"
#define RI_C7_HAVE_C8 1
#endif
#endif
#include "reimagined/c8/c8_game.h"
#include "reimagined/c7/c7_ids.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/extortion.h"
#include "reimagined/c7/c7game.h"

// Pentest feature: an attack on a company the player recently audited raises its suspicion.
#if defined(__has_include)
#if __has_include("reimagined/pentest/pentest.h")
#include "reimagined/pentest/pentest.h"
#define RI_C7_PENTEST(company) RiPentestOnPlayerAttack ( company )
#endif
#endif
#ifndef RI_C7_PENTEST
#define RI_C7_PENTEST(company) ((void) 0)
#endif

#include "mmgr.h"


// ---- time and helpers ---------------------------------------------------------------

long long RiC7MinuteNow ()
{
    return RiMarketHourNow () * 60 + game->GetWorld ()->date.GetMinute ();
}

int RiC7DayNow () { return (int) ( RiMarketHourNow () / 24 ); }

static Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

Computer *RiC7ComputerAt ( const char *ip )
{
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    return vl ? game->GetWorld ()->GetComputer ( vl->computer ) : NULL;
}

float RiC7PayKnob ()
{
    return RiDiff ( "payment" ) * ( RiNgScalePayment ( 100000 ) / 100000.0f );
}

void RiC7Mail ( const char *from, const char *subject, const char *body )
{
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject );
    msg->SetBody ( (char *) body );
    msg->Send ();
}

void RiC7LeaveLog ( Computer *comp, const char *text )
{
    if ( !comp ) return;
    char *ghost = ThePlayer ()->GetConnection ()->GetGhost ();
    AccessLog *log = new AccessLog ();
    log->SetProperties ( &(game->GetWorld ()->date), ghost ? ghost : (char *) "", (char *) "PLAYER", LOG_SUSPICIOUS, LOG_TYPE_TEXT );
    log->SetData1 ( (char *) text );
    comp->logbank.AddLog ( log );
}

bool RiC7HasLog ( Computer *comp, const char *text )
{
    if ( !comp ) return false;
    for ( int i = 0; i < comp->logbank.logs.Size (); ++i ) {
        if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *log = comp->logbank.logs.GetData ( i );
        if ( log && log->data1 && strcmp ( log->data1, text ) == 0 ) return true;
    }
    return false;
}

bool RiC7RemoveLog ( Computer *comp, const char *text )
{
    if ( !comp ) return false;
    bool removed = false;
    for ( int i = 0; i < comp->logbank.logs.Size (); ++i ) {
        if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *log = comp->logbank.logs.GetData ( i );
        if ( log && log->data1 && strcmp ( log->data1, text ) == 0 ) { delete log; comp->logbank.logs.RemoveData ( i ); removed = true; }
    }
    return removed;
}

void RiC7CorpHeat ( const char *company, int amount, const char *why )
{
    if ( company && company [0] && amount > 0 ) RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, company ).c_str (), amount, why );
}

void RiC7Fine ( const char *company, int credits, const char *reason )
{
    Company *c = game->GetWorld ()->GetCompany ( (char *) company );
    if ( !c || credits <= 0 ) return;
    credits = (int) ( credits * RiDiff ( "fine" ) + 0.5f );
    Date due;
    due.SetDate ( &(game->GetWorld ()->date) );
    due.AdvanceMinute ( TIME_TOPAYLEGALFINE );
    due.SetDate ( 0, 0, 0, due.GetDay (), due.GetMonth (), due.GetYear () );
    Mission *m = MissionGenerator::Generate_PayFine ( ThePlayer (), c, credits, &due, (char *) reason );
    ThePlayer ()->GiveMission ( m );
}

void RiC7Pay ( int credits, const char *reason, const char *source )
{
    if ( credits <= 0 ) return;
    ThePlayer ()->ChangeBalance ( credits, (char *) reason );
#ifdef RI_C7_HAVE_C8
    RiDirtyIncome ( credits, source );                          // C8 ledger: feds heat until laundered
#else
    int heat = credits / 4000;
    RiHeatAdd ( "feds", heat < 1 ? 1 : heat > 8 ? 8 : heat, source );
#endif
}

int RiC7HighestSecurity ( Computer *comp )
{
    int best = 0;
    for ( int i = 0; i < comp->security.NumSystems (); ++i ) {
        SecuritySystem *s = comp->security.GetSystem ( i );
        if ( s && s->level > best ) best = s->level;
    }
    return best;
}

// Companies the C7 tools never touch: the agency, the player, the state, banks, and plot companies.
bool RiC7ProtectedCompany ( const char *name )
{
    if ( !name || !name [0] ) return true;
    if ( strcmp ( name, "Uplink" ) == 0 || strcmp ( name, "Player" ) == 0 || strcmp ( name, "Government" ) == 0 ) return true;
    Company *c = game->GetWorld ()->GetCompany ( (char *) name );
    if ( !c ) return true;
    if ( c->TYPE == COMPANYTYPE_GOVERNMENT || c->TYPE == COMPANYTYPE_FINANCIAL ) return true;
    const RiMktCompany *m = RiMarketGet ().Find ( name );
    return m && m->isProtected;
}

// The connected system, when the player has admin on it.
int RiC7ConnectedAdmin ( Computer **out )
{
    *out = NULL;
    if ( !ThePlayer ()->IsConnected () ) return RI_C7_NOTCONNECTED;
    VLocation *vl = ThePlayer ()->GetRemoteHost ();
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( !comp ) return RI_C7_NOTCONNECTED;
    *out = comp;
    if ( game->GetInterface ()->GetRemoteInterface ()->security_level > 1 ) return RI_C7_NOACCESS;
    return RI_C7_OK;
}

// ---- data ---------------------------------------------------------------------------

static void DataFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    std::vector<std::string> warnings;
    RiC7TuneMerge ( root, source, warnings );
    RiExtTuneMerge ( root, source, warnings );             // the "extortion" section (extortion.h)
    for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings [i].c_str () );
}

void RiC7LoadTuning ()
{
    static bool loaded = false;
    if ( loaded ) return;
    loaded = true;
    RiC7TuneReset ();
    RiExtTuneReset ();
    RiForEachDataFile ( "data/c7/", DataFileFn, NULL );
}

// ---- ransomware ---------------------------------------------------------------------

static bool RansomTargetType ( Computer *comp )
{
    return ( comp->TYPE & ( COMPUTER_TYPE_INTERNALSERVICESMACHINE | COMPUTER_TYPE_CENTRALMAINFRAME | COMPUTER_TYPE_PUBLICACCESSSERVER ) ) != 0;
}

int RiRansomCheckTarget ( float version, std::string *name )
{
    RiC7LoadTuning ();
    Computer *comp;
    int r = RiC7ConnectedAdmin ( &comp );
    if ( name ) *name = comp ? comp->name : "";
    if ( r != RI_C7_OK ) return r;
    if ( !RansomTargetType ( comp ) || RiC7ProtectedCompany ( comp->companyname ) || !comp->isrunning ) return RI_C7_BADTARGET;
    for ( size_t i = 0; i < RiC7Get ().cases.size (); ++i )
        if ( RiC7Get ().cases [i].ip == comp->ip ) return RI_C7_EXISTS;
    int tier = RiC7Tier ( version, 3 );
    if ( RiRansomCountOpen () >= RiC7Tune ().ransomMaxCases [tier - 1] ) return RI_C7_LIMIT;
    if ( RiRansomOnCooldown ( comp->companyname, RiC7DayNow () ) ) return RI_C7_COOLDOWN;
    return RI_C7_OK;
}

int RiC7LifestylePayMod ( const char *company )
{
    const RiMktCompany *m = RiMarketGet ().Find ( company );
    if ( !m ) return 100;
    switch ( m->life ) {
        case RI_LIFE_DISTRESSED:   return 150;
        case RI_LIFE_DEFENSIVE:    return 120;
        case RI_LIFE_INVESTIGATED: return 130;
        case RI_LIFE_EXPANDING:    return 80;
        case RI_LIFE_RUTHLESS:     return 70;
        default:                   return 100;
    }
}

int RiRansomLock ( float version )
{
    int r = RiRansomCheckTarget ( version, NULL );
    if ( r != RI_C7_OK ) return r;

    Computer *comp = ThePlayer ()->GetRemoteHost ()->GetComputer ();
    Company *company = game->GetWorld ()->GetCompany ( comp->companyname );
    int tier = RiC7Tier ( version, 3 );

    RiRansomCase c;
    c.ip = comp->ip;
    c.company = comp->companyname;
    c.tier = tier;
    c.hours = 0;
    c.progress = 0.0f;
    float sizeMod = company && company->size > 30 ? 1.25f : 1.0f;
    c.restoreStep = RiRansomRestoreStep ( RiC7HighestSecurity ( comp ), sizeMod, tier );
    // C8 valuation: richer companies (by share price against the market median) face bigger demands,
    // 0.6x to 2.0x, the same factor that prices stolen user databases
    float value = (float) RiUndergroundValuationFactor ( comp->companyname );
    c.demand = RiRansomDemand ( company ? company->size : 20, tier, RiC7PayKnob () * value );
    c.payMod = RiC7LifestylePayMod ( comp->companyname );
    RiC7Get ().cases.push_back ( c );
    RiRansomSetCooldown ( comp->companyname, RiC7DayNow () );

    RiC7LeaveLog ( comp, RI_RANSOM_LOG_TEXT );
    comp->SetIsRunning ( false );                                  // the system is down until paid or restored

    RiC7CorpHeat ( comp->companyname, RiC7Tune ().ransomHeatLock, "ransomware" );
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_SYSTEM_SHUTDOWN, 0.4, true, false );
    RiStatAdd ( "c7.ransom_locked" );
    RI_C7_PENTEST ( comp->companyname );

    char subject [128], body [512];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_open_subject", "Ransom case opened: {1}" ), c.company.c_str () );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.ransom_open_body",
               "{1} is locked and {2} has received your demand for {3} credits.\n\n"
               "Their staff will try to restore it from backups. If they pay, the money reaches your account. "
               "The case closes within {4} hours.\n\nDelete the log on {1} before then, or the attack is traced to you." ),
               comp->name, c.company.c_str (), UtArg ( c.demand ), UtArg ( RiC7Tune ().ransomDeadlineHours ) );
    RiC7Mail ( UT ( "reimagined.c7.ransom_from", "Ransomware" ), subject, body );
    return RI_C7_OK;
}

static void CloseCase ( const RiRansomCase &c, int outcome )
{
    Computer *comp = RiC7ComputerAt ( c.ip.c_str () );
    if ( comp ) comp->SetIsRunning ( true );
    bool traced = comp && RiC7HasLog ( comp, RI_RANSOM_LOG_TEXT );
    const char *sysname = comp ? comp->name : c.ip.c_str ();

    char subject [128], body [512], headline [128], story [512];
    if ( outcome == RI_RANSOM_PAID ) {
        char reason [96];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.ransom_pay_reason", "Settlement from {1}" ), c.company.c_str () );
        RiC7Pay ( RiWorldEconAuthorise ( c.company.c_str (), c.demand, RI_ECO_PAY_RANSOM ), reason, "ransom" );     // ReImagined: the victim can only pay what its treasury holds
        RiStatAdd ( "c7.ransom_paid" );
        RiStatAdd ( "c7.ransom_credits", c.demand );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_paid_subject", "{1} paid" ), c.company.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.ransom_paid_body", "{1} paid {2} credits after {3} hours. {4} is running again." ),
                   c.company.c_str (), UtArg ( c.demand ), UtArg ( c.hours ), sysname );
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_paid_head", "{1} pays hackers to restore its systems" ), c.company.c_str () );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_paid_body", "{1} has confirmed that it paid an undisclosed sum to the group that locked one of its computer systems. Analysts question whether its backups were adequate." ), c.company.c_str () );
        RiMarketGet ().ApplyShock ( c.company.c_str (), RI_SHOCK_BAD_NEWS, 0.3, true, false );
    }
    else {
        RiC7CorpHeat ( c.company.c_str (), RiC7Tune ().ransomHeatFailed, "ransomware failed" );
        RiStatAdd ( "c7.ransom_restored" );
        if ( outcome == RI_RANSOM_RESTORED )
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_restored_subject", "{1} restored from backups" ), c.company.c_str () );
        else
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_refused_subject", "{1} refused to pay" ), c.company.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.ransom_failed_body", "{1} has brought {2} back without paying. The case is closed." ), c.company.c_str (), sysname );
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_restored_head", "{1} recovers from attack without paying" ), c.company.c_str () );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_restored_body", "{1} says its systems are back online after an attack that locked one of its computers. It refused the attackers' demands." ), c.company.c_str () );
    }
    RiC7Mail ( UT ( "reimagined.c7.ransom_from", "Ransomware" ), subject, body );
    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, c.company.c_str (), headline, story );

    if ( traced ) {
        RiHeatAdd ( "feds", 5, "ransomware traced" );
        RiC7CorpHeat ( c.company.c_str (), 15, "ransomware traced" );
        char reason [160];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.ransom_fine_reason", "You locked our system {1} and demanded payment." ), sysname );
        RiC7Fine ( c.company.c_str (), RiC7Tune ().ransomFinePerTier * c.tier, reason );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.ransom_traced_subject", "Attack on {1} traced to you" ), c.company.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.ransom_traced_body", "{1}'s investigators found the log you left on {2}. A fine has been issued." ), c.company.c_str (), sysname );
        RiC7Mail ( UT ( "reimagined.c7.ransom_from", "Ransomware" ), subject, body );
        RiStatAdd ( "c7.ransom_traced" );
    }
}

static void RansomHour ()
{
    std::vector<RiRansomCase> &cases = RiC7Get ().cases;
    for ( int i = (int) cases.size () - 1; i >= 0; --i ) {
        int outcome = RiRansomStep ( cases [i], NumberGenerator::RandomNumber ( 1000 ) );
        if ( outcome == RI_RANSOM_OPEN ) continue;
        RiRansomCase c = cases [i];
        cases.erase ( cases.begin () + i );
        CloseCase ( c, outcome );
    }
}

std::string RiRansomSummary ()
{
    const std::vector<RiRansomCase> &cases = RiC7Get ().cases;
    if ( cases.empty () ) return "";
    int worst = 0;
    for ( size_t i = 0; i < cases.size (); ++i ) if ( (int) cases [i].progress > worst ) worst = (int) cases [i].progress;
    char text [128];
    UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.ransom_summary", "{1} case(s) open, restore up to {2}%" ), UtArg ( (int) cases.size () ), UtArg ( worst ) );
    return text;
}

// ---- tick ---------------------------------------------------------------------------

static std::vector<RiC7HookFn> &DailyHooks () { static std::vector<RiC7HookFn> hooks; return hooks; }
RiC7DailyRegistrar::RiC7DailyRegistrar ( RiC7HookFn fn ) { DailyHooks ().push_back ( fn ); }

static std::vector<RiC7HookFn> &HourlyHooks () { static std::vector<RiC7HookFn> hooks; return hooks; }
RiC7HourlyRegistrar::RiC7HourlyRegistrar ( RiC7HookFn fn ) { HourlyHooks ().push_back ( fn ); }

void RiC7AttackNoticed ( const char *company ) { RI_C7_PENTEST ( company ); }

static void DailyStep ()
{
    for ( size_t i = 0; i < DailyHooks ().size (); ++i ) DailyHooks () [i] ();
}

static void C7Tick ()
{
    RiC7LoadTuning ();
    RansomHour ();
    for ( size_t i = 0; i < HourlyHooks ().size (); ++i ) HourlyHooks () [i] ();
    RiC7State &s = RiC7Get ();
    if ( ++s.hourCounter >= 24 ) { s.hourCounter = 0; DailyStep (); }
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_C7_TICK, "C7 tick", C7Tick, 60 );

// ---- saves --------------------------------------------------------------------------

static void Ransom_Save ( FILE *f )              { RiC7SaveRansom ( f ); }
static bool Ransom_Load ( FILE *f, int version ) { return RiC7LoadRansom ( f, version ); }
static void Ransom_Reset ()
{
    RiC7LoadTuning ();
    RiC7Get ().cases.clear ();
    RiC7Get ().cooldowns.clear ();
    RiC7Get ().hourCounter = 0;
    RiNotifyRequestEnsure ();
}
static bool Ransom_ShouldSave ()                 { return !RiC7Get ().cases.empty () || !RiC7Get ().cooldowns.empty (); }

static RiSaveExtRegistrar g_ransomReg ( "C7.ransom", 1, Ransom_Save, Ransom_Load, Ransom_Reset, Ransom_ShouldSave );
