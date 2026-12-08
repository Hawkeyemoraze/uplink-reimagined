// ReImagined: "time trial" - drops a player (or the bot) straight into the moment the real-play bot faces on a day-one job:
// a fresh agent with the starting tools, connected through the bot's bounce route to the job's target, sitting at the login
// screen, with the trace live and the game at normal speed. Records timestamps and writes a short result file so a human run
// and a bot run line up side by side (docs/reimagined/TIMETRIAL.md).
//
//   uplink.exe --timetrial[=<relays>] [--seed=<n>] [--who=human|bot]   (UPLINK_SEED also works) launch from the login menu;
//   the bot run is the same launch, driven by tools\timetrial.ps1 (it only adds "play step" calls)
//   bot: timetrial setup [hops=<n>] [seed=<n>] [who=human|bot] | status | result | reset
//
// The setup is the bot's own: it calls "play auto" (buy Password_Breaker + Log_Deleter, take the best playable contract, route
// with <relays> relays, connect), so the world, job, route and trace settings are the same as a bot run on the same seed.
// The recorder is passive and runs on a 100 ms timer for both players; it never touches the game.
#include "stdafx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "options/options.h"
#include "game/game.h"
#include "game/data/data.h"
#include "mainmenu/mainmenu.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/company/mission.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "reimagined/bot/bot.h"
#include "reimagined/localization/localization.h"
#include "reimagined/smoketest/smoketest.h"

namespace {

enum State { OFF, WAIT_MENU, NEWAGENT, SETUP, ARMED, DONE };
const char *StateName [] = { "off", "wait_menu", "newagent", "setup", "armed", "done" };

struct Run {
    State state;
    std::string who;                 // human | bot
    int hops, seed;
    std::string ip, company, file, employer;
    int size, pay;
    // wall-clock ms since armed (-1 = not happened), game seconds at the same moments
    double tArmed;
    double t [12]; long g [12]; int left [12];
    std::string outcome;
    int setupSteps, tick, armedTick, menuTick;
    long gArmed;
    int lastLeft;
    std::string lastTrace;
    std::vector<std::string> hopLog; int lastProgress;
    Run () : state ( OFF ), hops ( 5 ), seed ( 0 ), size ( 0 ), pay ( 0 ), tArmed ( 0 ), setupSteps ( 0 ), tick ( 0 ), armedTick ( 0 ), menuTick ( 0 ), gArmed ( 0 ), lastLeft ( -1 ), lastProgress ( 0 ) { Clear (); }
    void Clear () { for ( int i = 0; i < 12; ++i ) { t [i] = -1; g [i] = -1; left [i] = -1; } }
};
Run R;

// event slots
enum { E_TRACE, E_CRACK_START, E_CRACK_END, E_LOGIN, E_COPY_START, E_COPY_END, E_END, E_PUZZLE_START, E_PUZZLE_END, E_COUNT };
const char *EventName [] = { "trace_start", "crack_start", "crack_end", "login", "copy_start", "copy_end", "end", "puzzle_start", "puzzle_end" };

std::string X ( const std::string &c ) { return RiBotExecute ( c ); }

long GameSec ()
{
    Date &d = game->GetWorld ()->date;
    return ( (long) d.GetDay () * 24 + d.GetHour () ) * 3600L + d.GetMinute () * 60L + d.GetSecond ();
}

int Field ( const std::string &text, const char *key, int dflt )
{
    std::string k = std::string ( key ) + "=";
    size_t p = 0;
    while ( ( p = text.find ( k, p ) ) != std::string::npos ) {
        if ( p == 0 || text [p - 1] == '\n' || text [p - 1] == ' ' ) return atoi ( text.c_str () + p + k.size () );
        p += k.size ();
    }
    return dflt;
}

bool HasPrefix ( const char *prefix )
{
    size_t n = strlen ( prefix );
    for ( int i = 0; i < EclGetNumButtons (); ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( b && b->name && strncmp ( b->name, prefix, n ) == 0 ) return true;
    }
    return false;
}

std::string Caption ( const char *name ) { Button *b = EclGetButton ( (char *) name ); return b && b->caption ? b->caption : ""; }

Player *ThePlayer () { return game && game->IsRunning () && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL; }

// Clock zero: the moment cracking begins. Password_Breaker starts the trace when it is aimed at the login box, which can be
// well after its window opens (a person has to find the box); the bot aims at once. Without a trace (no monitor) it is the window.
double Base ()
{
    return R.t [E_TRACE] >= 0 ? R.t [E_TRACE] : R.t [E_CRACK_START] >= 0 ? R.t [E_CRACK_START] : -1;
}

// ---- on-screen briefing -------------------------------------------------------------------------------------------
const int LINES = 4;
void NoteName ( int i, char *out ) { snprintf ( out, 24, "ri_tt_line %d", i ); }

void NoteSet ( int i, const std::string &text )
{
    char n [24]; NoteName ( i, n );
    Button *b = EclGetButton ( n );
    if ( b && text != ( b->caption ? b->caption : "" ) ) { b->SetCaption ( (char *) text.c_str () ); EclDirtyButton ( n ); }
}

static void RunTool ( Button *b )
{
    const char *tool = strstr ( b->name, "ri_tt_run 0" ) ? "Password_Breaker" : "File_Copier";
    std::string r = X ( std::string ( "run " ) + tool );
    if ( r.compare ( 0, 5, "error" ) == 0 ) printf ( "[timetrial] cannot start %s: %s", tool, r.c_str () );
    fflush ( stdout );
}

void NoteShow ()
{
    int sw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int w = sw * 62 / 100, x = ( sw - w ) / 2, y = 30;
    for ( int i = 0; i < LINES; ++i ) {
        char n [24]; NoteName ( i, n );
        if ( !EclGetButton ( n ) ) {
            EclRegisterButton ( x, y + i * 16, w, 15, "", UT ( "reimagined.tt.tip", "Time trial: the clock and the briefing stay pinned here." ), n );
            EclRegisterButtonCallbacks ( n, textbutton_draw, NULL, NULL, NULL );
        }
        EclButtonBringToFront ( n );
    }
    // quick-launch for the two tools (a human should not have to hunt for them; the clock starts when Password_Breaker does)
    const char *tools [2] = { "Password_Breaker", "File_Copier" };
    for ( int i = 0; i < 2; ++i ) {
        char n [24]; snprintf ( n, sizeof n, "ri_tt_run %d", i );
        if ( !EclGetButton ( n ) ) {
            EclRegisterButton ( sw - 180, y + 4 + i * 24, 170, 20, (char *) tools [i], UT ( "reimagined.tt.run_tip", "Start this tool, then click its target: the Code box for Password_Breaker, the file's row for File_Copier" ), n );
            EclRegisterButtonCallbacks ( n, button_draw, RunTool, button_click, button_highlight );
        }
        EclButtonBringToFront ( n );
    }
}

std::string SizeText () { char b [32]; snprintf ( b, sizeof b, "%d GQ", R.size ); return b; }

void NoteUpdate ( double nowMs )
{
    if ( R.state != ARMED && R.state != DONE ) return;
    char b [200];
    snprintf ( b, sizeof b, UT ( "reimagined.tt.l0", "TIME TRIAL  -  copy %s (%s) from %s" ), R.file.c_str (), SizeText ().c_str (), R.ip.c_str () );
    NoteSet ( 0, b );
    snprintf ( b, sizeof b, UT ( "reimagined.tt.l1", "%s.  1) Password_Breaker (button, right), click the Code box, Proceed." ), R.company.c_str () );
    NoteSet ( 1, b );
    double base = Base ();      // the clock starts when cracking does
    double sec = base < 0 ? 0.0 : ( ( R.state == DONE && R.t [E_END] >= 0 ? R.t [E_END] : nowMs - R.tArmed ) - base ) / 1000.0;
    std::string stage = R.t [E_COPY_END] >= 0 ? "copied" : R.t [E_COPY_START] >= 0 ? "copying" : R.t [E_LOGIN] >= 0 ? "logged in" : R.t [E_CRACK_START] >= 0 ? "cracking" : "at the login";
    if ( R.state == DONE ) stage = "RESULT: " + R.outcome;
    int left = R.state == ARMED ? R.lastLeft : R.left [E_END];
    if ( left >= 0 ) snprintf ( b, sizeof b, UT ( "reimagined.tt.l2", "Clock %.1f s (from the start of cracking)   |   trace lands in %d s   |   %s" ), sec, left, stage.c_str () );
    else snprintf ( b, sizeof b, UT ( "reimagined.tt.l2n", "Clock 0.0 s   |   starts when you aim Password_Breaker at the Code box   |   %s" ), stage.c_str () );
    NoteSet ( 2, b );
    if ( R.state == ARMED ) NoteSet ( 3, UT ( "reimagined.tt.steps", "2) File Server, File_Copier (button), click the file, then click a free memory block." ) );
    if ( R.state == DONE ) {
        snprintf ( b, sizeof b, UT ( "reimagined.tt.l3", "Result saved: timetrial-%s.txt (your Uplink user folder)" ), R.who.c_str () );
        NoteSet ( 3, b );
    }
}

// ---- result ---------------------------------------------------------------------------------------------------------
std::string ResultText ()
{
    std::string o;
    char b [256];
    snprintf ( b, sizeof b, "who=%s\nseed=%d\nrelays=%d\ntarget=%s\ncompany=%s\nfile=%s\nsize_gq=%d\npay=%d\noutcome=%s\n", R.who.c_str (), R.seed, R.hops, R.ip.c_str (), R.company.c_str (), R.file.c_str (), R.size, R.pay, R.outcome.c_str () );
    o += b;
    // every time is measured from the moment Password_Breaker started (the trace starts then too); how long the player took to
    // find and start the tool is find_tools_s
    double base = Base () >= 0 ? Base () : 0;
    long gbase = R.t [E_TRACE] >= 0 ? R.g [E_TRACE] : R.g [E_CRACK_START] >= 0 ? R.g [E_CRACK_START] : R.gArmed;
    snprintf ( b, sizeof b, "clock_zero=trace_start (cracking begins)\nfind_tools_s=%.1f\naim_delay_s=%.1f\n", R.t [E_CRACK_START] >= 0 ? R.t [E_CRACK_START] / 1000.0 : -1.0,
               R.t [E_CRACK_START] >= 0 && R.t [E_TRACE] >= 0 ? ( R.t [E_TRACE] - R.t [E_CRACK_START] ) / 1000.0 : -1.0 );
    o += b;
    for ( int i = 0; i < E_COUNT; ++i ) {
        if ( R.t [i] < 0 ) { snprintf ( b, sizeof b, "%s_s=-\n", EventName [i] ); o += b; continue; }
        snprintf ( b, sizeof b, "%s_s=%.1f game_s=%ld trace_left=%d\n", EventName [i], ( R.t [i] - base ) / 1000.0, R.g [i] - gbase, R.left [i] );
        o += b;
    }
    for ( size_t h = 0; h < R.hopLog.size (); ++h ) o += R.hopLog [h];
    auto span = [&] ( int a, int z ) -> double { return R.t [a] >= 0 && R.t [z] >= 0 ? ( R.t [z] - R.t [a] ) / 1000.0 : -1; };
    snprintf ( b, sizeof b, "crack_s=%.1f\ncopy_s=%.1f\ntotal_to_copy_s=%.1f\n", span ( E_CRACK_START, E_CRACK_END ), span ( E_COPY_START, E_COPY_END ), R.t [E_COPY_END] >= 0 && Base () >= 0 ? ( R.t [E_COPY_END] - base ) / 1000.0 : -1.0 );
    o += b;
    return o;
}

void WriteResult ()
{
    std::string text = ResultText ();
    const char *dir = getenv ( "UPLINK_BOT_DIR" );
    std::vector<std::string> paths;
    paths.push_back ( std::string ( app->userpath ) + "timetrial-" + R.who + ".txt" );
    if ( dir && *dir ) paths.push_back ( std::string ( dir ) + "/timetrial-" + R.who + ".txt" );
    const char *smoke = RiSmokeModeName ();
    if ( smoke && *smoke ) paths.push_back ( std::string ( RiSmokeOutDir () ) + "/timetrial-" + R.who + ".txt" );
    for ( size_t i = 0; i < paths.size (); ++i ) {
        FILE *f = fopen ( paths [i].c_str (), "wb" );
        if ( f ) { fwrite ( text.data (), 1, text.size (), f ); fclose ( f ); }
    }
    printf ( "[timetrial] result:\n%s", text.c_str () ); fflush ( stdout );
}

void Mark ( int ev, double nowMs )
{
    if ( R.t [ev] >= 0 ) return;
    R.t [ev] = nowMs - R.tArmed;
    R.g [ev] = GameSec ();
    R.left [ev] = R.lastLeft;
    printf ( "[timetrial] %s at %.1f s (trace left %d)\n", EventName [ev], R.t [ev] / 1000.0, R.lastLeft ); fflush ( stdout );
}

void Finish ( const std::string &outcome, double nowMs )
{
    Mark ( E_END, nowMs );
    R.outcome = outcome;
    R.state = DONE;
    WriteResult ();
}

// ---- the 100 ms recorder ------------------------------------------------------------------------------------------
void Observe ()
{
    Player *p = ThePlayer ();
    double now = EclGetAccurateTime ();
    if ( !p ) return;
    Connection *c = p->GetConnection ();
    bool connected = p->IsConnected ();
    if ( connected && c->TraceInProgress () && c->traceprogress < c->GetSize () - 1 ) {
        R.lastLeft = p->TimeRemaining ();              // the same figure the bot's "trace" command reports
        if ( R.tick % 5 == 0 ) R.lastTrace = X ( "trace" );
    }
    if ( connected && c->TraceInProgress () ) Mark ( E_TRACE, now );
    if ( connected && c->TraceInProgress () && c->traceprogress != R.lastProgress ) {      // every hop the trace reaches, with the target's answer so far
        R.lastProgress = c->traceprogress;
        std::string tr = X ( "trace" );
        char b [200]; snprintf ( b, sizeof b, "trace_hop=%d of %d at %.1f s game_s=%ld left=%d response=%s\n", R.lastProgress, c->GetSize () - 1, ( now - R.tArmed - ( Base () >= 0 ? Base () : 0 ) ) / 1000.0, GameSec () - R.gArmed, p->TimeRemaining (), tr.find ( "response=none" ) != std::string::npos ? "none" : "answered" );
        R.hopLog.push_back ( b );
    }
    if ( connected ) {
        if ( HasPrefix ( "passwordbreaker " ) ) Mark ( E_CRACK_START, now );
        // the tool's window closes when it is done (the code then appears letter by letter in the box)
        if ( R.t [E_CRACK_START] >= 0 && !HasPrefix ( "passwordbreaker " ) && ( !Caption ( "useridscreen_code" ).empty () || !Caption ( "passwordscreen_password" ).empty () ) ) Mark ( E_CRACK_END, now );
        // a Security v2 puzzle (screen oid 2400+) between the login and the menu is part of the job, so it is timed on its own
        ComputerScreen *cs = game->GetInterface ()->GetRemoteInterface ()->GetComputerScreen ();
        bool puzzle = cs && cs->GetOBJECTID () >= 2400 && cs->GetOBJECTID () < 2500;
        if ( puzzle ) Mark ( E_PUZZLE_START, now ); else if ( R.t [E_PUZZLE_START] >= 0 ) Mark ( E_PUZZLE_END, now );
        if ( HasPrefix ( "menuscreentext" ) ) Mark ( E_LOGIN, now );
        if ( HasPrefix ( "filecopier_title " ) && R.t [E_LOGIN] >= 0 ) Mark ( E_COPY_START, now );      // ReImagined: a File_Copier window left over from an earlier run is not this run's copy
    }
    if ( p->gateway.databank.GetData ( (char *) R.file.c_str () ) ) {
        Mark ( E_COPY_START, now ); Mark ( E_COPY_END, now );
        Finish ( "copied", now );
        return;
    }
    if ( !connected && R.tick - R.armedTick > 5 ) {
        bool traced = R.t [E_TRACE] >= 0 && R.lastLeft >= 0 && R.lastLeft <= 3;
        printf ( "[timetrial] disconnected; last trace report: %s\n", R.lastTrace.c_str () ); fflush ( stdout );
        Finish ( traced ? "traced" : "disconnected", now );
    }
}

// ---- setup: new agent, then the bot's own "play auto" until it has connected ----------------------------------------
bool Started () { return ThePlayer () && ThePlayer ()->IsConnected (); }

void Arm ()
{
    Player *p = ThePlayer ();
    R.state = ARMED; R.armedTick = R.tick; R.Clear (); R.tArmed = EclGetAccurateTime (); R.gArmed = GameSec (); R.lastLeft = -1;
    if ( game->GameSpeed () != 1 ) game->SetGameSpeed ( 1 );
    // the job: the newest mission the bot took
    Mission *m = p->missions.Size () > 0 ? p->missions.GetData ( p->missions.Size () - 1 ) : NULL;
    if ( m ) {
        R.ip = m->completionA; R.file = m->completionB; R.employer = m->employer; R.pay = m->payment;
        VLocation *vl = game->GetWorld ()->GetVLocation ( m->completionA );
        if ( vl && vl->GetComputer () ) {
            R.company = vl->GetComputer ()->companyname;
            Data *d = vl->GetComputer ()->databank.GetData ( m->completionB );
            R.size = d ? d->size : 0;
        }
    }
    // A copy of the same file from an earlier job would make the run "copied" at once: clear it so the trial starts clean
    for ( int guard = 0; guard < 8 && !R.file.empty () && p->gateway.databank.GetData ( (char *) R.file.c_str () ); ++guard ) {
        for ( int i = 0; i < p->gateway.databank.GetDataSize (); ++i ) {
            Data *gd = p->gateway.databank.GetDataFile ( i );
            if ( gd && R.file == gd->title ) { p->gateway.databank.RemoveDataFile ( i ); break; }
        }
    }
    NoteShow ();
    printf ( "[timetrial] armed: %s on %s via %d relays, file %s (%d GQ)\n", R.who.c_str (), R.ip.c_str (), R.hops, R.file.c_str (), R.size ); fflush ( stdout );
}

// Only a steal-a-file job: the time trial times a copy (a destroy job has nothing to copy).
// The job is taken at once, in the same call that created the world, so no game time has passed and the contract board is the
// one the generator made: a seed gives the same job for a human run and a bot run. The bot's "play auto" then adopts it.
void TakeJob ()
{
    std::string r = X ( "job take steal" );
    printf ( "[timetrial] job: %s", r.c_str () ); fflush ( stdout );
    if ( r.compare ( 0, 5, "error" ) != 0 ) X ( "play set adopt 1" );
}

void Tick ( int );
void Schedule () { GciTimerFunc ( 100, Tick, 0 ); }

void Tick ( int )
{
    ++R.tick;
    if ( R.state == WAIT_MENU ) {
        bool menuUp = app->GetMainMenu () && app->GetMainMenu ()->InScreen () == MAINMENU_LOGIN && ( EclGetButton ( (char *) "newgame" ) || EclGetButton ( (char *) "newgame_text" ) );
        bool firstRun = ThePlayer () && strcmp ( ThePlayer ()->handle, "NEWAGENT" ) == 0;    // a first run goes straight into the intro game
        if ( !menuUp && !firstRun ) R.menuTick = R.tick;                 // the login menu has to be up (and settled for a second) before a world is made
        if ( R.tick - R.menuTick > 10 ) {
            R.state = NEWAGENT;
            if ( R.seed ) { srand ( (unsigned) R.seed ); }
            printf ( "[timetrial] creating the agent (world seed %d)...\n", R.seed ); fflush ( stdout );
            std::string r = X ( std::string ( "newagent TimeTrial" ) );
            printf ( "[timetrial] newagent: %s\n", r.c_str () ); fflush ( stdout );
            if ( r.compare ( 0, 2, "ok" ) != 0 ) { R.state = DONE; R.outcome = "error: " + r; Schedule (); return; }
            R.state = SETUP; R.setupSteps = 0;
            TakeJob ();
        }
    }
    else if ( R.state == SETUP && R.tick % 7 == 0 ) {                  // the bot calls "play auto" about every 0.7 s
        if ( ++R.setupSteps > 400 ) { R.state = DONE; R.outcome = "error: setup did not finish"; Schedule (); return; }
        if ( R.setupSteps == 1 ) { X ( "play set hops " + std::to_string ( R.hops ) ); X ( "play set bail 0" ); }     // like a person, the bot does not bail out early
        std::string r = X ( "play auto" );
        if ( r.compare ( 0, 7, "started" ) == 0 ) {
            printf ( "[timetrial] %s\n", r.c_str () ); fflush ( stdout );
            Arm ();
        }
        else if ( r.compare ( 0, 5, "error" ) == 0 && R.setupSteps > 60 ) { R.state = DONE; R.outcome = "error: " + r; }
    }
    else if ( R.state == ARMED ) { Observe (); NoteUpdate ( EclGetAccurateTime () ); }
    else if ( R.state == DONE ) { NoteUpdate ( EclGetAccurateTime () ); if ( R.tick % 10 == 0 ) { char n [24]; for ( int i = 0; i < LINES; ++i ) { NoteName ( i, n ); if ( EclGetButton ( n ) ) EclButtonBringToFront ( n ); } } }
    if ( R.state == ARMED && R.tick % 10 == 0 ) { char n [24]; for ( int i = 0; i < LINES; ++i ) { NoteName ( i, n ); if ( EclGetButton ( n ) ) EclButtonBringToFront ( n ); } }
    Schedule ();
}

std::string Begin ( const std::string &who, int hops, int seed )
{
    if ( R.state != OFF && R.state != DONE ) return "error: a time trial is running\n";
    R = Run ();
    R.who = who; R.hops = hops > 0 ? hops : 5; R.seed = seed;
    if ( game && game->IsRunning () && ThePlayer () && strcmp ( ThePlayer ()->handle, "NEWAGENT" ) != 0 ) { R.state = SETUP; if ( seed ) srand ( (unsigned) seed ); TakeJob (); }
    else R.state = WAIT_MENU;
    static bool scheduled = false;
    if ( !scheduled ) { scheduled = true; Schedule (); }
    return std::string ( "ok state=" ) + StateName [R.state] + "\n";
}

std::string Status ()
{
    char b [300];
    snprintf ( b, sizeof b, "state=%s who=%s outcome=%s relays=%d target=%s file=%s size_gq=%d trace_left=%d\n", StateName [R.state], R.who.c_str (), R.outcome.c_str (), R.hops, R.ip.c_str (), R.file.c_str (), R.size, R.lastLeft );
    return b;
}

std::string Cmd ( const std::string &args )
{
    size_t sp = args.find ( ' ' );
    std::string sub = args.substr ( 0, sp ), rest = sp == std::string::npos ? "" : args.substr ( sp + 1 );
    if ( sub == "setup" ) {
        std::string who = "bot"; int hops = 5, seed = 0;
        const char *env = getenv ( "UPLINK_SEED" ); if ( env && *env ) seed = atoi ( env );
        size_t i = 0;
        while ( i < rest.size () ) {
            size_t j = rest.find ( ' ', i ); if ( j == std::string::npos ) j = rest.size ();
            std::string t = rest.substr ( i, j - i ); i = j + 1;
            if ( t.compare ( 0, 5, "hops=" ) == 0 ) hops = atoi ( t.c_str () + 5 );
            else if ( t.compare ( 0, 5, "seed=" ) == 0 ) seed = atoi ( t.c_str () + 5 );
            else if ( t.compare ( 0, 4, "who=" ) == 0 ) who = t.substr ( 4 );
        }
        return Begin ( who, hops, seed );
    }
    if ( sub == "status" ) return Status ();
    if ( sub == "result" ) return R.state == DONE ? ResultText () : "error: not finished (" + Status () + ")";
    if ( sub == "reset" ) { R.state = OFF; return "ok\n"; }
    return "timetrial setup [hops=<n>] [seed=<n>] [who=human|bot] | status | result | reset\n";
}

struct Registrar { Registrar () { RiBotRegisterCommand ( "timetrial", Cmd ); } };
Registrar g_reg;

bool g_launch = false; int g_launchHops = 5, g_launchSeed = 0; std::string g_launchWho = "human";

} // namespace

// uplink.cpp: --timetrial[=<relays>] [--seed=<n>]
void RiTimeTrial_Init ( int argc, char **argv )
{
    const char *env = getenv ( "UPLINK_SEED" ); if ( env && *env ) g_launchSeed = atoi ( env );
    for ( int i = 1; i < argc; ++i ) {
        if ( strncmp ( argv [i], "--timetrial", 11 ) == 0 ) { g_launch = true; if ( argv [i][11] == '=' ) g_launchHops = atoi ( argv [i] + 12 ); }
        else if ( strncmp ( argv [i], "--seed=", 7 ) == 0 ) g_launchSeed = atoi ( argv [i] + 7 );
        else if ( strncmp ( argv [i], "--who=", 6 ) == 0 ) g_launchWho = argv [i] + 6;
    }
}

void RiTimeTrial_Start ()
{
    if ( !g_launch ) return;
    Begin ( g_launchWho, g_launchHops, g_launchSeed );
}
