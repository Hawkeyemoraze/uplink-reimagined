// ReImagined: heat (F-HEAT), game side: hooks, daily upkeep, save block "HEAT.table".

#include <string.h>

#include <string>
#include <vector>

#include "stdafx.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/person.h"
#include "world/vlocation.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/computer/computer.h"
#include "world/computer/logbank.h"
#include "world/company/companyuplink.h"
#include "world/company/news.h"

#include "reimagined/core/saveext.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/localization/localization.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/defenserules.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/heat/heat_game.h"
#include "reimagined/coverup/coverup_game.h"
#include "reimagined/world/worldstate.h"

#include "mmgr.h"

static bool IsPlayer ( Person *person )
{
    return person && game && game->GetWorld () && person == (Person *) game->GetWorld ()->GetPlayer ();
}

static bool HeatWorthy ( const char *company )
{
    // The player's own machines and the employer of last resort hold no grudges.
    return company && company [0] && strcmp ( company, "Uplink" ) != 0 && strcmp ( company, "Player" ) != 0;
}

// ---- tiers: config, big crimes, announcements -----------------------------------

static std::string F ( const char *tmpl, const char *a1 = NULL )
{
    char buffer [1024];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, NULL, NULL, NULL );
    return buffer;
}

static void Announce ( const char *headline, const std::string &body )
{
    if ( !game || !game->GetWorld () ) return;
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    if ( !cu ) return;
    std::string h = headline;
    if ( h.size () >= SIZE_NEWS_HEADLINE ) h.resize ( SIZE_NEWS_HEADLINE - 1 );
    News *news = new News ();
    news->SetHeadline ( (char *) h.c_str () );
    news->SetDetails ( (char *) body.c_str () );
    cu->CreateNews ( news );
}

// A tier went up (never while a save loads): a news item and a Script Daemon line.
static void OnTierUp ( const char *key, int from, int to )
{
    (void) from;
    if ( !game || !game->GetWorld () ) return;
    std::string name = RiHeatName ( key );
    char topic [64];
    if ( RiHeatKind ( key ) == RI_HEAT_KIND_FEDS ) {
        if ( to < 2 ) return;
        snprintf ( topic, sizeof ( topic ), "heat.feds.t%d", to );
        switch ( to ) {
            case 2:
                Announce ( UT ( "reimagined.heat.news_feds2_h", "Police open inquiry into computer intrusions" ),
                           UT ( "reimagined.heat.news_feds2_b", "Local police say a run of break-ins on corporate and financial systems is now under investigation. Officers have asked network providers to keep their logs." ) );
                RiDaemonSay ( topic, UT ( "reimagined.heat.daemon_feds2", "local police have a file on you now. lie low for a while." ) );
                break;
            case 3:
                Announce ( UT ( "reimagined.heat.news_feds3_h", "Regional task force formed to hunt hacker" ),
                           UT ( "reimagined.heat.news_feds3_b", "Police forces across several regions are pooling evidence against a single hacker. A spokesperson said the investigation would be long." ) );
                RiDaemonSay ( topic, UT ( "reimagined.heat.daemon_feds3", "a regional task force is on you. they do not forget quickly." ), true );
                break;
            case 4:
                Announce ( UT ( "reimagined.heat.news_feds4_h", "National agency makes hacker a priority" ),
                           UT ( "reimagined.heat.news_feds4_b", "A national agency has taken over the hunt for a hacker blamed for attacks on government and banking systems. Officials would not say how close they are." ) );
                RiDaemonSay ( topic, UT ( "reimagined.heat.daemon_feds4", "national level now. this will not cool for weeks. hide the gateway." ), true );
                break;
            default:
                Announce ( UT ( "reimagined.heat.news_feds5_h", "International manhunt launched for hacker" ),
                           UT ( "reimagined.heat.news_feds5_b", "Police agencies in several countries have issued a joint warrant for a hacker. Experts say a case this size stays open for months." ) );
                RiDaemonSay ( topic, UT ( "reimagined.heat.daemon_feds5", "international warrant. expect months before this cools. do not get sloppy." ), true );
                break;
        }
    }
    else if ( RiHeatKind ( key ) == RI_HEAT_KIND_CORP && to >= 3 ) {
        snprintf ( topic, sizeof ( topic ), "heat.corp.t%d", to );
        const char *headline = to == 3 ? UT ( "reimagined.heat.news_corp3_h", "{1} hires investigators after repeated attacks" )
                             : to == 4 ? UT ( "reimagined.heat.news_corp4_h", "{1} calls on national authorities over network attacks" )
                                       : UT ( "reimagined.heat.news_corp5_h", "{1} backs international task force against hacker" );
        Announce ( F ( headline, name.c_str () ).c_str (),
                   F ( UT ( "reimagined.heat.news_corp_b", "{1} says it will pursue whoever is behind the attacks on its systems for as long as it takes." ), name.c_str () ) );
        RiDaemonSay ( topic, F ( UT ( "reimagined.heat.daemon_corp", "{1} has made you a priority. that grudge will outlast most." ), name.c_str () ).c_str (), to >= 4 );
    }
}

static void SyncTiers ()
{
    RiHeatTierConfigSet ( RiDefenseConfig ().heatTiers );
    RiHeatTierSetHook ( OnTierUp );
}

// A big crime jumps straight to a tier; one at or below the tier already held only adds heat.
static void Jump ( const char *key, int tier, double repeatHeat, const char *why )
{
    if ( tier < 1 ) return;
    if ( RiHeatTier ( key ) >= tier ) RiHeatAdd ( key, repeatHeat, why );
    else RiHeatRaiseToTier ( key, tier, why );
}

static void BigCrime ( Computer *comp )
{
    const RiDefConfig &cfg = RiDefenseConfig ();
    std::string corp = RiHeatKey ( RI_HEAT_KIND_CORP, comp->companyname );
    if ( comp->TYPE == COMPUTER_TYPE_PUBLICBANKSERVER ) {
        Jump ( "feds", cfg.crimeBankFeds, cfg.crimeRepeatHeat, "bank hacked" );
        Jump ( corp.c_str (), cfg.crimeBankCorp, cfg.crimeRepeatHeat, "bank hacked" );
    }
    if ( strcmp ( comp->companyname, "Government" ) == 0 ) {
        int tier = cfg.crimeGovFeds;
        for ( size_t i = 0; i < cfg.crimeNamed.size (); ++i )
            if ( strcmp ( cfg.crimeNamed [i].first.c_str (), comp->name ) == 0 && cfg.crimeNamed [i].second > tier ) tier = cfg.crimeNamed [i].second;
        Jump ( "feds", tier, cfg.crimeRepeatHeat, "government system hacked" );
    }
}

void RiHeatOnComputerHacked ( Computer *comp, AccessLog *al )
{
    if ( !comp || !al || strcmp ( al->fromname, "PLAYER" ) != 0 || !HeatWorthy ( comp->companyname ) ) return;
    SyncTiers ();
    RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, comp->companyname ).c_str (), 8, "break-in noticed" );
    BigCrime ( comp );
}

void RiHeatOnCaughtHacking ( Person *person, Computer *comp )
{
    if ( !comp || !IsPlayer ( person ) || !HeatWorthy ( comp->companyname ) ) return;
    SyncTiers ();
    RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, comp->companyname ).c_str (), 15, "traced" );
    RiHeatAdd ( "feds", 5, "traced" );
    RiCoverOnCaughtHacking ( comp );            // COVERUP: traced at the case file, or while forging evidence
}

void RiHeatOnMissionCompleted ( Mission *mission, Person *person )
{
    if ( !mission || !IsPlayer ( person ) ) return;

    // Missions that ruin a person (frame, remove user, trace a hacker) make an enemy of them.
    if ( mission->TYPE == MISSION_FRAMEUSER || mission->TYPE == MISSION_REMOVEUSER || mission->TYPE == MISSION_TRACEUSER ) {
        Person *victim = mission->completionA ? game->GetWorld ()->GetPerson ( mission->completionA ) : NULL;
        if ( victim && victim != person && victim->GetStatus () == PERSON_STATUS_NONE && victim->rating.uplinkrating > 0 )
            RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_AGENT, victim->name ).c_str (), 25, "mission harmed an agent" );
        return;
    }

    if ( !mission->completionA ) return;
    VLocation *vl = game->GetWorld ()->GetVLocation ( mission->completionA );
    Computer *target = vl ? game->GetWorld ()->GetComputer ( vl->computer ) : NULL;
    if ( target && HeatWorthy ( target->companyname ) && strcmp ( target->companyname, mission->employer ) != 0 )
        RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, target->companyname ).c_str (), 5, "mission against it" );
}

void RiHeatDaily ( double decayPerDay )
{
    SyncTiers ();
    RiHeatDecay ( decayPerDay );                                // rival agents and factions
    RiHeatTierDaily ( RiDiff ( "heat_cooling" ), 1.0 );         // feds and corp heat, by tier

    // B5: the companies that hold a grudge are at least that hot here.
    std::vector<std::string> grudges;
    RiWorldGrudges ( grudges, 5 );
    for ( size_t i = 0; i < grudges.size (); ++i ) {
        int heat = RiWorldCompanyHeat ( grudges [i].c_str () );
        if ( heat > 0 && HeatWorthy ( grudges [i].c_str () ) )
            RiHeatRaiseTo ( RiHeatKey ( RI_HEAT_KIND_CORP, grudges [i].c_str () ).c_str (), heat );
    }

    std::vector<RiHeatEntry> all;
    RiHeatTop ( -1, all );
    for ( size_t i = 0; i < all.size (); ++i ) {
        const char *key = all [i].key.c_str ();
        std::string name = RiHeatName ( key );
        if ( RiHeatKind ( key ) == RI_HEAT_KIND_CORP ) {
            if ( RiWorldCompanyIsDefunct ( name.c_str () ) ) RiHeatSet ( key, 0 );
        }
        else if ( RiHeatKind ( key ) == RI_HEAT_KIND_AGENT ) {
            Person *p = game->GetWorld ()->GetPerson ( (char *) name.c_str () );
            // COVERUP made the roster rivals citizens (not Agent objects); their heat is still dropped here, as before.
            if ( !p || p->GetOBJECTID () != OID_AGENT || p->GetStatus () != PERSON_STATUS_NONE ) RiHeatSet ( key, 0 );
        }
    }
}

int RiHeatNotoriety ()
{
    int total = RiHeatTotal ();
    int world = RiWorldNotoriety ();
    return total > world ? total : world;
}

// ---- save block ---------------------------------------------------------------

static void Heat_Save  ( FILE *f )          { RiHeatSave ( f ); }
static bool Heat_Load  ( FILE *f, int )     { return RiHeatLoad ( f ); }
static void Heat_Reset ()                   { RiHeatClear (); SyncTiers (); }
static bool Heat_ShouldSave ()              { return RiHeatCount () > 0; }

// The tier state (floors) lives in its own block so HEAT.table keeps its layout.
static void HeatTier_Save  ( FILE *f )      { RiHeatTierSave ( f ); }
static bool HeatTier_Load  ( FILE *f, int ) { return RiHeatTierLoad ( f ); }
static void HeatTier_Reset ()               { RiHeatTierClear (); }
static bool HeatTier_ShouldSave ()          { return RiHeatTierConfigGet ().enabled && RiHeatCount () > 0; }

static RiSaveExtRegistrar g_heatTierReg ( "HEAT.tiers", 1, HeatTier_Save, HeatTier_Load, HeatTier_Reset, HeatTier_ShouldSave );
static RiSaveExtRegistrar g_heatReg ( "HEAT.table", 1, Heat_Save, Heat_Load, Heat_Reset, Heat_ShouldSave );
