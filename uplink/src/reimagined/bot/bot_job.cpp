// ReImagined: bot command "job" - plays a paid contract end to end (docs/reimagined/BOT.md, "Paid jobs").
//
//   job list              player missions the bot can play (steal or destroy one named file), with the target
//   job take [steal] [real]  take the best-paying playable contract (real: only targets Password_Breaker alone can open, no proxy / firewall) from the Uplink BBS (rolls new ones if the board has none)
//   job do <n>            play player mission n: bounce route, connect, copy or delete the file, clear our logs,
//                         disconnect, mail the employer, get paid
//   job auto [count]      take + do, up to <count> contracts (default 1)
//   job stats             jobs done / failed, money earned, companies hit, and the last failure reason
//
// The cracking tools are skipped (the macro does what the tool windows end up doing), so a job costs no game time. What
// it does exercise for real: the route and Connection, the file and log banks, the mission check and its payment.
#include "stdafx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <set>
#include <string>
#include <vector>

#include "eclipse.h"
#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "reimagined/bot/bot.h"

namespace {

struct JobStats { int done, failed, taken; long earned; std::set<std::string> companies; std::string lastError; };
static JobStats g_stats = { 0, 0, 0, 0, std::set<std::string> (), std::string () };

std::string F ( const char *fmt, ... )
{
    char buf [1024];
    va_list ap;
    va_start ( ap, fmt );
    vsnprintf ( buf, sizeof ( buf ), fmt, ap );
    va_end ( ap );
    return buf;
}

bool Playable ( Mission *m, std::string *why = NULL, bool real = false )
{
    if ( !m ) return false;
    if ( m->TYPE != MISSION_STEALFILE && m->TYPE != MISSION_DESTROYFILE ) { if ( why ) *why = "type not played by the bot"; return false; }
    if ( strcmp ( m->completionB, "ALL" ) == 0 || !m->completionB [0] ) { if ( why ) *why = "needs every file"; return false; }
    VLocation *vl = game->GetWorld ()->GetVLocation ( m->completionA );
    if ( !vl || !vl->GetComputer () ) { if ( why ) *why = "target computer missing"; return false; }
    Data *d = vl->GetComputer ()->databank.GetData ( m->completionB );
    if ( real ) {      // real play has only Password_Breaker and Log_Deleter: a proxy or firewall needs a bypasser the bot does not buy
        Security &sec = vl->GetComputer ()->security;
        for ( int i = 0; i < sec.NumSystems (); ++i ) {
            SecuritySystem *ss = sec.GetSystem ( i );
            if ( ss && ss->enabled && ( ss->TYPE == SECURITY_TYPE_PROXY || ss->TYPE == SECURITY_TYPE_FIREWALL ) ) { if ( why ) *why = "needs a proxy or firewall bypasser"; return false; }
        }
    }
    if ( m->TYPE == MISSION_STEALFILE && d && d->encrypted > 0 &&
         !game->GetWorld ()->GetPlayer ()->gateway.databank.ContainsData ( (char *) "Decrypter" ) ) { if ( why ) *why = "encrypted file and no Decrypter"; return false; }
    return true;
}

CompanyUplink *Bbs () { return (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" ); }

std::string List ()
{
    Player *p = game->GetWorld ()->GetPlayer ();
    std::string out;
    for ( int i = 0; i < p->missions.Size (); ++i ) {
        Mission *m = p->missions.GetData ( i );
        std::string why;
        bool ok = Playable ( m, &why );
        if ( m ) out += F ( "%d|%s|pay=%d|%s|target=%s|file=%s|%s\n", i, m->employer, m->payment, m->TYPE == MISSION_STEALFILE ? "steal" : m->TYPE == MISSION_DESTROYFILE ? "destroy" : "other",
                            m->completionA, m->completionB, ok ? "playable" : why.c_str () );
    }
    return out.empty () ? "none\n" : out;
}

std::string Take ( bool stealOnly = false, bool real = false )
{
    CompanyUplink *cu = Bbs ();
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( !cu ) return "error: no Uplink company";
    for ( int attempt = 0; attempt < 2; ++attempt ) {
        int best = -1, pay = -1;
        for ( int i = 0; i < cu->missions.Size (); ++i ) {
            if ( !cu->missions.ValidIndex ( i ) ) continue;
            Mission *m = cu->missions.GetData ( i );
            if ( Playable ( m, NULL, real ) && ( !stealOnly || m->TYPE == MISSION_STEALFILE ) && m->payment > pay ) { best = i; pay = m->payment; }
        }
        if ( best >= 0 ) {
            Mission *m = cu->missions.GetData ( best );
            cu->missions.RemoveData ( best );
            p->GiveMission ( m );
            ++g_stats.taken;
            return F ( "taken=1 index=%d pay=%d employer=%s\n", p->missions.Size () - 1, m->payment, m->employer );
        }
        for ( int k = 0; k < 40; ++k ) MissionGenerator::GenerateMission ();   // none on the board: post some more
    }
    return "error: no playable contract on the board\n";
}

// Up to 'hops' known computers that are not the target or our gateway, in link order.
std::vector<std::string> Relays ( Player *p, const char *target, int hops )
{
    std::vector<std::string> r;
    for ( int i = 0; i < p->links.Size () && (int) r.size () < hops; ++i ) {
        char *ip = p->links.GetData ( i );
        if ( !ip || strcmp ( ip, target ) == 0 || strcmp ( ip, p->localhost ) == 0 ) continue;
        VLocation *vl = game->GetWorld ()->GetVLocation ( ip );
        if ( !vl || !vl->GetComputer () ) continue;
        bool dup = false;
        for ( size_t k = 0; k < r.size (); ++k ) if ( r [k] == ip ) dup = true;
        if ( !dup ) r.push_back ( ip );
    }
    return r;
}

std::string Fail ( const std::string &why )
{
    ++g_stats.failed;
    g_stats.lastError = why;
    return "job=failed reason=" + why + "\n";
}

std::string Do ( int index, int hops )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( index < 0 || index >= p->missions.Size () ) return "error: job do <player mission index> (see job list)\n";
    Mission *m = p->missions.GetData ( index );
    std::string why;
    if ( !Playable ( m, &why ) ) return "error: " + why + "\n";
    std::string ip = m->completionA, title = m->completionB, employer = m->employer;
    int type = m->TYPE, pay = m->payment;
    Computer *comp = game->GetWorld ()->GetVLocation ( (char *) ip.c_str () )->GetComputer ();

    Data *onTarget = comp->databank.GetData ( (char *) title.c_str () );
    if ( !onTarget ) return Fail ( "file '" + title + "' is not on " + ip );
    bool wasEncrypted = onTarget->encrypted > 0;
    if ( wasEncrypted && type == MISSION_STEALFILE && !p->gateway.databank.ContainsData ( (char *) "Decrypter" ) )
        return Fail ( "file is encrypted and the gateway has no Decrypter" );
    if ( type == MISSION_STEALFILE && p->gateway.databank.FindValidPlacement ( onTarget ) < 0 ) return Fail ( "gateway memory is full" );
    if ( type == MISSION_STEALFILE && p->gateway.databank.ContainsData ( (char *) title.c_str () ) ) { /* a copy from an earlier job is fine */ }

    // bounce route, then the connection; the world is updated while it is up
    Connection *c = p->GetConnection ();
    c->Disconnect (); c->Reset ();
    std::vector<std::string> relays = Relays ( p, ip.c_str (), hops );
    for ( size_t i = 0; i < relays.size (); ++i ) c->AddVLocation ( (char *) relays [i].c_str () );
    c->AddVLocation ( (char *) ip.c_str () );
    c->Connect ();
    if ( !c->Connected () ) return Fail ( "could not connect to " + ip );
    char *ghost = c->GetGhost ();
    std::string from = ghost ? ghost : p->localhost;

    // the access log our connection leaves, then the action's own suspicious log
    AccessLog *open = new AccessLog ();
    Date now; now.SetDate ( &game->GetWorld ()->date );
    open->SetProperties ( &now, (char *) from.c_str (), (char *) p->handle, LOG_NOTSUSPICIOUS, LOG_TYPE_CONNECTIONOPENED );
    comp->logbank.AddLog ( open );
    AccessLog *act = new AccessLog ();
    act->SetProperties ( &now, (char *) from.c_str (), (char *) p->handle, LOG_SUSPICIOUS, LOG_TYPE_TEXT );
    act->SetData1 ( (char *) ( type == MISSION_STEALFILE ? "File copied" : "File deleted" ) );
    comp->logbank.AddLog ( act );

    Data *carry = NULL;
    if ( type == MISSION_STEALFILE ) {
        carry = new Data ( onTarget );
        carry->encrypted = 0;                                   // the Decrypter's job
        Data *toGateway = new Data ( carry );
        if ( !p->gateway.databank.PutData ( toGateway ) ) { delete toGateway; delete carry; c->Disconnect (); return Fail ( "gateway memory is full" ); }
    } else {
        int mem = comp->databank.GetMemoryIndex ( 0 ), found = -1;
        for ( int i = 0; i < comp->databank.GetSize (); ++i ) if ( comp->databank.GetData ( i ) == onTarget ) { found = i; break; }
        (void) mem;
        if ( found >= 0 ) comp->databank.RemoveData ( found );
    }

    // clear logs: everything that came from our route end
    int cleared = 0;
    for ( int i = comp->logbank.logs.Size () - 1; i >= 0; --i ) {
        if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *l = comp->logbank.logs.GetData ( i );
        if ( l && ( l == open || l == act ) ) { comp->logbank.logs.RemoveData ( i ); ++cleared; }
    }
    c->Disconnect ();

    // mail the employer
    int before = p->GetBalance ();
    Message *msg = new Message ();
    msg->SetTo ( m->contact );
    msg->SetFrom ( (char *) "PLAYER" );
    msg->SetSubject ( (char *) "done" );
    msg->SetBody ( (char *) m->description );
    if ( carry ) msg->AttachData ( carry );
    bool ok = MissionGenerator::IsMissionComplete ( m, p, msg );
    delete msg;
    if ( !ok ) return Fail ( "the employer did not accept the job" );
    for ( int k = 0; k < p->missions.Size (); ++k ) if ( p->missions.GetData ( k ) == m ) { p->missions.RemoveData ( k ); break; }
    delete m;
    int paid = p->GetBalance () - before;
    ++g_stats.done; g_stats.earned += paid;
    g_stats.companies.insert ( comp->companyname );
    RiBotLedgerHacked ( comp->companyname ); RiBotLedgerJob ( employer.c_str (), comp->companyname, paid > 0 ? paid : pay, "job" ); RiBotLedgerSampleHeat ();
    return F ( "job=done employer=%s company=%s type=%s relays=%d paid=%d balance=%d cleared_logs=%d\n", employer.c_str (), comp->companyname,
               type == MISSION_STEALFILE ? "steal" : "destroy", (int) relays.size (), paid > 0 ? paid : pay, p->GetBalance (), cleared );
}

std::string Stats ()
{
    std::string names;
    for ( std::set<std::string>::iterator it = g_stats.companies.begin (); it != g_stats.companies.end (); ++it ) names += ( names.empty () ? "" : ";" ) + *it;
    return F ( "done=%d failed=%d taken=%d earned=%ld companies=%d last_error=%s hacked=%s\n", g_stats.done, g_stats.failed, g_stats.taken, g_stats.earned,
               (int) g_stats.companies.size (), g_stats.lastError.empty () ? "none" : g_stats.lastError.c_str (), names.c_str () );
}

std::string BotJob ( const std::string &args )
{
    if ( !game || !game->IsRunning () || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return "error: no game running\n";
    std::string sub = args.substr ( 0, args.find ( ' ' ) );
    std::string rest = args.size () > sub.size () ? args.substr ( sub.size () + 1 ) : "";
    int n = rest.empty () ? -1 : atoi ( rest.c_str () );
    if ( sub == "list" ) return List ();
    if ( sub == "stats" ) return Stats ();
    if ( sub == "take" ) return Take ( rest.find ( "steal" ) != std::string::npos, rest.find ( "real" ) != std::string::npos );
    if ( sub == "do" ) return Do ( n, 3 );
    if ( sub == "auto" ) {
        std::string out;
        for ( int i = 0; i < ( n < 1 ? 1 : n ); ++i ) {
            std::string t = Take ();
            out += t;
            if ( t.compare ( 0, 5, "error" ) == 0 ) break;
            Player *p = game->GetWorld ()->GetPlayer ();
            out += Do ( p->missions.Size () - 1, 3 );
        }
        return out;
    }
    return "job list|take|do <n>|auto [count]|stats\n";
}

struct JobRegistrar { JobRegistrar () { RiBotRegisterCommand ( "job", BotJob ); } };
static JobRegistrar g_job;

} // namespace
