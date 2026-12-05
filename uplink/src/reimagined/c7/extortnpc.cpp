// ReImagined (C7 extortion): NPC ransomware gangs and incident-response contracts.
// Design: docs/reimagined/design/C7_EXTORTION.md section 13.
//
// Only profiles with the extortion flow (RiExtEnabled) get NPC gangs. Every day there is a small
// chance that a gang locks a company's Internal Services Machine for a day or three. The victim
// posts an incident-response contract on the BBS; the player can take it (that speeds the restore
// up) and mail the employer afterwards for the fee. The victim of the player's own attack may post
// one too: a player can be paid by the company they are extorting, at the price of a faster restore.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "app/miscutils.h"
#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/missiontwists.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/c7/c7_ids.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/extortion.h"
#include "reimagined/c7/extortgame.h"
#include "reimagined/daemon/daemon_api.h"

#include "mmgr.h"

namespace {

struct NpcAttack
{
    std::string company, ip;
    int gang;
    int hoursLeft;
    bool willPay;
};

std::vector<NpcAttack> g_attacks;
int g_daysSince = 0;

#define GANGS 5

const char *GangName ( int i )
{
    switch ( i % GANGS ) {
        case 0:  return UT ( "reimagined.c7x.gang0", "Crimson Ferret" );
        case 1:  return UT ( "reimagined.c7x.gang1", "Null Harvest" );
        case 2:  return UT ( "reimagined.c7x.gang2", "Paper Wolves" );
        case 3:  return UT ( "reimagined.c7x.gang3", "Glass Tide" );
        default: return UT ( "reimagined.c7x.gang4", "Hollow Anchor" );
    }
}

Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

CompanyUplink *Uplink ()
{
    return (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
}

bool IsIr ( Mission *m, const char *company )
{
    return m && m->TYPE == MISSION_RI_C7_IR && company && strcmp ( m->employer, company ) == 0;
}

bool PlayerCaseActive ( const char *company )
{
    const std::vector<RiExtCase> &cases = RiExtGet ().cases;
    for ( size_t i = 0; i < cases.size (); ++i )
        if ( cases [i].company == company && RiExtActive ( cases [i] ) ) return true;
    return false;
}

NpcAttack *FindAttack ( const char *company )
{
    for ( size_t i = 0; i < g_attacks.size (); ++i ) if ( g_attacks [i].company == company ) return &g_attacks [i];
    return NULL;
}

} // namespace

// ---- the contract ---------------------------------------------------------------------------

bool RiExtIrHeld ( const char *company )
{
    LList <Mission *> &mine = ThePlayer ()->missions;
    for ( int i = 0; i < mine.Size (); ++i )
        if ( mine.ValidIndex ( i ) && IsIr ( mine.GetData ( i ), company ) ) return true;
    return false;
}

static bool OnBoard ( const char *company )
{
    CompanyUplink *cu = Uplink ();
    if ( !cu ) return false;
    for ( int i = 0; i < cu->missions.Size (); ++i )
        if ( cu->missions.ValidIndex ( i ) && IsIr ( cu->missions.GetData ( i ), company ) ) return true;
    return false;
}

void RiExtWithdrawIrContract ( const char *company )
{
    CompanyUplink *cu = Uplink ();
    if ( !cu ) return;
    for ( int i = cu->missions.Size () - 1; i >= 0; --i ) {
        if ( !cu->missions.ValidIndex ( i ) || !IsIr ( cu->missions.GetData ( i ), company ) ) continue;
        delete cu->missions.GetData ( i );
        cu->missions.RemoveData ( i );
    }
}

Mission *RiExtPostIrContract ( const char *company, bool ownVictim )
{
    Company *employer = company ? game->GetWorld ()->GetCompany ( (char *) company ) : NULL;
    CompanyUplink *cu = Uplink ();
    if ( !employer || !cu || OnBoard ( company ) || RiExtIrHeld ( company ) ) return NULL;
    const RiExtTuning &t = RiExtTune ();
    int fee = t.irFeeBase + t.irFeePerSize * employer->size;

    char contact [SIZE_PERSON_NAME], description [128], details [512], full [1024];
    UplinkSnprintf ( contact, sizeof ( contact ), "internal@%s.net", employer->name );
    UtFormat ( description, sizeof ( description ), UT ( "reimagined.c7x.ir_description", "Contain the ransomware attack on {1}" ), employer->name );
    UtFormat ( details, sizeof ( details ),
               UT ( "reimagined.c7x.ir_details", "Payment for this job is {1} credits.\nOne of our systems was locked by a ransomware group and we need outside help getting it back.\n\n" ),
               UtArg ( fee ) );
    UtFormat ( full, sizeof ( full ),
               ownVictim
               ? UT ( "reimagined.c7x.ir_full_own", "One of {1}'s systems was locked and its data may have been stolen. We need an agent to work with our response team and get the system running again.\n\nTaking this job puts you on the response team. Mail {2} when the system is back up.\n\nEND" )
               : UT ( "reimagined.c7x.ir_full", "A ransomware group has locked one of {1}'s systems. We need an agent to work with our response team and get the system running again.\n\nTaking this job puts you on the response team and the restore will go faster. Mail {2} when the system is back up.\n\nEND" ),
               employer->name, contact );

    Mission *m = new Mission ();
    m->SetTYPE         ( MISSION_RI_C7_IR );
    m->SetCompletion   ( (char *) "PLAYER", NULL, NULL, NULL, NULL );
    m->SetEmployer     ( employer->name );
    m->SetContact      ( contact );
    m->SetPayment      ( fee, (int) ( fee * 1.1 ) );
    m->SetDifficulty   ( 4 );
    m->SetMinRating    ( 1 );
    m->SetAcceptRating ( 1 );
    RiMissionSetDescription ( m, description );
    m->SetDetails      ( details );
    m->SetFullDetails  ( full );
    m->SetWhySoMuchMoney ( UT ( "reimagined.c7x.ir_why", "Every hour offline costs us more than this." ) );
    m->SetHowSecure      ( UT ( "reimagined.c7x.ir_secure", "Nothing to break into: the work is on our side." ) );
    m->SetWhoIsTheTarget ( UT ( "reimagined.c7x.ir_who", "The ransomware group. You will not be asked to find them." ) );
    cu->CreateMission ( m );
    RiStatAdd ( ownVictim ? "c7x.ir_own_posted" : "c7x.ir_posted" );
    return m;
}

// Not offered at random: a ransomware attack posts it.
static Mission *GenIr ( const RiMissionGenContext & ) { return NULL; }

// The employer is asked whether the system is back up.
static bool DoneIr ( Mission *m, Person *person, Message *msg )
{
    if ( RiExtNpcAttacked ( m->employer ) || PlayerCaseActive ( m->employer ) ) {
        MissionGenerator::MissionNotCompleted ( m, person, msg,
            (char *) UT ( "reimagined.c7x.ir_notdone", "Our system is still locked. Keep working." ) );
        return false;
    }
    RiStatAdd ( "c7x.ir_done" );
    MissionGenerator::MissionCompleted ( m, person, msg );
    return true;
}

//                                     key     TYPE             generate complete mask flags neuro vanilla
static const RiMissionKind kIr = { "c7_ir", MISSION_RI_C7_IR, GenIr,   DoneIr,  0,   0,    0,   false };
RI_REGISTER_MISSION_KIND ( kIr );

// ---- NPC gangs ------------------------------------------------------------------------------

void RiExtNpcReset () { g_attacks.clear (); g_daysSince = 0; }
bool RiExtNpcAttacked ( const char *company ) { return company && FindAttack ( company ) != NULL; }
int  RiExtNpcActive () { return (int) g_attacks.size (); }

std::string RiExtNpcStart ( const char *notCompany )
{
    const RiExtTuning &t = RiExtTune ();
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    int count = all->Size ();
    int start = count > 0 ? NumberGenerator::RandomNumber ( count ) : 0;
    Computer *victim = NULL;
    for ( int k = 0; k < count && !victim; ++k ) {
        int i = ( start + k ) % count;
        Computer *c = all->ValidIndex ( i ) ? all->GetData ( i ) : NULL;
        if ( !c || c->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE || !c->isrunning ) continue;
        if ( RiC7ProtectedCompany ( c->companyname ) || ( notCompany && strcmp ( notCompany, c->companyname ) == 0 ) ) continue;
        if ( FindAttack ( c->companyname ) || PlayerCaseActive ( c->companyname ) || RiRansomOnCooldown ( c->companyname, RiC7DayNow () ) ) continue;
        victim = c;
    }
    delete all;
    if ( !victim ) return "";

    NpcAttack a;
    a.company = victim->companyname;
    a.ip = victim->ip;
    a.gang = NumberGenerator::RandomNumber ( GANGS );
    a.hoursLeft = t.npcHoursMin + NumberGenerator::RandomNumber ( t.npcHoursMax - t.npcHoursMin + 1 );
    a.willPay = NumberGenerator::RandomUniformNumber () < t.npcPaidChance;
    g_attacks.push_back ( a );
    g_daysSince = 0;

    victim->SetIsRunning ( false );
    RiRansomSetCooldown ( victim->companyname, RiC7DayNow () );
    RiMarketGet ().ApplyShock ( victim->companyname, RI_SHOCK_SYSTEM_SHUTDOWN, 0.4, false, false );
    char headline [128], story [512];
    UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7x.npc_head", "{1} claims attack on {2}" ), GangName ( a.gang ), victim->companyname );
    UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7x.npc_body", "The ransomware group {1} says it has locked a computer system belonging to {2} and wants to be paid. The company has not said whether it will negotiate." ),
               GangName ( a.gang ), victim->companyname );
    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, victim->companyname, headline, story );
    RiStatAdd ( "c7x.npc_attacks" );
    char remark [200];
    UtFormat ( remark, sizeof ( remark ), UT ( "reimagined.c7x.daemon_npc", "somebody else just locked {1}. there may be a contract on the board." ), victim->companyname );
    RiDaemonSay ( "c7x.npc", remark );
    RiExtPostIrContract ( victim->companyname, false );
    return a.company;
}

static void Resolve ( size_t index )
{
    NpcAttack a = g_attacks [index];
    g_attacks.erase ( g_attacks.begin () + index );
    Computer *comp = RiC7ComputerAt ( a.ip.c_str () );
    if ( comp ) comp->SetIsRunning ( true );
    bool helped = RiExtIrHeld ( a.company.c_str () );
    bool paid = a.willPay && !helped;
    char headline [128], story [512];
    if ( paid ) {
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7x.npc_paid_head", "{1} pays {2} to unlock its systems" ), a.company.c_str (), GangName ( a.gang ) );
        UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7x.npc_paid_body", "{1} has confirmed it paid {2} an undisclosed sum. Its system is running again." ), a.company.c_str (), GangName ( a.gang ) );
        RiMarketGet ().ApplyShock ( a.company.c_str (), RI_SHOCK_BAD_NEWS, 0.2, false, false );
    }
    else {
        UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7x.npc_restored_head", "{1} restores its systems without paying" ), a.company.c_str () );
        UtFormat ( story, sizeof ( story ), helped
                   ? UT ( "reimagined.c7x.npc_restored_help", "{1} says outside specialists helped it recover from the attack by {2}. It did not pay." )
                   : UT ( "reimagined.c7x.npc_restored_body", "{1} says it recovered from the attack by {2} from backups. It did not pay." ), a.company.c_str (), GangName ( a.gang ) );
        RiMarketGet ().ApplyShock ( a.company.c_str (), RI_SHOCK_GOOD_NEWS, 0.1, false, false );
    }
    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, a.company.c_str (), headline, story );
    RiExtWithdrawIrContract ( a.company.c_str () );
    RiStatAdd ( paid ? "c7x.npc_paid" : "c7x.npc_restored" );
}

static void NpcHour ()
{
    if ( !RiExtEnabled () ) return;
    for ( int i = (int) g_attacks.size () - 1; i >= 0; --i ) {
        g_attacks [i].hoursLeft -= RiExtIrHeld ( g_attacks [i].company.c_str () ) ? 2 : 1;      // the player's help halves the time
        if ( g_attacks [i].hoursLeft <= 0 ) Resolve ( (size_t) i );
    }
}

static void NpcDaily ()
{
    if ( !RiExtEnabled () ) return;
    const RiExtTuning &t = RiExtTune ();
    if ( ++g_daysSince < t.npcMinDays || (int) g_attacks.size () >= t.npcMax ) return;
    if ( NumberGenerator::RandomNumber ( 1000 ) >= t.npcDailyChance ) return;
    RiExtNpcStart ( NULL );
}

RI_C7_HOURLY ( NpcHour );
RI_C7_DAILY ( NpcDaily );

// ---- save block "C7.extort.npc" v1 ----------------------------------------------------------

static void Npc_Save ( FILE *f )
{
    RiWriteInt ( f, g_daysSince );
    RiWriteInt ( f, (int) g_attacks.size () );
    for ( size_t i = 0; i < g_attacks.size (); ++i ) {
        RiWriteStr ( f, g_attacks [i].company );
        RiWriteStr ( f, g_attacks [i].ip );
        RiWriteInt ( f, g_attacks [i].gang );
        RiWriteInt ( f, g_attacks [i].hoursLeft );
        RiWriteInt ( f, g_attacks [i].willPay ? 1 : 0 );
    }
}

static bool Npc_Load ( FILE *f, int )
{
    int32_t days, n;
    if ( !RiReadInt ( f, days ) || !RiReadCount ( f, n, 1000 ) ) return false;
    std::vector<NpcAttack> list;
    for ( int i = 0; i < n; ++i ) {
        NpcAttack a;
        int32_t gang, hours, pay;
        if ( !RiReadStr ( f, a.company, 256 ) || !RiReadStr ( f, a.ip, 64 ) || !RiReadInt ( f, gang ) || !RiReadInt ( f, hours ) || !RiReadInt ( f, pay ) ) return false;
        a.gang = gang < 0 ? 0 : gang % GANGS;
        a.hoursLeft = hours;
        a.willPay = pay != 0;
        list.push_back ( a );
    }
    g_daysSince = days;
    g_attacks = list;
    return true;
}

static void Npc_Reset () { g_attacks.clear (); g_daysSince = 0; }
static bool Npc_ShouldSave () { return RiExtEnabled (); }

static RiSaveExtRegistrar g_npcReg ( "C7.extort.npc", 1, Npc_Save, Npc_Load, Npc_Reset, Npc_ShouldSave );
