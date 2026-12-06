// ReImagined (cheats): flag, option and the action table. See cheats.h.

#include "stdafx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "app/app.h"
#include "game/game.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/generator/worldgenerator.h"
#include "world/generator/missiongenerator.h"
#include "world/company/company.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/bot/bot.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/cheats/cheats.h"
#include "reimagined/cheats/cheats_ids.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"

// ---- enable / flag ------------------------------------------------------------------------

static bool g_used = false;

bool RiCheatsEnabled ()
{
    const char *env = getenv ( "RI_CHEATS" );
    if ( env && env [0] && env [0] != '0' ) return true;
    if ( app && app->GetOptions () && app->GetOptions ()->GetOption ( "game_cheat_menu" ) )
        return app->GetOptions ()->GetOptionValue ( "game_cheat_menu" ) != 0;
    return false;
}

void RiCheatsSetEnabled ( bool on )
{
    if ( app && app->GetOptions () )
        app->GetOptions ()->SetOptionValue ( (char *) "game_cheat_menu", on ? 1 : 0, (char *) "ReImagined: enable the cheat / debug menu (F1). An agent that uses it is flagged and earns no achievements", true, true );
}

bool RiCheatsUsed () { return g_used; }
void RiCheatsMarkUsed () { g_used = true; }

static void Cheat_Reset () { g_used = false; }
static void Cheat_Save ( FILE *file ) { int v = 1; fwrite ( &v, sizeof ( v ), 1, file ); }
static bool Cheat_Load ( FILE *file, int /*version*/ )
{
    int v = 0;
    if ( fread ( &v, sizeof ( v ), 1, file ) != 1 ) return false;
    g_used = ( v != 0 );
    return true;
}
static bool Cheat_ShouldSave () { return g_used; }
static RiSaveExtRegistrar g_cheatSave ( "CHEAT.used", 1, Cheat_Save, Cheat_Load, Cheat_Reset, Cheat_ShouldSave );

// ---- actions ------------------------------------------------------------------------------

static Player *ThePlayer () { return game && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL; }

static std::string g_corp;                      // company the heat and strike actions aim at

static std::string Corp ()
{
    if ( g_corp.empty () ) {
        for ( int i = 0; i < 20 && g_corp.empty (); ++i ) {
            Company *c = WorldGenerator::GetRandomCompany ();
            if ( c && strcmp ( c->name, "Uplink" ) != 0 ) g_corp = c->name;
        }
    }
    return g_corp;
}

static void SetTier ( const char *key, int tier )
{
    RiHeatForget ( key );
    if ( tier > 0 ) RiHeatRaiseToTier ( key, tier, "cheat menu" );
}

static void Credits10k ( std::string &r )  { ThePlayer ()->ChangeBalance ( 10000, "Cheat menu" );   r = UT ( "reimagined.cheats.r_credits", "Added credits." ); }
static void Credits100k ( std::string &r ) { ThePlayer ()->ChangeBalance ( 100000, "Cheat menu" );  r = UT ( "reimagined.cheats.r_credits", "Added credits." ); }
static void RatingNext ( std::string &r )
{
    Player *p = ThePlayer ();
    p->rating.SetUplinkRating ( p->rating.uplinkrating + 1 );
    p->rating.ChangeUplinkScore ( 1 );
    r = UT ( "reimagined.cheats.r_rating", "Uplink rating raised." );
}
static void RatingMax ( std::string &r ) { ThePlayer ()->rating.SetUplinkRating ( NUM_UPLINKRATINGS - 1 ); r = UT ( "reimagined.cheats.r_ratingmax", "Uplink rating maxed." ); }
static void AllHardware ( std::string &r ) { ThePlayer ()->gateway.GiveAllHardware (); r = UT ( "reimagined.cheats.r_hw", "All hardware given." ); }
static void AllSoftware ( std::string &r )
{
    ThePlayer ()->gateway.SetMemorySize ( 256 );
    ThePlayer ()->gateway.GiveAllSoftware ();
    r = UT ( "reimagined.cheats.r_sw", "All software given (memory set to 256)." );
}
static void RevealMap ( std::string &r ) { ThePlayer ()->GiveAllLinks (); r = UT ( "reimagined.cheats.r_links", "Every server is now on your links and the map." ); }

static int g_fedTier = 0, g_corpTier = 0;
static void FedTierNext ( std::string &r )
{
    g_fedTier = ( g_fedTier + 1 ) % ( RI_HEAT_TIERS + 1 );
    SetTier ( "feds", g_fedTier );
    char b [96]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_fed", "Fed heat tier set to %d (0 = none)." ), g_fedTier ); r = b;
}
static void CorpTierNext ( std::string &r )
{
    g_corpTier = ( g_corpTier + 1 ) % ( RI_HEAT_TIERS + 1 );
    std::string key = RiHeatKey ( RI_HEAT_KIND_CORP, Corp ().c_str () );
    SetTier ( key.c_str (), g_corpTier );
    char b [160]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_corp", "%s heat tier set to %d (0 = none)." ), Corp ().c_str (), g_corpTier ); r = b;
}
static void CorpPick ( std::string &r )
{
    g_corp.clear ();
    g_corpTier = 0;
    char b [160]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_corppick", "Target company is now %s." ), Corp ().c_str () ); r = b;
}
static void HeatClear ( std::string &r ) { RiHeatClear (); RiHeatTierClear (); g_fedTier = g_corpTier = 0; r = UT ( "reimagined.cheats.r_heatclear", "All heat cleared." ); }

static int g_speed = GAMESPEED_NORMAL;
static void SpeedNext ( std::string &r )
{
    g_speed = g_speed >= GAMESPEED_MEGAFAST ? GAMESPEED_PAUSED : g_speed + 1;
    game->SetGameSpeed ( g_speed );
    static const char *names [] = { "paused", "normal", "fast", "mega fast" };
    char b [96]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_speed", "World speed: %s." ), names [g_speed] ); r = b;
}
static void SkipDay ( std::string &r )  { game->GetWorld ()->date.AdvanceDay ( 1 );  r = UT ( "reimagined.cheats.r_day", "Skipped one day." ); }
static void SkipWeek ( std::string &r ) { game->GetWorld ()->date.AdvanceDay ( 7 );  r = UT ( "reimagined.cheats.r_week", "Skipped seven days." ); }
static void MarketCrash ( std::string &r )
{
    RiMarket &m = RiMarketGet ();
    for ( int s = 0; s < RI_SECTOR_COUNT; ++s ) m.SectorShock ( s, -1.0 );
    m.SetPanic ( 1.0 );
    r = UT ( "reimagined.cheats.r_crash", "Market crash: panic at maximum, every sector shocked." );
}
static void MarketCalm ( std::string &r ) { RiMarketGet ().SetPanic ( 0.0 ); for ( int s = 0; s < RI_SECTOR_COUNT; ++s ) RiMarketGet ().SectorShock ( s, 0.5 ); r = UT ( "reimagined.cheats.r_boom", "Sectors lifted." ); }

static int g_strike = 0;
static void Strike ( std::string &r )
{
    std::string key = RiHeatKey ( RI_HEAT_KIND_CORP, Corp ().c_str () );
    RiHeatRaiseTo ( key.c_str (), 60 );
    int strike = g_strike;
    g_strike = ( g_strike + 1 ) % RI_STRIKE_COUNT;
    bool ok = RiDefenseStartThreat ( key.c_str (), strike, true );
    char b [160];
    snprintf ( b, sizeof ( b ), ok ? UT ( "reimagined.cheats.r_strike", "Started: %s." ) : UT ( "reimagined.cheats.r_strikeno", "Refused (a strike is already running): %s." ), RiDefenseStrikeName ( strike ).c_str () );
    r = b;
}

static void SpawnMissions ( std::string &r )
{
    int made = 0;
    for ( int i = 0; i < 5; ++i ) if ( MissionGenerator::GenerateMission () ) ++made;
    char b [96]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_missions", "%d contracts posted to the BBS." ), made ); r = b;
}
static void FillInbox ( std::string &r )
{
    for ( int i = 0; i < 10; ++i ) {
        char subject [64], body [96];
        snprintf ( subject, sizeof ( subject ), "Cheat menu test mail %d", i + 1 );
        snprintf ( body, sizeof ( body ), "Filler mail %d, sent from the cheat menu.", i + 1 );
        Message *msg = new Message ();
        msg->SetTo ( (char *) "PLAYER" );
        msg->SetFrom ( (char *) "Cheat Menu" );
        msg->SetSubject ( subject );
        msg->SetBody ( body );
        msg->Send ();
    }
    r = UT ( "reimagined.cheats.r_fill", "Ten mails sent." );
}
static void ClearInbox ( std::string &r )
{
    Player *p = ThePlayer ();
    int n = 0;
    for ( int i = p->messages.Size () - 1; i >= 0; --i ) {
        if ( !p->messages.ValidIndex ( i ) ) continue;
        delete p->messages.GetData ( i );
        p->messages.RemoveData ( i );
        ++n;
    }
    char b [96]; snprintf ( b, sizeof ( b ), UT ( "reimagined.cheats.r_clear", "%d mails deleted." ), n ); r = b;
}

static const RiCheatAction kActions [] = {
    { "credits10k",  0, "+10,000 credits",    "Add 10,000 credits to your account",                       Credits10k },
    { "credits100k", 0, "+100,000 credits",   "Add 100,000 credits to your account",                      Credits100k },
    { "ratingnext",  0, "Next Uplink rating", "Raise your Uplink rating by one step",                     RatingNext },
    { "ratingmax",   0, "Max Uplink rating",  "Jump to the highest Uplink rating",                        RatingMax },
    { "hardware",    0, "All hardware",       "Give the gateway every hardware upgrade",                  AllHardware },
    { "software",    0, "All software",       "Give every software tool at its best version (memory 256)", AllSoftware },
    { "links",       0, "Reveal map",         "Add every server to your links and the world map",         RevealMap },

    { "fedtier",     1, "Fed heat: next tier",  "Cycle your fed heat through tiers 0 to 5",               FedTierNext },
    { "corptier",    1, "Corp heat: next tier", "Cycle heat for the target company through tiers 0 to 5", CorpTierNext },
    { "corppick",    1, "Pick another company", "Choose a different random target company",               CorpPick },
    { "heatclear",   1, "Clear all heat",       "Remove every heat entry and tier floor",                 HeatClear },

    { "speed",       2, "World speed: cycle",   "Cycle pause, normal, fast, mega fast",                   SpeedNext },
    { "skipday",     2, "Skip one day",         "Move the game date forward a day",                       SkipDay },
    { "skipweek",    2, "Skip seven days",      "Move the game date forward a week",                     SkipWeek },
    { "crash",       2, "Market crash",         "Panic at maximum and every sector shocked",              MarketCrash },
    { "boom",        2, "Market calm / lift",   "Clear panic and lift every sector",                      MarketCalm },
    { "strike",      2, "Defence strike",       "Start the next C1 strike type against you (intrusion, backtrace, flood, frame, bounty, raid)", Strike },

    { "missions",    3, "Spawn 5 contracts",    "Generate five random contracts on the BBS",              SpawnMissions },
    { "fillinbox",   3, "Fill inbox",           "Send ten filler mails to your inbox",                    FillInbox },
    { "clearinbox",  3, "Clear inbox",          "Delete every mail in your inbox",                        ClearInbox },
};

int RiCheatCount () { return (int) ( sizeof ( kActions ) / sizeof ( kActions [0] ) ); }
const RiCheatAction *RiCheatAt ( int index ) { return index >= 0 && index < RiCheatCount () ? &kActions [index] : NULL; }

const char *RiCheatPageName ( int page )
{
    switch ( page ) {
        case 0:  return UT ( "reimagined.cheats.page0", "Player" );
        case 1:  return UT ( "reimagined.cheats.page1", "Heat" );
        case 2:  return UT ( "reimagined.cheats.page2", "World" );
        default: return UT ( "reimagined.cheats.page3", "Missions" );
    }
}

std::string RiCheatRun ( int index )
{
    const RiCheatAction *a = RiCheatAt ( index );
    if ( !a || !ThePlayer () ) return "";
    RiCheatsMarkUsed ();
    std::string result;
    a->run ( result );
    return result;
}

// Command layer for other callers (the playtest bot): run by stable id. Returns false for an unknown id.
bool RiCheatRunById ( const char *id, std::string &result )
{
    for ( int i = 0; i < RiCheatCount (); ++i )
        if ( strcmp ( kActions [i].id, id ) == 0 ) { result = RiCheatRun ( i ); return true; }
    return false;
}

void RiCheatsHotkey ()
{
    if ( !RiCheatsEnabled () || !game || !game->IsRunning () || !ThePlayer () ) return;
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    li->RunScreen ( li->InScreen () == SCREEN_RI_CHEATS ? SCREEN_NONE : SCREEN_RI_CHEATS );
}

static bool Cheats_Visible () { return RiCheatsEnabled (); }
static const RiHudButton kCheatsButton = {
    "ri_cheats_menu", "Cheats", "Cheat / debug menu (F1). Using it flags this agent and turns achievements off",
    NULL, NULL, NULL, SCREEN_RI_CHEATS, NULL, Cheats_Visible, 85
};
RI_REGISTER_HUD_BUTTON ( kCheatsButton );

// Bot control: "cheat list" or "cheat <id>". Refused unless the menu is enabled (option or RI_CHEATS=1).
static std::string BotCheat ( const std::string &args )
{
    if ( !RiCheatsEnabled () ) return "error: cheats are off (Options toggle or RI_CHEATS=1)";
    if ( !ThePlayer () ) return "error: no game running";
    if ( args == "list" || args.empty () ) {
        std::string out;
        for ( int i = 0; i < RiCheatCount (); ++i ) { out += RiCheatAt ( i )->id; out += "\n"; }
        return out;
    }
    std::string result;
    if ( !RiCheatRunById ( args.c_str (), result ) ) return "error: unknown cheat " + args;
    return result;
}
struct BotCheatRegistrar { BotCheatRegistrar () { RiBotRegisterCommand ( "cheat", BotCheat ); } };
static BotCheatRegistrar g_botCheat;
