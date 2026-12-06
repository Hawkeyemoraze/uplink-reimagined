// ReImagined (balance playtest): smoke mode "playtest" (tools/ci/smoke-linux.sh ... playtest).
//
// The pacing smoke ticks the market and the economy on their own in a world with no player. This
// mode runs the whole game instead: a real new agent, the real world update (scheduler, every
// recurring feature notification, NPC agents, story, rivals, C1 threats, C7 gangs, the economy, the
// digest), in 10-minute steps for several game months, with a scripted player who takes and
// finishes contracts, trades, hacks and answers threats at the rate of a chosen profile:
//
//   RI_PLAYTEST_PROFILE   quiet | normal | aggressive   (default normal)
//   RI_PLAYTEST_MONTHS    1 .. 12                       (default 2; 30-day months)
//
// The report (<out>/playtest.log, also in debug.log) gives per month: money in and out, rating,
// heat, threats, regulator findings and every mail the player received, by sender. It is the
// stand-in for a long manual playtest; see docs/reimagined/BALANCE.md for the tuned numbers.
// It fails only on a broken run (the agent died, nothing happened, money went negative for good),
// on mail flooding (more than RI_PLAYTEST_MAX_MAILS a game day on average, default 6), or when the
// real save / log out / load round trip afterwards loses state.

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/game.h"
#include "game/gameobituary.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/newsgenerator.h"

#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8rules.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/hooks.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/threats.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/heat/heat_game.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/worldecon/worldecon.h"

#include "mmgr.h"



struct PtProfile
{
    const char *name;
    int contractsPerWeek;       // finished contracts (own list first, then the BBS)
    int noticedPct;             // share of contracts whose break-in the target notices
    int tracedPerMonth;         // times the player is traced (corp and fed heat, the victim knows)
    int destroysPerMonth;       // systems the player destroys outright
    int sharesPerMonth;         // share round trips (buy, sell two weeks later)
    int insiderPerMonth;        // puts bought before one of the player's own destroys
    int plan, uplinks;          // line plan from the second week
    bool defends;               // disconnects intruders and repairs damage
    bool takesFixer;            // accepts the fixer's offers
    int tumbler;                // Crypto_Tumbler version the player buys once dirty money arrives (0 = never launders)
};

static const PtProfile kProfiles [] = {
    //  name          c/w  ntc trc dst shr ins plan up defends fixer
    //  name          c/w  ntc trc dst shr ins plan up defends fixer tumbler
    { "quiet",         2,  10,  0,  0,  1,  0,  0,  0, true,  false, 1 },
    { "normal",        5,  25,  1,  1,  3,  0,  1,  0, true,  true,  2 },
    { "aggressive",    9,  50,  3,  4,  4,  3,  2,  1, true,  true,  3 },
};

struct PtMonth
{
    int laundered, launderFees, finesPaid, dirtyEnd;
    int contracts, contractPay, tradePnl, fines, billsPaid;
    int balanceEnd, rating, feds, notoriety, threats, strikes, damage;
    int mails;
    std::map<std::string, int> bySender;
    PtMonth () : laundered ( 0 ), launderFees ( 0 ), finesPaid ( 0 ), dirtyEnd ( 0 ), contracts ( 0 ), contractPay ( 0 ), tradePnl ( 0 ), fines ( 0 ), billsPaid ( 0 ), balanceEnd ( 0 ), rating ( 0 ),
                 feds ( 0 ), notoriety ( 0 ), threats ( 0 ), strikes ( 0 ), damage ( 0 ), mails ( 0 ) {}
};

struct PtShareLot { std::string company; int qty; int cost; int sellDay; };

static const PtProfile *g_prof = NULL;
static int g_months = 2, g_day = 0;
static unsigned int g_rng = 2026;
static std::vector<PtMonth> g_report;
static std::vector<PtShareLot> g_lots;
static std::set<Message *> g_seen;
static std::vector<std::string> g_lines;
static int g_finesBefore = 0, g_paidBefore = 0, g_threatsBefore = 0;
static bool g_wasUnderAttack = false;
static int g_tumbler = 0;           // version the player owns
static bool g_noLaunder = false;    // RI_PLAYTEST_NOLAUNDER=1: the player ignores dirty money
static int g_gameOverDay = -1;

static Player *P () { return game->GetWorld ()->GetPlayer (); }
static int Rand ( int n ) { g_rng = g_rng * 1103515245u + 12345u; return n > 0 ? (int) ( ( g_rng >> 8 ) % (unsigned) n ) : 0; }
static int DueToday ( int perMonth, int day ) { return ( perMonth * ( day % 30 + 1 ) ) / 30 - ( perMonth * ( day % 30 ) ) / 30; }

static void Line ( const char *fmt, ... )
{
    char b [700];
    va_list a;
    va_start ( a, fmt );
    vsnprintf ( b, sizeof ( b ), fmt, a );
    va_end ( a );
    g_lines.push_back ( b );
}

static PtMonth &Month () { return g_report [g_day / 30 < (int) g_report.size () ? g_day / 30 : g_report.size () - 1]; }

static void NoteMails ()
{
    LList <Message *> &l = P ()->messages;
    for ( int i = 0; i < l.Size (); ++i ) {
        Message *m = l.GetData ( i );
        if ( !m || g_seen.count ( m ) ) continue;
        g_seen.insert ( m );
        ++Month ().mails;
        ++Month ().bySender [m->from];
        if ( getenv ( "RI_PLAYTEST_DUMP" ) ) {
            std::string body = m->GetBody () ? m->GetBody () : "";
            for ( size_t k = 0; k < body.size (); ++k ) if ( body [k] == '\n' ) body [k] = '|';
            RiSmokeLog ( "mail day %d (%s) from %s: %s :: %.300s", g_day, m->date.GetShortString (), m->from, m->GetSubject (), body.c_str () );
        }
    }
}

// A computer of a company that trades, for the player's hacks.
static Computer *PickTarget ()
{
    RiMarket &market = RiMarketGet ();
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    std::vector<Computer *> ok;
    for ( int i = 0; i < all->Size (); ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Computer *c = all->GetData ( i );
        const RiMktCompany *mc = c ? market.Find ( c->companyname ) : NULL;
        if ( mc && mc->IsTrading () && !mc->isProtected && !mc->isBank ) ok.push_back ( c );
    }
    delete all;
    return ok.empty () ? NULL : ok [Rand ( (int) ok.size () )];
}

static void LeavePlayerLog ( Computer *comp, int suspicious )
{
    AccessLog *al = new AccessLog ();
    al->SetProperties ( &game->GetWorld ()->date, (char *) "1.2.3.4", (char *) "PLAYER", suspicious );
    al->SetData1 ( (char *) "Connection from playtest" );
    comp->logbank.AddLog ( al );
}

static void Noticed ( Computer *comp )
{
    LeavePlayerLog ( comp, LOG_SUSPICIOUS );
    AccessLog al;
    al.SetProperties ( &game->GetWorld ()->date, (char *) "1.2.3.4", (char *) "PLAYER", LOG_SUSPICIOUS );
    NewsGenerator::ComputerHacked ( comp, &al );
    RiMarketOnComputerHacked ( comp, &al );
    RiHeatOnComputerHacked ( comp, &al );
}

static void Destroy ( Computer *comp, bool insider )
{
    if ( insider ) {
        int cost = 0;
        if ( RiTradeBuyOption ( comp->companyname, RI_TRADE_PUT, 2, 0, RiTradeOptionRoom ( comp->companyname ), &cost ) == RI_TRADE_OK )
            Month ().tradePnl -= cost;
    }
    LeavePlayerLog ( comp, LOG_SUSPICIOUS );
    NewsGenerator::ComputerDestroyed ( comp, true );
}

static void CompleteMission ( Mission *m )
{
    int before = P ()->GetBalance ();
    Message done;
    done.SetTo ( m->contact );
    done.SetFrom ( (char *) "PLAYER" );
    done.SetSubject ( (char *) "done" );
    done.SetBody ( m->description );
    VLocation *vl = m->completionA ? game->GetWorld ()->GetVLocation ( m->completionA ) : NULL;
    Computer *target = vl ? vl->GetComputer () : NULL;
    MissionGenerator::MissionCompleted ( m, P (), &done );
    LList <Mission *> &l = P ()->missions;
    for ( int i = 0; i < l.Size (); ++i ) if ( l.GetData ( i ) == m ) { l.RemoveData ( i ); break; }
    delete m;
    ++Month ().contracts;
    Month ().contractPay += P ()->GetBalance () - before;
    if ( target && Rand ( 100 ) < g_prof->noticedPct ) Noticed ( target );
}

static bool Completable ( Mission *m )
{
    if ( !m || m->TYPE == MISSION_PAYFINE || m->TYPE == MISSION_SPECIAL ) return false;
    if ( m->TYPE == MISSION_TRACEUSER && m->completionA && strcmp ( m->completionA, "PLAYER" ) == 0 ) return false;
    return m->contact && m->contact [0];
}

static void DoContract ()
{
    // The player's own list first (fixer jobs, chain stages, story hand-overs), oldest first.
    LList <Mission *> &own = P ()->missions;
    for ( int i = 0; i < own.Size (); ++i )
        if ( Completable ( own.GetData ( i ) ) ) { CompleteMission ( own.GetData ( i ) ); return; }

    // Else the best-paid BBS contract the rating allows.
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    int rating = P ()->rating.uplinkrating, best = -1, pay = -1;
    for ( int i = 0; i < cu->missions.Size (); ++i ) {
        Mission *m = cu->missions.GetData ( i );
        if ( !Completable ( m ) || m->acceptrating < 0 || m->acceptrating > rating ) continue;
        if ( m->payment > pay ) { pay = m->payment; best = i; }
    }
    if ( best < 0 ) return;
    Mission *m = cu->missions.GetData ( best );
    cu->missions.RemoveData ( best );
    P ()->GiveMission ( m );
    CompleteMission ( m );
}

static void DoShares ()
{
    Computer *c = PickTarget ();
    if ( !c ) return;
    const RiMktCompany *mc = RiMarketGet ().Find ( c->companyname );
    int qty = mc && mc->price > 0 ? (int) ( P ()->GetBalance () * 0.1 / mc->price ) : 0;
    if ( qty <= 0 ) return;
    int before = P ()->GetBalance ();
    if ( RiTradeShares ( c->companyname, qty ) != RI_TRADE_OK ) return;
    PtShareLot lot = { c->companyname, qty, before - P ()->GetBalance (), g_day + 14 };
    g_lots.push_back ( lot );
}

static void SellLots ()
{
    for ( int i = (int) g_lots.size () - 1; i >= 0; --i ) {
        if ( g_lots [i].sellDay > g_day ) continue;
        int before = P ()->GetBalance ();
        int qty = RiTradeSharesOwned ( g_lots [i].company.c_str () );
        if ( qty > 0 && RiTradeShares ( g_lots [i].company.c_str (), -qty ) == RI_TRADE_OK )
            Month ().tradePnl += P ()->GetBalance () - before - g_lots [i].cost;
        else if ( qty <= 0 )
            Month ().tradePnl -= g_lots [i].cost;          // the company went under
        g_lots.erase ( g_lots.begin () + i );
    }
}

static void CloseOptions ()
{
    RiTrading &t = RiTradingGet ();
    for ( int k = t.NumOptions () - 1; k >= 0; --k ) {
        int payout = 0;
        if ( RiTradeCloseOption ( t.GetOption ( k )->id, &payout ) == RI_TRADE_OK ) Month ().tradePnl += payout;
    }
}

static void Defend ()
{
    if ( !g_prof->defends ) return;
    if ( RiDefenseUnderAttack () ) RiDefenseDisconnectIntruder ();
    RiDefState &st = RiDefStateGet ();
    for ( int i = 0; i < (int) st.damage.size (); ++i ) {
        int cost = RiDefenseRepairCost ( i );
        if ( st.damage [i].repairDoneAt < 0 && cost >= 0 && cost < P ()->GetBalance () / 4 ) RiDefenseRepair ( i );
    }
}

// Buys the profile's tumbler when dirty money shows up and launders what the daily cap allows,
// like pressing Launder on the real Crypto_Tumbler every morning.
static void Launder ()
{
    if ( g_noLaunder || g_prof->tumbler <= 0 ) return;
    RiDirtyLedger &l = RiDirtyGetLedger ();
    if ( l.dirty <= 0 ) return;
    static const int kCost [4] = { 0, 3000, 10000, 24000 };
    while ( g_tumbler < g_prof->tumbler && P ()->GetBalance () > kCost [g_tumbler + 1] * 3 ) {
        ++g_tumbler;
        P ()->ChangeBalance ( -kCost [g_tumbler], (char *) "Crypto_Tumbler" );
        Month ().launderFees += kCost [g_tumbler];
        // Into memory like a bought program, so V2 and V3 can launder incoming pay automatically.
        Data *d = new Data ();
        d->SetTitle ( (char *) "Crypto_Tumbler" );
        d->SetDetails ( DATATYPE_PROGRAM, 1, 0, 0, (float) g_tumbler );
        if ( !P ()->gateway.databank.PutData ( d ) ) delete d;
        if ( g_tumbler >= 2 ) l.autoTumble = true;
    }
    if ( g_tumbler <= 0 ) return;
    const RiC8Tuning &t = RiC8GetTuning ();
    RiDirtyClampToBalance ( l, P ()->GetBalance () );
    long long today = RiC8DayNow ();
    long long amount = RiTumblerAllowance ( t, l, g_tumbler, l.dirty, today );
    if ( amount <= 0 ) return;
    long long fee = RiTumblerFee ( t, g_tumbler, amount );
    if ( fee > P ()->GetBalance () ) return;
    RiTumblerLaunder ( t, l, g_tumbler, amount, RiC8HourNow (), today );
    P ()->ChangeBalance ( (int) -fee, (char *) "Crypto tumbler fee" );
    RiDirtyClampToBalance ( l, P ()->GetBalance () );
    Month ().laundered += (int) amount;
    Month ().launderFees += (int) fee;
}

// Pays every fine in the list (the bank transfer the fine asks for).
static void PayFines ()
{
    LList <Mission *> &l = P ()->missions;
    for ( int i = l.Size () - 1; i >= 0; --i ) {
        Mission *m = l.GetData ( i );
        if ( !m || m->TYPE != MISSION_PAYFINE ) continue;
        int amount = atoi ( m->completionC );
        if ( amount > P ()->GetBalance () ) continue;
        P ()->ChangeBalance ( -amount, (char *) "fine" );
        Month ().finesPaid += amount;
        l.RemoveData ( i );
        delete m;
    }
}

// One game day in 10-minute steps of the real world.
static bool RunDay ()
{
    World *world = game->GetWorld ();
    const PtProfile &p = *g_prof;
    int dow = g_day % 7;

    if ( g_day == 7 && ( p.plan || p.uplinks ) ) RiEconSetService ( p.plan, p.uplinks, NULL );

    int contracts = ( p.contractsPerWeek * ( dow + 1 ) ) / 7 - ( p.contractsPerWeek * dow ) / 7;
    for ( int k = 0; k < contracts; ++k ) DoContract ();
    for ( int k = DueToday ( p.sharesPerMonth, g_day ); k > 0; --k ) DoShares ();
    for ( int k = DueToday ( p.tracedPerMonth, g_day ); k > 0; --k ) {
        Computer *c = PickTarget ();
        if ( c ) { RiMarketOnCaughtHacking ( P (), c ); RiHeatOnCaughtHacking ( P (), c ); }
    }
    int destroys = DueToday ( p.destroysPerMonth, g_day ), insider = DueToday ( p.insiderPerMonth, g_day );
    for ( int k = 0; k < destroys; ++k ) {
        Computer *c = PickTarget ();
        if ( c ) Destroy ( c, k < insider );
    }
    PayFines ();
    Launder ();
    if ( p.takesFixer && RiFixer ().HasOffer () && !RiFixer ().HasJob () ) {
        std::string why;
        if ( !RiFixerAccept ( &why ) ) RiFixerDecline ();
    }

    for ( int step = 0; step < 144; ++step ) {
        world->date.AdvanceMinute ( 10 );
        world->Update ();
        RiRunTicks ();
        if ( !game->IsRunning () || game->GameSpeed () == GAMESPEED_GAMEOVER ) {
            const char *why = game->GetObituary ()->GameOverReason ();
            Line ( "game over on day %d: %s", g_day, why ? why : "(no reason)" );
            return false;
        }
        bool attacked = RiDefenseUnderAttack ();
        if ( attacked && !g_wasUnderAttack ) ++Month ().strikes;
        g_wasUnderAttack = attacked;
        Defend ();
        if ( step == 102 ) { SellLots (); CloseOptions (); }       // 17:00
    }
    NoteMails ();
    return true;
}

static void EndMonth ()
{
    PtMonth &m = Month ();
    RiTrading &t = RiTradingGet ();
    m.balanceEnd = P ()->GetBalance ();
    m.rating = P ()->rating.uplinkrating;
    m.feds = RiHeatGet ( "feds" );
    m.notoriety = RiHeatNotoriety ();
    m.fines = (int) t.FinesPaid () - g_finesBefore;           g_finesBefore = (int) t.FinesPaid ();
    m.billsPaid = (int) RiEconBills ().paidTotal - g_paidBefore; g_paidBefore = (int) RiEconBills ().paidTotal;
    m.threats = RiDefStateGet ().threatsSeen - g_threatsBefore; g_threatsBefore = RiDefStateGet ().threatsSeen;
    m.damage = (int) RiDefStateGet ().damage.size ();
    m.dirtyEnd = RiDirtyBalance ();
}

static void Report ()
{
    Line ( "playtest: profile %s%s, %d month(s)%s", g_prof->name, g_noLaunder ? " (never launders)" : "", g_months, g_gameOverDay >= 0 ? " (GAME OVER)" : "" );
    std::map<std::string, int> total;
    int mails = 0;
    for ( size_t i = 0; i < g_report.size (); ++i ) {
        const PtMonth &m = g_report [i];
        Line ( "month %d: contracts %d paying %d, trades %+d, fines %d, line bills %d; balance %d, rating %d, feds %d, notoriety %d",
               (int) i + 1, m.contracts, m.contractPay, m.tradePnl, m.fines, m.billsPaid, m.balanceEnd, m.rating, m.feds, m.notoriety );
        Line ( "  threats %d, strikes %d, open damage %d; fines paid %d; laundered %d (tumbler and fees %d), dirty left %d; mails %d (%.1f a day)",
               m.threats, m.strikes, m.damage, m.finesPaid, m.laundered, m.launderFees, m.dirtyEnd, m.mails, m.mails / 30.0 );
        std::string s = "  mail by sender:";
        for ( std::map<std::string, int>::const_iterator it = m.bySender.begin (); it != m.bySender.end (); ++it ) {
            char b [160];
            snprintf ( b, sizeof ( b ), " %s %d;", it->first.c_str (), it->second );
            s += b;
            total [it->first] += it->second;
        }
        Line ( "%s", s.c_str () );
        mails += m.mails;
    }
    {   // ReImagined: living economy (docs/reimagined/WORLDECON.md)
        RiMarket &mk = RiMarketGet ();
        const RiWorldEcon &eco = RiWorldEconGet ();
        int st [3]; eco.StressCounts ( mk, st );
        Line ( "economy: treasury %.0f; player out %lld (bills %lld, fees %lld), in %lld (contracts %lld, ransoms %lld, buy-back %lld), refused %lld; companies flush %d, tight %d, crunch %d",
               eco.TotalCash ( mk ), (long long) eco.Totals ().PlayerOut (), (long long) eco.Totals ().flow [RI_ECO_SINK_BILL], (long long) eco.Totals ().flow [RI_ECO_SINK_TRADE_FEE],
               (long long) eco.Totals ().PlayerIn (), (long long) eco.Totals ().flow [RI_ECO_PAY_CONTRACT], (long long) eco.Totals ().flow [RI_ECO_PAY_RANSOM],
               (long long) eco.Totals ().flow [RI_ECO_PAY_BUYBACK], (long long) eco.Totals ().refused, st [0], st [1], st [2] );
    }
    std::vector<std::pair<int, std::string> > top;
    for ( std::map<std::string, int>::const_iterator it = total.begin (); it != total.end (); ++it ) top.push_back ( std::make_pair ( -it->second, it->first ) );
    std::sort ( top.begin (), top.end () );
    std::string s = "total mail by sender:";
    for ( size_t i = 0; i < top.size (); ++i ) {
        char b [160];
        snprintf ( b, sizeof ( b ), " %s %d (%.1f/mo);", top [i].second.c_str (), -top [i].first, -top [i].first / (double) g_report.size () );
        s += b;
    }
    Line ( "%s", s.c_str () );
    Line ( "total: %d mails in %d days (%.2f a day)", mails, (int) g_report.size () * 30, mails / ( g_report.size () * 30.0 ) );

    char path [600];
    snprintf ( path, sizeof ( path ), "%s/playtest.log", RiSmokeOutDir () );
    FILE *f = fopen ( path, "wt" );
    for ( size_t i = 0; i < g_lines.size (); ++i ) {
        RiSmokeLog ( "%s", g_lines [i].c_str () );
        if ( f ) fprintf ( f, "%s\n", g_lines [i].c_str () );
    }
    if ( f ) fclose ( f );
}

static int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) {
        const char *want = getenv ( "RI_PLAYTEST_PROFILE" );
        g_prof = &kProfiles [1];
        for ( size_t i = 0; i < sizeof ( kProfiles ) / sizeof ( kProfiles [0] ); ++i )
            if ( want && strcmp ( want, kProfiles [i].name ) == 0 ) g_prof = &kProfiles [i];
        const char *mo = getenv ( "RI_PLAYTEST_MONTHS" );
        g_months = mo && *mo ? atoi ( mo ) : 2;
        if ( g_months < 1 ) g_months = 1;
        if ( g_months > 12 ) g_months = 12;
        g_report.assign ( g_months, PtMonth () );
        g_day = 0;
        g_seen.clear ();
        g_lines.clear ();
        g_lots.clear ();
        g_tumbler = 0;
        const char *nl = getenv ( "RI_PLAYTEST_NOLAUNDER" );
        g_noLaunder = nl && atoi ( nl ) != 0;
        NoteMails ();
        Month () = PtMonth ();          // the registration mails are not part of the run
        g_finesBefore = (int) RiTradingGet ().FinesPaid ();
        g_paidBefore = (int) RiEconBills ().paidTotal;
        g_threatsBefore = RiDefStateGet ().threatsSeen;
        RiSmokeLog ( "playtest: profile %s for %d month(s), %d mail(s) in the inbox at the start", g_prof->name, g_months, P ()->messages.Size () );
        return 1;
    }

    // One week of game time per stage, so real frames run in between.
    for ( int d = 0; d < 7 && g_day < g_months * 30; ++d ) {
        if ( !RunDay () ) { g_gameOverDay = g_day; break; }
        ++g_day;
        if ( g_day % 30 == 0 ) { --g_day; EndMonth (); ++g_day; }
    }
    if ( g_gameOverDay < 0 && g_day < g_months * 30 ) return 1;

    if ( g_gameOverDay >= 0 ) { if ( g_day % 30 ) EndMonth (); g_report.resize ( g_day / 30 + 1 ); }
    Report ();
    if ( g_gameOverDay >= 0 ) { error = "the agent's game ended on day " + std::to_string ( g_gameOverDay ); return -1; }

    int mails = 0;
    for ( size_t i = 0; i < g_report.size (); ++i ) mails += g_report [i].mails;
    const char *mx = getenv ( "RI_PLAYTEST_MAX_MAILS" );
    double maxPerDay = mx && *mx ? atof ( mx ) : 6.0;
    double perDay = mails / ( g_months * 30.0 );
    char b [200];
    if ( perDay > maxPerDay ) { snprintf ( b, sizeof ( b ), "mail is flooding: %.1f a day (limit %.1f)", perDay, maxPerDay ); error = b; return -1; }
    int contracts = 0;
    for ( size_t i = 0; i < g_report.size (); ++i ) contracts += g_report [i].contracts;
    if ( contracts == 0 ) { error = "the player never found a contract to take"; return -1; }
    if ( P ()->GetBalance () < 0 ) { error = "the agent ended in debt"; return -1; }
    shot = "";
    return 0;
}

static const RiSmokeMode kMode = { "playtest", Stage, NULL, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );
