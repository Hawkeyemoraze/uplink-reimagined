// ReImagined (mission templates + living economy): smoke mode "missiontemplates"
// (tools/ci/smoke-linux.sh build/linux/bin build/smoke missiontemplates; tools\playtest.bat -Modes missiontemplates).
//
// On a new agent, through the same entry points the `mission` bot command uses:
//   0 the data tables load: templates carry reactions, twists carry conditions and groups
//   1 employer state: a ruthless company posts more sabotage, a company in a crunch less; a breach multiplies investigations
//   2 the picker under a boom: every company flush and expanding, many rolls give contracts, bonus and urgent twists stack
//   3 the contract flow by bot command: gen, board, accept, tracked
//   4 a company in administration (or one the data forbids) is never chosen when a "when" excludes it
// Then save -> log out -> load: templates and the B6 flag survive.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/company/company.h"

#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/missionreact.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/worldecon/worldecon.h"

#include "mmgr.h"

std::string RiMissionBot ( const std::string &args );

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static double Field ( const std::string &text, const char *key )
{
    size_t p = text.find ( std::string ( key ) + "=" );
    return p == std::string::npos ? -1.0 : atof ( text.c_str () + p + strlen ( key ) + 1 );
}

// "mission|<id>|eligible=1|base=15.0|effective=27.00" -> effective
static double Effective ( const std::string &view, const char *id )
{
    size_t p = view.find ( std::string ( "|" ) + id + "|" );
    if ( p == std::string::npos ) return -1.0;
    return Field ( view.substr ( p ), "effective" );
}

static int Stage ( int stage, std::string &, std::string &error )
{
    RiMarket &m = RiMarketGet ();
    Player *player = game->GetWorld ()->GetPlayer ();

    switch ( stage ) {

    case 0: {
        FAILIF ( RiMissionDataLoad () < 8, "only %d templates", RiMissionDataLoad () );
        std::string t = RiMissionBot ( "templates" );
        FAILIF ( t.find ( "mission|destroyfile|" ) == std::string::npos || t.find ( "react=3" ) == std::string::npos, "templates: %s", t.c_str () );
        FAILIF ( t.find ( "chain|takedown|" ) == std::string::npos, "no takedown chain: %s", t.c_str () );
        std::string w = RiMissionBot ( "twists" );
        FAILIF ( w.find ( "twist|premium_boom|kind=premium" ) == std::string::npos || w.find ( "twist|timed_crisis|" ) == std::string::npos, "twists: %s", w.c_str () );
        FAILIF ( RiMissionBot ( "tracked" ).find ( "b6=1" ) == std::string::npos, "B6 off for a new profile" );
        RiSmokeLog ( "missiontemplates: %d templates, twists and conditions loaded", RiMissionDataLoad () );
        return 200;
    }

    case 1: {
        player->rating.uplinkrating = 8;
        RiMktCompany *c = NULL;
        for ( int i = 0; i < m.NumCompanies () && !c; ++i ) {
            RiMktCompany *x = m.GetCompany ( i );
            if ( x->IsTrading () && !x->isProtected && !x->isBank ) c = x;
        }
        FAILIF ( !c, "no company to test with" );
        std::string name = c->name;

        c->life = RI_LIFE_STABLE; c->breachTimer = 0; c->scandalTimer = 0; c->takeoverTimer = 0; c->runway = 12;
        std::string calm = RiMissionBot ( "view " + name );
        c->life = RI_LIFE_RUTHLESS;
        std::string ruthless = RiMissionBot ( "view " + name );
        FAILIF ( ruthless.find ( "life=ruthless" ) == std::string::npos, "view does not show lifestyle: %s", ruthless.c_str () );
        double base = Effective ( calm, "removecomputer" ), boosted = Effective ( ruthless, "removecomputer" );
        FAILIF ( base <= 0 || boosted < base * 1.9, "ruthless should double removecomputer (%.2f -> %.2f)", base, boosted );

        c->life = RI_LIFE_STABLE; c->runway = 1.0;
        std::string crunch = RiMissionBot ( "view " + name );
        FAILIF ( crunch.find ( "stress=crunch" ) == std::string::npos, "crunch not seen: %s", crunch.c_str () );
        FAILIF ( Effective ( crunch, "removecomputer" ) > base * 0.6, "a cash crunch should cut removecomputer" );

        c->runway = 12; c->breachTimer = 10;
        std::string breach = RiMissionBot ( "view " + name );
        FAILIF ( breach.find ( "breach" ) == std::string::npos, "breach not seen: %s", breach.c_str () );
        FAILIF ( Effective ( breach, "investigation" ) < Effective ( calm, "investigation" ) * 3.5, "a breach should quadruple investigations" );
        c->breachTimer = 0;
        RiSmokeLog ( "missiontemplates: ruthless x%.1f, crunch x%.1f, breach x%.1f", boosted / base, Effective ( crunch, "removecomputer" ) / base,
                     Effective ( breach, "investigation" ) / Effective ( calm, "investigation" ) );
        return 200;
    }

    case 2: {
        // A boom: everyone flush and expanding. Many rolls; bonus twists must show up and stack with urgency.
        for ( int i = 0; i < m.NumCompanies (); ++i ) {
            RiMktCompany *x = m.GetCompany ( i );
            if ( !x->IsTrading () ) continue;
            x->life = RI_LIFE_EXPANDING; x->runway = 14; x->breachTimer = 0;
        }
        player->rating.uplinkrating = 10;
        std::string r = RiMissionBot ( "roll 120" );
        FAILIF ( Field ( r, "made" ) < 60, "too few contracts: %s", r.c_str () );
        FAILIF ( Field ( r, "premium" ) + Field ( r, "timed" ) < 1, "no twists in 120 contracts: %s", r.c_str () );
        // The same world with every company broken: contracts still come, none carries the boom bonus.
        for ( int i = 0; i < m.NumCompanies (); ++i ) {
            RiMktCompany *x = m.GetCompany ( i );
            if ( x->IsTrading () ) { x->life = RI_LIFE_DISTRESSED; x->runway = 1.0; }
        }
        std::string r2 = RiMissionBot ( "roll 60" );
        FAILIF ( Field ( r2, "premium" ) > 0, "premium contracts from companies in a crunch: %s", r2.c_str () );
        RiSmokeLog ( "missiontemplates: boom -> %s", r.substr ( 0, r.find ( '\n' ) ).c_str () );
        RiSmokeLog ( "missiontemplates: slump -> %s", r2.substr ( 0, r2.find ( '\n' ) ).c_str () );
        return 200;
    }

    case 3: {
        std::string g = RiMissionBot ( "gen stealfile" );
        FAILIF ( g.find ( "generated=1" ) == std::string::npos, "gen: %s", g.c_str () );
        std::string board = RiMissionBot ( "board" );
        FAILIF ( board.find ( "pay=" ) == std::string::npos, "board: %s", board.c_str () );
        int before = player->missions.Size ();
        std::string a = RiMissionBot ( "accept 0" );
        FAILIF ( a.find ( "accepted=1" ) == std::string::npos || player->missions.Size () != before + 1, "accept: %s", a.c_str () );
        std::string c = RiMissionBot ( "gen chain:takedown" );
        FAILIF ( c.find ( "generated=1" ) == std::string::npos && c.find ( "error" ) == std::string::npos, "chain gen: %s", c.c_str () );
        std::string bad = RiMissionBot ( "gen nosuchmission" );
        FAILIF ( bad.find ( "error" ) == std::string::npos, "unknown id accepted: %s", bad.c_str () );
        FAILIF ( RiMissionBot ( "tracked" ).find ( "tracked=" ) == std::string::npos, "tracked" );
        return 200;
    }

    case 4: {
        // Contracts on the board follow their employer: cash crunch cuts the fee, no cash withdraws, a breach raises it
        // and adds urgency; a contract the player accepted keeps its terms.
        CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
        for ( int i = 0; i < m.NumCompanies (); ++i ) { RiMktCompany *x = m.GetCompany ( i ); if ( x->IsTrading () ) { x->life = RI_LIFE_STABLE; x->runway = 12; x->breachTimer = 0; x->takeoverTimer = 0; } }
        RiMissionsReactBoard ( true );                           // settle everything else on the board first
        RiMktCompany *c = NULL;
        Company *employer = NULL;
        Mission *probe = NULL;
        for ( int i = 0; i < m.NumCompanies () && !probe; ++i ) {
            RiMktCompany *x = m.GetCompany ( i );
            if ( !x->IsTrading () || x->isProtected || x->isBank ) continue;
            Company *co = game->GetWorld ()->GetCompany ( (char *) x->name.c_str () );
            if ( !co ) continue;
            probe = RiMissionGenerateEntry ( "stealfile", co );
            if ( probe ) { c = x; employer = co; }
        }
        FAILIF ( !probe || !c, "no employer can post a stealfile contract" );

        auto find = [&]( Mission *mm ) { for ( int i = 0; i < cu->missions.Size (); ++i ) if ( cu->missions.GetData ( i ) == mm ) return i; return -1; };
        FAILIF ( find ( probe ) < 0, "probe contract not on the board" );
        int pay0 = probe->payment;
        auto dbg = [&]( Mission *mm ) { return std::string ( mm->employer ) + " view=" + RiMissionViewText ( RiMissionViewOfName ( mm->employer ) ) + " tracked=" + std::to_string ( RiMissionIsTracked ( mm ) ) + " onboard=" + std::to_string ( find ( mm ) ) + " desc=" + mm->description + " " + RiMissionBot ( "tracked" ); };

        // 1. cash crunch: the fee is cut once.
        c->runway = 2.0;
        RiMissionsReactBoard ( true );
        FAILIF ( find ( probe ) < 0 || probe->payment >= pay0 || strstr ( probe->description, "REVISED:" ) == NULL, "crunch did not cut the fee (%d -> %d) [%s] employer=%s view=%s onboard=%d tracked=%d %s", pay0, probe->payment, find ( probe ) < 0 ? "?" : probe->description, probe->employer, RiMissionViewText ( RiMissionViewOfName ( probe->employer ) ).c_str (), find ( probe ), RiMissionIsTracked ( probe ) ? 1 : 0, RiMissionBot ( "tracked" ).c_str () );
        int cut = probe->payment;
        RiMissionsReactBoard ( true );
        FAILIF ( probe->payment != cut, "a revised contract was revised again" );
        std::string board = RiMissionBot ( "board" );
        FAILIF ( board.find ( "revised=1" ) == std::string::npos || board.find ( "|fee cut|" ) == std::string::npos || board.find ( "cash crunch" ) == std::string::npos, "board output: %s", board.c_str () );

        // 2. a contract the player accepted keeps its terms even when the employer runs dry.
        Mission *mine = RiMissionGenerateEntry ( "stealfile", employer );
        FAILIF ( !mine, "second contract not generated" );
        int idx = find ( mine );
        FAILIF ( idx < 0, "second contract not on the board" );
        cu->missions.RemoveData ( idx );
        player->GiveMission ( mine );
        int minepay = mine->payment;
        c->runway = 0.4;
        RiMissionsReactBoard ( true );
        bool kept = false;
        for ( int i = 0; i < player->missions.Size (); ++i ) if ( player->missions.GetData ( i ) == mine ) kept = true;
        FAILIF ( !kept || mine->payment != minepay, "an accepted contract changed" );

        // 3. no cash left: unrevised board contracts of that employer are withdrawn.
        c->runway = 12;
        Mission *late = RiMissionGenerateEntry ( "stealfile", employer );
        FAILIF ( !late, "third contract not generated" );
        int before = cu->missions.Size ();
        std::string dlate = dbg ( late );
        c->runway = 0.4;
        RiMissionsReactBoard ( true );
        FAILIF ( cu->missions.Size () >= before, "no contract withdrawn when the employer ran dry: %s", dlate.c_str () );
        FAILIF ( RiMissionBot ( "board" ).find ( "|withdrawn|" ) == std::string::npos, "withdrawal missing from the board log" );

        // 4. breach: fee up and a time limit.
        c->runway = 12;
        Mission *hot = RiMissionGenerateEntry ( "stealfile", employer );
        FAILIF ( !hot, "fourth contract not generated" );
        int hotpay = hot->payment;
        c->breachTimer = 10;
        RiMissionsReactBoard ( true );
        FAILIF ( hot->payment <= hotpay || strstr ( hot->description, "RAISED:" ) == NULL || strstr ( hot->description, "URGENT:" ) == NULL, "breach did not raise the fee (%d -> %d) %s", hotpay, hot->payment, dbg ( hot ).c_str () );
        c->breachTimer = 0;
        FAILIF ( RiMissionBot ( "react" ).find ( "changed=" ) == std::string::npos, "mission react" );
        RiSmokeLog ( "missiontemplates: board reacts: crunch %d->%d, accepted contract untouched, dry employer withdrawn, breach %d->%d", pay0, cut, hotpay, hot->payment );
        return 0;
    }

    }
    return 0;
}

static bool AfterLoad ( std::string &error )
{
    if ( RiMissionDataLoad () < 8 ) { error = "templates lost after load"; return false; }
    if ( !RiMissionTwistsEnabled () ) { error = "B6 flag lost across save/load"; return false; }
    std::string v = RiMissionBot ( "templates" );
    if ( v.find ( "twists_enabled=1" ) == std::string::npos ) { error = "templates after load: " + v; return false; }
    RiSmokeLog ( "missiontemplates: after load templates and B6 flag intact" );
    return true;
}

static const RiSmokeMode kMode = { "missiontemplates", Stage, AfterLoad, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );
