// ReImagined (C7): Botnet_Controller, engine side. Rules in c7rules.h, design in
// docs/reimagined/design/C7_CYBERCRIME.md section 3.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/hooks.h"
#include "reimagined/localization/localization.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/extortgame.h"

// Pentest feature: an attack on a company the player recently audited raises its suspicion.
#if defined(__has_include)
#if __has_include("reimagined/pentest/pentest.h")
#include "reimagined/pentest/pentest.h"
#include "reimagined/hardware/hwgame.h"
#define RI_C7_PENTEST(company) RiPentestOnPlayerAttack ( company )
#endif
#endif
#ifndef RI_C7_PENTEST
#define RI_C7_PENTEST(company) ((void) 0)
#endif

#include "mmgr.h"

#define RI_BOT_LOG_TEXT     "Remote agent installed"       // matched, not translated

static const char *From () { return UT ( "reimagined.c7.bot_from", "Botnet Controller" ); }

// Floods don't touch the state's or the banks' systems; recruiting skips them too.
static bool FloodProof ( Computer *comp )
{
    if ( !comp ) return true;
    if ( comp->TYPE == COMPUTER_TYPE_PUBLICBANKSERVER ) return true;
    Company *c = game->GetWorld ()->GetCompany ( comp->companyname );
    return !c || c->TYPE == COMPANYTYPE_GOVERNMENT || c->TYPE == COMPANYTYPE_FINANCIAL ||
           strcmp ( comp->companyname, "Uplink" ) == 0 || strcmp ( comp->companyname, "Player" ) == 0;
}

// ---- recruit ------------------------------------------------------------------------

int RiBotCheckRecruit ( float version, std::string *name )
{
    RiC7LoadTuning ();
    Computer *comp;
    int r = RiC7ConnectedAdmin ( &comp );
    if ( name ) *name = comp ? comp->name : "";
    if ( r != RI_C7_OK ) return r;
    if ( RiC7ProtectedCompany ( comp->companyname ) || FloodProof ( comp ) ) return RI_C7_BADTARGET;
    if ( RiBotFindNode ( comp->ip ) >= 0 ) return RI_C7_EXISTS;
    if ( (int) RiC7Get ().nodes.size () >= RiBotMaxNodes ( RiC7Tier ( version, 3 ) ) ) return RI_C7_LIMIT;
    return RI_C7_OK;
}

int RiBotRecruit ( float version )
{
    int r = RiBotCheckRecruit ( version, NULL );
    if ( r != RI_C7_OK ) return r;
    Computer *comp = game->GetWorld ()->GetPlayer ()->GetRemoteHost ()->GetComputer ();
    RiBotNode n; n.ip = comp->ip; n.age = 0;
    RiC7State &s = RiC7Get ();
    s.nodes.push_back ( n );
    int tier = RiC7Tier ( version, 3 );
    if ( tier > s.botTier ) s.botTier = tier;
    RiC7LeaveLog ( comp, RI_BOT_LOG_TEXT );
    RiStatAdd ( "c7.botnet_recruited" );
    RI_C7_PENTEST ( comp->companyname );
    RiStatMax ( "c7.botnet_most_nodes", (long long) s.nodes.size () );
    return RI_C7_OK;
}

// ---- renting ------------------------------------------------------------------------

bool RiBotRenting () { return RiC7Get ().renting; }
void RiBotSetRenting ( bool on ) { RiC7Get ().renting = on; }

// ---- flood --------------------------------------------------------------------------

static bool FloodActiveNow ()
{
    const RiC7State &s = RiC7Get ();
    return !s.floodTarget.empty () && RiC7MinuteNow () < s.floodEnd;
}

int RiBotCheckFlood ( std::string *name )
{
    RiC7LoadTuning ();
    const RiC7State &s = RiC7Get ();
    Player *p = game->GetWorld ()->GetPlayer ();
    VLocation *vl = p->IsConnected () ? p->GetRemoteHost () : NULL;
    Computer *comp = vl ? vl->GetComputer () : NULL;
    if ( name ) *name = comp ? comp->name : "";
    if ( !comp ) return RI_C7_NOTCONNECTED;
    if ( FloodProof ( comp ) ) return RI_C7_BADTARGET;
    if ( RiC7MinuteNow () < s.floodCooldownEnd || FloodActiveNow () ) return RI_C7_SPENT;
    if ( RiBotFloodMinutes ( (int) s.nodes.size () ) <= 0 ) return RI_C7_TOOSMALL;
    return RI_C7_OK;
}

static void EndFlood ()
{
    RiC7State &s = RiC7Get ();
    Computer *comp = RiC7ComputerAt ( s.floodTarget.c_str () );
    if ( comp ) {
        for ( int i = 0; i < comp->security.NumSystems () && i < 31; ++i ) {
            SecuritySystem *sys = comp->security.GetSystem ( i );
            if ( sys && ( s.floodMonitorMask & ( 1 << i ) ) ) sys->Enable ();
        }
    }
    s.floodMonitorMask = 0;
    s.floodTarget.clear ();
    s.floodEnd = 0;
}

static void LoseNodes ( int rollScalePercent, int *lost, int *traced );

int RiBotFlood ()
{
    int r = RiBotCheckFlood ( NULL );
    if ( r != RI_C7_OK ) return r;
    RiC7State &s = RiC7Get ();
    Computer *comp = game->GetWorld ()->GetPlayer ()->GetRemoteHost ()->GetComputer ();

    long long now = RiC7MinuteNow ();
    s.floodTarget = comp->ip;
    // HW: a flood is steered over your own line, so a fast modem keeps it up for longer (x0.8 at 1 Gq/s .. x1.25 at 10 Gq/s)
    int floodMinutes = (int) ( RiBotFloodMinutes ( (int) s.nodes.size () ) * RiHwFloodFactor () + 0.5 );
    s.floodEnd = now + ( floodMinutes < 1 ? 1 : floodMinutes );
    s.floodCooldownEnd = now + 60LL * RiC7Tune ().botFloodCooldownHours;
    s.floodMonitorMask = 0;
    for ( int i = 0; i < comp->security.NumSystems () && i < 31; ++i ) {
        SecuritySystem *sys = comp->security.GetSystem ( i );
        if ( sys && sys->TYPE == SECURITY_TYPE_MONITOR && sys->enabled ) { sys->Disable (); s.floodMonitorMask |= 1 << i; }
    }

    RiC7CorpHeat ( comp->companyname, RiC7Tune ().botHeatFloodCorp, "botnet flood" );
    RiHeatAdd ( "feds", RiC7Tune ().botHeatFloodFeds, "botnet flood" );
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_BAD_NEWS, 0.2, true, false );
    RiStatAdd ( "c7.botnet_floods" );
    RI_C7_PENTEST ( comp->companyname );

    // the traffic burst exposes nodes: every node rolls discovery once more, at the flood rate
    int lost = 0, traced = 0;
    LoseNodes ( (int) ( RiC7Tune ().botFloodDiscoveryMult * 100.0f + 0.5f ), &lost, &traced );
    if ( lost > 0 ) {
        char subject [128], body [384];
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.bot_floodloss_subject", "{1} node(s) lost in the flood" ), UtArg ( lost ) );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.bot_floodloss_body", "The flood on {1} drew attention to {2} of your nodes and they were cleaned up. {3} of them still had your log on them." ),
                   comp->name, UtArg ( lost ), UtArg ( traced ) );
        RiC7Mail ( From (), subject, body );
    }
    return RI_C7_OK;
}

float RiC7TraceDivisor ( const char *tracerIP )
{
    float alarm = RiExtAlarmTraceFactor ( tracerIP );              // extortion: above 1 after a transfer alarm
    if ( !tracerIP || !FloodActiveNow () || RiC7Get ().floodTarget != tracerIP ) return alarm;
    return RiBotFloodTraceMult () * alarm;
}

static void FloodTick ()
{
    const RiC7State &s = RiC7Get ();
    if ( !s.floodTarget.empty () && RiC7MinuteNow () >= s.floodEnd ) EndFlood ();
}

RI_REGISTER_TICK ( FloodTick );

// ---- daily --------------------------------------------------------------------------

// Rolls discovery for every node; scale is a percent multiplier on the daily chance.
static void LoseNodes ( int scalePercent, int *lost, int *traced )
{
    RiC7State &s = RiC7Get ();
    float knob = RiDiff ( "c7_discovery" );
    *lost = *traced = 0;
    for ( int i = (int) s.nodes.size () - 1; i >= 0; --i ) {
        int chance = RiBotNodeDiscovery ( s.botTier, s.nodes [i].age, s.renting, knob ) * scalePercent / 100;
        if ( NumberGenerator::RandomNumber ( 1000 ) >= chance ) continue;
        Computer *comp = RiC7ComputerAt ( s.nodes [i].ip.c_str () );
        if ( comp && RiC7HasLog ( comp, RI_BOT_LOG_TEXT ) ) {
            RiC7CorpHeat ( comp->companyname, RiC7Tune ().botHeatNode, "botnet node found" );
            ++*traced;
        }
        s.nodes.erase ( s.nodes.begin () + i );
        ++*lost;
    }
    if ( *lost ) RiStatAdd ( "c7.botnet_lost", *lost );
}

static void BotDaily ()
{
    RiC7State &s = RiC7Get ();
    if ( s.nodes.empty () ) return;
    for ( size_t i = 0; i < s.nodes.size (); ++i ) s.nodes [i].age += 1;

    int lost = 0, traced = 0;
    LoseNodes ( 100, &lost, &traced );

    int rent = 0;
    if ( s.renting && RiC7MinuteNow () >= s.floodCooldownEnd && !s.nodes.empty () ) {
        rent = RiBotDailyRent ( (int) s.nodes.size (), s.botTier, RiC7PayKnob () );
        RiC7Pay ( rent, UT ( "reimagined.c7.bot_rent_reason", "Bandwidth lease" ), "botnet_rent" );
        RiStatAdd ( "c7.botnet_rent_credits", rent );
    }
    if ( lost == 0 && rent == 0 ) return;

    char subject [128], body [512];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.bot_daily_subject", "Botnet report: {1} node(s)" ), UtArg ( (int) s.nodes.size () ) );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.bot_daily_body",
               "Rent paid today: {1} credits.\nNodes found and cleaned today: {2} ({3} of them still had your log, and their owners are angry).\nNodes left: {4}." ),
               UtArg ( rent ), UtArg ( lost ), UtArg ( traced ), UtArg ( (int) s.nodes.size () ) );
    RiC7Mail ( From (), subject, body );
}

RI_C7_DAILY ( BotDaily );

std::string RiBotSummary ()
{
    const RiC7State &s = RiC7Get ();
    char text [160];
    if ( FloodActiveNow () )
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.bot_summary_flood", "{1} nodes, flood {2}m" ),
                   UtArg ( (int) s.nodes.size () ), UtArg ( (int) ( s.floodEnd - RiC7MinuteNow () ) ) );
    else if ( RiC7MinuteNow () < s.floodCooldownEnd )
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.bot_summary_spent", "{1} nodes, rest {2}h" ),
                   UtArg ( (int) s.nodes.size () ), UtArg ( (int) ( ( s.floodCooldownEnd - RiC7MinuteNow () + 59 ) / 60 ) ) );
    else
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.bot_summary", "{1} nodes" ), UtArg ( (int) s.nodes.size () ) );
    return text;
}

// ---- save ---------------------------------------------------------------------------

#include "reimagined/core/saveext.h"

static void Bot_Save ( FILE *f )              { RiC7SaveBotnet ( f ); }
static bool Bot_Load ( FILE *f, int version ) { return RiC7LoadBotnet ( f, version ); }
static void Bot_Reset ()
{
    RiC7State &s = RiC7Get ();
    s.nodes.clear (); s.botTier = 0; s.renting = false;
    s.floodCooldownEnd = 0; s.floodTarget.clear (); s.floodEnd = 0; s.floodMonitorMask = 0;
}
static bool Bot_ShouldSave ()                 { return !RiC7Get ().nodes.empty () || !RiC7Get ().floodTarget.empty () || RiC7Get ().renting; }

static RiSaveExtRegistrar g_botReg ( "C7.botnet", 1, Bot_Save, Bot_Load, Bot_Reset, Bot_ShouldSave );
