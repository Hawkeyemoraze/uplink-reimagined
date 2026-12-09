// ReImagined: random world events, strange encounters and side-mysteries (task B4).
// Design: docs/reimagined/MARKET.md §5. Everything here rides on the living market:
// events move prices, encounters trade in information about them, and the mysteries
// are about people who seem to know what the market will do next.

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
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/recordbank.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/worldgenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/events/worldevents.h"


// === State (save block "B4.events") =========================================

struct Tip
{
    std::string company;
    int         direction;      // +1 up, -1 down
    long long   dueDay;
    bool        truthful;
};

struct EventsState
{
    long long   lastDay;                    // last day the daily roll ran
    long long   firstDay;                   // day the feature first ran in this profile
    std::map<int, long long> lastFired;     // event / encounter id -> day
    std::vector<Tip> tips;
    int         sureTips;                   // tips guaranteed true (reward of the Phantom Trader)

    long long   blackmailDay;               // 0 = none pending

    int         phantomStage;               // 0 dormant, 1 story printed, 2 file planted, 3 solved
    long long   phantomDay;
    int         phantomCollapses;
    std::string phantomIP;

    int         deadStage;                  // 0 dormant, 1 story, 2 letter sent, 3 player bought in, 4 paid off
    long long   deadDay;
    std::string deadCompany;
    std::string deadName;

    int         numbersStage;               // broadcasts sent so far, 100 = signed off
    long long   numbersDay;
    int         numbersSector;
    int         numbersDirection;
    bool        numbersHinted;

    void Reset ()
    {
        lastDay = firstDay = 0;
        lastFired.clear ();
        tips.clear ();
        sureTips = 0;
        blackmailDay = 0;
        phantomStage = 0; phantomDay = 0; phantomCollapses = 0; phantomIP.clear ();
        deadStage = 0; deadDay = 0; deadCompany.clear (); deadName.clear ();
        numbersStage = 0; numbersDay = 0; numbersSector = 0; numbersDirection = 0; numbersHinted = false;
    }
};

static EventsState g_state;

#define PHANTOM_FILE    "phantom-ledger"
#define NUMBERS_TOTAL   8


// === Helpers ================================================================

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL,
                       const char *a4 = NULL, const char *a5 = NULL )
{
    char buffer [1536];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3, a4, a5 );
    return buffer;
}

static std::string Num ( long long value )
{
    char buffer [32];
    snprintf ( buffer, sizeof ( buffer ), "%lld", value );
    return buffer;
}

static int Roll ( int n ) { return NumberGenerator::RandomNumber ( n ); }

static bool PlayerExists ()
{
    return game->GetWorld ()->GetPerson ( "PLAYER" ) != NULL;
}

static Message *NewMail ( const char *from, const std::string &subject, const std::string &body )
{
    Message *msg = new Message ();
    msg->SetTo ( "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    return msg;
}

// The self test runs with the interface in states the game never shows a new
// link in (giving a link redraws the links screen), so it sends mail without them.
static bool g_attachLinks = true;

static void Attach ( Message *msg, const char *ip, const char *code = NULL )
{
    if ( !g_attachLinks || !ip ) return;
    msg->GiveLink ( (char *) ip );
    if ( code ) msg->GiveCode ( (char *) ip, (char *) code );
}

static void Mail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( PlayerExists () ) NewMail ( from, subject, body )->Send ();
}

static void News ( const char *company, const std::string &headline, const std::string &body )
{
    RiMarketPostNews ( RI_NEWS_WORLD_EVENT, company, headline, body );
}

// A trading company that is neither a bank nor part of the story. life < 0 = any.
static const RiMktCompany *RandomCompany ( int life = -1, int sector = -1 )
{
    RiMarket &market = RiMarketGet ();
    std::vector<const RiMktCompany *> pool;
    for ( int i = 0; i < market.NumCompanies (); ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( !c->IsTrading () || c->isProtected || c->isBank ) continue;
        if ( life >= 0 && c->life != life ) continue;
        if ( sector >= 0 && c->sector != sector ) continue;
        pool.push_back ( c );
    }
    return pool.empty () ? NULL : pool [Roll ( (int) pool.size () )];
}

static Computer *ComputerOf ( const char *company, int typeMask )
{
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    Computer *found = NULL;
    for ( int i = 0; i < all->Size () && !found; ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Computer *comp = all->GetData ( i );
        if ( comp && ( comp->TYPE & typeMask ) && strcmp ( comp->companyname, company ) == 0 ) found = comp;
    }
    delete all;
    return found;
}

static bool Cooldown ( int id, long long day, int days )
{
    std::map<int, long long>::iterator it = g_state.lastFired.find ( id );
    if ( it != g_state.lastFired.end () && day - it->second < days && day >= it->second ) return false;
    g_state.lastFired [id] = day;
    return true;
}


// === World events ===========================================================

enum {
    EV_FIRE = 1, EV_STRIKE, EV_RECALL, EV_STATE_CONTRACT, EV_CRACKDOWN, EV_CABLE, EV_WHISTLEBLOWER,
    EV_MERGER_RUMOUR, EV_SOLAR_STORM, EV_PATENT,
    EV_COUNT_PLUS_ONE
};

static bool FireWorldEvent ( int id, long long day )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = RandomCompany ();
    if ( !c ) return false;
    std::string name = c->name;         // ApplyShock may reorder nothing, but keep our own copy
    const char *n = name.c_str ();

    switch ( id ) {

        case EV_FIRE:
            if ( !Cooldown ( id, day, 25 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_BAD_NEWS, 0.7 );
            News ( n, F ( UT ( "events.fire.h", "Fire guts {1} data centre" ), n ),
                   F ( UT ( "events.fire.b", "A fire broke out overnight at a data centre operated by {1}. Nobody was hurt, but the "
                            "company admits that some systems will be running on backups for days.\n\nInvestigators have not ruled "
                            "out an electrical fault. They have not ruled out anything else either." ), n ) );
            return true;

        case EV_STRIKE:
            c = RandomCompany ( -1, Roll ( 2 ) ? RI_SECTOR_INDUSTRIAL : RI_SECTOR_ENERGY );
            if ( !c || !Cooldown ( id, day, 30 ) ) return false;
            name = c->name; n = name.c_str ();
            market.ApplyShock ( n, RI_SHOCK_BAD_NEWS, 0.5 );
            News ( n, F ( UT ( "events.strike.h", "Staff walk out at {1}" ), n ),
                   F ( UT ( "events.strike.b", "Workers at {1} have walked out in a dispute over pay. Production has stopped and "
                            "management is said to be considering its options.\n\nCompetitors are already taking orders from its "
                            "customers." ), n ) );
            return true;

        case EV_RECALL:
            if ( !Cooldown ( id, day, 30 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_BAD_NEWS, 0.9 );
            News ( n, F ( UT ( "events.recall.h", "{1} recalls flagship product" ), n ),
                   F ( UT ( "events.recall.b", "{1} has recalled its best selling product after a serious fault was found. The cost "
                            "of the recall will be heavy.\n\nA former engineer claims the fault was known internally for months. "
                            "The company's own records would settle the matter, if anyone could read them." ), n ) );
            return true;

        case EV_STATE_CONTRACT:
            if ( !Cooldown ( id, day, 20 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_GOOD_NEWS, 0.8 );
            News ( n, F ( UT ( "events.contract.h", "{1} wins major government contract" ), n ),
                   F ( UT ( "events.contract.b", "{1} has been awarded a government contract worth many millions of credits, "
                            "beating several competitors.\n\nThe losing bidders have asked how the winner knew so much about their "
                            "offers." ), n ) );
            return true;

        case EV_CRACKDOWN:
        {
            if ( !Cooldown ( id, day, 35 ) ) return false;
            int sector = Roll ( RI_SECTOR_COUNT );
            market.SectorShock ( sector, -0.7 );
            const char *s = RiMarket::SectorName ( sector );
            News ( NULL, F ( UT ( "events.crackdown.h", "Government announces crackdown on {1} sector" ), s ),
                   F ( UT ( "events.crackdown.b", "Ministers have promised tough new controls on the {1} sector after a series of "
                            "scandals. Shares in the sector fell at once.\n\nCompanies with something to hide have a few weeks "
                            "to tidy their records." ), s ) );
            return true;
        }

        case EV_CABLE:
            if ( !Cooldown ( id, day, 60 ) ) return false;
            market.SectorShock ( RI_SECTOR_TECH, -0.4 );
            market.SectorShock ( RI_SECTOR_MEDIA, -0.5 );
            News ( NULL, UT ( "events.cable.h", "Undersea cable fault disrupts transatlantic links" ),
                   UT ( "events.cable.b", "A fault on a major undersea cable has disrupted data traffic between Europe and "
                        "America. Network operators are re-routing connections through other continents.\n\nEngineers say repairs "
                        "will take days. Telecom and technology shares fell." ) );
            return true;

        case EV_WHISTLEBLOWER:
            if ( !Cooldown ( id, day, 30 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_RECORDS_FORGED, 0.8 );
            News ( n, F ( UT ( "events.whistle.h", "Whistleblower accuses {1} of falsifying records" ), n ),
                   F ( UT ( "events.whistle.b", "A former employee of {1} has gone public with claims that the company falsified "
                            "its records. Regulators say they are taking the claims seriously.\n\nThe company calls the claims "
                            "\"the fantasies of a disgruntled individual\" and is understood to be looking for outside help." ), n ) );
            return true;

        case EV_MERGER_RUMOUR:
            if ( !Cooldown ( id, day, 20 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_GOOD_NEWS, 0.5 );
            News ( n, F ( UT ( "events.rumour.h", "{1} shares jump on merger talk" ), n ),
                   F ( UT ( "events.rumour.b", "Shares in {1} jumped on rumours that it is in talks with a larger company. Neither "
                            "side would comment.\n\nSomebody bought heavily the day before the rumour appeared." ), n ) );
            ++g_state.phantomCollapses;
            return true;

        case EV_SOLAR_STORM:
            if ( !Cooldown ( id, day, 90 ) ) return false;
            market.SectorShock ( RI_SECTOR_ENERGY, -0.3 );
            market.SetPanic ( 0.15 );
            News ( NULL, UT ( "events.solar.h", "Solar storm knocks out satellites" ),
                   UT ( "events.solar.b", "The strongest solar storm in a decade has disabled several communications satellites "
                        "and caused power failures in the north.\n\nOperators warn of unreliable connections for the next day. "
                        "Trace equipment is affected like everything else, an engineer admitted." ) );
            return true;

        case EV_PATENT:
        {
            RiMktCompany *loser = market.Find ( n );
            std::string rival = loser ? loser->rivals [0] : "";
            if ( rival.empty () || !Cooldown ( id, day, 30 ) ) return false;
            market.ApplyShock ( n, RI_SHOCK_BAD_NEWS, 0.6, false, false, rival.c_str () );
            market.ApplyShock ( rival.c_str (), RI_SHOCK_GOOD_NEWS, 0.4 );
            News ( n, F ( UT ( "events.patent.h", "{1} loses patent fight with {2}" ), n, rival.c_str () ),
                   F ( UT ( "events.patent.b", "A court has ruled for {2} in its long patent dispute with {1}.\n\n{1} must pay "
                            "damages and stop selling the product. Its lawyers say crucial evidence went missing from the "
                            "company's own file server shortly before the hearing." ), n, rival.c_str () ) );
            return true;
        }
    }

    return false;
}


// === Encounters =============================================================

enum {
    EN_TIP = 101, EN_MISDIRECTED, EN_HEADHUNTER, EN_INSIDER, EN_BLACKMAIL, EN_FAN
};

static void QueueTip ( long long day )
{
    const RiMktCompany *c = RandomCompany ();
    if ( !c ) return;

    Tip tip;
    tip.company = c->name;
    tip.direction = c->perf >= 0 ? 1 : -1;
    tip.dueDay = c->nextEarningsDay > day ? c->nextEarningsDay : day + 30;
    tip.truthful = g_state.sureTips > 0 || Roll ( 100 ) < RiTradingGet ().tuning.previewAccuracy;
    if ( g_state.sureTips > 0 ) --g_state.sureTips;
    if ( !tip.truthful ) tip.direction = -tip.direction;
    g_state.tips.push_back ( tip );
    RiTradingGet ().AddPreview ( tip.company.c_str (), tip.direction, tip.dueDay, tip.truthful );

    const char *n = c->name.c_str ();
    if ( tip.direction > 0 )
        Mail ( "anon-7731@relay.net", UT ( "events.tip.subject", "A word to the wise" ),
               F ( UT ( "events.tip.up", "You don't know me. I know some of your work.\n\n{1} is about to announce something. "
                        "Something good. If I were you I would own some of it before the end of the week.\n\nI am right more often "
                        "than I am wrong. Draw your own conclusions about the rest." ), n ) );
    else
        Mail ( "anon-7731@relay.net", UT ( "events.tip.subject", "A word to the wise" ),
               F ( UT ( "events.tip.down", "You don't know me. I know some of your work.\n\n{1} is sitting on bad news and it comes "
                        "out this week. If you hold any of it, sell. If you were planning to work for them, get paid first.\n\n"
                        "I am right more often than I am wrong. Draw your own conclusions about the rest." ), n ) );
}

static void ResolveTips ( long long day )
{
    for ( size_t i = 0; i < g_state.tips.size (); ) {
        Tip &tip = g_state.tips [i];
        if ( day < tip.dueDay ) { ++i; continue; }
        // The ordinary earnings calendar, not the tipster, moves the price.
        // Therefore acting on a legal preview never creates player hack taint.
        g_state.tips.erase ( g_state.tips.begin () + i );
    }
}

static bool Misdirected ()
{
    // Not every company has an internal services machine with an admin account.
    const RiMktCompany *c = NULL;
    Computer *comp = NULL;
    char *password = NULL;
    for ( int attempt = 0; attempt < 12 && !password; ++attempt ) {
        c = RandomCompany ();
        comp = c ? ComputerOf ( c->name.c_str (), COMPUTER_TYPE_INTERNALSERVICESMACHINE ) : NULL;
        Record *admin = comp ? comp->recordbank.GetRecordFromName ( (char *) RECORDBANK_ADMIN ) : NULL;
        password = admin ? admin->GetField ( (char *) RECORDBANK_PASSWORD ) : NULL;
    }
    if ( !password ) return false;

    char code [128];
    Computer::GenerateAccessCode ( (char *) RECORDBANK_ADMIN, password, code, sizeof ( code ) );

    Message *msg = NewMail ( F ( "sysadmin@{1}.net", c->name.c_str () ).c_str (),
        UT ( "events.misdirected.subject", "Fwd: new admin login as requested" ),
        F ( UT ( "events.misdirected.body",
                 "Dave,\n\nAs requested, the new admin login for the {1}. Please do NOT write it on the whiteboard this "
                 "time.\n\nAnd check the address before you forward this to anybody. Last month's went to half the "
                 "industry.\n\n(The login is attached to this message.)" ), comp->name ) );
    Attach ( msg, comp->ip, code );
    msg->Send ();
    return true;
}

static bool Headhunter ()
{
    const RiMktCompany *c = RandomCompany ( RI_LIFE_EXPANDING );
    if ( !c ) return false;
    RiMktCompany *m = RiMarketGet ().Find ( c->name.c_str () );
    if ( m ) m->standing = m->standing + 10.0 > 100.0 ? 100.0 : m->standing + 10.0;

    Mail ( F ( "recruitment@{1}.net", c->name.c_str () ).c_str (),
           UT ( "events.headhunter.subject", "We have been following your career" ),
           F ( UT ( "events.headhunter.body",
                    "Agent,\n\n{1} is growing and people with your talents are hard to find. We cannot offer you a desk, "
                    "for obvious reasons, but we want you to know that contracts we post from now on will be worth your "
                    "while.\n\nWe pay better than our competitors. At the moment we can afford to." ), c->name.c_str () ) );
    return true;
}

static bool Insider ()
{
    const RiMktCompany *c = RandomCompany ( RI_LIFE_DISTRESSED );
    if ( !c ) return false;
    Computer *comp = ComputerOf ( c->name.c_str (), COMPUTER_TYPE_INTERNALSERVICESMACHINE );

    Message *msg = NewMail ( "worried.employee@relay.net",
        UT ( "events.insider.subject", "You did not get this from me" ),
        F ( c->runway < 3.0
              ? UT ( "events.insider.bad", "I work at {1}. I can't say where.\n\nIt is worse than the papers say. There is "
                     "money for a few more weeks at most. Management knows and is selling its own shares quietly.\n\nIf they "
                     "offer you work, get paid before you start. If you own their shares, you know what to do." )
              : UT ( "events.insider.ok", "I work at {1}. I can't say where.\n\nEverybody thinks we are finished. We are not. "
                     "There is more cash than the market believes, and the board is prepared to play dirty to survive. "
                     "Expect ugly contracts, and expect them to pay." ),
            c->name.c_str () ) );
    if ( comp ) Attach ( msg, comp->ip );
    msg->Send ();
    return true;
}

static bool Blackmail ( long long day )
{
    if ( RiMarketGet ().Notoriety () < 35.0 || g_state.blackmailDay != 0 ) return false;
    g_state.blackmailDay = day + 3 + Roll ( 3 );
    Mail ( "a.friend@relay.net", UT ( "events.blackmail.subject", "I know what you did" ),
           UT ( "events.blackmail.body",
                "You have been busy. I have connection logs that put your gateway inside systems that later made the "
                "news. A few people would pay for them.\n\nI have not decided what to do with them yet. Keep a low "
                "profile for a few days and perhaps I will lose interest. Make more headlines and I will not." ) );
    return true;
}

static void ResolveBlackmail ( long long day )
{
    if ( g_state.blackmailDay == 0 || day < g_state.blackmailDay ) return;
    g_state.blackmailDay = 0;
    RiMarket &market = RiMarketGet ();

    // The blackmailer keeps their word: staying quiet is what saves you.
    if ( market.Notoriety () < 30.0 ) {
        Mail ( "a.friend@relay.net", UT ( "events.blackmail.off.subject", "Forget it" ),
               UT ( "events.blackmail.off.body", "You kept your head down. Sensible. I have found somebody more interesting "
                    "to sell.\n\nThe logs are deleted. You will have to take my word for that." ) );
        return;
    }

    market.AddNotoriety ( 12.0 );
    std::vector<std::string> grudges;
    market.Grudges ( grudges, 2 );
    for ( size_t i = 0; i < grudges.size (); ++i ) {
        RiMktCompany *c = market.Find ( grudges [i].c_str () );
        if ( c ) { c->heat = c->heat + 25.0 > 100.0 ? 100.0 : c->heat + 25.0; c->standing = c->standing - 20.0 < -100.0 ? -100.0 : c->standing - 20.0; }
    }
    News ( NULL, UT ( "events.blackmail.news.h", "Dossier on \"ghost\" hacker sent to victims" ),
           UT ( "events.blackmail.news.b", "Several companies hit by recent computer break-ins have received an anonymous "
                "dossier of connection logs said to identify the agent responsible.\n\nThe companies will not say what "
                "they intend to do with it. One security chief said only: \"We have a long memory.\"" ) );
    Mail ( "a.friend@relay.net", UT ( "events.blackmail.on.subject", "Too late" ),
           UT ( "events.blackmail.on.body", "I did warn you. The logs went out this morning to the people you upset "
                "most.\n\nNothing personal." ) );
}

static bool Fan ()
{
    if ( RiMarketGet ().Notoriety () < 15.0 ) return false;
    Mail ( "zer0c00l_99@relay.net", UT ( "events.fan.subject", "r u the 1???" ),
           UT ( "events.fan.body", "ok so every1 on the boards is saying the last few big hacks r all the same person & i "
                "think its u\n\nif it is u r a LEGEND. if it isnt sorry 4 wasting ur time\n\nps if it is u, the feds read "
                "the same boards we do. just saying" ) );
    return true;
}

static void RollEncounter ( long long day )
{
    switch ( Roll ( 6 ) ) {
        case 0: if ( Cooldown ( EN_TIP, day, 6 ) )           QueueTip ( day );                                  break;
        case 1: if ( Cooldown ( EN_MISDIRECTED, day, 25 ) )  { if ( !Misdirected () ) g_state.lastFired.erase ( EN_MISDIRECTED ); } break;
        case 2: if ( Cooldown ( EN_HEADHUNTER, day, 20 ) )   { if ( !Headhunter () )  g_state.lastFired.erase ( EN_HEADHUNTER ); }  break;
        case 3: if ( Cooldown ( EN_INSIDER, day, 15 ) )      { if ( !Insider () )     g_state.lastFired.erase ( EN_INSIDER ); }     break;
        case 4: if ( Cooldown ( EN_BLACKMAIL, day, 40 ) )    { if ( !Blackmail ( day ) ) g_state.lastFired.erase ( EN_BLACKMAIL ); } break;
        case 5: if ( Cooldown ( EN_FAN, day, 45 ) )          { if ( !Fan () )         g_state.lastFired.erase ( EN_FAN ); }         break;
    }
}


// === Mystery 1: the Phantom Trader ==========================================
// Somebody profits from every collapse. A story, then a tired compliance
// officer who names a file; bring the file home and the trader is unmasked.

static void PhantomUpdate ( long long day )
{
    switch ( g_state.phantomStage ) {

        case 0:
            if ( g_state.phantomCollapses < 3 ) return;
            g_state.phantomStage = 1;
            g_state.phantomDay = day;
            News ( NULL, UT ( "events.phantom.news1.h", "Who is the Phantom Trader?" ),
                   UT ( "events.phantom.news1.b", "Three times in recent weeks, somebody has traded heavily in a company's shares "
                        "days before news that moved the price. Each time the trades were routed through a different broker. "
                        "Each time the profit was enormous.\n\nDealers have started calling the unknown investor the Phantom "
                        "Trader. The exchange says it is \"aware of the pattern\". It does not say it knows who is behind it." ) );
            return;

        case 1:
        {
            if ( day - g_state.phantomDay < 5 || !PlayerExists () ) return;
            const RiMktCompany *c = RandomCompany ();
            Computer *comp = c ? ComputerOf ( c->name.c_str (), COMPUTER_TYPE_INTERNALSERVICESMACHINE ) : NULL;
            if ( !comp ) return;

            Data *ledger = new Data ();
            ledger->SetTitle ( (char *) PHANTOM_FILE );
            ledger->SetDetails ( DATATYPE_DATA, 3, 4, 0 );
            if ( comp->databank.FindValidPlacement ( ledger ) == -1 )
                comp->databank.SetSize ( comp->databank.GetSize () + ledger->size + 2 );
            comp->databank.InsertData ( ledger );

            g_state.phantomIP = comp->ip;
            g_state.phantomStage = 2;
            g_state.phantomDay = day;

            Message *msg = NewMail ( "compliance.night.desk@relay.net",
                UT ( "events.phantom.mail.subject", "The thing the exchange will not look at" ),
                F ( UT ( "events.phantom.mail.body",
                         "I work in compliance at the exchange. I have spent a month being told to stop asking about the "
                         "Phantom Trader.\n\nEvery one of those trades was settled through a nominee account, and the nominee "
                         "keeps a private ledger. It is not on our systems. It is on the {1}, in a file called {2}. It is "
                         "encrypted, which tells you something by itself.\n\nI cannot go and get it. You can. Copy it to your "
                         "gateway and I will know. I check for these things; it is the only part of my job I still enjoy." ),
                    comp->name, PHANTOM_FILE ) );
            Attach ( msg, comp->ip );
            msg->Send ();
            return;
        }

        case 2:
        {
            if ( !PlayerExists () ) return;
            Player *player = game->GetWorld ()->GetPlayer ();
            if ( !player->gateway.databank.ContainsData ( (char *) PHANTOM_FILE ) ) return;

            g_state.phantomStage = 3;
            g_state.sureTips = 3;
            player->ChangeBalance ( 8000, "Finder's fee" );
            RiTradeGrantBurnerEdit ();
            Mail ( "compliance.night.desk@relay.net", UT ( "events.phantom.done.subject", "You found it" ),
                   UT ( "events.phantom.done.body",
                        "I have the ledger. Thank you.\n\nThere is no Phantom Trader. There are eleven of them: directors, a "
                        "regulator, two journalists, and one man who has been dead for a year according to his own bank. They "
                        "tip each other off and take turns.\n\nI have sent it to people who will have to act. I have also sent "
                        "you 8000 credits, which is most of my savings, and it is still cheap.\n\nOne more thing. The tipster "
                        "who writes to people like you is one of the eleven, and he is now very keen to stay useful. For a "
                        "while, I would believe what he tells you." ) );
            News ( NULL, UT ( "events.phantom.news2.h", "Phantom Trader unmasked: eleven face insider dealing charges" ),
                   UT ( "events.phantom.news2.b", "The so-called Phantom Trader was not one investor but a ring of eleven, "
                        "the exchange admitted today, after a private ledger of their trades reached investigators.\n\nThe "
                        "ledger had been held on a company file server. Nobody will say how it left. The exchange's head of "
                        "compliance has resigned." ) );
            RiMarketGet ().SectorShock ( RI_SECTOR_FINANCE, -0.5 );
            return;
        }
    }
}


// === Mystery 2: Dead Man's Portfolio ========================================
// An account in a dead man's name is still trading. His lawyer wants a
// witness: own some of what he owned and see what he knew.

// ReImagined: the lawyer only writes to someone who already owns shares.
static bool PlayerOwnsShares ()
{
    if ( !PlayerExists () ) return false;
    Player *player = game->GetWorld ()->GetPlayer ();
    RiMarket &market = RiMarketGet ();
    bool any = false;
    for ( int i = 0; i < market.NumCompanies () && !any; ++i ) {
        const RiMktCompany *c = market.GetCompany ( i );
        if ( c && player->NumSharesOwned ( (char *) c->name.c_str () ) > 0 ) any = true;
    }
    return any;
}

static void DeadManUpdate ( long long day )
{
    RiMarket &market = RiMarketGet ();

    switch ( g_state.deadStage ) {

        case 0:
        {
            if ( day - g_state.firstDay < 12 || !PlayerOwnsShares () || Roll ( 6 ) != 0 ) return;
            const RiMktCompany *c = RandomCompany ( RI_LIFE_STABLE );
            Person *person = WorldGenerator::GetRandomPerson ();
            if ( !c || !person ) return;
            g_state.deadCompany = c->name;
            g_state.deadName = person->name;
            g_state.deadStage = 1;
            g_state.deadDay = day;
            News ( c->name.c_str (), UT ( "events.dead.news1.h", "Dead investor's account \"still trading\"" ),
                   F ( UT ( "events.dead.news1.b", "A bank has admitted that a share account belonging to the late {1} has gone "
                            "on buying shares for months after the death was registered.\n\nThe account holds a single "
                            "company: {2}. The bank calls it \"an automated instruction that was never cancelled\". Relatives "
                            "say the deceased never owned a share in life." ),
                       g_state.deadName.c_str (), g_state.deadCompany.c_str () ) );
            return;
        }

        case 1:
            if ( day - g_state.deadDay < 4 ) return;
            g_state.deadStage = 2;
            g_state.deadDay = day;
            Mail ( "h.marlowe@marlowe-and-finch.net", UT ( "events.dead.mail.subject", "The estate of my late client" ),
                   F ( UT ( "events.dead.mail.body",
                            "I act for the family of the late {1}. You will have seen the story.\n\nThe account is real and "
                            "the orders are still arriving. They come from nowhere I can trace, and whoever sends them has "
                            "not been wrong yet. The family is frightened. I am curious.\n\nI am told you understand "
                            "computers and markets. I ask one thing: buy some shares in {2}, as he did, and hold them. If "
                            "nothing happens, you have lost nothing. If something does, you will know what he knew, and I "
                            "would like to hear from someone I can believe." ),
                       g_state.deadName.c_str (), g_state.deadCompany.c_str () ) );
            return;

        case 2:
        {
            const RiMktCompany *c = market.Find ( g_state.deadCompany.c_str () );
            if ( !c || !c->IsTrading () || day - g_state.deadDay > 40 ) {       // the trail went cold
                g_state.deadStage = 4;
                return;
            }
            if ( !PlayerExists () ) return;
            if ( game->GetWorld ()->GetPlayer ()->NumSharesOwned ( (char *) g_state.deadCompany.c_str () ) <= 0 ) return;
            g_state.deadStage = 3;
            g_state.deadDay = day;
            return;
        }

        case 3:
        {
            if ( day - g_state.deadDay < 3 ) return;
            g_state.deadStage = 4;
            const char *n = g_state.deadCompany.c_str ();
            const RiMktCompany *c = market.Find ( n );
            if ( !c || !c->IsTrading () ) return;
            market.ApplyShock ( n, RI_SHOCK_GOOD_NEWS, 1.0 );
            market.ApplyShock ( n, RI_SHOCK_GOOD_NEWS, 1.0 );
            RiTradeGrantHauntedPortfolio ( n );
            News ( n, F ( UT ( "events.dead.news2.h", "{1} soars on secret research breakthrough" ), n ),
                   F ( UT ( "events.dead.news2.b", "{1} stunned the market by revealing a research breakthrough it had kept "
                            "secret for a year. The shares soared.\n\nThe biggest winner outside the company appears to be "
                            "the estate of a dead man." ), n ) );
            Mail ( "h.marlowe@marlowe-and-finch.net", UT ( "events.dead.done.subject", "So now we know" ),
                   F ( UT ( "events.dead.done.body",
                            "You held the shares. So you have seen it for yourself.\n\nMy client spent his last year as a "
                            "night cleaner at {1}. He could not have understood what was on those screens, but somebody he "
                            "talked to did, and that somebody is still sending orders in his name.\n\nThe family will keep "
                            "the money. I have advised them not to ask where it came from. I advise you the same about "
                            "yours." ), n ) );
            return;
        }
    }
}


// === Mystery 3: the Numbers Station =========================================
// Strings of digits arrive by email. The first group is an exchange sector
// code, the last digit says up (odd) or down (even), and the next day the
// sector does exactly that. Nobody explains; a news story drops the hint.

static void NumbersUpdate ( long long day )
{
    RiMarket &market = RiMarketGet ();
    if ( g_state.numbersStage >= 100 ) return;

    // Yesterday's broadcast comes true today.
    if ( g_state.numbersDirection != 0 && day > g_state.numbersDay ) {
        market.SectorShock ( g_state.numbersSector, g_state.numbersDirection * 0.9 );
        g_state.numbersDirection = 0;
    }

    if ( day - g_state.firstDay < 8 || !PlayerExists () ) return;
    if ( g_state.numbersStage > 0 && day - g_state.numbersDay < 5 ) return;
    if ( g_state.numbersStage == 0 && Roll ( 5 ) != 0 ) return;

    if ( g_state.numbersStage >= NUMBERS_TOTAL ) {
        g_state.numbersStage = 100;
        Mail ( "0000@0.0.0.0", "73 73 73", UT ( "events.numbers.end", "73 73 73\n\nEND OF LINE" ) );
        return;
    }

    if ( g_state.numbersStage == 3 && !g_state.numbersHinted ) {
        g_state.numbersHinted = true;
        News ( NULL, UT ( "events.numbers.news.h", "Hobbyists puzzled by \"numbers\" messages" ),
               UT ( "events.numbers.news.b", "Network hobbyists report receiving unsigned messages made up only of groups "
                    "of digits. Nobody admits to sending them.\n\nOne recipient, a retired stockbroker, noticed that the "
                    "first group is always a number between 1 and 8. \"The exchange numbers its sectors one to eight,\" "
                    "he said. \"Technology is one, finance two, and so on down the board. I expect it is a coincidence.\" "
                    "He would not say whether he had checked the last digit of each message against the next day's prices." ) );
    }

    g_state.numbersSector = Roll ( RI_SECTOR_COUNT );
    g_state.numbersDirection = Roll ( 2 ) ? 1 : -1;
    g_state.numbersDay = day;
    ++g_state.numbersStage;

    // "<sector 1..8>  <three noise groups>  <last digit odd = up, even = down>"
    char body [128];
    int last = Roll ( 5 ) * 2 + ( g_state.numbersDirection > 0 ? 1 : 0 );
    snprintf ( body, sizeof ( body ), "%d\n\n%03d %03d %03d\n\n%d%d", g_state.numbersSector + 1,
               Roll ( 1000 ), Roll ( 1000 ), Roll ( 1000 ), Roll ( 10 ), last );
    Mail ( "0000@0.0.0.0", Num ( 1000 + Roll ( 9000 ) ), body );
}


// === Daily roll =============================================================

static void OnMarketEvent ( const RiMarketEvent &e )
{
    // The Phantom Trader story needs a few collapses to have happened.
    if ( e.type == RI_MEV_ADMINISTRATION || e.type == RI_MEV_LIQUIDATED ) ++g_state.phantomCollapses;
    if ( e.type == RI_MEV_HACK_FOLLOWUP && e.value <= -15.0 ) ++g_state.phantomCollapses;
}

void RiWorldEventsDaily ()
{
    if ( !game || !game->GetWorld () ) return;
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;          // the market tick lists the companies first

    static bool subscribed = false;
    if ( !subscribed ) { subscribed = true; RiMarketSubscribe ( OnMarketEvent ); }

    long long day = RiMarketHourNow () / 24;
    if ( g_state.firstDay == 0 ) g_state.firstDay = day;
    if ( day <= g_state.lastDay ) return;
    g_state.lastDay = day;

    ResolveTips ( day );
    ResolveBlackmail ( day );

    PhantomUpdate ( day );
    DeadManUpdate ( day );
    NumbersUpdate ( day );

    // A quiet first few days, then something happens somewhere about twice a week,
    // and somebody writes to the player about once a week.
    if ( day - g_state.firstDay < 3 ) return;
    if ( Roll ( 100 ) < 28 ) FireWorldEvent ( 1 + Roll ( EV_COUNT_PLUS_ONE - 1 ), day );
    if ( PlayerExists () && Roll ( 100 ) < 16 ) RollEncounter ( day );
}

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_B4_DAILYEVENTS, "World events", RiWorldEventsDaily, 24 * 60 );


// === Test hooks =============================================================

bool RiWorldEventsForce ( int id )
{
    long long day = RiMarketHourNow () / 24;
    g_state.lastFired.erase ( id );
    if ( id >= EV_FIRE && id < EV_COUNT_PLUS_ONE ) return FireWorldEvent ( id, day );
    switch ( id ) {
        case EN_TIP:            QueueTip ( day ); return !g_state.tips.empty ();
        case EN_MISDIRECTED:    return Misdirected ();
        case EN_HEADHUNTER:     return Headhunter ();
        case EN_INSIDER:        return Insider ();
        case EN_BLACKMAIL:      return Blackmail ( day );
        case EN_FAN:            return Fan ();
    }
    return false;
}

int RiWorldEventsCount ()           { return EV_COUNT_PLUS_ONE - 1; }
int RiWorldEventsMysteryStage ( int mystery )
{
    return mystery == 0 ? g_state.phantomStage : ( mystery == 1 ? g_state.deadStage : g_state.numbersStage );
}
void RiWorldEventsNoteCollapse ()   { ++g_state.phantomCollapses; }


// === Save block =============================================================

static void WInt ( FILE *f, long long v )       { fwrite ( &v, sizeof ( v ), 1, f ); }
static bool RInt ( FILE *f, long long &v )      { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static void WStr ( FILE *f, const std::string &s )
{
    WInt ( f, (long long) s.size () );
    if ( !s.empty () ) fwrite ( s.data (), 1, s.size (), f );
}
static bool RStr ( FILE *f, std::string &s )
{
    long long n;
    if ( !RInt ( f, n ) || n < 0 || n > 4096 ) return false;
    s.resize ( (size_t) n );
    return n == 0 || fread ( &s [0], 1, (size_t) n, f ) == (size_t) n;
}
static bool RIntAs ( FILE *f, int &v ) { long long t; if ( !RInt ( f, t ) ) return false; v = (int) t; return true; }

static void Events_Save ( FILE *f )
{
    const EventsState &s = g_state;
    WInt ( f, s.lastDay ); WInt ( f, s.firstDay );
    WInt ( f, (long long) s.lastFired.size () );
    for ( std::map<int, long long>::const_iterator it = s.lastFired.begin (); it != s.lastFired.end (); ++it ) {
        WInt ( f, it->first ); WInt ( f, it->second );
    }
    WInt ( f, (long long) s.tips.size () );
    for ( size_t i = 0; i < s.tips.size (); ++i ) {
        WStr ( f, s.tips [i].company ); WInt ( f, s.tips [i].direction ); WInt ( f, s.tips [i].dueDay ); WInt ( f, s.tips [i].truthful ? 1 : 0 );
    }
    WInt ( f, s.sureTips ); WInt ( f, s.blackmailDay );
    WInt ( f, s.phantomStage ); WInt ( f, s.phantomDay ); WInt ( f, s.phantomCollapses ); WStr ( f, s.phantomIP );
    WInt ( f, s.deadStage ); WInt ( f, s.deadDay ); WStr ( f, s.deadCompany ); WStr ( f, s.deadName );
    WInt ( f, s.numbersStage ); WInt ( f, s.numbersDay ); WInt ( f, s.numbersSector ); WInt ( f, s.numbersDirection );
    WInt ( f, s.numbersHinted ? 1 : 0 );
}

static bool Events_Load ( FILE *f, int )
{
    EventsState &s = g_state;
    s.Reset ();
    long long n, a, b;
    if ( !RInt ( f, s.lastDay ) || !RInt ( f, s.firstDay ) ) return false;
    if ( !RInt ( f, n ) || n < 0 || n > 1000 ) return false;
    for ( long long i = 0; i < n; ++i ) {
        if ( !RInt ( f, a ) || !RInt ( f, b ) ) return false;
        s.lastFired [(int) a] = b;
    }
    if ( !RInt ( f, n ) || n < 0 || n > 1000 ) return false;
    for ( long long i = 0; i < n; ++i ) {
        Tip tip;
        if ( !RStr ( f, tip.company ) || !RIntAs ( f, tip.direction ) || !RInt ( f, tip.dueDay ) || !RInt ( f, a ) ) return false;
        tip.truthful = a != 0;
        s.tips.push_back ( tip );
    }
    if ( !RIntAs ( f, s.sureTips ) || !RInt ( f, s.blackmailDay ) ) return false;
    if ( !RIntAs ( f, s.phantomStage ) || !RInt ( f, s.phantomDay ) || !RIntAs ( f, s.phantomCollapses ) || !RStr ( f, s.phantomIP ) ) return false;
    if ( !RIntAs ( f, s.deadStage ) || !RInt ( f, s.deadDay ) || !RStr ( f, s.deadCompany ) || !RStr ( f, s.deadName ) ) return false;
    if ( !RIntAs ( f, s.numbersStage ) || !RInt ( f, s.numbersDay ) || !RIntAs ( f, s.numbersSector ) || !RIntAs ( f, s.numbersDirection ) ) return false;
    if ( !RInt ( f, a ) ) return false;
    s.numbersHinted = a != 0;
    if ( s.numbersSector < 0 || s.numbersSector >= RI_SECTOR_COUNT ) s.numbersSector = 0;
    return true;
}

static void Events_Reset ()
{
    g_state.Reset ();
    RiNotifyRequestEnsure ();
}

RI_REGISTER_SAVE_EXTENSION ( "B4.events", 1, Events_Save, Events_Load, Events_Reset );


// === Self test (features smoke test) ========================================

bool RiWorldEventsSelfTest ( std::string &report )
{
    if ( !PlayerExists () ) { report = "no player"; return false; }
    Player *player = game->GetWorld ()->GetPlayer ();
    RiMarket &market = RiMarketGet ();

    EventsState saved = g_state;
    int mailBefore = player->messages.Size ();
    int balanceBefore = player->GetBalance ();
    bool ok = true;
    char buffer [160];
#define EFAIL(...) do { snprintf ( buffer, sizeof ( buffer ), __VA_ARGS__ ); report = buffer; ok = false; } while (0)

    g_state.Reset ();
    g_attachLinks = false;

    // Every world event runs at least once on a real world (a few need a matching company).
    int fired = 0;
    for ( int id = 1; id <= RiWorldEventsCount (); ++id )
        for ( int attempt = 0; attempt < 4; ++attempt )
            if ( RiWorldEventsForce ( id ) ) { ++fired; break; }
    if ( fired < RiWorldEventsCount () - 2 ) EFAIL ( "only %d of %d world events could fire", fired, RiWorldEventsCount () );

    // Encounters put mail in the inbox.
    market.AddNotoriety ( 50.0 );
    int mails = player->messages.Size ();
    RiWorldEventsForce ( EN_TIP );
    if ( ok && !RiWorldEventsForce ( EN_MISDIRECTED ) ) EFAIL ( "the misdirected login email could not be built" );
    RiWorldEventsForce ( EN_BLACKMAIL );
    RiWorldEventsForce ( EN_FAN );
    if ( ok && player->messages.Size () < mails + 4 ) EFAIL ( "encounters sent %d emails, expected 4", player->messages.Size () - mails );

    // Sixty days of daily rolls: tips resolve, the blackmailer acts, the mysteries move.
    g_state.phantomCollapses = 3;
    for ( int d = 0; ok && d < 60; ++d ) {
        game->GetWorld ()->date.AdvanceDay ( 1 );
        RiMarketTick ();
        RiWorldEventsDaily ();
    }
    if ( ok && !g_state.tips.empty () && g_state.tips [0].dueDay < g_state.lastDay ) EFAIL ( "a tip was never resolved" );
    if ( ok && g_state.blackmailDay != 0 ) EFAIL ( "the blackmail never resolved" );
    if ( ok && g_state.phantomStage != 2 ) EFAIL ( "Phantom Trader is at stage %d after 60 days, expected 2", g_state.phantomStage );
    if ( ok && g_state.numbersStage < 3 ) EFAIL ( "Numbers Station sent %d broadcasts in 60 days", g_state.numbersStage );
    if ( ok && g_state.deadStage != 0 ) EFAIL ( "Dead Man's Portfolio started although the player owns no shares" );
    if ( ok ) {                                         // buy in, and it can start
        const RiMktCompany *any = RandomCompany ( RI_LIFE_STABLE );
        if ( any ) {
            int before = player->GetBalance ();
            player->ChangeBalance ( 1000000, "Self test" );
            player->TradeShares ( (char *) any->name.c_str (), 1 );
            player->ChangeBalance ( before - player->GetBalance (), "Self test" );
        }
        for ( int d = 0; ok && any && d < 120 && g_state.deadStage < 1; ++d ) {
            game->GetWorld ()->date.AdvanceDay ( 1 );
            RiMarketTick ();
            RiWorldEventsDaily ();
        }
        if ( ok && any && g_state.deadStage < 1 ) EFAIL ( "Dead Man's Portfolio never started for a shareholder" );
        if ( any ) player->TradeShares ( (char *) any->name.c_str (), -1 );
    }

    // Bring the ledger home: the mystery is solved and pays.
    if ( ok ) {
        Data *copy = new Data ();
        copy->SetTitle ( (char *) PHANTOM_FILE );
        copy->SetDetails ( DATATYPE_DATA, 1, 0, 0 );
        if ( !player->gateway.databank.PutData ( copy ) ) { delete copy; EFAIL ( "no room in the gateway for the ledger" ); }
    }
    if ( ok ) {
        int before = player->GetBalance ();
        game->GetWorld ()->date.AdvanceDay ( 1 );
        RiWorldEventsDaily ();
        // The same day's roll may also send a tip (uses one sure tip) or an encounter that moves a little money.
        int gained = player->GetBalance () - before;
        if ( g_state.phantomStage != 3 || gained < 4000 || g_state.sureTips < 2 )
            EFAIL ( "bringing the ledger home did not solve the Phantom Trader (stage %d, paid %d, sure tips %d)",
                    g_state.phantomStage, gained, g_state.sureTips );
    }

    // Save block round trip.
    if ( ok ) {
        const char *file = "ri_events_selftest.tmp";
        EventsState before = g_state;
        FILE *f = fopen ( file, "wb" );
        if ( f ) { Events_Save ( f ); fclose ( f ); }
        f = fopen ( file, "rb" );
        bool loaded = f && Events_Load ( f, 1 );
        bool atEnd = f && fgetc ( f ) == EOF;
        if ( f ) fclose ( f );
        remove ( file );
        if ( !loaded || !atEnd ) EFAIL ( "the events save block did not round trip" );
        else if ( g_state.phantomStage != before.phantomStage || g_state.lastFired.size () != before.lastFired.size () ||
                  g_state.numbersStage != before.numbersStage || g_state.deadName != before.deadName || g_state.lastDay != before.lastDay )
            EFAIL ( "the events save block changed on reload" );
    }
#undef EFAIL

    // Put things back.
    for ( int i = 0; i < 64; ++i ) {
        int at = -1;
        for ( int m = 0; m < 64 && at < 0; ++m ) {
            Data *d = player->gateway.databank.GetData ( m );
            if ( d && strcmp ( d->title, PHANTOM_FILE ) == 0 ) at = m;
        }
        if ( at < 0 ) break;
        player->gateway.databank.RemoveData ( at );
    }
    while ( player->messages.Size () > mailBefore ) {
        int last = player->messages.Size () - 1;
        delete player->messages.GetData ( last );
        player->messages.RemoveData ( last );
    }
    int delta = player->GetBalance () - balanceBefore;
    if ( delta != 0 ) player->ChangeBalance ( -delta, "Self test" );
    g_state = saved;
    g_attachLinks = true;

    return ok;
}
