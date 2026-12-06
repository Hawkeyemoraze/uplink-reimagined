// ReImagined: the living market inside the game (tasks B5 + B4). See market_game.h.

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <map>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/company/news.h"
#include "world/computer/computer.h"
#include "world/computer/logbank.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/plotgenerator.h"

#include "reimagined/difficulty/difficulty.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/contracts.h"
#include "reimagined/market/trading_game.h"


#define RI_MARKET_PRICE_SCALE       10          // vanilla share prices are multiplied by this at listing
#define RI_MARKET_SENDER            "International Stock Market"


// === Small helpers ==========================================================

static std::vector<RiMarketListener> &Listeners ()
{
    static std::vector<RiMarketListener> list;
    return list;
}

void RiMarketSubscribe ( RiMarketListener listener )
{
    if ( listener ) Listeners ().push_back ( listener );
}

static bool GameReady ()
{
    return game && game->GetWorld () && game->GetWorld ()->GetCompany ( "Uplink" ) != NULL;
}

static bool PlayerExists ()
{
    return GameReady () && game->GetWorld ()->GetPerson ( "PLAYER" ) != NULL;
}

long long RiMarketHourNow ()
{
    Date &d = game->GetWorld ()->date;
    long long days = ( (long long) d.GetYear () * 12 + ( d.GetMonth () - 1 ) ) * 30 + ( d.GetDay () - 1 );
    return days * 24 + d.GetHour ();
}

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL,
                       const char *a4 = NULL, const char *a5 = NULL, const char *a6 = NULL )
{
    char buffer [1536];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3, a4, a5, a6 );
    return buffer;
}

static std::string Num ( double value )
{
    char buffer [32];
    snprintf ( buffer, sizeof ( buffer ), "%d", (int) floor ( fabs ( value ) + 0.5 ) );
    return buffer;
}

static std::string Signed ( double value )
{
    char buffer [32];
    snprintf ( buffer, sizeof ( buffer ), "%+.1f", value );
    return buffer;
}

static int Pick ( int n )
{
    return NumberGenerator::RandomNumber ( n );
}

void RiMarketPostNews ( int newstype, const char *company, const std::string &headline, const std::string &body )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
    if ( !cu ) return;

    std::string h = headline;
    if ( h.size () >= SIZE_NEWS_HEADLINE ) h.resize ( SIZE_NEWS_HEADLINE - 1 );

    char data1 [SIZE_NEWS_DATA];
    UplinkStrncpy ( data1, company ? company : " ", sizeof ( data1 ) );

    News *news = new News ();
    news->SetHeadline ( (char *) h.c_str () );
    news->SetDetails ( (char *) body.c_str () );
    news->SetData ( newstype, data1 );
    cu->CreateNews ( news );
}

static void SendMail ( const std::string &subject, const std::string &body )
{
    if ( !PlayerExists () ) return;
    Message *msg = new Message ();
    msg->SetTo ( "PLAYER" );
    msg->SetFrom ( RI_MARKET_SENDER );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

static Computer *ComputerAtIP ( const char *text )
{
    if ( !text ) return NULL;
    char ip [SIZE_VLOCATION_IP + 64];
    if ( sscanf ( text, "%63s", ip ) != 1 ) return NULL;
    VLocation *vl = game->GetWorld ()->GetVLocation ( ip );
    return vl ? vl->GetComputer () : NULL;
}

static bool PlayerTouched ( Computer *comp )
{
    // internallogs keeps the original of every log, even ones the intruder edited or deleted.
    for ( int i = 0; i < comp->logbank.internallogs.Size (); ++i ) {
        if ( !comp->logbank.internallogs.ValidIndex ( i ) ) continue;
        AccessLog *al = comp->logbank.internallogs.GetData ( i );
        if ( al && strcmp ( al->fromname, "PLAYER" ) == 0 ) return true;
    }
    return false;
}

static bool IsPlayer ( Person *person )
{
    return person && PlayerExists () && person == (Person *) game->GetWorld ()->GetPlayer ();
}


// === Listing the world's companies ==========================================

static bool Listable ( Company *company )
{
    if ( !company ) return false;
    if ( company->TYPE != COMPANYTYPE_INDUSTRIAL &&
         company->TYPE != COMPANYTYPE_COMMERCIAL &&
         company->TYPE != COMPANYTYPE_FINANCIAL ) return false;
    if ( strcmp ( company->name, "Player" ) == 0 ) return false;
    if ( strcmp ( company->name, "Government" ) == 0 ) return false;
    if ( strcmp ( company->name, "Sample Company" ) == 0 ) return false;
    return true;
}

static bool Protected ( Company *company )
{
    return strcmp ( company->name, "Uplink" ) == 0 || PlotGenerator::IsPlotCompany ( company->name );
}

static void CashOutPlayerShares ()
{
    // Prices are about to be re-denominated. Holdings from before the living
    // market are sold at their current value so nobody gains or loses.
    if ( !PlayerExists () ) return;
    Player *player = game->GetWorld ()->GetPlayer ();

    int total = 0;
    int before = player->GetBalance ();

    DArray <Company *> *all = game->GetWorld ()->companies.ConvertToDArray ();
    for ( int i = 0; i < all->Size (); ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Company *company = all->GetData ( i );
        int owned = player->NumSharesOwned ( company->name );
        // The market is not seeded yet, so this sells at the old (vanilla) price.
        if ( owned > 0 ) player->TradeShares ( company->name, -owned );
    }
    delete all;

    total = player->GetBalance () - before;

    if ( total > 0 ) {

        SendMail ( UT ( "market.mail.redenominated.subject", "Exchange re-denomination" ),
                   F ( UT ( "market.mail.redenominated.body",
                            "The International Stock Market has moved to continuous trading with finer prices.\n\n"
                            "All listed shares have been re-denominated. Your existing holdings were sold at "
                            "their market value and {1} credits have been paid into your account.\n\n"
                            "Prices now move every hour. Watch the news." ),
                       Num ( total ).c_str () ) );
    }
}

static void SyncCompanies ()
{
    RiMarket &market = RiMarketGet ();
    bool first = !market.IsSeeded ();

    if ( first ) {
        unsigned long long seed = 0;
        for ( int i = 0; i < 4; ++i ) seed = ( seed << 16 ) ^ (unsigned long long) NumberGenerator::RandomNumber ( 65536 );
        market.Seed ( seed ^ (unsigned long long) RiMarketHourNow () );
        CashOutPlayerShares ();
    }

    DArray <Company *> *all = game->GetWorld ()->companies.ConvertToDArray ();
    bool added = false;

    for ( int i = 0; i < all->Size (); ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Company *company = all->GetData ( i );
        if ( !Listable ( company ) || market.Find ( company->name ) ) continue;

        int raw = company->RiRawSharePrice ();
        if ( raw < 1 ) raw = company->size > 0 ? company->size : 1;
        company->RiScaleShareHistory ( RI_MARKET_PRICE_SCALE );

        market.AddCompany ( company->name, -1, (double) raw * RI_MARKET_PRICE_SCALE, company->growth, company->size,
                            company->alignment, company->TYPE == COMPANYTYPE_FINANCIAL, Protected ( company ) );
        added = true;
    }
    delete all;

    if ( first )        market.MarkSeeded ( RiMarketHourNow () );
    else if ( added )   market.AssignRivals ();
}


// === Prices for the vanilla code ============================================

bool RiMarketLivePrice ( const char *company, int *price )
{
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    if ( !c ) return false;

    double p = c->price;
    if ( c->life == RI_LIFE_ADMINISTRATION ) p = c->suspendedPrice;
    if ( c->life == RI_LIFE_DEFUNCT ) p = 0;

    int rounded = (int) floor ( p + 0.5 );
    if ( c->IsListed () && rounded < 1 ) rounded = 1;
    if ( price ) *price = rounded;
    return true;
}

bool RiMarketDayChange ( const char *company, int *percent )
{
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    if ( !c ) return false;
    double change = c->IsTrading () ? c->DayChangePct () : 0;
    if ( percent ) *percent = (int) ( change < 0 ? ceil ( change - 0.5 ) : floor ( change + 0.5 ) );
    return true;
}

bool RiMarketCanTrade ( const char *company )
{
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    return !c || c->IsTrading ();
}

const char *RiMarketStatusLabel ( const char *company )
{
    const RiMktCompany *c = RiMarketGet ().Find ( company );
    if ( !c ) return "";
    if ( c->life == RI_LIFE_ADMINISTRATION ) return UT ( "market.status.suspended", "SUSPENDED" );
    if ( c->life == RI_LIFE_DEFUNCT )        return UT ( "market.status.delisted", "DELISTED" );
    return "";
}


// === News ===================================================================

static void ReportHackFollowup ( const RiMarketEvent &e )
{
    if ( e.value > -1.5 ) return;                   // the market shrugged: no story
    const char *n = e.company.c_str ();
    std::string pct = Num ( e.value );
    std::string h, b;

    switch ( e.kind ) {
        case RI_SHOCK_BREACH:
            h = F ( UT ( "market.news.breach.h", "{1} shares slip {2}% after security breach" ), n, pct.c_str () );
            b = F ( UT ( "market.news.breach.b",
                         "Shares in {1} fell {2}% in the hours after the company confirmed that one of its computer "
                         "systems had been broken into.\n\nTraders said the breach raises fresh questions about the "
                         "company's security. A spokesman said outside specialists had been hired to find those responsible." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_DATA_STOLEN:
            h = F ( UT ( "market.news.stolen.h", "{1} down {2}% as stolen files surface" ), n, pct.c_str () );
            b = F ( UT ( "market.news.stolen.b",
                         "Investors marked {1} down {2}% after it emerged that an entire archive of company files "
                         "had been copied by intruders.\n\nAnalysts warned that years of work may now be in the hands "
                         "of competitors, and that rivals stand to gain most from the leak." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_DATA_DELETED:
            h = F ( UT ( "market.news.deleted.h", "{1} loses {2}% after data wipe" ), n, pct.c_str () );
            b = F ( UT ( "market.news.deleted.b",
                         "{1} lost {2}% of its market value today after intruders wiped the contents of one of its "
                         "systems.\n\nThe company would not say how much could be restored from backups. Competitors' "
                         "shares rose on the news." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_SYSTEM_SHUTDOWN:
            h = F ( UT ( "market.news.shutdown.h", "{1} tumbles {2}% as key system goes dark" ), n, pct.c_str () );
            b = F ( UT ( "market.news.shutdown.b",
                         "Shares in {1} tumbled {2}% after a hacker shut down one of the company's main computer "
                         "systems.\n\nThe outage is costing the company money by the hour. Brokers said the size of "
                         "the fall reflects doubts about how quickly normal operations can resume." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_SYSTEM_DESTROYED:
            h = F ( UT ( "market.news.destroyed.h", "{1} in freefall: {2}% wiped out after system destroyed" ), n, pct.c_str () );
            b = F ( UT ( "market.news.destroyed.b",
                         "{1} shares collapsed by {2}% after one of its core systems was destroyed together with "
                         "all the data it held.\n\nAnalysts are now asking openly whether the company has the cash "
                         "to rebuild. Its competitors were the day's biggest winners." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_EXEC_ARRESTED:
            h = F ( UT ( "market.news.arrest.h", "{1} sinks {2}% following executive's arrest" ), n, pct.c_str () );
            b = F ( UT ( "market.news.arrest.b",
                         "The arrest of a senior figure at {1} sent its shares down {2}%.\n\nInvestigators are "
                         "expected to go through the company's records, and investors fear what they may find." ),
                    n, pct.c_str () );
            break;
        case RI_SHOCK_BANK_FRAUD:
            h = F ( UT ( "market.news.fraud.h", "{1} shares hit by fraud report, down {2}%" ), n, pct.c_str () );
            b = F ( UT ( "market.news.fraud.b",
                         "{1} fell {2}% after reports that money was moved out of a customer account without "
                         "authorisation.\n\nThe bank said affected customers would be compensated. Confidence in its "
                         "security has taken a knock." ),
                    n, pct.c_str () );
            break;
        default:
            h = F ( UT ( "market.news.records.h", "{1} drops {2}% amid questions over records" ), n, pct.c_str () );
            b = F ( UT ( "market.news.records.b",
                         "Shares in {1} dropped {2}% as doubts spread about the accuracy of records connected to "
                         "the company." ),
                    n, pct.c_str () );
            break;
    }

    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n, h, b );
}

static const char *SectorLabel ( int sector )
{
    switch ( sector ) {
        case RI_SECTOR_TECH:        return UT ( "market.sector.tech", "Technology" );
        case RI_SECTOR_FINANCE:     return UT ( "market.sector.finance", "Finance" );
        case RI_SECTOR_BIOTECH:     return UT ( "market.sector.biotech", "Biotech" );
        case RI_SECTOR_INDUSTRIAL:  return UT ( "market.sector.industrial", "Industrial" );
        case RI_SECTOR_DEFENCE:     return UT ( "market.sector.defence", "Defence" );
        case RI_SECTOR_MEDIA:       return UT ( "market.sector.media", "Media" );
        case RI_SECTOR_ENERGY:      return UT ( "market.sector.energy", "Energy" );
        case RI_SECTOR_CONSUMER:    return UT ( "market.sector.consumer", "Consumer" );
    }
    return "";
}

static void WithdrawContracts ( const char *company )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
    if ( !cu ) return;
    for ( int i = cu->missions.Size () - 1; i >= 1; --i ) {
        Mission *mission = cu->missions.GetData ( i );
        if ( mission && mission->TYPE != MISSION_SPECIAL && strcmp ( mission->employer, company ) == 0 ) {
            delete mission;
            cu->missions.RemoveData ( i );
        }
    }
}

static void WipeOutShareholders ( const char *company )
{
    if ( !PlayerExists () ) return;
    Player *player = game->GetWorld ()->GetPlayer ();
    int owned = player->NumSharesOwned ( (char *) company );
    // The delisted price is 0, so this cancels the holding without paying anything.
    if ( owned > 0 ) player->TradeShares ( (char *) company, -owned );
    if ( owned > 0 )
        SendMail ( F ( UT ( "market.mail.wipedout.subject", "{1}: shares cancelled" ), company ),
                   F ( UT ( "market.mail.wipedout.body",
                            "{1} has been liquidated and removed from the exchange.\n\n"
                            "Your {2} shares have been cancelled. Creditors are paid before shareholders, "
                            "and nothing is left to distribute.\n\nWe are sorry for your loss." ),
                       company, Num ( owned ).c_str () ) );
}

static void PayDividend ( const RiMarketEvent &e )
{
    if ( !PlayerExists () ) return;
    Player *player = game->GetWorld ()->GetPlayer ();
    int owned = player->NumSharesOwned ( (char *) e.company.c_str () );
    if ( owned <= 0 ) return;
    int amount = (int) floor ( owned * e.value + 0.5 );
    if ( amount < 1 ) return;

    player->ChangeBalance ( amount, RI_MARKET_SENDER );
    SendMail ( F ( UT ( "market.mail.dividend.subject", "Dividend from {1}" ), e.company.c_str () ),
               F ( UT ( "market.mail.dividend.body",
                        "{1} has paid a dividend to its shareholders.\n\n"
                        "You hold {2} shares. {3} credits have been paid into your account." ),
                   e.company.c_str (), Num ( owned ).c_str (), Num ( amount ).c_str () ) );
}

struct DayDigest
{
    std::vector<std::string> ratings;       // rating changes, folded into the daily report
    int stories;                            // optional stories posted since the last close
    std::map<std::string, long long> told;  // company -> day of its last story

    DayDigest () : stories ( 0 ) {}

    // Routine stories are rationed so a world with a hundred companies does not
    // bury the news page, and one company is not reported twice for one move.
    bool Allow ( const RiMarketEvent &e, int budget = 4 )
    {
        long long day = e.hour / 24;
        std::map<std::string, long long>::iterator it = told.find ( e.company );
        if ( it != told.end () && day - it->second <= 2 && day >= it->second ) return false;
        if ( stories >= budget ) return false;
        ++stories;
        told [e.company] = day;
        return true;
    }
    void Note ( const RiMarketEvent &e ) { told [e.company] = e.hour / 24; }
};

// The Script Daemon (C3-AI) remarks on the things a trader would want pointed out.
// RiDaemonSay drops the line when the daemon is not installed or spoke recently.
static void DaemonRemark ( const RiMarketEvent &e )
{
    const char *n = e.company.c_str ();
    Player *player = game->GetWorld ()->GetPlayer ();
    bool holder = player && !e.company.empty () && player->NumSharesOwned ( (char *) n ) > 0;
    std::string pct = Num ( fabs ( e.value ) );

    switch ( e.type ) {
        case RI_MEV_ADMINISTRATION:
            if ( holder ) RiDaemonSay ( "b5.admin", F ( UT ( "market.daemon.admin_held", "{1} just went into administration. you hold shares. they are frozen." ), n ).c_str (), true );
            else          RiDaemonSay ( "b5.admin", F ( UT ( "market.daemon.admin", "{1} just went into administration. trading suspended." ), n ).c_str () );
            break;
        case RI_MEV_LIQUIDATED:
            RiDaemonSay ( "b5.liquidated", F ( UT ( "market.daemon.liquidated", "{1} is being liquidated. nothing left for shareholders." ), n ).c_str (), holder );
            break;
        case RI_MEV_RESCUED:
            RiDaemonSay ( "b5.rescued", F ( UT ( "market.daemon.rescued", "{1} got rescued. it trades again." ), n ).c_str () );
            break;
        case RI_MEV_PANIC:
            RiDaemonSay ( "b5.panic", UT ( "market.daemon.panic", "the whole market is selling. scared companies pay for security work." ) );
            break;
        case RI_MEV_TAKEOVER_APPROACH:
            RiDaemonSay ( "b5.bid", F ( UT ( "market.daemon.bid", "{1} is bidding for {2}. both sides will be hiring." ), e.other.c_str (), n ).c_str () );
            break;
        case RI_MEV_BIG_MOVE:
            if ( holder && e.value <= -8.0 )
                RiDaemonSay ( "b5.held_drop", F ( UT ( "market.daemon.held_drop", "your {1} shares are down {2}% today." ), n, pct.c_str () ).c_str () );
            else if ( holder && e.value >= 8.0 )
                RiDaemonSay ( "b5.held_rise", F ( UT ( "market.daemon.held_rise", "your {1} shares are up {2}% today." ), n, pct.c_str () ).c_str () );
            break;
        case RI_MEV_HACK_FOLLOWUP:
            if ( e.value <= -15.0 )
                RiDaemonSay ( "b5.crash", F ( UT ( "market.daemon.crash", "{1} has lost {2}% since the break-in. somebody did that." ), n, pct.c_str () ).c_str () );
            break;
        default: break;
    }
}

static void ReportEvent ( const RiMarketEvent &e, DayDigest &digest )
{
    DaemonRemark ( e );
    const char *n = e.company.c_str ();
    const char *o = e.other.c_str ();
    std::string pct = Num ( e.value );
    RiMarket &market = RiMarketGet ();

    switch ( e.type ) {

        case RI_MEV_HACK_FOLLOWUP:
            ReportHackFollowup ( e );
            digest.Note ( e );
            break;

        case RI_MEV_BIG_MOVE:
            if ( fabs ( e.value ) < 11.0 || !digest.Allow ( e, 2 ) ) break;
            if ( e.value > 0 )
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.surge.h", "{1} surges {2}% in heavy trading" ), n, pct.c_str () ),
                    F ( UT ( "market.news.surge.b",
                             "{1} was the talk of the exchange today, closing {2}% higher.\n\nDealers could not point "
                             "to a single reason for the rise, but several said buyers seemed very sure of themselves." ),
                        n, pct.c_str () ) );
            else
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.slump.h", "{1} slumps {2}% as sellers pile in" ), n, pct.c_str () ),
                    F ( UT ( "market.news.slump.b",
                             "{1} closed {2}% lower after a day of relentless selling.\n\nThe company made no "
                             "announcement. Rumours on the trading floor ranged from lost contracts to trouble with "
                             "its computer systems." ),
                        n, pct.c_str () ) );
            break;

        case RI_MEV_EARNINGS:
            if ( fabs ( e.value ) >= 8.0 && e.value > 0 && Pick ( 2 ) == 0 ) RiContractsOnRivalSuccess ( n );
            if ( fabs ( e.value ) < 6.0 || !digest.Allow ( e ) ) break;
            if ( e.value > 0 )
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.beat.h", "{1} beats forecasts, shares up {2}%" ), n, pct.c_str () ),
                    F ( UT ( "market.news.beat.b",
                             "{1} reported results well ahead of expectations and its shares rose {2}%.\n\n"
                             "Management spoke of strong demand and said it intends to invest in growth. "
                             "Competitors will be studying how it was done." ),
                        n, pct.c_str () ) );
            else
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.miss.h", "{1} misses forecasts, shares fall {2}%" ), n, pct.c_str () ),
                    F ( UT ( "market.news.miss.b",
                             "{1} disappointed investors with results below expectations. The shares fell {2}%.\n\n"
                             "The board promised a review of costs. Analysts cut their forecasts." ),
                        n, pct.c_str () ) );
            break;

        case RI_MEV_RATING_CHANGE:
        {
            const char *word = e.kind > 0 ? UT ( "market.rating.buy", "Buy" )
                             : ( e.kind < 0 ? UT ( "market.rating.sell", "Sell" ) : UT ( "market.rating.hold", "Hold" ) );
            digest.ratings.push_back ( F ( UT ( "market.news.rating.line", "{1} moved to {2}" ), n, word ) );
            break;
        }

        case RI_MEV_LIFESTYLE_CHANGE:
            if ( e.kind == RI_LIFE_INVESTIGATED && Pick ( 2 ) == 0 ) RiContractsOnScandal ( n );
            if ( e.kind == RI_LIFE_EXPANDING && ( Pick ( 3 ) != 0 || !digest.Allow ( e ) ) ) break;
            if ( e.kind == RI_LIFE_DISTRESSED && !digest.Allow ( e, 6 ) ) break;
            if ( e.kind == RI_LIFE_RUTHLESS && ( Pick ( 2 ) != 0 || !digest.Allow ( e ) ) ) break;
            if ( e.kind == RI_LIFE_EXPANDING )
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.expanding.h", "{1} announces expansion plans" ), n ),
                    F ( UT ( "market.news.expanding.b",
                             "Buoyed by a rising share price, {1} has announced plans to expand.\n\nThe company is "
                             "recruiting, opening new facilities and is said to be paying well for anything that keeps "
                             "it ahead of its competitors." ), n ) );
            else if ( e.kind == RI_LIFE_DISTRESSED )
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.distressed.h", "{1} cuts costs as cash runs short" ), n ),
                    F ( UT ( "market.news.distressed.b",
                             "{1} has frozen spending and begun laying off staff.\n\nPeople close to the company "
                             "describe a board prepared to consider almost anything to survive. Rivals are watching "
                             "closely." ), n ) );
            else if ( e.kind == RI_LIFE_RUTHLESS )
                RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                    F ( UT ( "market.news.ruthless.h", "{1} accused of dirty tactics" ), n ),
                    F ( UT ( "market.news.ruthless.b",
                             "Competitors have accused {1} of going beyond fair competition in its fight for market "
                             "share.\n\nThe company denies any wrongdoing and says it will defend its position "
                             "\"by every available means\"." ), n ) );
            break;

        case RI_MEV_PROFIT_WARNING:
            if ( fabs ( e.value ) < 8.0 || !digest.Allow ( e ) ) break;
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.warning.h", "{1} issues profit warning, shares down {2}%" ), n, pct.c_str () ),
                F ( UT ( "market.news.warning.b",
                         "{1} warned that profits will fall short this quarter. The shares lost {2}%.\n\n"
                         "It is the kind of announcement that makes lenders nervous." ), n, pct.c_str () ) );
            break;

        case RI_MEV_PRODUCT_LAUNCH:
            if ( fabs ( e.value ) < 7.0 || !digest.Allow ( e ) ) break;
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.launch.h", "{1} unveils new product, shares gain {2}%" ), n, pct.c_str () ),
                F ( UT ( "market.news.launch.b",
                         "{1} shares gained {2}% after the company unveiled the result of a long research "
                         "programme.\n\nCompetitors are thought to be some way behind, and keen to catch up." ),
                    n, pct.c_str () ) );
            break;

        case RI_MEV_REGULATOR_PROBE:
            digest.Note ( e );
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.probe.h", "Regulators open inquiry into {1}" ), n ),
                F ( UT ( "market.news.probe.b",
                         "Financial regulators have opened an inquiry into the affairs of {1}. The shares fell {2}%.\n\n"
                         "Investigators will want to see the company's records. The company says it has nothing to hide." ),
                    n, pct.c_str () ) );
            break;

        case RI_MEV_TAKEOVER_APPROACH:
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.bid.h", "{1} makes takeover approach for {2}" ), o, n ),
                F ( UT ( "market.news.bid.b",
                         "{1} has made an approach to buy its struggling competitor {2}, at a premium of {3}% to "
                         "the market price.\n\nThe board of {2} has not yet responded. A takeover battle can turn "
                         "ugly, and both sides have reasons to want the other embarrassed." ),
                    o, n, pct.c_str () ) );
            RiContractsOnTakeoverBattle ( n, o );
            break;

        case RI_MEV_TAKEOVER_COMPLETED:
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.biddone.h", "{1} completes takeover of {2}" ), o, n ),
                F ( UT ( "market.news.biddone.b",
                         "Shareholders in {2} have accepted the offer from {1}.\n\n{2} will keep its name and "
                         "continue to trade, with new money behind it." ), o, n ) );
            break;

        case RI_MEV_TAKEOVER_FAILED:
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, n,
                F ( UT ( "market.news.bidfail.h", "{1} walks away from {2} deal" ), o, n ),
                F ( UT ( "market.news.bidfail.b",
                         "{1} has withdrawn its offer for {2}, whose shares fell sharply.\n\nNo reason was given, "
                         "but the target's recent troubles are understood to have changed the buyer's mind." ), o, n ) );
            break;

        case RI_MEV_ADMINISTRATION:
            digest.Note ( e );
            RiMarketPostNews ( RI_NEWS_MARKET_FAILURE, n,
                F ( UT ( "market.news.admin.h", "{1} collapses into administration, shares suspended" ), n ),
                F ( UT ( "market.news.admin.b",
                         "Trading in {1} was suspended today after the company admitted it can no longer pay its "
                         "debts.\n\nAdministrators have been appointed and have a few days to find a buyer. If they "
                         "fail, the company will be broken up and its shareholders will get nothing.\n\nAll contracts "
                         "offered by the company have been frozen." ), n ) );
            WithdrawContracts ( n );
            break;

        case RI_MEV_RESCUED:
            if ( e.other.empty () )
                RiMarketPostNews ( RI_NEWS_MARKET_FAILURE, n,
                    F ( UT ( "market.news.rescued.h", "{1} saved by emergency funding" ), n ),
                    F ( UT ( "market.news.rescued.b",
                             "{1} has been pulled back from the brink by an emergency funding deal.\n\nThe shares "
                             "return to the exchange at a fraction of their former price. The company that emerges "
                             "is smaller, poorer and short of friends." ), n ) );
            else
                RiMarketPostNews ( RI_NEWS_MARKET_FAILURE, n,
                    F ( UT ( "market.news.rescuedby.h", "{1} rescued by {2}" ), n, o ),
                    F ( UT ( "market.news.rescuedby.b",
                             "{2} has stepped in to rescue {1} from administration.\n\nThe shares return to the "
                             "exchange at a fraction of their former price." ), n, o ) );
            break;

        case RI_MEV_LIQUIDATED:
            RiMarketPostNews ( RI_NEWS_MARKET_FAILURE, n,
                F ( UT ( "market.news.liquidated.h", "{1} to be liquidated: no buyer found" ), n ),
                F ( UT ( "market.news.liquidated.b",
                         "Administrators have failed to find a buyer for {1}. The company will be wound up and "
                         "its name removed from the exchange.\n\nShareholders have lost everything. Staff were told "
                         "this morning. Its systems remain online under the control of the liquidators while the "
                         "assets are sold.\n\nCompetitors' shares rose as they prepared to pick up its customers." ), n ) );
            WithdrawContracts ( n );
            WipeOutShareholders ( n );
            {
                Company *company = game->GetWorld ()->GetCompany ( (char *) n );
                if ( company ) { company->SetGrowth ( 0 ); company->RiSetShareHistory ( game->GetWorld ()->date.GetMonth () - 1, 0 ); }
            }
            break;

        case RI_MEV_DIVIDEND:
            PayDividend ( e );
            break;

        case RI_MEV_SECTOR_NEWS:
        {
            const char *s = SectorLabel ( e.sector );
            static const char *goodKey [4] = { "market.news.sector.good0", "market.news.sector.good1", "market.news.sector.good2", "market.news.sector.good3" };
            static const char *goodTxt [4] = {
                "Regulators have relaxed rules that had held the {1} sector back. Shares across the sector rose.",
                "Demand in the {1} sector is running well ahead of forecasts, industry figures show. Investors piled in.",
                "A technical breakthrough promises to cut costs across the {1} sector. Analysts raised their targets.",
                "Supply problems that dogged the {1} sector have eased. Companies expect a strong quarter." };
            static const char *badKey [4] = { "market.news.sector.bad0", "market.news.sector.bad1", "market.news.sector.bad2", "market.news.sector.bad3" };
            static const char *badTxt [4] = {
                "New regulations will raise costs across the {1} sector. Shares fell on the announcement.",
                "Demand in the {1} sector has weakened sharply, industry figures show. Investors headed for the exit.",
                "A safety scare has cast a shadow over the whole {1} sector. Analysts cut their targets.",
                "Shortages are disrupting production across the {1} sector. Companies warn of a difficult quarter." };
            int k = e.kind & 3;
            if ( e.value > 0 )
                RiMarketPostNews ( RI_NEWS_MARKET, NULL, F ( UT ( "market.news.sector.goodh", "{1} shares rally" ), s ),
                           F ( UT ( goodKey [k], goodTxt [k] ), s ) );
            else
                RiMarketPostNews ( RI_NEWS_MARKET, NULL, F ( UT ( "market.news.sector.badh", "{1} shares under pressure" ), s ),
                           F ( UT ( badKey [k], badTxt [k] ), s ) );
            break;
        }

        case RI_MEV_REGIME_CHANGE:
            if ( e.kind > 0 )
                RiMarketPostNews ( RI_NEWS_MARKET, NULL, UT ( "market.news.bull.h", "Optimism returns to the markets" ),
                           UT ( "market.news.bull.b", "Confidence is back. Brokers report steady buying across the exchange, and companies are "
                                "talking about growth again. Expect them to spend." ) );
            else if ( e.kind < 0 )
                RiMarketPostNews ( RI_NEWS_MARKET, NULL, UT ( "market.news.bear.h", "Markets turn gloomy" ),
                           UT ( "market.news.bear.b", "The mood on the exchange has darkened. Sellers outnumber buyers, weaker companies are "
                                "finding it hard to raise money, and boards are looking for ways to cut costs." ) );
            break;

        case RI_MEV_PANIC:
            RiMarketPostNews ( RI_NEWS_MARKET, NULL, UT ( "market.news.panic.h", "Panic selling grips the exchange" ),
                       UT ( "market.news.panic.b", "Share prices are falling across every sector as reports spread of computer systems failing "
                            "around the world.\n\nNobody seems to know how far the damage goes. Investors are not waiting to find out." ) );
            break;

        case RI_MEV_MARKET_WRAP:
        {
            // A report every third day, or at once after a big day. Rating changes wait for it.
            digest.stories = 0;
            if ( fabs ( e.value ) < 1.5 && ( e.hour / 24 ) % 3 != 0 ) break;

            std::string body = F ( e.value >= 0 ? UT ( "market.news.wrap.up", "The UPLX composite index closed up {1}% at {2}." )
                                                : UT ( "market.news.wrap.down", "The UPLX composite index closed down {1}% at {2}." ),
                                   UtArg ( fabs ( e.value ), 1 ), Num ( e.value2 ).c_str () );

            const RiMktCompany *best = market.Find ( n );
            const RiMktCompany *worst = market.Find ( o );
            // The books are already closed, so the day's change is the last two closes.
            if ( best && best->daily.size () >= 2 && best->daily [best->daily.size () - 2] > 0 ) {
                double chg = ( best->daily.back () / best->daily [best->daily.size () - 2] - 1.0 ) * 100.0;
                body += "\n\n" + F ( UT ( "market.news.wrap.best", "Best performer: {1} ({2}%)." ), n, Signed ( chg ).c_str () );
            }
            if ( worst && worst != best && worst->daily.size () >= 2 && worst->daily [worst->daily.size () - 2] > 0 ) {
                double chg = ( worst->daily.back () / worst->daily [worst->daily.size () - 2] - 1.0 ) * 100.0;
                body += "\n" + F ( UT ( "market.news.wrap.worst", "Worst performer: {1} ({2}%)." ), o, Signed ( chg ).c_str () );
            }
            if ( !digest.ratings.empty () ) {
                body += "\n\n";
                body += UT ( "market.news.wrap.ratings", "Analyst ratings:" );
                size_t from = digest.ratings.size () > 6 ? digest.ratings.size () - 6 : 0;
                for ( size_t i = from; i < digest.ratings.size (); ++i ) body += "\n  " + digest.ratings [i];
            }

            RiMarketPostNews ( RI_NEWS_MARKET, NULL,
                       F ( e.value >= 0 ? UT ( "market.news.wrap.huph", "Market report: UPLX up {1}%" )
                                        : UT ( "market.news.wrap.hdownh", "Market report: UPLX down {1}%" ),
                           UtArg ( fabs ( e.value ), 1 ) ),
                       body );
            digest.ratings.clear ();
            break;
        }

        default:
            break;
    }
}


// === The hourly tick ========================================================

static void FeedPanic ()
{
    DArray <Computer *> *computers = game->GetWorld ()->computers.ConvertToDArray ();
    int infected = 0;
    for ( int i = 0; i < computers->Size (); ++i )
        if ( computers->ValidIndex ( i ) && computers->GetData ( i )->isinfected_revelation > 0 ) ++infected;
    delete computers;
    if ( infected > 0 ) RiMarketGet ().SetPanic ( 0.2 + infected / 20.0 );
}

static void WriteMonthlyHistory ()
{
    RiMarket &market = RiMarketGet ();
    int month = game->GetWorld ()->date.GetMonth () - 1;
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c->IsListed () ) continue;
        Company *company = game->GetWorld ()->GetCompany ( (char *) c->name.c_str () );
        int price;
        if ( company && RiMarketLivePrice ( c->name.c_str (), &price ) ) company->RiSetShareHistory ( month, price );
    }
}

// data/market/*.json: { "lifestyle_min_days": 60 }. Later files (mods) win.
static void TuningFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    if ( !root.IsObject () ) { printf ( "market tuning: %s is not an object, ignored\n", source.c_str () ); return; }
    RiMarketTuning &t = RiMarketGet ().tuning;
    bool ok = true;
    int days = root.GetInt ( "lifestyle_min_days", t.lifestyleMinDays, &ok );
    if ( !ok || days < 1 || days > 720 ) printf ( "market tuning: %s: lifestyle_min_days must be 1 to 720, ignored\n", source.c_str () );
    else t.lifestyleMinDays = days;
}

static void LoadTuningOnce ()
{
    static bool loaded = false;
    if ( loaded ) return;
    loaded = true;
    RiForEachDataFile ( "data/market/", TuningFileFn, NULL );
}

void RiMarketTick ()
{
    if ( !GameReady () ) return;

    LoadTuningOnce ();
    RiMarket &market = RiMarketGet ();
    SyncCompanies ();
    FeedPanic ();
    market.Advance ( RiMarketHourNow () );

    std::vector<RiMarketEvent> events;
    market.PollEvents ( events );

    static DayDigest digest;
    for ( size_t i = 0; i < events.size (); ++i ) {
        ReportEvent ( events [i], digest );
        for ( size_t l = 0; l < Listeners ().size (); ++l ) Listeners () [l] ( events [i] );
    }

    WriteMonthlyHistory ();
    RiTradingTick ();               // player trading: option expiries and the regulator
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_B5_MARKETTICK, "Stock market tick", RiMarketTick, 60 );


// === Hooks from the generators ==============================================

static std::map<std::string, long long> g_recent;       // "company|group" -> hour, not saved

static bool Recently ( const char *company, const char *group, int hours )
{
    std::string key = std::string ( company ) + "|" + group;
    long long now = RiMarketHourNow ();
    std::map<std::string, long long>::iterator it = g_recent.find ( key );
    if ( it != g_recent.end () && now - it->second < hours && now >= it->second ) return true;
    g_recent [key] = now;
    return false;
}

static double Severity ()
{
    double severity = 0.2 + 0.6 * ( NumberGenerator::RandomNumber ( 1000 ) / 1000.0 );
    float scale = RiDiff ( "b5_consequence" );                       // C6: World reaction knob (1.0 on Agent)
    if ( scale != 1.0f ) { severity *= scale; if ( severity > 1.0 ) severity = 1.0; }
    return severity;
}

static bool Ready ()
{
    // Hooks can fire before the first tick has listed the companies.
    if ( !GameReady () ) return false;
    if ( !RiMarketGet ().IsSeeded () ) SyncCompanies ();
    return true;
}

void RiMarketOnComputerHacked ( Computer *comp, AccessLog *al )
{
    if ( !comp || !Ready () ) return;
    bool byPlayer = al && strcmp ( al->fromname, "PLAYER" ) == 0;
    if ( Recently ( comp->companyname, "breach", 6 ) ) return;
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_BREACH, Severity (), byPlayer, false );
}

void RiMarketOnComputerDestroyed ( Computer *comp, bool filesdeleted )
{
    if ( !comp || !Ready () ) return;
    if ( Recently ( comp->companyname, comp->ip, 24 ) ) return;
    RiMarketGet ().ApplyShock ( comp->companyname, filesdeleted ? RI_SHOCK_SYSTEM_DESTROYED : RI_SHOCK_SYSTEM_SHUTDOWN,
                                Severity (), PlayerTouched ( comp ), false );
}

void RiMarketOnAllFilesStolen ( Computer *comp, Mission *mission, Person *thief )
{
    if ( !comp || !Ready () ) return;
    if ( Recently ( comp->companyname, "stolen", 12 ) ) return;
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_DATA_STOLEN, Severity (), IsPlayer ( thief ), false,
                                mission ? mission->employer : NULL );
}

void RiMarketOnAllFilesDeleted ( Computer *comp )
{
    if ( !comp || !Ready () ) return;
    if ( Recently ( comp->companyname, "deleted", 12 ) ) return;
    RiMarketGet ().ApplyShock ( comp->companyname, RI_SHOCK_DATA_DELETED, Severity (), PlayerTouched ( comp ), false );
}

void RiMarketOnArrested ( Person *person )
{
    if ( !person || !Ready () ) return;
    RiMarket &market = RiMarketGet ();
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        Company *company = game->GetWorld ()->GetCompany ( (char *) c->name.c_str () );
        if ( !company ) continue;
        if ( strcmp ( company->boss, person->name ) == 0 || strcmp ( company->administrator, person->name ) == 0 ) {
            std::string name = c->name;
            market.ApplyShock ( name.c_str (), RI_SHOCK_EXEC_ARRESTED, Severity () );
        }
    }
}

void RiMarketOnCaughtHacking ( Person *person, Computer *comp )
{
    if ( !comp || !IsPlayer ( person ) || !Ready () ) return;
    RiMarket &market = RiMarketGet ();
    RiMktCompany *c = market.Find ( comp->companyname );
    if ( c ) {
        c->standing = c->standing - 40.0 < -100.0 ? -100.0 : c->standing - 40.0;
        c->heat = c->heat + 20.0 > 100.0 ? 100.0 : c->heat + 20.0;
    }
    market.AddNotoriety ( 8.0 );
}

void RiMarketOnMissionCompleted ( Mission *mission, Person *person )
{
    if ( !mission || !Ready () ) return;
    RiMarket &market = RiMarketGet ();
    bool byPlayer = IsPlayer ( person );

    market.ContractCompleted ( mission->employer, byPlayer );
    if ( byPlayer ) RiWorldEconContractPaid ( mission->employer, mission->payment );     // ReImagined: living economy

    Computer *target = NULL;

    switch ( mission->TYPE ) {

        case MISSION_STEALFILE:
            // "ALL" is reported separately through RiMarketOnAllFilesStolen.
            if ( strcmp ( mission->completionB, "ALL" ) != 0 )
                market.ApplyShock ( mission->employer, RI_SHOCK_GOOD_NEWS, 0.1 );
            break;

        case MISSION_DESTROYFILE:
            target = ComputerAtIP ( mission->completionA );
            if ( !target ) break;
            if ( strcmp ( mission->completionB, "ALL" ) == 0 ) {
                if ( !Recently ( target->companyname, "deleted", 12 ) )
                    market.ApplyShock ( target->companyname, RI_SHOCK_DATA_DELETED, Severity (), byPlayer, false, mission->employer );
            }
            else
                market.ApplyShock ( target->companyname, RI_SHOCK_BAD_NEWS, 0.1, false, false, mission->employer );
            break;

        case MISSION_CHANGEACCOUNT:
            target = ComputerAtIP ( mission->completionA );
            if ( target && !Recently ( target->companyname, "fraud", 12 ) )
                market.ApplyShock ( target->companyname, RI_SHOCK_BANK_FRAUD, Severity (), byPlayer, false, NULL );
            break;

        case MISSION_REMOVECOMPUTER:
            target = ComputerAtIP ( mission->completionA );
            if ( target && !Recently ( target->companyname, target->ip, 24 ) )
                market.ApplyShock ( target->companyname, RI_SHOCK_SYSTEM_DESTROYED, Severity (), byPlayer, false, mission->employer );
            break;

        default:
            break;
    }
}


// === Save block =============================================================

static void Market_Save ( FILE *file )
{
    RiMarketGet ().Save ( file );
}

static bool Market_Load ( FILE *file, int version )
{
    return RiMarketGet ().Load ( file, version );
}

static void Market_Reset ()
{
    RiMarketGet ().Reset ();
    g_recent.clear ();
    RiNotifyRequestEnsure ();
}

RI_REGISTER_SAVE_EXTENSION ( "B5.market", 1, Market_Save, Market_Load, Market_Reset );
