// ReImagined: bot command "ledger" - exact figures for a bot session (docs/reimagined/BOT.md, "Ledger").
//   ledger          start / spent / earned / end, then spent|<what>|<total>|<count>, earned|<what>|<total>|<count>
//                   (what = the ChangeBalance description, e.g. "Uplink Corporation Software sales", a mission payment),
//                   hacked|<company>|<times>, heat|<key>|<peak>
//   ledger reset    start counting from the current balance
// Every balance change goes through Person::ChangeBalance, which calls RiBotLedgerNote, so nothing is estimated.
#include "stdafx.h"
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "reimagined/heat/heat.h"
#include "reimagined/bot/bot.h"

namespace {

struct Tally { long total; int count; Tally () : total ( 0 ), count ( 0 ) {} };
std::map<std::string, Tally> g_spent, g_earned;
std::map<std::string, int> g_hacked;
std::map<std::string, double> g_peak;
struct JobRow { std::string employer, company, how; int pay; };
std::vector<JobRow> g_jobs;
bool g_started = false;
int g_startBalance = 0;

void EnsureStarted ()
{
    if ( g_started || !game || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return;
    g_started = true;
    g_startBalance = game->GetWorld ()->GetPlayer ()->GetBalance ();
}

std::string Report ()
{
    EnsureStarted ();
    RiBotLedgerSampleHeat ();
    long spent = 0, earned = 0;
    std::string rows;
    char buf [256];
    for ( std::map<std::string, Tally>::iterator it = g_spent.begin (); it != g_spent.end (); ++it ) { spent += it->second.total; snprintf ( buf, sizeof ( buf ), "spent|%s|%ld|%d\n", it->first.c_str (), it->second.total, it->second.count ); rows += buf; }
    for ( std::map<std::string, Tally>::iterator it = g_earned.begin (); it != g_earned.end (); ++it ) { earned += it->second.total; snprintf ( buf, sizeof ( buf ), "earned|%s|%ld|%d\n", it->first.c_str (), it->second.total, it->second.count ); rows += buf; }
    for ( size_t i = 0; i < g_jobs.size (); ++i ) { snprintf ( buf, sizeof ( buf ), "job|%s|%s|%d|%s\n", g_jobs [i].employer.c_str (), g_jobs [i].company.c_str (), g_jobs [i].pay, g_jobs [i].how.c_str () ); rows += buf; }
    for ( std::map<std::string, int>::iterator it = g_hacked.begin (); it != g_hacked.end (); ++it ) { snprintf ( buf, sizeof ( buf ), "hacked|%s|%d\n", it->first.c_str (), it->second ); rows += buf; }
    for ( std::map<std::string, double>::iterator it = g_peak.begin (); it != g_peak.end (); ++it ) { snprintf ( buf, sizeof ( buf ), "heat|%s|%.1f\n", it->first.c_str (), it->second ); rows += buf; }
    snprintf ( buf, sizeof ( buf ), "start=%d spent=%ld earned=%ld end=%d hacked=%d\n", g_startBalance, spent, earned, game->GetWorld ()->GetPlayer ()->GetBalance (), (int) g_hacked.size () );
    return buf + rows;
}

std::string BotLedger ( const std::string &args )
{
    if ( !game || !game->IsRunning () || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return "error: no game running\n";
    if ( args == "reset" ) {
        g_spent.clear (); g_earned.clear (); g_jobs.clear (); g_hacked.clear (); g_peak.clear ();
        g_started = false; EnsureStarted ();
        return "ok\n";
    }
    return Report ();
}

struct LedgerRegistrar { LedgerRegistrar () { RiBotRegisterCommand ( "ledger", BotLedger ); } };
static LedgerRegistrar g_reg;

} // namespace

void RiBotLedgerNote ( int amount, const char *description )
{
    if ( !g_started && game && game->GetWorld () && game->GetWorld ()->GetPlayer () ) { g_started = true; g_startBalance = game->GetWorld ()->GetPlayer ()->GetBalance () - amount; }
    if ( amount == 0 ) return;
    Tally &t = amount < 0 ? g_spent [description ? description : "?"] : g_earned [description ? description : "?"];
    t.total += amount < 0 ? -amount : amount;
    ++t.count;
}

void RiBotLedgerJob ( const char *employer, const char *company, int pay, const char *how )
{
    JobRow r; r.employer = employer ? employer : ""; r.company = company ? company : ""; r.how = how ? how : ""; r.pay = pay;
    g_jobs.push_back ( r );
}

void RiBotLedgerHacked ( const char *company ) { if ( company && company [0] ) ++g_hacked [company]; }

void RiBotLedgerSampleHeat ()
{
    std::vector<RiHeatEntry> top;
    RiHeatTop ( 50, top );
    for ( size_t i = 0; i < top.size (); ++i ) { double &p = g_peak [top [i].key]; if ( top [i].heat > p ) p = top [i].heat; }
}
