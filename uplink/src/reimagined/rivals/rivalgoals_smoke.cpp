// ReImagined (rival goals): smoke mode "rivalgoals" (tools/ci/smoke-linux.sh ... rivalgoals).
//
// On a new agent, through the same entry point the bot command `rivals` uses:
//   0 the four rivals are listed; a forced raid on a company drains its treasury, pays the rival, plants a log and leaves a trace
//   1 the player hits a company: a rival shadows it, another frames the player with a forged log, corp heat rises
//   2 the forged log is deleted like the Log Deleter does: heat is given back; a strong trace hands over the rival's gateway
//   3 contract-chasing goals raise the claim bias; the world then runs 40 days by itself and rivals set and finish their own goals
// Then the real save -> log out -> load round trip, which must keep goals, hunts and traces.

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "game/game.h"
#include "world/world.h"
#include "world/date.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "world/computer/logbank.h"

#include "reimagined/core/hooks.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/rivals/rivalgoals.h"
#include "reimagined/rivals/rivalgoals_game.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/worldecon/worldecon_game.h"

#include "mmgr.h"

#define FAILIF(cond, ...) do { if ( cond ) { char b_ [500]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return -1; } } while (0)

static std::string g_company;
static int g_tracesAtSave = 0, g_huntsAtSave = 0;
static long long g_completedAtSave = 0;

static std::string Bot ( const std::string &args ) { return RiRivalGoalsBot ( args ); }

static RiMktCompany *Pick ( int skip )
{
    RiMarket &m = RiMarketGet ();
    int seen = 0;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        RiMktCompany *c = m.GetCompany ( i );
        if ( !c->IsTrading () || c->isProtected || c->isBank || c->size < 3 ) continue;
        std::string server = c->name + " Internal Services Machine";
        if ( !game->GetWorld ()->GetComputer ( (char *) server.c_str () ) ) continue;
        if ( seen++ >= skip ) return c;
    }
    return NULL;
}

static bool HasRaidLog ( const std::string &company, const char *handle )
{
    std::string server = company + " Internal Services Machine";
    Computer *c = game->GetWorld ()->GetComputer ( (char *) server.c_str () );
    for ( int i = 0; c && i < c->logbank.logs.Size (); ++i )
        if ( c->logbank.logs.ValidIndex ( i ) && c->logbank.logs.GetData ( i ) && strcmp ( c->logbank.logs.GetData ( i )->fromname, handle ) == 0 ) return true;
    return false;
}

static int Stage ( int stage, std::string &, std::string &error )
{
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &b = RiGoals ();

    switch ( stage ) {

    case 0: {
        std::string s = Bot ( "step 1" );
        s = Bot ( "list" );
        FAILIF ( w.defs.size () != 4 || s.find ( "GLASSWREN" ) == std::string::npos || s.find ( "goal=" ) == std::string::npos, "rivals list: %s", s.c_str () );
        RiMktCompany *c = Pick ( 0 );
        FAILIF ( !c, "no company with a server" );
        g_company = c->name;
        int64_t paid0 = RiWorldEconGet ().Totals ().flow [RI_ECO_PAY_OTHER];
        long long money0 = w.states [0].money;
        s = Bot ( "goal GLASSWREN hit " + g_company );
        FAILIF ( s.find ( "hit" ) == std::string::npos, "goal: %s", s.c_str () );
        s = Bot ( "step 14" );
        FAILIF ( b.completed < 1, "the raid did not finish in 14 days (goal %s, %d/%d)", RiGoalKindName ( b.goals [0].kind ), b.goals [0].progress, b.goals [0].needed );
        FAILIF ( RiWorldEconGet ().Totals ().flow [RI_ECO_PAY_OTHER] <= paid0, "the victim's treasury paid nothing" );    // runway also regrows with income, so read the flow
        FAILIF ( w.states [0].money <= money0, "the rival earned nothing" );
        FAILIF ( b.traces.empty (), "no trace was left" );
        FAILIF ( !HasRaidLog ( g_company, "GLASSWREN" ) && !HasRaidLog ( g_company, w.defs [0].name.c_str () ), "no log on %s's server", g_company.c_str () );
        s = Bot ( "traces" );
        FAILIF ( s.find ( g_company ) == std::string::npos || s.find ( "strength=" ) == std::string::npos, "rivals traces: %s", s.c_str () );
        RiSmokeLog ( "rivalgoals: raid on %s paid %lld, trace strength %d", g_company.c_str (), w.states [0].money - money0, b.traces.back ().strength );
        return 200;
    }

    case 1: {
        RiMktCompany *c = Pick ( 1 );
        FAILIF ( !c, "no second company" );
        g_company = c->name;
        std::string s = Bot ( "hit " + g_company );
        FAILIF ( s.find ( "noted hit" ) == std::string::npos, "hit: %s", s.c_str () );
        s = Bot ( "hunts" );
        FAILIF ( s.find ( "hunted=1" ) == std::string::npos, "hunts: %s", s.c_str () );
        long long frames0 = b.framesPlanted;
        int corp0 = RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, g_company.c_str () ).c_str () );
        Bot ( "goal MOTHLEDGER frame " + g_company );
        Bot ( "goal NULLSAINT shadow " + g_company );
        Bot ( "step 10" );
        FAILIF ( b.framesPlanted <= frames0, "no frame was planted" );
        int framed = -1;
        for ( size_t i = 0; i < b.traces.size (); ++i ) if ( b.traces [i].framed && b.traces [i].company == g_company ) framed = (int) i;
        FAILIF ( framed < 0, "no framed trace on %s", g_company.c_str () );
        FAILIF ( !RiRivalGoalsFrameLogPresent ( framed ), "the forged log is missing" );
        FAILIF ( b.traces [framed].heat != b.tuning.frameHeat, "frame heat missing (corp heat was %d)", corp0 );
        RiSmokeLog ( "rivalgoals: framed on %s, corp heat %d", g_company.c_str (), RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, g_company.c_str () ).c_str () ) );
        return 200;
    }

    case 2: {
        int framed = -1;
        for ( size_t i = 0; i < b.traces.size (); ++i ) if ( b.traces [i].framed && !b.traces [i].scrubbed ) framed = (int) i;
        FAILIF ( framed < 0, "no frame to scrub" );
        RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, b.traces [framed].company.c_str () ).c_str (), 30 );    // heat cools daily; make room to see it given back
        int before = RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, b.traces [framed].company.c_str () ).c_str () );
        char cmd [64]; snprintf ( cmd, sizeof ( cmd ), "scrub %d", framed );
        std::string s = Bot ( cmd );
        FAILIF ( s.find ( "scrubbed=1" ) == std::string::npos, "scrub: %s", s.c_str () );
        FAILIF ( RiRivalGoalsFrameLogPresent ( framed ), "forged log still there" );
        FAILIF ( RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, b.traces [framed].company.c_str () ).c_str () ) >= before, "heat was not given back" );
        FAILIF ( b.framesScrubbed < 1, "scrub not counted" );
        snprintf ( cmd, sizeof ( cmd ), "follow %d", 0 );
        s = Bot ( cmd );
        FAILIF ( s.find ( "gateway=" ) == std::string::npos, "follow: %s", s.c_str () );
        FAILIF ( !b.traces [0].followed, "trace not marked followed" );
        RiSmokeLog ( "rivalgoals: frame scrubbed, gateway %s", s.c_str () );
        return 200;
    }

    case 3: {
        FAILIF ( !Bot ( "goal BRUTECHOIR earn" ).size (), "earn goal" );
        std::vector<int> bias; b.ClaimBias ( w, bias );
        FAILIF ( bias.size () != 4 || bias [1] <= 0, "claim bias for a contract-chasing rival is %d", bias.size () == 4 ? bias [1] : -999 );
        long long done0 = b.completed;
        Bot ( "step 40" );
        FAILIF ( !game->IsRunning (), "game ended during the run" );
        FAILIF ( b.completed < done0 + 4, "rivals set and finished only %lld goals by themselves in 40 days", b.completed - done0 );
        std::string s = Bot ( "list" );
        FAILIF ( s.find ( "completed=" ) == std::string::npos, "list: %s", s.c_str () );
        FAILIF ( Bot ( "nonsense" ).find ( "rivals list" ) == std::string::npos, "usage text" );
        g_tracesAtSave = (int) b.traces.size ();
        g_huntsAtSave = (int) b.hunts.size ();
        g_completedAtSave = b.completed;
        RiSmokeLog ( "rivalgoals: %lld goals done, %d traces, %d hunts", b.completed, g_tracesAtSave, g_huntsAtSave );
        return 0;
    }
    }
    return 0;
}

static bool AfterLoad ( std::string &error )
{
    RiGoalBook &b = RiGoals ();
#define NEED(c, ...) do { if ( !( c ) ) { char b_ [400]; snprintf ( b_, sizeof ( b_ ), __VA_ARGS__ ); error = b_; return false; } } while (0)
    NEED ( (int) b.traces.size () == g_tracesAtSave, "traces lost across save/load (%d of %d)", (int) b.traces.size (), g_tracesAtSave );
    NEED ( (int) b.hunts.size () == g_huntsAtSave, "hunts lost across save/load" );
    NEED ( b.completed == g_completedAtSave, "goal counters lost across save/load" );
    std::string s = RiRivalGoalsBot ( "step 3" );
    NEED ( s.find ( "advanced" ) != std::string::npos, "rivals step after load: %s", s.c_str () );
    RiSmokeLog ( "rivalgoals: after load goals, hunts and traces intact" );
    return true;
#undef NEED
}

static const RiSmokeMode kMode = { "rivalgoals", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );
