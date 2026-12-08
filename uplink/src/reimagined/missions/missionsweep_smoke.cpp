// ReImagined (verify build): smoke mode "missionsweep" (tools/ci/smoke-linux.sh build/linux/bin build/smoke missionsweep;
// tools\playtest.bat -Modes missionsweep; docs/reimagined/MISSIONS.md, "Mission sweep").
//
// Can every kind of contract the game posts be finished? On a new agent, for every mission kind (the vanilla kinds, the B8 DNS
// kinds, investigations) and for both multi-stage chains, generate contracts, accept them, check that mailing the employer
// BEFORE doing the work is refused, do the work in the world the way the screens and tools do it (copy or delete the file,
// change the record, move the money, shut the machine down, convict the person), mail the employer and require the mission
// check to accept it and the payment to arrive. Each contract also gets a "solvability" line: what protects the target
// (password, proxy, firewall, monitor, encryption) and how big the file is against the gateway's memory.
//
// This is not the real loop (cracking tools, game time, live trace): the bot's `play` command does that for steal / destroy
// (tools\bot\scenarios\missionplay.ps1 runs it on Windows). The sweep proves the generator, the world data and the completion
// check agree for every kind, in every world seed. Result table: <out>/missionsweep.txt, one row per contract.
// RI_SWEEP_REPEAT=<n> (default 3) contracts per kind.

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/bankaccount.h"
#include "world/computer/bankcomputer.h"
#include "world/computer/logbank.h"
#include "world/computer/recordbank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/company/company.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/company/news.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/newsgenerator.h"
#include "world/generator/worldgenerator.h"
#include "world/scheduler/arrestevent.h"

#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missiondata.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"
#include "reimagined/smoketest/smoketest.h"

#include "mmgr.h"

std::string RiMissionBot ( const std::string &args );

namespace {

struct Row { std::string kind, result, detail; int pay; };

std::vector<Row> g_rows;
std::vector<std::string> g_wiped;      // machines an earlier contract of this run already destroyed (their news is still there)
int g_fail = 0, g_skip = 0, g_pass = 0;

struct Case { const char *name; bool entry; };      // entry: a data entry id (BBS template), else a kind key
const Case kCases [] = {
    { "stealfile", true }, { "steal_single", false }, { "steal_all", false },
    { "destroyfile", true }, { "destroy_single", false }, { "destroy_all", false },
    { "changedata", true }, { "change_academic", false }, { "change_social", false }, { "change_criminal", false },
    { "finddata", true }, { "find_financial", false },
    { "changeaccount", true }, { "removecomputer", true }, { "removeuser", true }, { "frameuser", true },
    { "investigation", true },
    { "dns_steal", true }, { "dns_destroy", true }, { "dns_lan", true }, { "dns_blackout", true }, { "dns_redirect", true },
};
const int NCASES = (int) ( sizeof ( kCases ) / sizeof ( kCases [0] ) );
const char *kChains [] = { "takedown", "dismantle" };
const int NCHAINS = 2;

Player *P () { return game->GetWorld ()->GetPlayer (); }

Computer *CompOf ( const char *ip )
{
    if ( !ip || !ip [0] ) return NULL;
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    return vl ? vl->GetComputer () : NULL;
}

std::string Fmt ( const char *f, ... )
{
    char b [400];
    va_list a; va_start ( a, f ); vsnprintf ( b, sizeof ( b ), f, a ); va_end ( a );
    return b;
}

const char *SecName ( int t )
{
    switch ( t ) {
        case SECURITY_TYPE_PROXY: return "proxy";
        case SECURITY_TYPE_FIREWALL: return "firewall";
        case SECURITY_TYPE_ENCRYPTION: return "encryption";
        case SECURITY_TYPE_MONITOR: return "monitor";
    }
    return "other";
}

// What protects a machine, and which shop tool beats each layer (the bot buys Password_Breaker, Log_Deleter; the rest are shop items).
std::string Protection ( Computer *c )
{
    if ( !c ) return "none";
    std::string s;
    for ( int i = 0; i < c->security.NumSystems (); ++i ) {
        SecuritySystem *ss = c->security.GetSystem ( i );
        if ( !ss || !ss->enabled ) continue;
        s += Fmt ( "%s%s%d", s.empty () ? "" : "+", SecName ( ss->TYPE ), ss->level );
    }
    return s.empty () ? "plain-login" : s;
}

Mission *Generate ( const Case &cs, Company *&usedEmployer )
{
    static RiJson noParams;
    for ( int i = 0; i < 60; ++i ) {
        Company *c = WorldGenerator::GetRandomCompany ();
        if ( !c || strcmp ( c->name, "Uplink" ) == 0 ) continue;
        Mission *m = NULL;
        if ( cs.entry ) m = RiMissionGenerateEntry ( cs.name, c );
        else {
            const RiMissionKind *k = RiFindMissionKind ( cs.name );
            if ( !k ) return NULL;
            RiMissionGenContext ctx = { c, NULL, &noParams, 0, 1 };
            m = k->generate ( ctx );
        }
        if ( m ) { usedEmployer = c; return m; }
    }
    return NULL;
}

bool TakeFromBBS ( Mission *m )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    for ( int i = 0; i < cu->missions.Size (); ++i )
        if ( cu->missions.GetData ( i ) == m ) { cu->missions.RemoveData ( i ); P ()->GiveMission ( m ); return true; }
    return false;
}

void ForgetMission ( Mission *m )
{
    LList <Mission *> &l = P ()->missions;
    for ( int i = 0; i < l.Size (); ++i ) if ( l.GetData ( i ) == m ) { l.RemoveData ( i ); break; }
}

// Mails the employer like the mail screen does; true when the mission check accepted it (the mission is then gone).
bool Mail ( Mission *m, const std::string &extra, Data *attach )
{
    Message *msg = new Message ();
    msg->SetTo ( m->contact );
    msg->SetFrom ( (char *) "PLAYER" );
    msg->SetSubject ( (char *) "done" );
    std::string body = std::string ( m->description ) + "\n" + extra;
    msg->SetBody ( (char *) body.c_str () );
    if ( attach ) msg->AttachData ( new Data ( attach ) );
    bool ok = MissionGenerator::IsMissionComplete ( m, P (), msg );
    delete msg;
    return ok;
}

// The names the mission check wants, as the screens would show them to the player.
struct Work { Data *attach; std::string body, note; bool needsDecrypter; };

bool Arrest ( const char *name, const char *ip )
{
    Person *p = game->GetWorld ()->GetPerson ( (char *) name );
    if ( !p ) return false;
    ArrestEvent *ae = new ArrestEvent ();
    ae->SetName ( (char *) name );
    ae->SetReason ( (char *) "computer crimes" );
    if ( ip && ip [0] ) ae->SetIP ( (char *) ip );
    ae->Run ();
    delete ae;
    return true;
}

// The in-world effect of finishing the job. Returns "" when done, else why it cannot be done (a defect).
std::string DoWork ( Mission *m, Work &w )
{
    w.attach = NULL; w.needsDecrypter = false;
    Computer *t = CompOf ( m->completionA );

    switch ( m->TYPE ) {

    case MISSION_STEALFILE: {
        if ( !t ) return Fmt ( "target %s is not a computer", m->completionA );
        w.note = Protection ( t );
        if ( strcmp ( m->completionB, "ALL" ) == 0 ) {
            Computer *dump = CompOf ( m->completionC );
            if ( !dump ) return Fmt ( "dump server %s is not a computer", m->completionC );
            int numfiles = 0, datasize = 0;
            sscanf ( m->completionD, "%d %d", &numfiles, &datasize );
            // the files the mission check looks for: "<first four letters of the company>-<type> <n>.dat"
            std::string pre;
            const char *ty = m->completionE;
            const char *tag = !strcmp ( ty, "SCIENTIFIC" ) || !strcmp ( ty, "RESEARCH" ) ? "rsrch" : !strcmp ( ty, "CORPORATE" ) ? "corp" : !strcmp ( ty, "CUSTOMER" ) ? "custmr" : "softw";
            pre = Fmt ( "%c%c%c%c-%s", t->companyname [0], t->companyname [1], t->companyname [2], t->companyname [3], tag );
            int copied = 0;
            if ( getenv ( "RI_SWEEP_DEBUG" ) ) {
                int used = 0; for ( int i = 0; i < dump->databank.GetDataSize (); ++i ) { Data *x = dump->databank.GetDataFile ( i ); if ( x ) used += x->size; }
                int onTarget = 0, nOnTarget = 0;
                for ( int i = 0; i < t->databank.GetDataSize (); ++i ) { Data *x = t->databank.GetDataFile ( i ); if ( x && strstr ( x->title, pre.c_str () ) ) { onTarget += x->size; ++nOnTarget; } }
                RiSmokeLog ( "missionsweep: steal-all dump %s memory=%d used=%d files=%d needs=%d (%d files); on target %d GQ in %d files", dump->ip, dump->databank.GetSize (), used, dump->databank.NumDataFiles (), datasize, numfiles, onTarget, nOnTarget );
            }
            // two steal-all contracts on one target and type leave files with the same names (original game); take the smallest of each name
            std::vector<Data *> pick ( numfiles > 0 ? numfiles : 1, (Data *) NULL );
            for ( int i = 0; i < t->databank.GetDataSize (); ++i ) {
                Data *d = t->databank.GetDataFile ( i );
                if ( !d || !strstr ( d->title, pre.c_str () ) ) continue;
                const char *sp = strrchr ( d->title, ' ' );
                int idx = -1;
                if ( !sp || sscanf ( sp, " %d.dat", &idx ) != 1 || idx < 0 || idx >= numfiles ) continue;
                if ( !pick [idx] || d->size < pick [idx]->size ) pick [idx] = d;
            }
            for ( int idx = 0; idx < numfiles; ++idx ) {
                Data *d = pick [idx];
                if ( !d ) continue;
                if ( d->encrypted ) w.needsDecrypter = true;
                Data *c = new Data ( d );
                c->encrypted = 0;
                if ( !dump->databank.PutData ( c ) ) { delete c; return Fmt ( "dump server %s (%s, memory %d, %d files) has no room for %s (%d GQ)", dump->ip, dump->name, dump->databank.GetSize (), dump->databank.NumDataFiles (), d->title, d->size ); }
                ++copied;
            }
            if ( copied == 0 ) return Fmt ( "no files named %s on %s", pre.c_str (), t->ip );
            w.note += Fmt ( " files=%d/%d size=%dGQ", copied, numfiles, datasize );
            return "";
        }
        Data *d = t->databank.GetData ( m->completionB );
        if ( !d ) return Fmt ( "file '%s' is not on %s", m->completionB, t->ip );
        w.note += Fmt ( " file=%dGQ%s", d->size, d->encrypted ? " encrypted" : "" );
        Data probe ( d );
        int room = P ()->gateway.databank.FindValidPlacement ( &probe );
        if ( room < 0 ) return Fmt ( "the %d GQ file cannot fit in a new gateway's memory", d->size );
        if ( d->encrypted ) w.needsDecrypter = true;
        w.attach = new Data ( d );
        w.attach->encrypted = 0;                       // the Decrypter's job
        return "";
    }

    case MISSION_DESTROYFILE: {
        if ( !t ) return Fmt ( "target %s is not a computer", m->completionA );
        w.note = Protection ( t );
        if ( strcmp ( m->completionB, "ALL" ) == 0 ) {
            for ( int i = t->databank.GetDataSize () - 1; i >= 0; --i ) if ( t->databank.GetDataFile ( i ) ) t->databank.RemoveDataFile ( i );
            if ( t->databank.NumDataFiles () != 0 ) return "files are left after deleting all";
            t->CheckForSecurityBreaches ();            // the world notices the wiped databank and posts the news
            return "";
        }
        Data *d = t->databank.GetData ( m->completionB );
        if ( !d ) return Fmt ( "file '%s' is not on %s", m->completionB, t->ip );
        int idx = -1;
        for ( int i = 0; i < t->databank.GetSize (); ++i ) if ( t->databank.GetData ( i ) == d ) { idx = i; break; }
        if ( idx < 0 ) return "file has no memory slot";
        t->databank.RemoveData ( idx );
        return "";
    }

    case MISSION_FINDDATA: {
        char ip [64]; int acc = 0;
        if ( sscanf ( m->completionA, "%63s %d", ip, &acc ) != 2 ) return Fmt ( "bad account reference '%s'", m->completionA );
        char accs [16]; snprintf ( accs, sizeof accs, "%d", acc );
        BankAccount *a = BankAccount::GetAccount ( ip, accs );
        if ( !a ) return Fmt ( "account %s %d does not exist", ip, acc );
        w.note = Protection ( CompOf ( ip ) );
        if ( !strcmp ( m->completionB, "Balance" ) ) w.body = Fmt ( "Balance %d", a->balance );
        else if ( !strcmp ( m->completionB, "Loan" ) ) w.body = Fmt ( "Loan %d", a->loan );
        else if ( !strcmp ( m->completionB, "TraceTransfer" ) ) w.body = m->completionC ? m->completionC : "";
        else return Fmt ( "unknown field '%s'", m->completionB );
        return "";
    }

    case MISSION_CHANGEDATA: {
        if ( !t ) return Fmt ( "target %s is not a computer", m->completionA );
        w.note = Protection ( t );
        Record *r = t->recordbank.GetRecordFromName ( m->completionB );
        if ( !r ) return Fmt ( "record '%s' is not on %s (the mission check would abort)", m->completionB, t->ip );
        if ( !m->completionD || !m->completionE ) return "the mission has no target strings";
        r->ChangeField ( m->completionC, (char *) ( std::string ( m->completionD ) + " " + m->completionE ).c_str () );
        return "";
    }

    case MISSION_CHANGEACCOUNT: {
        char sip [64], tip [64]; int sacc, tacc, amount;
        if ( sscanf ( m->completionA, "%63s %d", sip, &sacc ) != 2 || sscanf ( m->completionB, "%63s %d", tip, &tacc ) != 2 || sscanf ( m->completionC, "%d", &amount ) != 1 )
            return "bad account references";
        char ss [16], ts [16]; snprintf ( ss, sizeof ss, "%d", sacc ); snprintf ( ts, sizeof ts, "%d", tacc );
        if ( !BankAccount::GetAccount ( sip, ss ) || !BankAccount::GetAccount ( tip, ts ) ) return "an account of the transfer does not exist";
        w.note = Protection ( CompOf ( sip ) ) + " amount=" + Fmt ( "%d", amount );
        if ( !BankAccount::TransferMoney ( sip, ss, tip, ts, amount, P () ) ) return "the bank refused the transfer";
        return "";
    }

    case MISSION_REMOVECOMPUTER: {
        if ( !t ) return Fmt ( "target %s is not a computer", m->completionA );
        w.note = Protection ( t );
        t->databank.Format ();
        t->SetIsRunning ( false );
        t->CheckForSecurityBreaches ();                // shut down and wiped: "destroyed" news
        return "";
    }

    case MISSION_REMOVEUSER:
        if ( !Arrest ( m->completionA, NULL ) ) return Fmt ( "person '%s' does not exist", m->completionA );
        return "";

    case MISSION_FRAMEUSER: {
        const char *what = m->completionB ? m->completionB : "";
        const char *ip = m->completionC;
        w.note = what;
        if ( !game->GetWorld ()->GetPerson ( m->completionA ) ) return Fmt ( "person '%s' does not exist", m->completionA );
        if ( !strcmp ( what, "FINANCIAL" ) ) {
            Computer *bank = CompOf ( ip );
            if ( !bank ) return Fmt ( "bank %s is not a computer", ip ? ip : "" );
            AccessLog al;
            al.SetProperties ( &game->GetWorld ()->date, (char *) "1.2.3.4", (char *) "PLAYER", LOG_SUSPICIOUS );
            NewsGenerator::ComputerHacked ( bank, &al );
        }
        else if ( !strcmp ( what, "DESTROYALL" ) ) {
            Computer *c = CompOf ( ip );
            if ( !c ) return Fmt ( "target %s is not a computer", ip ? ip : "" );
            for ( int i = c->databank.GetDataSize () - 1; i >= 0; --i ) if ( c->databank.GetDataFile ( i ) ) c->databank.RemoveDataFile ( i );
            c->CheckForSecurityBreaches ();
        }
        return Arrest ( m->completionA, ip ) ? "" : "arrest failed";
    }

    case MISSION_TRACEUSER: {
        // the answer is on the screens: the access logs of the hacked machine name the intruder
        if ( !m->completionA || !game->GetWorld ()->GetPerson ( m->completionA ) )
            return Fmt ( "the person to trace ('%s') does not exist", m->completionA ? m->completionA : "" );
        if ( m->links.Size () > 0 ) {
            Computer *hacked = CompOf ( m->links.GetData ( 0 ) );
            if ( hacked ) {
                bool trail = false;
                for ( int i = 0; i < hacked->logbank.logs.Size (); ++i )
                    if ( hacked->logbank.logs.ValidIndex ( i ) && strcmp ( hacked->logbank.logs.GetData ( i )->fromname, m->completionA ) == 0 ) trail = true;
                if ( !trail ) return Fmt ( "no log naming %s on %s", m->completionA, hacked->name );
                w.note = Protection ( hacked );
            }
        }
        w.body = m->completionA;
        return "";
    }

    default:
        break;
    }

    if ( m->TYPE >= RI_MISSIONTYPE_BASE ) {            // B8 DNS zone edits: change the host record on the root server
        Computer *root = CompOf ( m->completionA );
        if ( !root ) root = game->GetWorld ()->GetComputer ( m->completionA );
        Record *rec = NULL;
        for ( int i = 0; root && i < root->recordbank.records.Size () && !rec; ++i ) {
            Record *r = root->recordbank.records.GetData ( i );
            char *n = r ? r->GetField ( (char *) RECORDBANK_NAME ) : NULL;
            if ( n && strcmp ( n, m->completionB ) == 0 ) rec = r;
        }
        if ( !rec ) return Fmt ( "host %s not found on %s", m->completionB, m->completionA );
        w.note = Protection ( root );
        rec->ChangeField ( (char *) "Address", m->completionC ? m->completionC : (char *) "0.0.0.0" );
        return "";
    }
    return Fmt ( "no work known for mission type %d", m->TYPE );
}

// One contract, start to finish. Returns "" on success, else the defect.
std::string RunContract ( Mission *m, std::string &detail, int &pay )
{
    pay = m->payment;
    bool mine = false;      // a later chain stage is handed to the player directly
    for ( int i = 0; i < P ()->missions.Size (); ++i ) if ( P ()->missions.GetData ( i ) == m ) mine = true;
    if ( !mine && !TakeFromBBS ( m ) ) return "the contract was not on the Uplink board";
    RiMissionsUpdate ();
    if ( getenv ( "RI_SWEEP_DEBUG" ) ) RiSmokeLog ( "missionsweep: after accept, chains open=%d", RiMissionChainCount () );
    int type = m->TYPE;

    // refused before the work (a mission whose check accepts nothing, or crashes, is a defect)
    bool refuseCheck = type != MISSION_TRACEUSER && type != MISSION_FINDDATA && type != MISSION_REMOVEUSER && type != MISSION_FRAMEUSER;
    // (destroy "ALL" and remove-computer are news-based: a wipe of the same machine by an earlier contract would already count)
    bool wipedBefore = false;
    {   // the world's news already says this machine was wiped or destroyed (an earlier contract in this run hit the same machine)
        CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
        for ( int i = 0; cu && m->completionA && i < cu->news.Size (); ++i ) {
            News *n = cu->news.GetData ( i );
            if ( n && n->data1 && ( n->NEWSTYPE == NEWS_TYPE_DELETED || n->NEWSTYPE == NEWS_TYPE_COMPUTERDESTROYED ) && !strcmp ( n->data1, m->completionA ) ) wipedBefore = true;
        }
    }
    for ( size_t i = 0; i < g_wiped.size (); ++i ) if ( g_wiped [i] == m->completionA ) wipedBefore = true;
    if ( m->TYPE == MISSION_REMOVECOMPUTER || ( m->TYPE == MISSION_DESTROYFILE && !strcmp ( m->completionB, "ALL" ) ) ) g_wiped.push_back ( m->completionA );
    if ( refuseCheck && m->TYPE != MISSION_CHANGEDATA && !wipedBefore ) {
        if ( Mail ( m, "", NULL ) ) return "the employer paid before any work was done";
    }

    if ( getenv ( "RI_SWEEP_DEBUG" ) ) RiSmokeLog ( "missionsweep: after refusal check, chains open=%d", RiMissionChainCount () );
    Work w;
    std::string why = DoWork ( m, w );
    if ( !why.empty () ) { delete w.attach; return why; }
    detail = w.note + ( w.needsDecrypter ? " needs-Decrypter" : "" );

    int before = P ()->GetBalance ();
    bool ok = Mail ( m, w.body, w.attach );
    delete w.attach;
    if ( !ok ) return "the employer refused the finished work";
    int got = P ()->GetBalance () - before;
    ForgetMission ( m );
    delete m;
    RiMissionsUpdate ();       // drops the finished contract's tracking now, so a new contract at the same address is not mistaken for it
    if ( got <= 0 ) return Fmt ( "completed but no payment arrived (%d)", got );
    detail += Fmt ( " paid=%d", got );
    return "";
}

void Note ( const std::string &kind, const std::string &result, const std::string &detail, int pay )
{
    Row r = { kind, result, detail, pay };
    g_rows.push_back ( r );
    if ( result == "PASS" ) ++g_pass; else if ( result == "FAIL" ) ++g_fail; else ++g_skip;
    RiSmokeLog ( "missionsweep: %-16s %-5s %s", kind.c_str (), result.c_str (), detail.c_str () );
}

int Repeat ()
{
    const char *e = getenv ( "RI_SWEEP_REPEAT" );
    int n = e ? atoi ( e ) : 3;
    return n < 1 ? 1 : n > 20 ? 20 : n;
}

void RunCase ( const Case &cs, int n )
{
    for ( int k = 0; k < n; ++k ) {
        Company *emp = NULL;
        Mission *m = Generate ( cs, emp );
        if ( !m ) { Note ( cs.name, "SKIP", "no contract of this kind could be generated in this world", 0 ); return; }
        std::string d, why;
        int pay = 0;
        std::string head = Fmt ( "%s employer=%s", m->description, emp ? emp->name : "?" );
        why = RunContract ( m, d, pay );
        if ( why.empty () ) Note ( cs.name, "PASS", d, pay );
        else Note ( cs.name, "FAIL", why + " | " + head + " | " + d, pay );
    }
}

void RunChain ( const char *id )
{
    const RiMissionChainDef *def = RiMissionGetTables ().FindChain ( id );
    if ( !def ) { Note ( std::string ( "chain:" ) + id, "FAIL", "chain is missing from the mission data", 0 ); return; }
    Company *employer = NULL;
    for ( int i = 0; i < 20 && !employer; ++i ) { Company *c = WorldGenerator::GetRandomCompany (); if ( c && strcmp ( c->name, "Uplink" ) != 0 ) employer = c; }
    Mission *cur = NULL;
    for ( int i = 0; i < 30 && !cur; ++i ) cur = RiMissionStartChain ( *def, employer, 1.0 );
    if ( !cur ) { Note ( std::string ( "chain:" ) + id, "SKIP", "no chain could be started in this world", 0 ); return; }
    RiSmokeLog ( "missionsweep: chain %s started, chains open=%d", id, RiMissionChainCount () );
    int total = (int) def->stages.size (), paidTotal = 0;
    std::string trail;
    for ( int stage = 1; stage <= total && cur; ++stage ) {
        std::string d;
        int pay = 0;
        char prefix [64];
        UtFormat ( prefix, sizeof ( prefix ), UT ( "missions.b6.chain.prefix", "Part {1} of {2}: " ), UtArg ( stage ), UtArg ( total ) );
        if ( strncmp ( cur->description, prefix, strlen ( prefix ) ) != 0 ) { Note ( std::string ( "chain:" ) + id, "FAIL", Fmt ( "stage %d is described as '%s'", stage, cur->description ), 0 ); return; }
        std::string why = RunContract ( cur, d, pay );
        RiSmokeLog ( "missionsweep: chain %s stage %d done, chains open=%d; %s", id, stage, RiMissionChainCount (), RiMissionBot ( "tracked" ).substr ( 0, 300 ).c_str () );
        if ( !why.empty () ) { Note ( std::string ( "chain:" ) + id, "FAIL", Fmt ( "stage %d/%d (%s): ", stage, total, def->stages [stage - 1].c_str () ) + why + " | " + d, pay ); return; }
        trail += Fmt ( "%s%s", trail.empty () ? "" : " > ", def->stages [stage - 1].c_str () );
        paidTotal += pay;
        cur = NULL;
        if ( stage < total ) {
            UtFormat ( prefix, sizeof ( prefix ), UT ( "missions.b6.chain.prefix", "Part {1} of {2}: " ), UtArg ( stage + 1 ), UtArg ( total ) );
            for ( int tries = 0; tries < 6 && !cur; ++tries ) {       // a stage that cannot be issued at once is retried on later updates
                RiMissionsUpdate ();
                for ( int i = 0; i < P ()->missions.Size (); ++i )
                    if ( strncmp ( P ()->missions.GetData ( i )->description, prefix, strlen ( prefix ) ) == 0 ) cur = P ()->missions.GetData ( i );
            }
            if ( !cur ) {
                std::string last;                // the employer's own explanation, if it sent one
                for ( int i = P ()->messages.Size () - 1; i >= 0 && last.empty (); --i ) {
                    Message *mm = P ()->messages.GetData ( i );
                    if ( mm && mm->GetSubject () && strstr ( mm->GetSubject (), "ontract" ) ) last = mm->GetSubject ();
                }
                RiSmokeLog ( "missionsweep: chains open=%d tracked=%d", RiMissionChainCount (), RiMissionTrackedCount () );
                for ( int i = P ()->messages.Size () - 1; i >= 0 && i > P ()->messages.Size () - 4; --i ) { Message *mm = P ()->messages.GetData ( i ); if ( mm ) RiSmokeLog ( "missionsweep: mail '%s' from %s", mm->GetSubject () ? mm->GetSubject () : "", mm->from ); }
                Note ( std::string ( "chain:" ) + id, "FAIL", Fmt ( "stage %d was not handed over after stage %d (%s)", stage + 1, stage, trail.c_str () ) + " mail: " + last, 0 );
                return;
            }
        }
    }
    Note ( std::string ( "chain:" ) + id, "PASS", trail + Fmt ( " | all %d stages finished and paid", total ), paidTotal );
}

void WriteReport ()
{
    std::string path = std::string ( RiSmokeOutDir () ) + "/missionsweep.txt";
    FILE *f = fopen ( path.c_str (), "wb" );
    if ( !f ) return;
    fprintf ( f, "kind|result|pay|detail\n" );
    for ( size_t i = 0; i < g_rows.size (); ++i ) fprintf ( f, "%s|%s|%d|%s\n", g_rows [i].kind.c_str (), g_rows [i].result.c_str (), g_rows [i].pay, g_rows [i].detail.c_str () );
    fprintf ( f, "summary|pass=%d fail=%d skip=%d\n", g_pass, g_fail, g_skip );
    fclose ( f );
}

int Stage ( int stage, std::string &, std::string &error )
{
    if ( stage == 0 ) {
        if ( RiMissionDataLoad () < 8 ) { error = "mission data did not load"; return -1; }
        P ()->rating.uplinkrating = 15;                // every contract is open to the sweep; the rating gate is not under test
        return 100;
    }
    if ( stage <= NCASES ) { RunCase ( kCases [stage - 1], Repeat () ); return 50; }
    if ( stage <= NCASES + NCHAINS ) { RunChain ( kChains [stage - NCASES - 1] ); return 50; }
    WriteReport ();
    RiSmokeLog ( "missionsweep: %d pass, %d fail, %d skipped (rows in missionsweep.txt)", g_pass, g_fail, g_skip );
    if ( g_fail > 0 ) {
        std::string first;
        for ( size_t i = 0; i < g_rows.size (); ++i ) if ( g_rows [i].result == "FAIL" ) { first = g_rows [i].kind + ": " + g_rows [i].detail; break; }
        error = Fmt ( "%d contract(s) cannot be finished; first: ", g_fail ) + first.substr ( 0, 300 );
        return -1;
    }
    return 0;
}

const RiSmokeMode kMode = { "missionsweep", Stage, NULL, NULL, 0, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
