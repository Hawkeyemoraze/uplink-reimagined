// ReImagined: the living economy inside the game (see worldecon_game.h).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "game/game.h"
#include "world/world.h"
#include "world/date.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/company/news.h"

#include "reimagined/bot/bot.h"
#include "reimagined/core/hooks.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/notifyschedule.h"
#include "reimagined/core/saveext.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/worldecon/worldecon_game.h"
#include "reimagined/worldecon/worldecon_ids.h"

#include "mmgr.h"

static bool GameUp ()
{
    return game && game->GetWorld () && game->GetWorld ()->GetPlayer ();
}

void RiWorldEconInstall ()
{
    RiMarketGet ().hiringHook = RiWorldEconHiringHook;
}

// === News ===================================================================

static void Report ( const RiEcoEvent &e )
{
    const char *sector = RiMarket::SectorName ( e.sector >= 0 ? e.sector : 0 );
    char head [160], body [512];
    switch ( e.type ) {
        case RI_ECOEV_CRUNCH:
            UtFormat ( head, sizeof ( head ), UT ( "reimagined.worldecon.news_crunch_head", "{1} burns through its cash reserves" ), e.company.c_str () );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.worldecon.news_crunch_body", "Analysts say {1} has only about {2} months of cash left. Suppliers are asking for payment up front and new projects have been put on hold." ),
                       e.company.c_str (), UtArg ( (int) e.value ) );
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, e.company.c_str (), head, body );
            break;
        case RI_ECOEV_RECOVERED:
            UtFormat ( head, sizeof ( head ), UT ( "reimagined.worldecon.news_recovered_head", "{1} rebuilds its cash position" ), e.company.c_str () );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.worldecon.news_recovered_body", "{1} says it is out of the danger zone and is hiring contractors again." ), e.company.c_str () );
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, e.company.c_str (), head, body );
            break;
        case RI_ECOEV_SECTOR_BOOM:
            UtFormat ( head, sizeof ( head ), UT ( "reimagined.worldecon.news_boom_head", "Cash-rich {1} sector goes shopping" ), sector );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.worldecon.news_boom_body", "More than half the listed {1} companies are sitting on large cash piles. Expect more contracts and more takeover talk." ), sector );
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, NULL, head, body );
            break;
        case RI_ECOEV_SECTOR_SLUMP:
            UtFormat ( head, sizeof ( head ), UT ( "reimagined.worldecon.news_slump_head", "{1} sector short of cash" ), sector );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.worldecon.news_slump_body", "A growing number of {1} companies are close to running out of money. Bankers are turning down loans." ), sector );
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, NULL, head, body );
            break;
        default: break;
    }
}

// === Tick ===================================================================

void RiWorldEconTick ()
{
    if ( !GameUp () ) return;
    RiWorldEconInstall ();
    RiMarketTick ();
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;
    RiWorldEcon &econ = RiWorldEconGet ();
    econ.Tick ( market, RiMarketHourNow () );
    std::vector<RiEcoEvent> events;
    econ.PollEvents ( events );
    for ( size_t i = 0; i < events.size (); ++i ) Report ( events [i] );
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_WORLDECON_TICK, "Living economy", RiWorldEconTick, 60 );

// === Hooks ==================================================================

void RiWorldEconPlayerSpent ( int flow, int credits, const char *company, int sector )
{
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;
    RiWorldEconGet ().PlayerSpent ( market, flow, credits, company, sector );
}

int RiWorldEconAuthorise ( const char *company, int wanted, int flow )
{
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return wanted;
    return RiWorldEconGet ().Authorise ( market, company, wanted, flow );
}

void RiWorldEconContractPaid ( const char *company, int credits )
{
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;
    RiWorldEconGet ().Record ( market, company, credits, RI_ECO_PAY_CONTRACT );
}

double RiWorldEconPayFactor ( const char *company )
{
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    return c ? RiWorldEconGet ().PayFactor ( *c ) : 1.0;
}

void RiWorldEconEscrow ( const char *company, int credits )
{
    RiWorldEconGet ().EscrowContract ( company, credits );
}

// === Save ===================================================================

static void Save ( FILE *f ) { RiWorldEconGet ().Save ( f ); }
static bool Load ( FILE *f, int version ) { return RiWorldEconGet ().Load ( f, version ); }
static void Reset () { RiWorldEconGet ().Reset (); RiWorldEconInstall (); RiNotifyRequestEnsure (); }
static bool ShouldSave () { return RiWorldEconGet ().LastHour () != 0; }
static RiSaveExtRegistrar g_reg ( "WE.state", 1, Save, Load, Reset, ShouldSave );

// === Bot commands: `econ` and `stock` ========================================

static std::string F ( const char *fmt, ... )
{
    char b [1024];
    va_list ap; va_start ( ap, fmt ); vsnprintf ( b, sizeof ( b ), fmt, ap ); va_end ( ap );
    return b;
}

static std::vector<std::string> Words ( const std::string &s )
{
    std::vector<std::string> w;
    size_t i = 0;
    while ( i < s.size () ) {
        while ( i < s.size () && s [i] == ' ' ) ++i;
        size_t j = i;
        while ( j < s.size () && s [j] != ' ' ) ++j;
        if ( j > i ) w.push_back ( s.substr ( i, j - i ) );
        i = j;
    }
    return w;
}

static std::string Join ( const std::vector<std::string> &w, size_t from, size_t to )
{
    std::string out;
    for ( size_t i = from; i < to && i < w.size (); ++i ) { if ( !out.empty () ) out += " "; out += w [i]; }
    return out;
}

static const char *FlowName ( int f )
{
    static const char *names [RI_ECO_FLOW_COUNT] = { "bill", "fee", "spend", "contract", "ransom", "buyback", "other" };
    return f >= 0 && f < RI_ECO_FLOW_COUNT ? names [f] : "?";
}

static int FlowByName ( const std::string &s )
{
    for ( int i = 0; i < RI_ECO_FLOW_COUNT; ++i ) if ( s == FlowName ( i ) ) return i;
    return -1;
}

static const char *StressName ( int s ) { return s == RI_ECO_CRUNCH ? "crunch" : ( s == RI_ECO_TIGHT ? "tight" : "flush" ); }

static std::string Summary ()
{
    RiMarket &m = RiMarketGet ();
    RiWorldEcon &e = RiWorldEconGet ();
    int st [3]; e.StressCounts ( m, st );
    std::string out = F ( "hour=%lld market_hour=%lld seeded=%d companies=%d trading=%d\n", (long long) RiMarketHourNow (), (long long) m.LastHour (), m.IsSeeded () ? 1 : 0, m.NumCompanies (), m.NumTrading () );
    out += F ( "index=%.2f day_change=%+.2f%% mood=%d regime=%d panic=%.2f notoriety=%.1f\n", m.Index (), m.IndexDayChangePct (), m.Mood (), m.Regime (), m.Panic (), m.Notoriety () );
    out += F ( "treasury_total=%.0f flush=%d tight=%d crunch=%d\n", e.TotalCash ( m ), st [0], st [1], st [2] );
    const RiEcoTotals &t = e.Totals ();
    out += F ( "player_out=%lld player_in=%lld refused=%lld\n", (long long) t.PlayerOut (), (long long) t.PlayerIn (), (long long) t.refused );
    for ( int i = 0; i < RI_ECO_FLOW_COUNT; ++i ) out += F ( "flow.%s=%lld\n", FlowName ( i ), (long long) t.flow [i] );
    return out;
}

static std::string CompanyLine ( const RiMktCompany &c )
{
    RiWorldEcon &e = RiWorldEconGet ();
    return F ( "%s|sector=%s|price=%.2f|day=%+.2f%%|life=%s|runway=%.1f|cash=%.0f|budget=%.0f|hiring=%.2f|pay=%.2f|stress=%s|rating=%d|standing=%.0f",
               c.name.c_str (), RiMarket::SectorName ( c.sector ), c.price, c.DayChangePct (), RiMarket::LifestyleName ( c.life ), c.runway,
               e.Cash ( c ), e.ContractBudget ( c.name.c_str () ), e.HiringFactor ( c ), e.PayFactor ( c ), StressName ( e.Stress ( c ) ),
               c.rating, c.standing );
}

static std::string List ( int n )
{
    RiMarket &m = RiMarketGet ();
    std::string out;
    for ( int i = 0; i < m.NumCompanies () && i < n; ++i ) out += CompanyLine ( *m.GetCompany ( i ) ) + "\n";
    return out;
}

static std::string NewsList ( int n )
{
    CompanyUplink *cu = game && game->GetWorld () ? (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" ) : NULL;
    if ( !cu ) return "error: no Uplink company";
    std::string out;
    int total = cu->news.Size (), shown = 0;
    for ( int i = 0; i < total && shown < n; ++i, ++shown ) {                    // CreateNews puts the newest first
        News *ne = cu->news.GetData ( i );
        if ( ne ) out += F ( "%d|%s|%s|type=%d|%s\n", i, ne->date.GetShortString (), ne->headline, ne->NEWSTYPE, ne->data1 );
    }
    return out;
}

static std::string Contracts ( int n )
{
    CompanyUplink *cu = game && game->GetWorld () ? (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" ) : NULL;
    if ( !cu ) return "error: no Uplink company";
    RiMarket &m = RiMarketGet ();
    RiWorldEcon &e = RiWorldEconGet ();
    std::string out;
    int shown = 0;
    for ( int i = 0; i < cu->missions.Size () && shown < n; ++i ) {
        Mission *ms = cu->missions.GetData ( i );
        if ( !ms ) continue;
        const RiMktCompany *c = m.Find ( ms->employer );
        out += F ( "%d|%s|type=%d|pay=%d|budget=%.0f|hiring=%.2f|stress=%s\n", i, ms->employer, ms->TYPE, ms->payment,
                   e.ContractBudget ( ms->employer ), c ? e.HiringFactor ( *c ) : 1.0, c ? StressName ( e.Stress ( *c ) ) : "n/a" );
        ++shown;
    }
    if ( out.empty () ) out = "no contracts on the board\n";
    return out;
}

static std::string Step ( int hours )
{
    if ( hours < 1 || hours > 24 * 60 ) return "error: hours 1..1440";
    World *world = game->GetWorld ();
    // ReImagined: the clock moves only by the steps below. With it running, World::Update advanced it by real time as well, and
    // while the game is paused (a trace scenario or a dialog paused it) Date::Update aborted: "Unrecognised Game Speed"
    world->date.DeActivate ();
    for ( int h = 0; h < hours; ++h ) {
        for ( int k = 0; k < 6; ++k ) {
            world->date.AdvanceMinute ( 10 );
            world->Update ();
            RiRunTicks ();
        }
    }
    world->date.Activate ();
    RiWorldEconTick ();
    return F ( "advanced %d hours; now %s\n", hours, world->date.GetLongString () );
}

static std::string BotEcon ( const std::string &args )
{
    if ( !GameUp () ) return "error: no game running";
    std::vector<std::string> w = Words ( args );
    std::string sub = w.empty () ? "summary" : w [0];
    int num = w.size () > 1 ? atoi ( w [1].c_str () ) : 0;
    RiWorldEconTick ();                                     // reads are always current
    if ( sub == "summary" ) return Summary ();
    if ( sub == "list" )    return List ( num > 0 ? num : 20 );
    if ( sub == "news" )    return NewsList ( num > 0 ? num : 10 );
    if ( sub == "contracts" ) return Contracts ( num > 0 ? num : 20 );
    if ( sub == "step" )    return Step ( num > 0 ? num : 24 );
    if ( sub == "company" ) {
        const RiMktCompany *c = RiMarketGet ().Find ( Join ( w, 1, w.size () ).c_str () );
        return c ? CompanyLine ( *c ) + "\n" : "error: unknown company";
    }
    if ( sub == "events" ) {
        RiMarket &m = RiMarketGet ();
        return F ( "mood=%d regime=%d panic=%.2f index=%.2f\n", m.Mood (), m.Regime (), m.Panic (), m.Index () );
    }
    if ( sub == "pay" && w.size () >= 4 ) {                 // econ pay <company words> <amount> <flow>: a company pays the player
        int flow = FlowByName ( w.back () );
        int amount = atoi ( w [w.size () - 2].c_str () );
        if ( flow < RI_ECO_PAY_CONTRACT || amount <= 0 ) return "error: econ pay <company> <amount> contract|ransom|buyback|other";
        std::string company = Join ( w, 1, w.size () - 2 );
        int got = RiWorldEconAuthorise ( company.c_str (), amount, flow );
        game->GetWorld ()->GetPlayer ()->ChangeBalance ( got, (char *) "Economy test payment" );
        return F ( "asked=%d paid=%d balance=%d\n", amount, got, game->GetWorld ()->GetPlayer ()->GetBalance () );
    }
    if ( sub == "spend" && w.size () >= 3 ) {               // econ spend <amount> bill|fee|spend [company words]
        int amount = atoi ( w [1].c_str () );
        int flow = FlowByName ( w [2] );
        if ( flow < 0 || flow > RI_ECO_SINK_OTHER || amount <= 0 ) return "error: econ spend <amount> bill|fee|spend [company]";
        std::string company = Join ( w, 3, w.size () );
        game->GetWorld ()->GetPlayer ()->ChangeBalance ( -amount, (char *) "Economy test spending" );
        RiWorldEconPlayerSpent ( flow, amount, company.empty () ? NULL : company.c_str () );
        return F ( "spent=%d balance=%d\n", amount, game->GetWorld ()->GetPlayer ()->GetBalance () );
    }
    return "econ summary|list [n]|company <name>|news [n]|contracts [n]|step <hours>|pay <company> <amount> <flow>|spend <amount> <flow> [company]|events";
}

static std::string BotStock ( const std::string &args )
{
    if ( !GameUp () ) return "error: no game running";
    Player *player = game->GetWorld ()->GetPlayer ();
    RiWorldEconTick ();
    std::vector<std::string> w = Words ( args );
    if ( w.empty () ) return "stock quote <company>|buy <company> <qty>|sell <company> <qty>|portfolio|max <company>";
    const std::string &sub = w [0];
    RiMarket &m = RiMarketGet ();
    if ( sub == "portfolio" ) {
        std::string out;
        for ( int i = 0; i < m.NumCompanies (); ++i ) {
            const RiMktCompany *c = m.GetCompany ( i );
            int owned = player->NumSharesOwned ( (char *) c->name.c_str () );
            if ( owned > 0 ) out += F ( "%s|shares=%d|price=%.2f|value=%.0f|paid=%d\n", c->name.c_str (), owned, c->price, owned * c->price, player->SharesPricePaid ( (char *) c->name.c_str () ) );
        }
        return out.empty () ? "no shares\n" : out;
    }
    if ( w.size () < 2 ) return "error: company missing";
    if ( sub == "quote" || sub == "max" ) {
        std::string name = Join ( w, 1, w.size () );
        const RiMktCompany *c = m.Find ( name.c_str () );
        if ( !c ) return "error: unknown company";
        if ( sub == "max" ) return F ( "max_affordable=%d owned=%d\n", RiTradeMaxSharesAffordable ( name.c_str () ), RiTradeSharesOwned ( name.c_str () ) );
        return CompanyLine ( *c ) + F ( "|trading=%d|owned=%d\n", c->IsTrading () ? 1 : 0, RiTradeSharesOwned ( name.c_str () ) );
    }
    if ( ( sub == "buy" || sub == "sell" ) && w.size () >= 3 ) {
        int qty = atoi ( w.back ().c_str () );
        std::string name = Join ( w, 1, w.size () - 1 );
        if ( qty <= 0 || !m.Find ( name.c_str () ) ) return "error: stock buy|sell <company> <qty>";
        int before = player->GetBalance ();
        int r = RiTradeShares ( name.c_str (), sub == "buy" ? qty : -qty );
        return F ( "result=%s balance=%d change=%d owned=%d\n", RiTradeResultText ( r ), player->GetBalance (), player->GetBalance () - before, RiTradeSharesOwned ( name.c_str () ) );
    }
    return "error: unknown stock command";
}

std::string RiWorldEconBot ( const char *command, const std::string &args )
{
    return strcmp ( command, "stock" ) == 0 ? BotStock ( args ) : BotEcon ( args );
}

struct EconBotRegistrar { EconBotRegistrar () { RiBotRegisterCommand ( "econ", BotEcon ); RiBotRegisterCommand ( "stock", BotStock ); } };
static EconBotRegistrar g_econBot;
