// ReImagined: bot command "play" - a player-bot that plays a paid contract through the real screens and tools
// (docs/reimagined/BOT.md, "Real play"). One decision per "play step"; the script calls it every second or so while
// the game runs, so game time passes and the trace is live.
//
//   play start [hops]   take the best playable contract (buys Password_Breaker + Log_Deleter if the agent has none), build
//                       a bounce route of <hops> relays (default 5) and connect
//   play step           one decision: crack the login with the real tool, open the file server, copy or delete the file with
//                       the real tool, clear our logs with Log_Deleter, disconnect, mail the employer. Bails out (disconnects)
//                       when the trace has <= bail seconds left. Returns one status line
//   play auto           start a new attempt when idle, else step (what the timed session calls)
//   play set bail <s> | hops <n>
//   play stats          real-play results: attempts, paid, traced, bailed, failed, earned, per-phase seconds of the last run
//   play log            one line per finished attempt
//
// "Real" means: the screens, the Password_Breaker / File_Copier / File_Deleter / Log_Deleter tasks and their duration, and the
// live trace. The shortcuts are the shop (buy) and mailing the employer (a message is built instead of typed).
#include "stdafx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <string>
#include <vector>
#include <set>

#include "eclipse.h"
#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "world/computer/databank.h"
#include "reimagined/localization/localization.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "reimagined/bot/bot.h"

namespace {

enum Phase { IDLE, LOGIN, MENU, FILES, FILEWORK, TOADMIN, LOGSCREEN, LEAVE, PAYDAY, ENDED };
const char *PhaseName [] = { "idle", "login", "menu", "files", "filework", "admin", "logs", "leave", "payday", "ended" };

struct Attempt {
    std::string ip, file, employer, outcome;
    int type, pay, hops;
    long startSec, crackSec, fileSec, logSec, endSec; int fileSize;
    int traceLeftAtEnd;
    bool dirty;
};

struct State {
    Phase phase;
    Attempt cur;
    int stuck;
    Phase lastPhase;
    long lastSec; int bail, hops, skipLogsBelow, adopt;  // adopt: the next start uses the mission the time trial already took (reimagined/timetrial)
    int toolStage, homeSteps, logWait, retries; std::string pendingLog, lastHop, lastCode; std::set<int> baseline;
    std::vector<Attempt> done;
    int paid, traced, bailed, failed;
    long earned;
    State () : lastSec ( 0 ), phase ( IDLE ), stuck ( 0 ), lastPhase ( IDLE ), bail ( 8 ), hops ( 5 ), skipLogsBelow ( 20 ), adopt ( 0 ), toolStage ( 0 ), homeSteps ( 0 ), logWait ( 0 ), retries ( 0 ), paid ( 0 ), traced ( 0 ), bailed ( 0 ), failed ( 0 ), earned ( 0 ) {}
};
State S;

std::string X ( const std::string &c ) { return RiBotExecute ( c ); }

long GameSec ()
{
    Date &d = game->GetWorld ()->date;
    return ( (long) d.GetDay () * 24 + d.GetHour () ) * 3600L + d.GetMinute () * 60L + d.GetSecond ();
}

bool Has ( const char *name ) { return EclGetButton ( (char *) name ) != NULL; }

// First button whose name starts with prefix, or ""
std::string FindPrefix ( const char *prefix )
{
    size_t n = strlen ( prefix );
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( b && b->name && strncmp ( b->name, prefix, n ) == 0 ) return b->name;
    }
    return "";
}

std::string Caption ( const char *name ) { Button *b = EclGetButton ( (char *) name ); return b && b->caption ? b->caption : ""; }

int Field ( const std::string &text, const char *key, int dflt )
{
    std::string k = std::string ( key ) + "=";
    size_t p = 0;
    while ( ( p = text.find ( k, p ) ) != std::string::npos ) {
        if ( p == 0 || text [p - 1] == '\n' || text [p - 1] == '|' || text [p - 1] == ' ' ) return atoi ( text.c_str () + p + k.size () );
        p += k.size ();
    }
    return dflt;
}

void Trace ( const std::string &line )     // a log for iterating on the screens; not the report
{
    const char *dir = getenv ( "UPLINK_BOT_DIR" );
    if ( !dir ) return;
    FILE *f = fopen ( ( std::string ( dir ) + "/play-trace.txt" ).c_str (), "ab" );
    if ( f ) { fprintf ( f, "%s\n", line.c_str () ); fclose ( f ); }
}

void Finish ( const std::string &outcome )
{
    S.cur.outcome = outcome;
    S.cur.endSec = GameSec ();
    std::string t = X ( "trace" );
    S.cur.traceLeftAtEnd = Field ( t, "remaining_seconds", -1 );
    if ( outcome == "paid" ) { ++S.paid; S.earned += S.cur.pay; }
    else if ( outcome == "traced" ) ++S.traced;
    else if ( outcome == "bailed" ) ++S.bailed;
    else ++S.failed;
    S.done.push_back ( S.cur );
    Trace ( "FINISH " + S.cur.ip + " " + outcome + " type=" + std::string ( S.cur.type == MISSION_STEALFILE ? "steal" : "destroy" ) );
    S.phase = ENDED;
}

// Drops the connection the way the world map's Connect button does, then closes the "terminated" screen.
void Disconnect ()
{
    if ( Has ( "worldmap_connect" ) ) X ( "click worldmap_connect" );
}

bool Connected () { return game->GetWorld ()->GetPlayer ()->IsConnected (); }

// Mail the employer the finished work (file attached for a steal); the mission check pays out.
bool Mail ( int &paid )
{
    Player *p = game->GetWorld ()->GetPlayer ();
    for ( int i = 0; i < p->missions.Size (); ++i ) {
        Mission *m = p->missions.GetData ( i );
        if ( !m || S.cur.ip != m->completionA || S.cur.file != m->completionB ) continue;
        Message *msg = new Message ();
        msg->SetTo ( m->contact ); msg->SetFrom ( (char *) "PLAYER" ); msg->SetSubject ( (char *) "done" ); msg->SetBody ( (char *) m->description );
        if ( m->TYPE == MISSION_STEALFILE ) {
            Data *have = p->gateway.databank.GetData ( (char *) S.cur.file.c_str () );
            if ( have ) msg->AttachData ( new Data ( have ) );
        }
        int before = p->GetBalance ();
        bool ok = MissionGenerator::IsMissionComplete ( m, p, msg );
        delete msg;
        if ( !ok ) return false;
        for ( int k = 0; k < p->missions.Size (); ++k ) if ( p->missions.GetData ( k ) == m ) { p->missions.RemoveData ( k ); break; }
        delete m;
        paid = p->GetBalance () - before;
        return true;
    }
    return false;
}

std::string Start ()
{
    Player *p = game->GetWorld ()->GetPlayer ();
    if ( S.phase != IDLE && S.phase != ENDED ) return "error: an attempt is running (play step)\n";
    if ( Connected () ) return "error: disconnect first\n";
    if ( !Has ( "linksscreen_link 0" ) ) {
        S.homeSteps = 0;
        std::string ok = FindPrefix ( "disconnectedscreen_click" ); if ( !ok.empty () ) X ( "click " + ok );
        return "waiting for the home screen (links)\n";
    }
    if ( ++S.homeSteps < 5 ) return "waiting for the first-run dialogs to finish\n";   // the tutorial question arrives a few seconds late
    if ( !p->gateway.databank.GetData ( (char *) "Password_Breaker" ) ) { std::string r = X ( "buy Password_Breaker 1" ); if ( r.compare ( 0, 5, "error" ) == 0 ) return "error: cannot buy Password_Breaker: " + r; }
    if ( !p->gateway.databank.GetData ( (char *) "Log_Deleter" ) ) { std::string r = X ( "buy Log_Deleter 1" ); if ( r.compare ( 0, 5, "error" ) == 0 ) return "error: cannot buy Log_Deleter: " + r; }
    std::string t;
    int idx = -1;
    if ( S.adopt && p->missions.Size () > 0 ) { idx = p->missions.Size () - 1; S.adopt = 0; }   // the time trial took it already
    else {
        t = X ( "job take real" );      // ReImagined: only targets the starting tools can open (a person at this rating picks those too)
        if ( t.compare ( 0, 5, "error" ) == 0 ) return t;
        idx = Field ( t, "index", -1 );
    }
    if ( idx < 0 || idx >= p->missions.Size () ) return "error: no mission index\n";
    Mission *m = p->missions.GetData ( idx );
    S.cur = Attempt (); S.cur.dirty = false;
    S.cur.ip = m->completionA; S.cur.file = m->completionB; S.cur.employer = m->employer; S.cur.type = m->TYPE; S.cur.pay = m->payment;
    S.cur.hops = S.hops; S.cur.startSec = S.cur.crackSec = S.cur.fileSec = S.cur.logSec = S.cur.endSec = GameSec (); S.cur.traceLeftAtEnd = -1; S.cur.fileSize = -1;
    char cmd [128]; snprintf ( cmd, sizeof ( cmd ), "route %s %d", S.cur.ip.c_str (), S.hops );
    std::string r = X ( cmd );
    S.baseline.clear ();
    { std::string lg = X ( "logs" ); for ( size_t pos = 0; pos < lg.size (); ) { size_t nl = lg.find ( '\n', pos ); if ( nl == std::string::npos ) nl = lg.size (); if ( nl > pos && isdigit ( (unsigned char) lg [pos] ) ) S.baseline.insert ( atoi ( lg.c_str () + pos ) ); pos = nl + 1; } }
    S.phase = LOGIN; S.stuck = 0; S.toolStage = 0; S.logWait = 0; S.retries = 0; S.lastHop = ""; S.lastCode = "";
    Trace ( "START " + S.cur.ip + " file=" + S.cur.file + " " + r );
    return "started " + S.cur.ip + " " + S.cur.file + " " + r;
}

std::string Step ()
{
    if ( S.phase == IDLE || S.phase == ENDED ) return "idle\n";
    Player *p = game->GetWorld ()->GetPlayer ();
    RiBotLedgerSampleHeat ();
    std::string tr = X ( "trace" );
    int left = Field ( tr, "remaining_seconds", -1 );
    char head [160];
    snprintf ( head, sizeof ( head ), "phase=%s trace=%d left=%d ", PhaseName [S.phase], Field ( tr, "trace", 0 ), left );

    // dropped by the game (trace landed) or already gone
    if ( !Connected () && S.phase != PAYDAY && S.phase != LEAVE ) {
        std::string ok = FindPrefix ( "disconnectedscreen_click" );
        if ( !ok.empty () ) X ( "click " + ok );
        Finish ( "traced" );
        return std::string ( head ) + "outcome=traced\n";
    }
    if ( Field ( tr, "trace", 0 ) == 1 && left >= 0 && left <= S.bail && S.phase != PAYDAY && S.phase != LEAVE ) {
        Disconnect ();
        std::string ok = FindPrefix ( "disconnectedscreen_click" ); if ( !ok.empty () ) X ( "click " + ok );
        Finish ( "bailed" );
        return std::string ( head ) + "outcome=bailed\n";
    }
    if ( S.phase == S.lastPhase ) { if ( GameSec () != S.lastSec ) { ++S.stuck; S.lastSec = GameSec (); } } else { S.stuck = 0; S.lastPhase = S.phase; S.lastSec = GameSec (); }      // ReImagined: stuck counts game seconds, so a faster driver is not 'stuck'
    if ( S.stuck > 60 ) {
        std::string names; int n = 0;
        for ( int i = 0; i < EclGetNumButtons () && n < 12; ++i ) { Button *b = EclGetButtonAtIndex ( i ); if ( b && b->name && strncmp ( b->name, "hud_", 4 ) && strncmp ( b->name, "ri_", 3 ) ) { names += std::string ( b->name ) + ";"; ++n; } }
        Disconnect ();
        Finish ( "failed: stuck in " + std::string ( PhaseName [S.phase] ) + " [" + names + "]" );
        Trace ( "STUCK " + names );
        return std::string ( head ) + "outcome=failed stuck\n";
    }

    const std::string &ip = S.cur.ip;
    switch ( S.phase ) {
    case LOGIN: {
        bool tool = !FindPrefix ( "passwordbreaker " ).empty ();
        const char *codeBox = Has ( "useridscreen_code" ) ? "useridscreen_code" : Has ( "passwordscreen_password" ) ? "passwordscreen_password" : NULL;
        if ( FindPrefix ( "menuscreentext" ) != "" ) { S.cur.crackSec = GameSec (); S.phase = MENU; { VLocation *tv = game->GetWorld ()->GetVLocation ( (char *) S.cur.ip.c_str () ); if ( tv && tv->GetComputer () ) RiBotLedgerHacked ( tv->GetComputer ()->companyname ); } return std::string ( head ) + "logged in\n"; }
        if ( !codeBox ) {
            Trace ( "LOGIN unknown screen, buttons: " + X ( "list" ).substr ( 0, 400 ) );
            std::string names; for ( int i = 0; i < EclGetNumButtons () && names.size () < 260; ++i ) { Button *b = EclGetButtonAtIndex ( i ); if ( b && b->name && strncmp ( b->name, "hud_", 4 ) && strncmp ( b->name, "ri_", 3 ) && strncmp ( b->name, "svb_", 4 ) && strncmp ( b->name, "worldmap", 8 ) ) names += std::string ( b->name ) + ";"; }
            ComputerScreen *cs = game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
            char oid [48]; snprintf ( oid, sizeof ( oid ), "screen oid=%d", cs ? cs->GetOBJECTID () : -1 );
            if ( ++S.logWait > 4 ) {       // a screen the bot has no tool for (for example a Security v2 lock, oid 2400+): give up and say which
                Disconnect (); std::string ok = FindPrefix ( "disconnectedscreen_click" ); if ( !ok.empty () ) X ( "click " + ok );
                Finish ( std::string ( "failed: blocked by a screen the starting tools cannot pass (" ) + oid + ")" );
                return std::string ( head ) + "outcome=failed blocked " + oid + "\n";
            }
            return std::string ( head ) + "waiting for a login screen [" + names + "] " + oid + "\n";
        }
        if ( S.toolStage == 3 ) {
            if ( Caption ( "useridscreen_message" ).find ( "Invalid" ) != std::string::npos ) { std::string why = "failed: login refused (name [" + Caption ( "useridscreen_name" ) + "] code [" + Caption ( "useridscreen_code" ) + "] records " + X ( "peek " + ip ).substr ( 0, 120 ) + ")"; Disconnect (); Finish ( why ); return std::string ( head ) + "outcome=failed login\n"; }
            if ( ++S.logWait > 3 ) { S.logWait = 0; S.toolStage = 0; X ( "click useridscreen_proceed" ); return std::string ( head ) + "login did not advance: trying again\n"; }
            return std::string ( head ) + "waiting for the login\n";
        }
        // tool stage: 0 nothing run, 1 window opening, 2 aimed at the code box (cracking), then the box is filled and the window closes
        if ( S.toolStage == 1 && tool ) { X ( std::string ( "click " ) + codeBox ); S.toolStage = 2; return std::string ( head ) + "aimed Password_Breaker\n"; }
        if ( S.toolStage == 2 && tool ) return std::string ( head ) + "cracking\n";
        if ( S.toolStage == 1 && !tool ) { if ( ++S.logWait > 25 ) { S.toolStage = 0; S.logWait = 0; } else return std::string ( head ) + "waiting for the Password_Breaker window\n"; }      // ReImagined: a fast driver must not read the half-filled box
        if ( S.toolStage == 0 ) {
            if ( Has ( "useridscreen_name" ) && Caption ( "useridscreen_name" ).empty () ) { std::string c = X ( "click useridscreen_name" ); X ( "type admin" ); return std::string ( head ) + "typed admin (" + c.substr ( 0, 60 ) + ") now [" + Caption ( "useridscreen_name" ) + "]\n"; }
            if ( Caption ( codeBox ).empty () ) { X ( "run Password_Breaker" ); S.toolStage = 1; return std::string ( head ) + "started Password_Breaker\n"; }
        }
        // window closed: if the box is still empty the tool gave up, so start it again (twice at most) instead of logging in blind
        if ( Caption ( codeBox ).empty () && S.toolStage == 2 ) { S.toolStage = 0; if ( ++S.retries > 2 ) { Disconnect (); Finish ( "failed: Password_Breaker did not fill the code" ); return std::string ( head ) + "outcome=failed breaker\n"; } return std::string ( head ) + "breaker closed with an empty box: again\n"; }
        // window closed with the box filled: the code is revealed letter by letter after the tool's window is gone, so
        // wait until the box stops changing (clicking Proceed on "co" is refused as an invalid login)
        { std::string now = Caption ( codeBox ); if ( now != S.lastCode ) { S.lastCode = now; return std::string ( head ) + "code still appearing [" + now + "]\n"; } }
        // window closed with the box filled: log in
        if ( S.toolStage != 2 ) return std::string ( head ) + "waiting for the breaker\n";
        X ( Has ( "useridscreen_proceed" ) ? "click useridscreen_proceed" : "click passwordscreen_proceed" );
        S.toolStage = 3;
        if ( Caption ( "useridscreen_message" ).find ( "Invalid" ) != std::string::npos ) { std::string why = "failed: login refused (name [" + Caption ( "useridscreen_name" ) + "] code [" + Caption ( "useridscreen_code" ) + "] records " + X ( "peek " + ip ).substr ( 0, 120 ) + ")"; Disconnect (); Finish ( why ); return std::string ( head ) + "outcome=failed login\n"; }
        return std::string ( head ) + "proceed\n";
    }
    case MENU: {
        // the menu row captioned "File Server"
        for ( int i = 0; i < EclGetNumButtons (); ++i ) {
            Button *b = EclGetButtonAtIndex ( i );
            if ( b && b->name && strncmp ( b->name, "menuscreentext", 14 ) == 0 && b->caption && strstr ( b->caption, "File Server" ) ) { X ( std::string ( "click " ) + b->name ); S.phase = FILES; return std::string ( head ) + "opened file server\n"; }
        }
        return std::string ( head ) + "no File Server entry\n";
    }
    case FILES: case FILEWORK: {
        if ( Has ( "fileserverscreen_scroll" ) || !FindPrefix ( "fileserverscreen_file" ).empty () ) {
            std::string files = X ( "files" );
            int offset = Field ( files, "offset", 0 ), row = -1;
            size_t pos = 0;
            while ( ( pos = files.find ( "row=", pos ) ) != std::string::npos ) {
                int r = atoi ( files.c_str () + pos + 4 );
                size_t a = files.find ( '|', pos ), b = a == std::string::npos ? a : files.find ( '|', a + 1 ), c = b == std::string::npos ? b : files.find ( '|', b + 1 );
                if ( c != std::string::npos && files.substr ( b + 1, c - b - 1 ) == S.cur.file ) { row = r; break; }
                pos += 4;
            }
            if ( S.cur.fileSize < 0 && row >= 0 ) { size_t sp = files.find ( "size=", files.find ( S.cur.file ) ); if ( sp != std::string::npos ) S.cur.fileSize = atoi ( files.c_str () + sp + 5 ); }      // ReImagined: logged so file size vs trace time is visible
            if ( S.phase == FILEWORK ) {
                bool gone = row < 0, onGate = p->gateway.databank.GetData ( (char *) S.cur.file.c_str () ) != NULL;
                std::string tool = FindPrefix ( S.cur.type == MISSION_STEALFILE ? "filecopier_title " : "filedeleter_title " );
                if ( ( S.cur.type == MISSION_DESTROYFILE && gone ) || ( S.cur.type == MISSION_STEALFILE && onGate ) ) { /* ReImagined: File_Copier stays open after a finished copy; the file on the gateway is the proof */ S.cur.fileSec = GameSec (); S.phase = TOADMIN; S.toolStage = 0; return std::string ( head ) + "file done\n"; }
                if ( S.toolStage == 1 ) {                            // the tool follows the mouse: click the file's row to start it
                    // ReImagined: the list may have moved since the row was picked: bring the row back into view first
                    if ( row - offset < 0 ) { X ( "click scrollup fileserverscreen_scroll" ); return std::string ( head ) + "scrolling up to the file\n"; }
                    { char vis [64]; snprintf ( vis, sizeof ( vis ), "fileserverscreen_file %d", row - offset ); if ( !Has ( vis ) ) { X ( "click scrolldown fileserverscreen_scroll" ); return std::string ( head ) + "scrolling down to the file\n"; } }
                    char nm [64]; snprintf ( nm, sizeof ( nm ), "fileserverscreen_file %d", row - offset );
                    std::string cr = X ( std::string ( "click " ) + nm ); if ( cr.compare ( 0, 5, "error" ) == 0 ) return std::string ( head ) + "could not aim the file tool: " + cr; S.toolStage = 2; return std::string ( head ) + "aimed the file tool\n";      // ReImagined: a click that fails (a window over the row) is tried again, not counted as aimed
                }
                // the download is done: File_Copier now waits for a memory slot to put the file in (a person clicks a free block on the
                // Memory screen; without this the copy never finishes). Auto placement, as clicking a free block does.
                if ( !tool.empty () && S.cur.type == MISSION_STEALFILE ) {
                    std::string prog = FindPrefix ( "filecopier_progress " );
                    if ( !prog.empty () && Caption ( prog.c_str () ) == UT ( "taskmgr.filecopier.select_memory_slot", "Select memory slot" ) ) {
                        game->GetInterface ()->GetTaskManager ()->SetProgramTarget ( &p->gateway.databank, (char *) "memory_block 0", -1 );
                        return std::string ( head ) + "picked a memory slot\n";
                    }
                }
                if ( !tool.empty () ) { char sz [32]; snprintf ( sz, sizeof ( sz ), "tool working (file %d GQ)", S.cur.fileSize ); std::string pg = FindPrefix ( "filecopier_progress " ); return std::string ( head ) + sz + ( pg.empty () ? "" : " [" + Caption ( pg.c_str () ) + "]" ) + "\n"; }      // ReImagined: the copier's own caption shows where it waits
                if ( S.toolStage == 2 && ++S.stuck < 4 ) return std::string ( head ) + "waiting for the tool window\n";
                S.phase = FILES;      // tool closed without finishing: try again
            }
            if ( row < 0 ) { Disconnect (); Finish ( "failed: file not on the server" ); return std::string ( head ) + "outcome=failed nofile\n"; }
            int btn = row - offset;
            if ( btn < 0 ) { X ( "click scrollup fileserverscreen_scroll" ); return std::string ( head ) + "scrolling up\n"; }
            char name [64]; snprintf ( name, sizeof ( name ), "fileserverscreen_file %d", btn );
            if ( !Has ( name ) || X ( std::string ( "click " ) + name ).compare ( 0, 5, "error" ) == 0 ) { X ( "click scrolldown fileserverscreen_scroll" ); return std::string ( head ) + "scrolling down\n"; }      // ReImagined: one scroll click per step, the row is looked up again each time (a fixed run of clicks overshot the file)
            X ( S.cur.type == MISSION_STEALFILE ? "run File_Copier" : "run File_Deleter" );
            S.phase = FILEWORK; S.toolStage = 1;
            return std::string ( head ) + "started the file tool\n";
        }
        return std::string ( head ) + "no file server screen\n";
    }
    case TOADMIN: {
        if ( Field ( tr, "trace", 0 ) == 1 && left >= 0 && left <= S.skipLogsBelow ) { S.cur.logSec = GameSec (); S.cur.dirty = true; S.phase = LEAVE; return std::string ( head ) + "trace too close: leaving without clearing logs\n"; }
        // finished tool windows stay open: close them, then the file server, then Admin from the menu
        const char *closers [] = { "filedeleter_close ", "filecopier_close ", "logdeleter_close " };
        for ( size_t k = 0; k < 3; ++k ) { std::string c = FindPrefix ( closers [k] ); if ( !c.empty () ) { X ( "click " + c ); return std::string ( head ) + "closed a tool window\n"; } }
        std::string close = FindPrefix ( "fileserverscreen_click" );
        if ( !close.empty () ) { X ( "click " + close ); return std::string ( head ) + "closed file server\n"; }
        for ( int i = 0; i < EclGetNumButtons (); ++i ) {
            Button *b = EclGetButtonAtIndex ( i );
            if ( b && b->name && strncmp ( b->name, "menuscreentext", 14 ) == 0 && b->caption && strcmp ( b->caption, "Admin" ) == 0 ) {
                std::string nm = b->name;
                X ( "click " + nm );
                S.phase = LOGSCREEN; S.toolStage = 0;
                return std::string ( head ) + "opened Admin\n";
            }
        }
        return std::string ( head ) + "no Admin entry in the menu\n";
    }
    case LOGSCREEN: {
        if ( Field ( tr, "trace", 0 ) == 1 && left >= 0 && left <= S.skipLogsBelow ) { S.cur.logSec = GameSec (); S.cur.dirty = true; S.phase = LEAVE; return std::string ( head ) + "trace too close: leaving without clearing logs\n"; }
        // admin menu: follow the entry that has Log in its caption
        for ( int i = 0; i < EclGetNumButtons (); ++i ) {
            Button *b = EclGetButtonAtIndex ( i );
            if ( b && b->name && strncmp ( b->name, "menuscreentext", 14 ) == 0 && b->caption && strstr ( b->caption, "og" ) ) { std::string nm = b->name; X ( "click " + nm ); return std::string ( head ) + "opened logs\n"; }
        }
        std::string tool = FindPrefix ( "logdeleter_title " );
        if ( S.toolStage == 1 && !S.pendingLog.empty () ) { X ( "click " + S.pendingLog ); S.toolStage = 2; return std::string ( head ) + "aimed Log_Deleter\n"; }
        if ( !tool.empty () ) {
            // ReImagined: a finished Log_Deleter stays open on "Finished" (like File_Copier). Waiting for it to go away stuck the
            // bot in the log phase until the 60 s watchdog failed the job: close it and go on with the next log.
            std::string prog = FindPrefix ( "logdeleter_progress " );
            if ( !prog.empty () && Caption ( prog.c_str () ) == UT ( "taskmgr.logdeleter.finished", "Finished" ) ) {
                std::string c = FindPrefix ( "logdeleter_close " );
                if ( !c.empty () ) { X ( "click " + c ); S.toolStage = 0; return std::string ( head ) + "closed the finished Log_Deleter\n"; }
            }
            return std::string ( head ) + "Log_Deleter working\n";
        }
        if ( FindPrefix ( "logscreen_log " ).empty () ) {
            Trace ( "LOGSCREEN no log rows, buttons: " + X ( "list" ) );
            if ( ++S.logWait > 8 ) { S.cur.logSec = GameSec (); S.phase = LEAVE; return std::string ( head ) + "no logs screen; leaving\n"; }
            return std::string ( head ) + "waiting for the logs screen\n";
        }
        S.toolStage = 0;
        std::string cur = X ( "logs" );
        // rows: our own entries come from the route's last hop or mention the player; pick the first not yet deleted
        int idx = -1;
        for ( size_t pos = 0; pos < cur.size (); ) {
            size_t nl = cur.find ( '\n', pos ); if ( nl == std::string::npos ) nl = cur.size ();
            std::string line = cur.substr ( pos, nl - pos ); pos = nl + 1;
            if ( line.find ( "deleted" ) != std::string::npos ) continue;
            int li = atoi ( line.c_str () );
            if ( S.baseline.count ( li ) ) continue;       // there before we connected: not ours
            idx = li; break;
        }
        if ( idx < 0 ) { S.cur.logSec = GameSec (); S.phase = LEAVE; return std::string ( head ) + "logs clear\n"; }
        char name [64]; snprintf ( name, sizeof ( name ), "logscreen_log %d", idx );
        if ( !Has ( name ) ) { S.cur.logSec = GameSec (); S.phase = LEAVE; return std::string ( head ) + "log not on screen; leaving\n"; }
        X ( "run Log_Deleter" ); S.toolStage = 1; S.pendingLog = name;
        return std::string ( head ) + "started Log_Deleter\n";
    }
    case LEAVE: {
        if ( Connected () ) Disconnect ();
        std::string ok = FindPrefix ( "disconnectedscreen_click" ); if ( !ok.empty () ) X ( "click " + ok );
        if ( !Connected () ) { S.phase = PAYDAY; }
        return std::string ( head ) + "disconnected\n";
    }
    case PAYDAY: {
        int paid = 0;
        std::string ok = FindPrefix ( "disconnectedscreen_click" ); if ( !ok.empty () ) X ( "click " + ok );
        if ( Mail ( paid ) ) { S.cur.pay = paid > 0 ? paid : S.cur.pay; { VLocation *tv = game->GetWorld ()->GetVLocation ( (char *) S.cur.ip.c_str () ); RiBotLedgerJob ( S.cur.employer.c_str (), tv && tv->GetComputer () ? tv->GetComputer ()->companyname : "", S.cur.pay, "play" ); } Finish ( "paid" ); return std::string ( head ) + "outcome=paid pay=" + std::to_string ( S.cur.pay ) + "\n"; }
        Finish ( "failed: employer did not accept the job" );
        return std::string ( head ) + "outcome=failed mail\n";
    }
    default: break;
    }
    return "idle\n";
}

std::string Stats ()
{
    char buf [512];
    snprintf ( buf, sizeof ( buf ), "attempts=%d paid=%d traced=%d bailed=%d failed=%d earned=%ld\n", (int) S.done.size (), S.paid, S.traced, S.bailed, S.failed, S.earned );
    std::string out = buf;
    if ( !S.done.empty () ) {
        const Attempt &a = S.done.back ();
        snprintf ( buf, sizeof ( buf ), "last=%s crack_s=%ld file_s=%ld logs_s=%ld total_s=%ld trace_left_at_end=%d hops=%d\n", a.outcome.c_str (), a.crackSec - a.startSec, a.fileSec - a.crackSec, a.logSec - a.fileSec, a.endSec - a.startSec, a.traceLeftAtEnd, a.hops );
        out += buf;
    }
    return out;
}

std::string Log ()
{
    std::string out;
    for ( size_t i = 0; i < S.done.size (); ++i ) {
        const Attempt &a = S.done [i];
        char buf [400];
        snprintf ( buf, sizeof ( buf ), "%d|%s|%s|pay=%d|hops=%d|crack_s=%ld|file_s=%ld|logs_s=%ld|total_s=%ld|trace_left=%d|%s|%s\n", (int) i, a.outcome.c_str (), a.employer.c_str (), a.pay, a.hops,
                  a.crackSec - a.startSec, a.fileSec - a.crackSec, a.logSec - a.fileSec, a.endSec - a.startSec, a.traceLeftAtEnd, a.type == MISSION_STEALFILE ? "steal" : "destroy", a.dirty ? "logs-left" : "logs-clean" );
        out += buf;
    }
    return out.empty () ? "none\n" : out;
}

// The first-run screens (gateway location, welcome, tutorial question) that a new agent has to click through.
bool DismissIntro ()
{
    static const char *names [] = { "nearestgateway_location 0", "continue 34 6 234.773.0.666", "okbutton 7 0 127.0.0.1", "ri_c6_ask_later", "dontruntutorial 0 0 127.0.0.1" };
    for ( size_t i = 0; i < sizeof ( names ) / sizeof ( names [0] ); ++i ) if ( Has ( names [i] ) ) { X ( std::string ( "click " ) + names [i] ); return true; }
    return false;
}

std::string BotPlay ( const std::string &args )
{
    if ( !game || !game->IsRunning () || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return "error: no game running\n";
    size_t sp = args.find ( ' ' );
    std::string sub = args.substr ( 0, sp ), rest = sp == std::string::npos ? "" : args.substr ( sp + 1 );
    if ( sub == "start" ) { if ( !rest.empty () ) S.hops = atoi ( rest.c_str () ); return Start (); }
    if ( sub == "step" ) { if ( DismissIntro () ) return "intro\n"; return Step (); }
    if ( sub == "auto" ) {
        if ( DismissIntro () ) return "intro\n";
        if ( S.phase == IDLE || S.phase == ENDED ) {
            if ( Has ( "disconnectedscreen_click 0 127.0.0.1" ) ) X ( "click disconnectedscreen_click 0 127.0.0.1" );
            return Start ();
        }
        return Step ();
    }
    if ( sub == "set" ) {
        char k [16]; int v = 0;
        if ( sscanf ( rest.c_str (), "%15s %d", k, &v ) == 2 ) { if ( !strcmp ( k, "bail" ) ) S.bail = v; else if ( !strcmp ( k, "hops" ) ) S.hops = v; else if ( !strcmp ( k, "skiplogs" ) ) S.skipLogsBelow = v; else if ( !strcmp ( k, "adopt" ) ) S.adopt = v; else return "error: set bail|hops|skiplogs <n>\n"; return "ok\n"; }
        return "error: set bail|hops <n>\n";
    }
    if ( sub == "stats" ) return Stats ();
    if ( sub == "log" ) return Log ();
    return "play start [hops]|step|auto|set bail|hops <n>|stats|log   (real play: real screens, tools and trace)\n";
}

struct PlayRegistrar { PlayRegistrar () { RiBotRegisterCommand ( "play", BotPlay ); } };
static PlayRegistrar g_play;

} // namespace
