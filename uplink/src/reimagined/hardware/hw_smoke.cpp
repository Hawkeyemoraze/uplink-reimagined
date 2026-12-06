// ReImagined (HW): the "hardware" smoke mode (tools/ci/smoke-linux.sh ... hardware).
//
// Drives the real task manager core (vanbakel + RiHwTaskCycle) headless and times a fixed
// workload on a ladder of rigs. Each rung is one HWSIM line in debug.log:
//
//   HWSIM start       cpu    60  one tool    60/s  cracker     60/s  8 tools    60/s  programs  8
//
// Fails if a new agent's gateway is not at the original pace (60 ticks a second for any one
// tool), if a rung is slower than the one before it, or if the shop / install / old-save
// rules do not hold. The stage ends by putting the original hardware names back in the
// gateway, so the harness's real save and load exercises the old-save migration.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "vanbakel.h"
#include "task.h"

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "game/data/data.h"
#include "world/computer/computer.h"
#include "interface/taskmanager/taskmanager.h"
#include "world/world.h"
#include "world/player.h"
#include "world/company/companyuplink.h"
#include "world/company/sale.h"
#include "world/computer/gateway.h"
#include "world/computer/databank.h"
#include "world/computer/gatewaydef.h"

#include "reimagined/hardware/hwgame.h"
#include "reimagined/hardware/hwmodel.h"
#include "reimagined/hardware/hwpresets.h"
#include "reimagined/smoketest/smoketest.h"

namespace {

class CountTask : public Task
{
public:
    long *ticks;
    CountTask ( long *t ) : ticks ( t ) {}
    void Initialise () {}
    void Tick ( int n ) { *ticks += n; }
    void CreateInterface () {}
    void RemoveInterface () {}
    void ShowInterface () {}
    bool IsInterfaceVisible () { return false; }
};

Gateway &G () { return game->GetWorld ()->GetPlayer ()->gateway; }

void SetHardware ( const std::vector<std::string> &names )
{
    Gateway &g = G ();
    std::vector<std::string> keep;
    for ( int i = 0; i < g.hardware.Size (); ++i ) {
        const RiHwPart *p = RiHw ().FindPart ( g.hardware.GetData ( i ) );
        if ( !p || p->kind == RI_HW_OTHER || p->kind == RI_HW_STORAGE ) keep.push_back ( g.hardware.GetData ( i ) );
        delete [] g.hardware.GetData ( i );
    }
    g.hardware.Empty ();
    for ( size_t i = 0; i < names.size () + keep.size (); ++i ) {
        const std::string &n = i < names.size () ? names[i] : keep[i - names.size ()];
        char *c = new char [n.size () + 1];
        memcpy ( c, n.c_str (), n.size () + 1 );
        g.hardware.PutData ( c );
    }
}

int Count ( const char *name )
{
    int n = 0;
    for ( int i = 0; i < G ().hardware.Size (); ++i ) if ( strcmp ( G ().hardware.GetData ( i ), name ) == 0 ) ++n;
    return n;
}

void SetGateway ( const char *prefix )
{
    DArray <GatewayDef *> &defs = game->GetWorld ()->gatewaydefs;
    for ( int i = 0; i < defs.Size (); ++i )
        if ( defs.ValidIndex ( i ) && strncmp ( defs.GetData ( i )->name, prefix, strlen ( prefix ) ) == 0 ) {
            delete G ().curgatewaydef;
            G ().SetGateway ( defs.GetData ( i ) );
            return;
        }
}

// Ticks per game second for 'copies' copies of one tool, over 20 seconds of task cycles.
double Rate ( const char *tool, int copies )
{
    std::vector<long> ticks ( copies, 0 );
    std::vector<int> pids;
    for ( int i = 0; i < copies; ++i ) pids.push_back ( SvbRegisterTask ( (char *) tool, new CountTask ( &ticks[i] ) ) );
    const int cps = 10, seconds = 20;
    for ( int c = 0; c < cps * seconds; ++c ) SvbCycle ( RiHwTaskCycle ( cps ) );
    for ( int i = 0; i < copies; ++i ) SvbRemoveTask ( pids[i] );
    long total = 0;
    for ( int i = 0; i < copies; ++i ) total += ticks[i];
    return (double) total / seconds;
}

struct Rung
{
    const char *label, *gateway;
    const char *parts [12];
};

const Rung LADDER [] = {
    { "start",       "Gateway ALPHA",   { "Kestrel K3 1300", "Coreline 4 GB DDR3-1333", "Coreline 4 GB DDR3-1333", NULL } },
    { "first-gpu",   "Gateway ALPHA",   { "Kestrel K3 1300", "Coreline 4 GB DDR3-1333", "Coreline 4 GB DDR3-1333", "Kestrel Radiant R7 360", NULL } },
    { "alpha-max",   "Gateway ALPHA",   { "Halcyon h7-4770", "Valkyr 8 GB DDR3-1866", "Valkyr 8 GB DDR3-1866", "Vertex GTR 950", NULL } },
    { "kronos-mid",  "The KRONOS",      { "Kestrel K7 2750", "Kestrel K5 2650", "Valkyr 16 GB DDR4-3200", "Valkyr 16 GB DDR4-3200", "Vertex GTR 1070", NULL } },
    { "zion",        "The ZION",        { "Kestrel K9 3970", "Halcyon h9-9950", "Valkyr 16 GB DDR4-3600", "Valkyr 16 GB DDR4-3600", "Valkyr 16 GB DDR4-3600", "Valkyr 16 GB DDR4-3600", "Vertex RTR 2080", NULL } },
    { "unity-ddr5",  "The UNITY",       { "Kestrel K9 7970", "Kestrel K7 7850 Cache", "Valkyr 32 GB DDR5-6000", "Valkyr 32 GB DDR5-6000", "Valkyr 32 GB DDR5-6000", "Valkyr 32 GB DDR5-6000", "Vertex RTR 3090", NULL } },
    { "trinity",     "The TRINITY",     { "Kestrel K9 7970", "Kestrel K9 7970", "Halcyon Bastion 8495", "Valkyr 48 GB DDR5-6400", "Valkyr 48 GB DDR5-6400", "Valkyr 48 GB DDR5-6400", "Valkyr 48 GB DDR5-6400", "Vertex RTR 4090", "Vertex RTR 4090", NULL } },
    { "dream",       "The TRINITY",     { "Kestrel K9 7970", "Kestrel Forge Pro 7980", "Kestrel Forge Pro 7980", "Valkyr Apex 48 GB DDR5-8600", "Valkyr Apex 48 GB DDR5-8600", "Valkyr Apex 48 GB DDR5-8600", "Valkyr Apex 48 GB DDR5-8600",
                                          "Vertex Titanus H100", "Vertex Titanus H100", "Vertex RTR 4090", "Vertex RTR 4090", NULL } },
};

Sale *FindSale ( const char *title )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    for ( int i = 0; cu && i < cu->hw_sales.Size (); ++i )
        if ( strcmp ( cu->hw_sales.GetData ( i )->title, title ) == 0 ) return cu->hw_sales.GetData ( i );
    return NULL;
}

#define FAILIF(cond, msg) do { if ( cond ) { error = msg; return -1; } } while (0)

int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 1 ) {         // the Memory screen with the auto-arrange switch (screenshot)
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_MEMORY );
        shot = "hardware-memory.bmp";
        return 1500;
    }
    if ( stage == 2 ) {         // the hardware market menu, with Cooling and Power (screenshot)
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
        Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
        c->Disconnect (); c->Reset (); c->AddVLocation ( (char *) IP_UPLINKINTERNALSERVICES ); c->Connect ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 7 );
        shot = "hardware-market.bmp";
        return 1500;
    }
    if ( stage == 3 ) {         // the CPU presets panel (screenshot)
        Connection *c = game->GetWorld ()->GetPlayer ()->GetConnection ();
        c->Disconnect (); c->Reset ();
        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        RiHwPresetPanelToggle ();
        shot = "hardware-presets.bmp";
        return 1500;
    }
    if ( stage > 3 ) {
        // ---- an old save: original names, no RAM. The harness now saves and loads for real. ----
        RiHwPresetPanelToggle ();       // closed
        game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
        SetGateway ( "The ZION" );
        SetHardware ( std::vector<std::string> ( 3, "CPU ( Turbo 200 Ghz )" ) );
        return 0;
    }

    // ---- a new agent --------------------------------------------------------------
    FAILIF ( Count ( "Kestrel K3 1300" ) != 1 || Count ( "Coreline 4 GB DDR3-1333" ) != 2, "a new agent does not start with the K3 1300 and 2 x 4 GB" );
    FAILIF ( FindSale ( "CPU ( 60 Ghz )" ) != NULL, "a discontinued processor is on sale" );
    FAILIF ( !FindSale ( "Kestrel K7 2750" ) || !FindSale ( "Vertex GTR 1070" ) || !FindSale ( "Valkyr 16 GB DDR4-3200" ), "the hardware market lacks the modern parts" );
    FAILIF ( SvbNumTasks () != 0, "tasks were already running" );
    FAILIF ( game->GetInterface ()->GetTaskManager ()->CheckCanRun ( (char *) "File_Copier" ) != 0, "a new agent cannot start a program" );

    // ---- shop rules on the starting gateway ------------------------------------------
    std::string why;
    FAILIF ( RiHwCanBuy ( FindSale ( "Kestrel K7 2750" ), &why ) || why.empty (), "a KS4 processor was allowed in the ALPHA" );
    FAILIF ( RiHwCanBuy ( FindSale ( "Valkyr 16 GB DDR4-3200" ), &why ), "DDR4 was allowed in the ALPHA" );
    FAILIF ( RiHwCanBuy ( FindSale ( "Coreline 4 GB DDR3-1333" ), &why ), "a third stick was allowed in two slots" );
    FAILIF ( !RiHwCanBuy ( FindSale ( "Halcyon h7-4770" ), &why ) || !RiHwCanBuy ( FindSale ( "Coreline 8 GB DDR3-1333" ), &why )
             || !RiHwCanBuy ( FindSale ( "Vertex GT 720" ), &why ), "a part that fits the ALPHA was refused" );

    bool ok = false; char failure [128] = "";
    FAILIF ( !RiHwInstall ( FindSale ( "Vertex GT 720" ), 0, ok, failure, sizeof ( failure ) ) || !ok || Count ( "Vertex GT 720" ) != 1, "the graphics card was not installed" );
    FAILIF ( !RiHwInstall ( FindSale ( "Vertex GTR 950" ), 0, ok, failure, sizeof ( failure ) ) || !ok || Count ( "Vertex GT 720" ) != 0 || Count ( "Vertex GTR 950" ) != 1,
             "a better card did not replace the only card" );
    FAILIF ( !RiHwInstall ( FindSale ( "Coreline 8 GB DDR3-1333" ), 0, ok, failure, sizeof ( failure ) ) || !ok || RiHwPlayerRig ().ramgb != 12, "an 8 GB stick did not replace a 4 GB stick" );
    FAILIF ( !RiHwInstall ( FindSale ( "Coreline 8 GB DDR3-1600" ), 0, ok, failure, sizeof ( failure ) ) || !ok || RiHwPlayerRig ().ramgb != 8 || RiHwPlayerRig ().rammts != 1600,
             "a stick of another speed did not replace the set" );
    int balance = game->GetWorld ()->GetPlayer ()->GetBalance ();
    FAILIF ( !FindSale ( "Coreline 650W Power Supply" ) || !FindSale ( "Coreline Tower Air Cooler" ), "power supplies and coolers are not on sale" );
    FAILIF ( RiHwCanBuy ( FindSale ( "Vertex RTR 4090" ), &why ) || why.empty (), "a 450 W graphics card was allowed on the stock power supply" );
    FAILIF ( !RiHwInstall ( FindSale ( "Coreline 650W Power Supply" ), 0, ok, failure, sizeof ( failure ) ) || !ok || RiHwPlayerRig ().psu != 650, "the power supply was not installed" );
    FAILIF ( !RiHwCanBuy ( FindSale ( "Vertex RTR 4090" ), &why ), "the graphics card was refused with a power supply that runs it" );
    FAILIF ( !RiHwInstall ( FindSale ( "Valkyr 16 GB DDR4-3200" ), 777, ok, failure, sizeof ( failure ) ) || ok || game->GetWorld ()->GetPlayer ()->GetBalance () != balance + 777,
             "DDR4 arriving at a DDR3 gateway was not refused and refunded" );

    // ---- storage: drive speed, the modem's share of a download, auto-arrange -----------------
    {
        DataBank &bank = G ().databank;
        FAILIF ( !RiHwAutoArrange (), "auto-arrange is not on for a new agent" );
        FAILIF ( RiHwCopyTicks ( 450, true ) != 450 || RiHwCopyTicks ( 450, false ) != 450 || RiHwLocalTicks ( 90, &bank ) != 90, "the starting gateway's file work is not at the original pace" );
        FAILIF ( !FindSale ( "Coreline SATA SSD" ) || !RiHwCanBuy ( FindSale ( "Valkyr NVMe Gen3 SSD" ), &why ), "drives are not on sale" );
        FAILIF ( !RiHwInstall ( FindSale ( "Valkyr NVMe Gen3 SSD" ), 0, ok, failure, sizeof ( failure ) ) || !ok || RiHwStorageFactor () != 3.0, "the drive was not installed" );
        FAILIF ( RiHwCanBuy ( FindSale ( "Coreline SATA SSD" ), &why ), "a slower drive was offered as an upgrade" );
        FAILIF ( RiHwLocalTicks ( 90, &bank ) != 30 || RiHwCopyTicks ( 1000, true ) != 800 || RiHwCopyTicks ( 900, false ) != 300, "the drive did not speed up file work" );
        DataBank other;
        FAILIF ( RiHwLocalTicks ( 90, &other ) != 90, "the player's drive sped up a remote delete" );

        // Fragment the banks: fill the free space with 2 Gq files, delete every other one
        std::vector<Data *> made;
        for ( int i = 0; i < 64; ++i ) {
            Data *d = new Data ();
            char title [32]; snprintf ( title, sizeof ( title ), "hwsim_frag_%d", i );
            d->SetTitle ( title );
            d->SetDetails ( DATATYPE_DATA, 2 );
            if ( !bank.PutData ( d ) ) { delete d; break; }
            made.push_back ( d );
        }
        FAILIF ( made.size () < 4, "could not fill the memory banks" );
        int files = bank.NumDataFiles ();
        int removed = 0;
        for ( size_t i = 0; i < made.size (); i += 2 ) {
            char title [32]; snprintf ( title, sizeof ( title ), "hwsim_frag_%d", (int) i );
            for ( int m = 0; m < bank.GetSize (); ++m ) {
                Data *d = bank.GetData ( m );
                if ( d && strcmp ( d->title, title ) == 0 ) { bank.RemoveData ( m ); ++removed; break; }
            }
        }
        Data big; big.SetTitle ( (char *) "hwsim_big" ); big.SetDetails ( DATATYPE_DATA, 4 );
        FAILIF ( removed < 2 || bank.FindValidPlacement ( &big ) != -1, "the banks did not fragment as planned" );
        RiHwSetAutoArrange ( false );
        FAILIF ( RiHwFindPlacement ( &bank, &big ) != -1, "files were arranged with auto-arrange off" );
        RiHwSetAutoArrange ( true );
        int at = RiHwFindPlacement ( &bank, &big );
        FAILIF ( at < 0 || bank.IsValidPlacement ( &big, at ) != 0, "auto-arrange did not make room for a file that fits" );
        FAILIF ( bank.NumDataFiles () != files - removed, "auto-arrange lost or duplicated files" );
        FAILIF ( !bank.GetData ( (char *) "File_Copier" ) || !bank.GetData ( (char *) "hwsim_frag_1" ), "auto-arrange lost a file" );
        for ( int m = 0; m + 1 < bank.GetSize (); ++m )
            FAILIF ( !bank.GetData ( m ) && bank.GetData ( m + 1 ), "a gap was left after arranging" );
        RiSmokeLog ( "HWSIM storage: NVMe Gen3 x3, %d files arranged, 4 Gq file placed at %d of %d", bank.NumDataFiles (), at, bank.GetSize () );
        // tidy up so the rest of the run has its memory back
        for ( int m = bank.GetSize () - 1; m >= 0; --m ) {
            Data *d = bank.GetData ( m );
            if ( d && strncmp ( d->title, "hwsim_frag_", 11 ) == 0 ) bank.RemoveData ( m );
        }
        RiHwSetAutoArrange ( false );       // saved below; the load must bring it back as saved
    }

    // ---- CPU presets (they need a Task Manager Scheduler) -----------------------------------
    {
        static long s1 = 0, s2 = 0, s3 = 0;
        int pb = SvbRegisterTask ( (char *) "Password_Breaker", new CountTask ( &s1 ) );
        int ld = SvbRegisterTask ( (char *) "Log_Deleter", new CountTask ( &s2 ) );
        FAILIF ( RiHwPresetsAllowed () || RiHwPresetSave ( "cracking", &why ), "CPU presets work without a Task Manager Scheduler" );
        G ().GiveHardware ( (char *) "Task Manager Scheduler" );
        FAILIF ( !RiHwPresetsAllowed (), "CPU presets are locked with a Task Manager Scheduler fitted" );

        SvbHoldShare ( pb, 0.8 );
        SvbHoldShare ( ld, 0.2 );
        FAILIF ( !RiHwPresetSave ( "Cracking", &why ) || RiHwPresets ().list.size () != 1 || RiHwPresets ().list [0].name != "cracking", "the CPU split was not saved as a preset" );
        SvbHoldShare ( pb, 0.3 );           // the player moves the split somewhere else, pins off
        SvbHoldShare ( ld, 0.7 );
        SvbClearLimits ( pb );
        SvbClearLimits ( ld );
        FAILIF ( fabs ( SvbGetShare ( pb ) - 0.8 ) < 0.05, "the split did not move away from the preset (the test proves nothing)" );

        FAILIF ( !RiHwPresetApply ( "cracking", &why ), "the preset was not applied" );
        FAILIF ( fabs ( SvbGetShare ( pb ) - 0.8 ) > 0.01 || fabs ( SvbGetShare ( ld ) - 0.2 ) > 0.01, "the preset did not restore the 80 / 20 split" );

        int fc = SvbRegisterTask ( (char *) "File_Copier", new CountTask ( &s3 ) );     // a tool the preset does not name
        FAILIF ( !RiHwPresetApply ( "1", &why ), "the preset was not applied by number" );
        FAILIF ( fabs ( SvbGetShare ( pb ) - 0.8 * 0.94 ) > 0.01 || SvbGetShare ( fc ) < 0.05, "a tool outside the preset was not given room" );
        RiSmokeLog ( "HWSIM preset cracking: breaker %.0f%%, log deleter %.0f%%, file copier (not in it) %.0f%%",
                     SvbGetShare ( pb ) * 100, SvbGetShare ( ld ) * 100, SvbGetShare ( fc ) * 100 );
        FAILIF ( RiHwPresetApply ( "nope", &why ) || why.empty (), "an unknown preset was applied" );

        RiHwPresetOff ();
        FAILIF ( SvbGetFloor ( pb ) != 0.0 || SvbGetCeiling ( pb ) != 1.0, "switching the preset off left the pins on" );
        SvbRemoveTask ( pb ); SvbRemoveTask ( ld ); SvbRemoveTask ( fc );

        // the Scheduler comes out again: the ladder below counts programs without one
        {
            Gateway &g = G ();
            for ( int i = g.hardware.Size () - 1; i >= 0; --i )
                if ( strcmp ( g.hardware.GetData ( i ), "Task Manager Scheduler" ) == 0 ) { delete [] g.hardware.GetData ( i ); g.hardware.RemoveData ( i ); }
        }
        FAILIF ( RiHwPresetsAllowed (), "the Scheduler was not removed" );
    }

    // ---- the ladder --------------------------------------------------------------------
    double lastone = 0, lastcrack = 0, lastmany = 0;
    for ( size_t r = 0; r < sizeof ( LADDER ) / sizeof ( LADDER [0] ); ++r ) {
        const Rung &rung = LADDER [r];
        SetGateway ( rung.gateway );
        std::vector<std::string> parts;
        for ( int i = 0; rung.parts [i]; ++i ) {
            const RiHwPart *p = RiHw ().FindPart ( rung.parts [i] );
            if ( !p ) { error = std::string ( "no such part: " ) + rung.parts [i]; return -1; }
            if ( !RiHw ().Fits ( *p, RiHw ().PlatformFor ( G ().curgatewaydef->name ), NULL ) ) { error = std::string ( rung.label ) + ": part does not fit: " + rung.parts [i]; return -1; }
            parts.push_back ( rung.parts [i] );
        }
        bool fitted = RiHw ().PowerFit ( parts, true, NULL, NULL );       // a rig is built with the supply and cooler it needs
        if ( r <= 2 ) FAILIF ( fitted, "an early ALPHA rig needs more than the stock power supply and cooler" );
        SetHardware ( parts );
        RiHwOnGatewayChanged ( &G () );
        for ( size_t i = 0; i < parts.size (); ++i )
            if ( Count ( parts[i].c_str () ) == 0 ) { error = std::string ( rung.label ) + ": the gateway rejected " + parts[i]; return -1; }

        RiHwRig rig = RiHwPlayerRig ();
        double one = Rate ( "Log_Deleter", 1 ), crack = Rate ( "Password_Breaker", 1 ), many = Rate ( "Log_Deleter", 8 );
        int programs = 0;
        while ( programs < 64 && game->GetInterface ()->GetTaskManager ()->CheckCanRun ( (char *) "Some_Mod_Tool" ) == 0 ) {
            static long sink = 0;
            SvbRegisterTask ( (char *) "Filler", new CountTask ( &sink ) );
            ++programs;
        }
        while ( SvbNumTasks () > 0 ) SvbRemoveTask ( SvbGetTaskWrapperAtIndex ( 0 )->pid );

        RiSmokeLog ( "HWSIM %-11s cpu %5d  one tool %6.0f/s  cracker %7.0f/s  8 tools %6.0f/s  programs %2d  (%d cores, %d GB, gpu %d)",
                     rung.label, (int) ( rig.cputotal + 0.5 ), one, crack, many, programs, rig.cores, rig.ramgb, (int) rig.gputotal );
        {
            // Power: full-load draw, and a week's bill idle, at a quarter load and flat out
            const RiHwModel &m = RiHw ();
            double full = m.FullDraw ( rig ), idle = m.Draw ( rig, 0, 0 );
            RiSmokeLog ( "HWSIM %-11s power %5.0f W  supply %5.0f W  cooling %5.0f W  week idle %5dc  quarter load %5dc  flat out %6dc",
                         rung.label, full, rig.psu, rig.cooling, m.Bill ( rig, idle * 168, 7 ),
                         m.Bill ( rig, ( idle * 0.75 + full * 0.25 ) * 168, 7 ), m.Bill ( rig, full * 168, 7 ) );
            FAILIF ( full > rig.psu || full > rig.cooling, "a fitted rig is short of power or cooling" );
            if ( r == 0 ) FAILIF ( m.Bill ( rig, idle * 168, 7 ) != 0, "the starting gateway pays idle for power" );
        }

        if ( r == 0 ) {
            FAILIF ( one < 57 || one > 63 || crack < 57 || crack > 63 || many < 57 || many > 63, "the starting gateway is not at the original pace (60 ticks a second)" );
            FAILIF ( programs != 8, "the starting gateway does not run 8 programs" );
        }
        FAILIF ( one < lastone * 0.999 || crack < lastcrack * 0.999 || many < lastmany * 0.999, "a better rig is slower than the one before it" );
        lastone = one; lastcrack = crack; lastmany = many;
    }
    FAILIF ( lastone < 60 * 8, "the top rig runs one tool less than 8 times faster than the start" );
    FAILIF ( lastcrack < 60 * 100, "the top rig cracks less than 100 times faster than the start" );

    // ---- heat and the power bill, on the top rig (still installed) ------------------------
    {
        Player *player = game->GetWorld ()->GetPlayer ();
        FAILIF ( RiHwThrottle () != 1.0, "the gateway is throttled before anything ran" );

        // Take the cooler out: flat out, the rig overheats after a minute and slows down
        std::vector<std::string> hot;
        for ( int i = 0; i < G ().hardware.Size (); ++i ) {
            const RiHwPart *p = RiHw ().FindPart ( G ().hardware.GetData ( i ) );
            if ( p && p->kind != RI_HW_COOLING ) hot.push_back ( p->name );
        }
        SetHardware ( hot );
        static long sink = 0;
        int pid = SvbRegisterTask ( (char *) "Password_Breaker", new CountTask ( &sink ) );
        RiHwPowerAdvance ( 30 );
        FAILIF ( RiHwThrottle () != 1.0, "the gateway throttled before the delay" );
        RiHwPowerAdvance ( 60 );
        FAILIF ( RiHwThrottle () > 0.41, "a gateway far over its cooling did not throttle to the minimum" );
        double slow = Rate ( "Password_Breaker", 1 );
        FAILIF ( slow > lastcrack * 0.45, "an overheating gateway cracks at full speed" );
        RiSmokeLog ( "HWSIM overheat: %.0f W on stock cooling, speed x%.2f, cracker %.0f/s", RiHwPowerDraw (), RiHwThrottle (), slow );

        // Fit cooling from the shop: back to full speed
        bool ok = false;
        char failure [256];
        FAILIF ( !FindSale ( "Valkyr Cryo Plant" ) || !RiHwCanBuy ( FindSale ( "Valkyr Cryo Plant" ), &why ), "the top cooler is not on sale" );
        FAILIF ( !RiHwInstall ( FindSale ( "Valkyr Cryo Plant" ), 0, ok, failure, sizeof ( failure ) ) || !ok || Count ( "Valkyr Cryo Plant" ) != 1, "the cooler was not installed" );
        FAILIF ( RiHwCanBuy ( FindSale ( "Coreline Chilled Rack" ), &why ), "a smaller cooler was offered as an upgrade" );
        RiHwPowerAdvance ( 200 );
        FAILIF ( RiHwThrottle () != 1.0, "the gateway is still throttled with enough cooling" );

        // A week flat out: the bill comes off the account
        int before = player->GetBalance ();
        RiHwPowerAdvance ( 7 * 86400.0 );
        int bill = RiHwLastBill ();
        FAILIF ( bill < 1000, "a week flat out on the top rig cost next to nothing" );
        FAILIF ( player->GetBalance () != before - bill && RiHwPowerDebt () == 0, "the power bill was not taken from the account" );
        RiSmokeLog ( "HWSIM top rig, a week flat out: bill %dc, paid %dc, owed %dc", bill, before - player->GetBalance (), RiHwPowerDebt () );

        // An account that cannot pay: the bill becomes a debt, hardware is refused, and it is collected later
        int have = player->GetBalance ();
        if ( have > 0 ) player->ChangeBalance ( -have, (char *) "hwsim" );
        while ( RiHwPowerDebt () == 0 && bill > 0 ) { RiHwPowerAdvance ( 7 * 86400.0 ); bill = RiHwLastBill (); if ( player->GetBalance () > 0 ) break; }
        FAILIF ( RiHwPowerDebt () <= 0, "an unpaid power bill did not become a debt" );
        FAILIF ( player->GetBalance () < 0, "the power bill overdrew the account" );
        FAILIF ( RiHwCanBuy ( FindSale ( "Coreline 4 GB DDR3-1333" ), &why ) || why.empty (), "hardware was sold to an agent with an unpaid power bill" );
        SvbRemoveTask ( pid );
        player->ChangeBalance ( have + RiHwPowerDebt (), (char *) "hwsim" );
        RiHwPowerAdvance ( 2 * 3600.0 );
        FAILIF ( RiHwPowerDebt () != 0 || player->GetBalance () != have, "the debt was not collected once the account could pay" );
        player->ChangeBalance ( before - player->GetBalance (), (char *) "hwsim" );
    }

    // ---- the Gateway panel for a mid-game rig (screenshot) ------------------------------
    const Rung &show = LADDER [4];
    SetGateway ( show.gateway );
    std::vector<std::string> parts;
    for ( int i = 0; show.parts [i]; ++i ) parts.push_back ( show.parts [i] );
    RiHw ().PowerFit ( parts, true, NULL, NULL );
    SetHardware ( parts );
    game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_HW );
    shot = "hardware-panel.bmp";
    return 1500;
}

bool AfterLoad ( std::string &error )
{
    if ( Count ( "CPU ( Turbo 200 Ghz )" ) != 0 ) { error = "the old processors survived the load"; return false; }
    if ( Count ( "Kestrel K7 2750" ) != 3 ) { error = "three Turbo 200s did not become three K7 2750s"; return false; }
    RiHwRig rig = RiHwPlayerRig ();
    if ( RiHwAutoArrange () ) { error = "the auto-arrange switch was not saved (it was off)"; return false; }
    if ( rig.storage != 3.0 ) { error = "the drive did not survive the load"; return false; }
    if ( rig.ramgb <= 0 || rig.ramsticks != 2 ) { error = "the migrated gateway was not fitted with RAM"; return false; }
    if ( RiHw ().FullDraw ( rig ) > rig.cooling || RiHw ().FullDraw ( rig ) > rig.psu ) { error = "the migrated gateway was not fitted with the power supply and cooling it needs"; return false; }
    if ( Count ( "Coreline Tower Air Cooler" ) != 1 ) { error = "three K7 2750s did not get the tower cooler"; return false; }
    if ( RiHwThrottle () != 1.0 || RiHwPowerDebt () != 0 ) { error = "the loaded gateway is throttled or in debt"; return false; }
    if ( RiHwPresets ().list.size () != 1 || RiHwPresets ().list [0].name != "cracking" || RiHwPresets ().list [0].entries.size () != 2 || RiHwPresets ().active != -1 ) { error = "the CPU preset did not survive the load"; return false; }
    if ( FindSale ( "CPU ( Turbo 200 Ghz )" ) || !FindSale ( "Kestrel K9 7970" ) ) { error = "the hardware market was not resynced"; return false; }
    RiSmokeLog ( "HWSIM old save: 3 x Turbo 200 -> 3 x K7 2750, %d GB RAM, cpu %d", rig.ramgb, (int) ( rig.cputotal + 0.5 ) );
    return true;
}

const RiSmokeMode kMode = { "hardware", Stage, AfterLoad, NULL, 1 };       // 1: the refit mail sent by the load
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
