// ReImagined (D2-c/B6 + living economy): bot commands for the mission templates.
// Documented in docs/reimagined/MISSIONS.md ("Bot control"). Output is key=value lines.
//
//   mission templates            every data row: id, kind, weight at the current rating, reactions, conditions
//   mission twists               the twists with their chance at the current rating and conditions
//   mission view <company>       the employer's state and the effective weight of every template for it
//   mission gen <id> [company]   post one contract (a mission id, or chain:<id>) on the BBS; ignores weights
//   mission roll <n> [company]   run the real picker n times; counts how often each row, twist and employer came up
//   mission board                the contracts on the Uplink BBS, revised=1 on changed ones, then log| lines with what changed and why
//   mission react                run the board reaction now (cuts, raises, withdrawals; otherwise once per game hour)
//   mission accept <n>           take BBS contract n into the player's list
//   mission done <n> [text]      mail the employer as if finished: completes it if its check passes
//   mission tracked              tracked contract and open chain counts, the B6 flag

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include <map>
#include <string>
#include <vector>

#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/worldgenerator.h"

#include "reimagined/bot/bot.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/missionreact.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"

#include "mmgr.h"

static std::string F ( const char *fmt, ... )
{
    char buf [1024];
    va_list ap;
    va_start ( ap, fmt );
    vsnprintf ( buf, sizeof ( buf ), fmt, ap );
    va_end ( ap );
    return buf;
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

static std::string Join ( const std::vector<std::string> &w, size_t from )
{
    std::string out;
    for ( size_t i = from; i < w.size (); ++i ) { if ( !out.empty () ) out += " "; out += w [i]; }
    return out;
}

static std::string OneLine ( const char *t )
{
    std::string s = t ? t : "";
    for ( size_t i = 0; i < s.size (); ++i ) if ( s [i] == '\n' || s [i] == '\r' || s [i] == '|' ) s [i] = ' ';
    return s;
}

static bool GameUp () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }

static int Rating ()
{
    int r = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    return r < 0 ? 0 : r >= RI_MISSION_RATINGS ? RI_MISSION_RATINGS - 1 : r;
}

static Company *FindEmployer ( const std::string &name )
{
    if ( name.empty () ) {
        for ( int i = 0; i < 40; ++i ) {
            Company *c = WorldGenerator::GetRandomCompany ();
            if ( c && strcmp ( c->name, "Uplink" ) != 0 ) return c;
        }
        return NULL;
    }
    return game->GetWorld ()->GetCompany ( (char *) name.c_str () );
}

static CompanyUplink *Bbs () { return (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" ); }

static std::string Describe ( Mission *m, int index )
{
    return F ( "%d|%s|pay=%d|", index, m->employer, m->payment ) + OneLine ( m->description ) + "\n";
}

static std::string Templates ()
{
    RiMissionDataLoad ();
    const RiMissionTables &t = RiMissionGetTables ();
    int rating = Rating ();
    std::string out = F ( "rating=%d twists_enabled=%d\n", rating, RiMissionTwistsEnabled () ? 1 : 0 );
    for ( size_t i = 0; i < t.entries.size (); ++i ) {
        const RiMissionEntryDef &e = t.entries [i];
        out += F ( "mission|%s|kind=%s|enabled=%d|weight=%.1f|react=%d|conditions=%d\n", e.id.c_str (), e.kind.c_str (),
                   e.enabled ? 1 : 0, e.weight [rating], (int) e.react.size (), e.when.IsEmpty () ? 0 : 1 );
    }
    for ( size_t i = 0; i < t.chains.size (); ++i ) {
        const RiMissionChainDef &c = t.chains [i];
        out += F ( "chain|%s|stages=%d|enabled=%d|weight=%.1f|react=%d|conditions=%d\n", c.id.c_str (), (int) c.stages.size (),
                   c.enabled ? 1 : 0, c.weight [rating], (int) c.react.size (), c.when.IsEmpty () ? 0 : 1 );
    }
    return out;
}

static std::string Twists ()
{
    RiMissionDataLoad ();
    const RiMissionTables &t = RiMissionGetTables ();
    int rating = Rating ();
    std::string out;
    for ( size_t i = 0; i < t.twists.size (); ++i ) {
        const RiMissionTwistDef &w = t.twists [i];
        out += F ( "twist|%s|kind=%s|group=%s|enabled=%d|chance=%.0f|pay=%.2f|conditions=%d\n", w.id.c_str (), w.kind.c_str (),
                   ( w.group.empty () ? w.kind : w.group ).c_str (), w.enabled ? 1 : 0, w.chance [rating], w.paymentScale, w.when.IsEmpty () ? 0 : 1 );
    }
    return out;
}

static std::string View ( const std::string &name )
{
    Company *c = FindEmployer ( name );
    if ( !c ) return "error: unknown company";
    RiMissionDataLoad ();
    RiMissionWorldView v = RiMissionViewOf ( c );
    const RiMissionTables &t = RiMissionGetTables ();
    int rating = Rating ();
    std::string out = F ( "company=%s ", c->name ) + RiMissionViewText ( v ) + "\n";
    for ( size_t i = 0; i < t.entries.size (); ++i ) {
        const RiMissionEntryDef &e = t.entries [i];
        bool ok = RiMissionWhenMatch ( e.when, v );
        out += F ( "mission|%s|eligible=%d|base=%.1f|effective=%.2f\n", e.id.c_str (), ok ? 1 : 0, e.weight [rating],
                   ok ? e.weight [rating] * RiMissionReactFactor ( e.react, v ) : 0.0 );
    }
    for ( size_t i = 0; i < t.chains.size (); ++i ) {
        const RiMissionChainDef &ch = t.chains [i];
        bool ok = RiMissionWhenMatch ( ch.when, v );
        out += F ( "chain|%s|eligible=%d|base=%.1f|effective=%.2f\n", ch.id.c_str (), ok ? 1 : 0, ch.weight [rating],
                   ok ? ch.weight [rating] * RiMissionReactFactor ( ch.react, v ) : 0.0 );
    }
    return out;
}

static std::string Gen ( const std::vector<std::string> &w )
{
    if ( w.size () < 2 ) return "error: mission gen <id|chain:id> [company]";
    std::string name = Join ( w, 2 );
    if ( !name.empty () && !FindEmployer ( name ) ) return "error: unknown company";
    RiMissionDataLoad ();
    Mission *m = NULL;
    // Some contracts need a target an employer's world may lack (a public server, a mainframe): without a
    // named company try many employers, so the result does not depend on the random world.
    for ( int attempt = 0; attempt < ( name.empty () ? 60 : 1 ) && !m; ++attempt ) {
        Company *employer = FindEmployer ( name );
        if ( !employer ) continue;
        if ( w [1].compare ( 0, 6, "chain:" ) == 0 ) {
            const RiMissionChainDef *def = RiMissionGetTables ().FindChain ( w [1].substr ( 6 ) );
            if ( !def ) return "error: unknown chain";
            m = RiMissionStartChain ( *def, employer, 1.0 );
        }
        else m = RiMissionGenerateEntry ( w [1].c_str (), employer );
    }
    if ( !m ) return "error: nothing generated (no suitable target for this employer; try another)";
    CompanyUplink *cu = Bbs ();
    int index = -1;
    for ( int i = 0; cu && i < cu->missions.Size (); ++i ) if ( cu->missions.GetData ( i ) == m ) index = i;
    return "generated=1\n" + Describe ( m, index );
}

// Runs the real picker. Counts come from the description prefixes so the bot needs no hooks.
static std::string Roll ( const std::vector<std::string> &w )
{
    int n = w.size () > 1 ? atoi ( w [1].c_str () ) : 10;
    if ( n < 1 ) n = 1;
    if ( n > 200 ) n = 200;
    CompanyUplink *cu = Bbs ();
    if ( !cu ) return "error: no Uplink company";
    int made = 0, timed = 0, premium = 0, chains = 0;
    std::map<std::string, int> byemployer;
    for ( int i = 0; i < n; ++i ) {
        Mission *m = MissionGenerator::GenerateMission ();
        if ( !m ) continue;
        ++made;
        std::string d = m->description ? m->description : "";
        if ( d.compare ( 0, 7, "URGENT:" ) == 0 || d.find ( "TIME LIMIT" ) != std::string::npos ) ++timed;
        if ( d.find ( "BONUS:" ) != std::string::npos ) ++premium;
        if ( d.compare ( 0, 5, "Part " ) == 0 ) ++chains;
        byemployer [m->employer ? m->employer : "?"]++;
    }
    std::string out = F ( "rolled=%d made=%d timed=%d premium=%d chains=%d tracked=%d chains_open=%d\n", n, made, timed, premium, chains,
                          RiMissionTrackedCount (), RiMissionChainCount () );
    for ( std::map<std::string, int>::iterator it = byemployer.begin (); it != byemployer.end (); ++it )
        out += F ( "employer|%s|%d\n", it->first.c_str (), it->second );
    return out;
}

static std::string Board ()
{
    CompanyUplink *cu = Bbs ();
    if ( !cu ) return "error: no Uplink company";
    std::string out;
    for ( int i = 0; i < cu->missions.Size (); ++i ) {
        if ( !cu->missions.ValidIndex ( i ) ) continue;
        Mission *m = cu->missions.GetData ( i );
        std::string line = Describe ( m, i );
        if ( RiMissionIsRevised ( m ) ) line.insert ( line.size () - 1, "|revised=1" );
        out += line;
    }
    // What the board did on its own: fee cuts, raises, withdrawn jobs, with the reason.
    const std::vector<std::string> &log = RiMissionBoardLog ();
    for ( size_t i = 0; i < log.size (); ++i ) out += "log|" + log [i] + "\n";
    return out.empty () ? "board empty\n" : out;
}

// Runs the board reaction now (it runs by itself once per game hour).
static std::string React ()
{
    int n = RiMissionsReactBoard ( true );
    return F ( "changed=%d log=%d\n", n, (int) RiMissionBoardLog ().size () );
}

static std::string Accept ( const std::vector<std::string> &w )
{
    CompanyUplink *cu = Bbs ();
    int i = w.size () > 1 ? atoi ( w [1].c_str () ) : -1;
    if ( !cu || i < 0 || i >= cu->missions.Size () || !cu->missions.ValidIndex ( i ) ) return "error: mission accept <board index>";
    Mission *m = cu->missions.GetData ( i );
    cu->missions.RemoveData ( i );
    Player *p = game->GetWorld ()->GetPlayer ();
    p->GiveMission ( m );
    return F ( "accepted=1 player_missions=%d\n", p->missions.Size () );
}

static std::string Done ( const std::vector<std::string> &w )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    int i = w.size () > 1 ? atoi ( w [1].c_str () ) : -1;
    if ( i < 0 || i >= p->missions.Size () ) return "error: mission done <player mission index> [reply text]";
    Mission *m = p->missions.GetData ( i );
    Message *msg = new Message ();
    msg->SetTo ( m->contact );
    msg->SetFrom ( (char *) "PLAYER" );
    msg->SetSubject ( (char *) "done" );
    std::string body = std::string ( m->description ) + "\n" + Join ( w, 2 );
    msg->SetBody ( (char *) body.c_str () );
    bool ok = MissionGenerator::IsMissionComplete ( m, p, msg );
    delete msg;
    if ( ok ) {
        // As Person::Update does after the check passed: the mission leaves the list.
        for ( int k = 0; k < p->missions.Size (); ++k ) if ( p->missions.GetData ( k ) == m ) { p->missions.RemoveData ( k ); break; }
        delete m;
    }
    return F ( "complete=%d balance=%d player_missions=%d\n", ok ? 1 : 0, p->GetBalance (), p->missions.Size () );
}

static std::string BotMission ( const std::string &args )
{
    if ( !GameUp () ) return "error: no game running";
    std::vector<std::string> w = Words ( args );
    std::string sub = w.empty () ? "templates" : w [0];
    if ( sub == "templates" ) return Templates ();
    if ( sub == "twists" )    return Twists ();
    if ( sub == "view" )      return View ( Join ( w, 1 ) );
    if ( sub == "gen" )       return Gen ( w );
    if ( sub == "roll" )      return Roll ( w );
    if ( sub == "board" )     return Board ();
    if ( sub == "react" )     return React ();
    if ( sub == "accept" )    return Accept ( w );
    if ( sub == "done" )      return Done ( w );
    if ( sub == "tracked" )   return F ( "tracked=%d chains=%d b6=%d kinds=%d\n", RiMissionTrackedCount (), RiMissionChainCount (),
                                         RiMissionTwistsEnabled () ? 1 : 0, RiMissionKindCount () );
    return "mission templates|twists|view <company>|gen <id|chain:id> [company]|roll <n>|board|react|accept <n>|done <n> [text]|tracked";
}

std::string RiMissionBot ( const std::string &args ) { return BotMission ( args ); }

struct MissionBotRegistrar { MissionBotRegistrar () { RiBotRegisterCommand ( "mission", BotMission ); } };
static MissionBotRegistrar g_missionBot;
