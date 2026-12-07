// ReImagined: smoke mode "perf", a profiling harness for the whole game.
//
//   uplink --smoketest=perf --smoketest-timeout=900
//
// After the usual new game + registration it measures, in the real game:
//   - encrypted save (App::SaveGame) and plain save time and size, at the start and
//     after the simulated run;
//   - a simulated run of RI_PERF_DAYS game days (default 30): the date is stepped by
//     RI_PERF_STEP game seconds (default 303, like the FAST speed), stopping at each
//     scheduled event like Date::Update does, and Game::Update runs once per step (world,
//     scheduler, plot, story, view, interface, every feature tick). Per-day cost, the
//     slowest step and the world's growth are logged;
//   - frame time: RI_PERF_FRAMES frames (default 200) of Game::Update + display() on the
//     gateway screen and on the world map;
//   - the real load path (log out, then script 91 like the Proceed button).
// A plain save is written at the end of the run (perf-end.sav) with a hash, so two
// builds can be checked for identical behaviour with the same UPLINK_SEED.
// Results go to <out>/perf.log and to the [smoketest] lines.
// Not part of CI (it is a measuring tool); run it under `perf record` for hotspots.

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/opengl.h"
#include "game/game.h"
#include "game/scriptlibrary.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "mainmenu/mainmenu.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"
#include "world/company/companyuplink.h"
#include "world/scheduler/eventscheduler.h"

#include "reimagined/legibility/radar_interface.h"
#include "reimagined/smoketest/smoketest.h"

namespace {

double NowMs ()
{
    return std::chrono::duration<double, std::milli> ( std::chrono::steady_clock::now ().time_since_epoch () ).count ();
}

int EnvInt ( const char *name, int fallback )
{
    const char *v = getenv ( name );
    return v && *v ? atoi ( v ) : fallback;
}

FILE *s_log = NULL;

void Out ( const char *fmt, ... )
{
    char b [1024];
    va_list args;
    va_start ( args, fmt );
    vsnprintf ( b, sizeof ( b ), fmt, args );
    va_end ( args );
    RiSmokeLog ( "perf: %s", b );
    if ( s_log ) { fprintf ( s_log, "%s\n", b ); fflush ( s_log ); }
}

const char *OutDir ()
{
    const char *d = getenv ( "RI_PERF_OUT" );
    return d && *d ? d : ".";
}

long FileSize ( const char *path )
{
    FILE *f = fopen ( path, "rb" );
    if ( !f ) return -1;
    fseek ( f, 0, SEEK_END );
    long n = ftell ( f );
    fclose ( f );
    return n;
}

unsigned long long HashFile ( const char *path )
{
    FILE *f = fopen ( path, "rb" );
    if ( !f ) return 0;
    unsigned long long h = 1469598103934665603ULL;
    int c;
    while ( ( c = fgetc ( f ) ) != EOF ) { h ^= (unsigned char) c; h *= 1099511628211ULL; }
    fclose ( f );
    return h;
}

char s_handle [128];

CompanyUplink *Uplink ( World *world ) { return (CompanyUplink *) world->GetCompany ( "Uplink" ); }

void MeasureSaves ( const char *label )
{
    World *world = game->GetWorld ();
    snprintf ( s_handle, sizeof ( s_handle ), "%s", world->GetPlayer ()->handle );

    std::vector<double> enc;
    for ( int i = 0; i < 3; ++i ) {
        double t0 = NowMs ();
        app->SaveGame ( s_handle );
        enc.push_back ( NowMs () - t0 );
    }
    std::sort ( enc.begin (), enc.end () );
    char usr [700];
    snprintf ( usr, sizeof ( usr ), "%s%s.usr", app->userpath, s_handle );

    char plain [700];
    snprintf ( plain, sizeof ( plain ), "%s/perf-%s.sav", OutDir (), label );
    double t0 = NowMs ();
    FILE *f = fopen ( plain, "wb" );
    if ( f ) { game->Save ( f ); fclose ( f ); }
    double plainMs = NowMs () - t0;

    Out ( "save (%s): encrypted %.1f ms (median of 3), %ld bytes; plain %.1f ms, %ld bytes, hash %016llx",
          label, enc [1], FileSize ( usr ), plainMs, FileSize ( plain ), HashFile ( plain ) );
    Out ( "world (%s): date '%s', computers %d, people %d, companies %d, locations %d, events %d, uplink missions %d, news %d, player messages %d",
          label, world->date.GetLongString (), world->computers.Size (), world->people.Size (), world->companies.Size (),
          world->locations.Size (), world->scheduler.events.Size (),
          Uplink ( world )->missions.Size (), Uplink ( world )->news.Size (),
          world->GetPlayer ()->messages.Size () );
}

void Simulate ()
{
    World *world = game->GetWorld ();
    int days = EnvInt ( "RI_PERF_DAYS", 30 );
    int step = EnvInt ( "RI_PERF_STEP", 303 );
    if ( step < 1 ) step = 1;

    // Make the run independent of the few real-time seconds the harness spent before it.
    world->date.DeActivate ();
    {
        Date start;
        start.SetDate ( &world->date );
        start.AdvanceMinute ( 10 - start.GetMinute () % 10 );
        start.SetDate ( 0, start.GetMinute (), start.GetHour (), start.GetDay (), start.GetMonth (), start.GetYear () );
        world->date.SetDate ( &start );
        const char *seed = getenv ( "UPLINK_SEED" );
        srand ( seed && *seed ? (unsigned) strtoul ( seed, NULL, 10 ) + 7 : 7u );
    }

    Out ( "simulating %d game days, %d s steps, from '%s'", days, step, world->date.GetLongString () );

    Date end;
    end.SetDate ( &world->date );
    end.AdvanceDay ( days );

    double total = 0, worst = 0, dayMs = 0, worstDay = 0;
    long steps = 0, daySteps = 0;
    int lastDay = world->date.GetDay ();
    int dayIndex = 0;
    char worstAt [64] = "";

    while ( world->date.Before ( &end ) && game->IsRunning () ) {
        Date next;
        next.SetDate ( &world->date );
        next.AdvanceSecond ( step );
        Date *ev = world->scheduler.GetDateOfNextEvent ();
        if ( ev && ev->Before ( &next ) ) {
            Date e;
            e.SetDate ( ev );
            e.AdvanceSecond ( 1 );
            if ( world->date.Before ( &e ) ) next.SetDate ( &e );
        }
        world->date.SetDate ( &next );

        double t0 = NowMs ();
        game->Update ();
        double ms = NowMs () - t0;
        total += ms; dayMs += ms; ++steps; ++daySteps;
        if ( ms > worst ) { worst = ms; snprintf ( worstAt, sizeof ( worstAt ), "%s", world->date.GetLongString () ); }

        if ( world->date.GetDay () != lastDay ) {
            ++dayIndex;
            if ( dayMs > worstDay ) worstDay = dayMs;
            if ( dayIndex % 10 == 0 )
                Out ( "  day %d ('%s'): %.1f ms for %ld steps; events %d, computers %d, people %d, news %d",
                      dayIndex, world->date.GetShortString (), dayMs, daySteps, world->scheduler.events.Size (),
                      world->computers.Size (), world->people.Size (), Uplink ( world )->news.Size () );
            lastDay = world->date.GetDay ();
            dayMs = 0; daySteps = 0;
        }
    }
    world->date.Activate ();

    Out ( "simulation: %ld steps in %.0f ms: %.3f ms a step, %.1f ms a game day, slowest step %.1f ms at '%s', slowest day %.1f ms%s",
          steps, total, steps ? total / steps : 0.0, dayIndex ? total / dayIndex : 0.0, worst, worstAt, worstDay,
          game->IsRunning () ? "" : " (the game ended)" );
}

void Frames ( const char *label )
{
    int n = EnvInt ( "RI_PERF_FRAMES", 200 );
    std::vector<double> upd, draw, swap;
    game->GetWorld ()->date.DeActivate ();
    for ( int i = 0; i < n; ++i ) {
        double t0 = NowMs ();
        game->Update ();
        double t1 = NowMs ();
        display ();
        double t2 = NowMs ();
        upd.push_back ( t1 - t0 );
        draw.push_back ( t2 - t1 );
        swap.push_back ( GciGetLastSwapMs () );
    }
    game->GetWorld ()->date.Activate ();
    std::sort ( upd.begin (), upd.end () );
    std::sort ( draw.begin (), draw.end () );
    double su = 0, sd = 0, ss = 0;
    for ( size_t i = 0; i < upd.size (); ++i ) { su += upd [i]; sd += draw [i]; ss += swap [i]; }
    // ReImagined (render overhaul): "present" is GciSwapBuffers (submitting batches, scaling, the swap,
    // which may wait for the display); display minus present is the game drawing its buttons.
    // With the batching renderer, also how many draw calls and vertices the last frame took.
    char batches [96] = "";
    if ( ri_recording ) {
        int calls = 0, verts = 0;
        RiRenderStats ( &calls, &verts );
        snprintf ( batches, sizeof ( batches ), "; %d draw calls, %d vertices", calls, verts );
    }
    const char *sync = getenv ( "UPLINK_NOVSYNC" ) && *getenv ( "UPLINK_NOVSYNC" ) && *getenv ( "UPLINK_NOVSYNC" ) != '0' ? ", no vsync" : "";
    Out ( "frames (%s, %d, %s%s): update mean %.3f ms p95 %.3f ms; display mean %.2f ms p95 %.2f ms max %.2f ms; present mean %.2f ms%s",
          label, n, GciRendererName (), sync, su / n, upd [n * 95 / 100], sd / n, draw [n * 95 / 100], draw [n - 1], ss / n, batches );
}

void ClickButton ( const char *name )
{
    Button *b = EclGetButton ( (char *) name );
    if ( b && b->HasMouseUpFunction () ) b->MouseUp ();
    else Out ( "no button %s", name );
}

// The other key screens of the local interface, one measurement each (RI_PERF_SCREENS=0 skips them).
void ScreenFrames ()
{
    if ( EnvInt ( "RI_PERF_SCREENS", 1 ) == 0 ) return;
    struct Entry { int screen; const char *label; };
    static const Entry kScreens [] = {
        { SCREEN_HW, "hardware" }, { SCREEN_MEMORY, "memory" },
        { SCREEN_FINANCE, "finance" },
        { SCREEN_STATUS, "status" }, { SCREEN_RI_RADAR, "threat radar" }
    };
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    for ( size_t i = 0; i < sizeof ( kScreens ) / sizeof ( kScreens [0] ); ++i ) {
        li->RunScreen ( kScreens [i].screen );
        for ( int w = 0; w < 5; ++w ) { game->Update (); display (); }       // let the screen settle
        if ( li->InScreen () != kScreens [i].screen ) { Out ( "frames (%s): screen did not open", kScreens [i].label ); continue; }
        Frames ( kScreens [i].label );
    }
    li->RunScreen ( SCREEN_NONE );
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    (void) shot;
    if ( !s_log ) {
        char p [700];
        snprintf ( p, sizeof ( p ), "%s/perf.log", OutDir () );
        s_log = fopen ( p, "w" );
    }
    switch ( stage ) {
        case 0:
            MeasureSaves ( "start" );
            return 500;
        case 1:
            Simulate ();
            if ( !game->IsRunning () ) { error = "the game ended during the simulated run"; return -1; }
            MeasureSaves ( "end" );
            return 500;
        case 2:
            Frames ( "gateway" );
            ClickButton ( "worldmap_smallmap" );
            return 300;
        case 3:
            Frames ( "world map" );
            ClickButton ( "worldmap_close" );
            ScreenFrames ();
            // log out to the menu the way the game does it (cf. Script51), then load for real
            app->SaveGame ( s_handle );
            game->SetGameSpeed ( GAMESPEED_PAUSED );
            EclReset ( app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ),
                       app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ) );
            app->GetMainMenu ()->RunScreen ( MAINMENU_LOGIN );
            return 500;
        case 4: {
            double t0 = NowMs ();
            app->GetMainMenu ()->RunScreen ( MAINMENU_LOADING );
            app->SetNextLoadGame ( s_handle );
            ScriptLibrary::RunScript ( 91 );
            Out ( "load (real path, script 91): %.1f ms", NowMs () - t0 );
            if ( !game->IsRunning () ) { error = "the game did not load"; return -1; }
            if ( s_log ) { fclose ( s_log ); s_log = NULL; }
            return 0;
        }
    }
    return 0;
}

const RiSmokeMode kMode = { "perf", Stage, NULL, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

}
