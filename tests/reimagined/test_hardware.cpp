// ReImagined (HW): tests for the modern hardware model and the shipped hardware data.

#include <stdio.h>
#include <math.h>
#include <string>
#include <vector>

#include "reimagined/data/rijson.h"
#include "reimagined/hardware/hwmodel.h"
#include "reimagined/hardware/hwpresets.h"

static int failures = 0;

#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)
#define CLOSE(a,b,tol) do { double _a = (a), _b = (b); if ( fabs ( _a - _b ) > (tol) ) { printf ( "FAIL %s:%d  %s = %g, expected %g\n", __FILE__, __LINE__, #a, _a, _b ); ++failures; } } while (0)

static RiHwModel M;

static bool LoadFile ( const char *rel, bool model )
{
    std::string text, err;
    std::string path = std::string ( RI_CONTENT_DIR ) + "/" + rel;
    RiJson root;
    if ( !RiReadWholeFile ( path.c_str (), text ) || !RiJsonParse ( text, root, err ) ) {
        printf ( "FAIL cannot load %s: %s\n", rel, err.c_str () );
        ++failures;
        return false;
    }
    std::vector<std::string> warnings;
    if ( model ) M.AddModelFile ( root, rel, warnings );
    else M.AddHardwareFile ( root, rel, warnings );
    for ( size_t i = 0; i < warnings.size (); ++i ) { printf ( "FAIL warning: %s\n", warnings[i].c_str () ); ++failures; }
    return true;
}

static std::vector<std::string> V ( const char *a, int n = 1 )
{
    return std::vector<std::string> ( n, a );
}

static const char *GATEWAYS[] = {
    "Gateway ALPHA       ", "Gateway ALPHA  /CPU       ", "Gateway ALPHA  /MEMORY ", "The VIRTUANET R-Access Gateway",
    "The KRONOS Corp 80-860 Gateway", "The ZION-780 series Workstation", "The UNITY High-Security platform",
    "The AM-CORE File Server", "The OMEGA Parallel Supercomputer        ", "The TRINITY-1686a gateway", NULL
};
static const int GATEWAYCPUS[] = { 1, 2, 1, 2, 2, 3, 4, 3, 16, 8 };
static const int GATEWAYCOST[] = { 15000, 20000, 20000, 27000, 38000, 50000, 80000, 100000, 100000, 125000 };

static void TestData ()
{
    int cpus = 0, gpus = 0, rams = 0, legacy = 0;
    for ( size_t i = 0; i < M.parts.size (); ++i ) {
        const RiHwPart &p = M.parts[i];
        if ( p.kind == RI_HW_CPU && p.legacy ) ++legacy;
        else if ( p.kind == RI_HW_CPU ) {
            ++cpus;
            // the row's value is the rating the model computes
            if ( fabs ( M.CpuTotal ( p ) - p.value ) > 0.51 ) { printf ( "FAIL %s value %d, model %g\n", p.name.c_str (), p.value, M.CpuTotal ( p ) ); ++failures; }
            CHECK ( p.watts > 0 );
        }
        else if ( p.kind == RI_HW_GPU ) { ++gpus; CHECK ( p.value > 0 ); }
        else if ( p.kind == RI_HW_RAM ) ++rams;
    }
    CHECK ( legacy == 7 );
    CHECK ( cpus >= 15 );
    CHECK ( gpus >= 8 );
    CHECK ( rams >= 15 );

    // Every gateway has a CPU and a RAM kit that fit, and at least one GPU slot
    for ( int g = 0; GATEWAYS[g]; ++g ) {
        const RiHwPlatform &p = M.PlatformFor ( GATEWAYS[g] );
        if ( p.name == "default" ) { printf ( "FAIL no platform for '%s'\n", GATEWAYS[g] ); ++failures; }
        CHECK ( M.CheapestCpu ( p ) != NULL );
        CHECK ( M.DefaultRam ( p, GATEWAYCOST[g] ) != NULL );
        CHECK ( M.GpuSlots ( p, GATEWAYCPUS[g] ) >= 1 );
    }
}

static void TestArithmetic ()
{
    const RiHwPart *k3 = M.FindPart ( "Kestrel K3 1300" );
    const RiHwPart *ram8 = M.FindPart ( "Coreline 4 GB DDR3-1333" );
    CHECK ( k3 && ram8 );
    if ( !k3 || !ram8 ) return;

    // The starter rig runs every tool exactly at the original 60
    std::vector<std::string> start; start.push_back ( k3->name ); start.push_back ( ram8->name ); start.push_back ( ram8->name );
    RiHwRig rig = M.Rig ( start );
    CLOSE ( rig.cputotal, 60.0, 0.1 );
    CLOSE ( rig.ramfactor, 1.0, 1e-9 );
    CHECK ( rig.rambonus == 0 && rig.ramgb == 8 && rig.ramsticks == 2 );
    CLOSE ( M.ToolCap ( rig, "Log_Deleter" ), 60.0, 0.1 );
    CLOSE ( M.ToolCap ( rig, "Proxy_Bypass" ), 60.0, 0.1 );
    CLOSE ( M.ToolCap ( rig, "Password_Breaker" ), 60.0, 0.1 );
    CHECK ( rig.gputotal == 0 );

    // RAM: program bonus and speed
    CHECK ( M.RamBonus ( 8 ) == 0 );
    CHECK ( M.RamBonus ( 12 ) == 1 );
    CHECK ( M.RamBonus ( 16 ) == 2 );
    CHECK ( M.RamBonus ( 32 ) == 4 );
    CHECK ( M.RamBonus ( 96 ) == 7 );
    CHECK ( M.RamBonus ( 512 ) == 12 );
    CHECK ( M.RamBonus ( 2 ) == -2 );
    CHECK ( M.RamFactor ( 8600 ) > 1.3 && M.RamFactor ( 8600 ) < 1.35 );
    CHECK ( M.RamFactor ( 0 ) == 1.0 );

    // Desktop beats workstation on one tool, workstation wins on the total
    const RiHwPart *k9 = M.FindPart ( "Kestrel K9 7970" );
    const RiHwPart *fp = M.FindPart ( "Kestrel Forge Pro 7980" );
    CHECK ( k9 && fp );
    if ( k9 && fp ) {
        RiHwRig a = M.Rig ( V ( k9->name.c_str () ) ), b = M.Rig ( V ( fp->name.c_str () ) );
        CHECK ( M.ToolCap ( a, "Log_Deleter" ) > M.ToolCap ( b, "Log_Deleter" ) );
        CHECK ( b.cputotal > 4 * a.cputotal );
        CHECK ( M.ToolCap ( b, "Password_Breaker" ) > M.ToolCap ( a, "Password_Breaker" ) );
        CHECK ( a.cores == 16 && a.threads == 32 );
        // the cap is never more than the whole CPU
        CHECK ( M.ToolCap ( a, "Password_Breaker" ) <= a.cputotal + 1e-6 );
    }

    // Unknown tools (mods) are light
    CHECK ( M.ToolSlots ( "Some_Mod_Tool" ) == M.ToolSlots ( "Log_Deleter" ) );

    // GPU power goes to cracking tools only, split evenly
    std::vector<std::string> inst = start; inst.push_back ( "Vertex GTR 1070" );
    RiHwRig g = M.Rig ( inst );
    CLOSE ( g.gputotal, 420, 1e-9 );
    std::vector<std::string> tools; tools.push_back ( "Password_Breaker" ); tools.push_back ( "Log_Deleter" ); tools.push_back ( "Decrypter" );
    std::vector<double> split = RiHwGpuSplit ( M, g, tools );
    CLOSE ( split[0], 210, 1e-9 ); CLOSE ( split[1], 0, 1e-9 ); CLOSE ( split[2], 210, 1e-9 );

    // The flagship graphics card out-cracks the best desktop CPU many times over
    const RiHwPart *flag = M.FindPart ( "Vertex RTR 4090" );
    CHECK ( flag && k9 && flag->value > 6 * k9->value );
}

static bool Same ( const std::vector<std::string> &a, const std::vector<std::string> &b )
{
    return a == b;
}

static int Count ( const std::vector<std::string> &v, const char *name )
{
    int n = 0;
    for ( size_t i = 0; i < v.size (); ++i ) if ( v[i] == name ) ++n;
    return n;
}

static void TestCompatibility ()
{
    const RiHwPlatform &alpha = M.PlatformFor ( "Gateway ALPHA       " );
    const RiHwPlatform &trinity = M.PlatformFor ( "The TRINITY-1686a gateway" );
    std::string why;
    CHECK ( !M.Fits ( *M.FindPart ( "Kestrel K7 2750" ), alpha, &why ) && why.find ( "KS4" ) != std::string::npos );
    CHECK ( M.Fits ( *M.FindPart ( "Halcyon h7-4770" ), alpha, NULL ) );
    CHECK ( !M.Fits ( *M.FindPart ( "Valkyr 32 GB DDR4-3200" ), alpha, &why ) && why.find ( "DDR3" ) != std::string::npos );
    CHECK ( M.Fits ( *M.FindPart ( "Valkyr 8 GB DDR3-1866" ), alpha, NULL ) );
    CHECK ( !M.Fits ( *M.FindPart ( "Coreline 128 GB DDR5-5600 ECC" ), M.PlatformFor ( "The ZION-780 series Workstation" ), &why ) );
    CHECK ( alpha.ramslots == 2 && trinity.ramslots == 8 && alpha.ramgen == 3 && trinity.ramgen == 5 );
    CHECK ( M.Fits ( *M.FindPart ( "Kestrel Forge Pro 7980" ), trinity, NULL ) );
    CHECK ( M.PlatformFor ( "Some Modded Gateway" ).name == "default" );
}

static void TestRamSticks ()
{
    const RiHwPlatform &alpha = M.PlatformFor ( "Gateway ALPHA       " );       // DDR3, 2 slots
    const RiHwPlatform &mem = M.PlatformFor ( "Gateway ALPHA  /MEMORY " );      // DDR3, 4 slots
    const RiHwPart *s4 = M.FindPart ( "Coreline 4 GB DDR3-1333" ), *s8 = M.FindPart ( "Coreline 8 GB DDR3-1333" );
    const RiHwPart *f8 = M.FindPart ( "Coreline 8 GB DDR3-1600" ), *d4 = M.FindPart ( "Valkyr 16 GB DDR4-3200" );
    CHECK ( s4 && s8 && f8 && d4 );
    if ( !s4 || !s8 || !f8 || !d4 ) return;

    std::vector<std::string> inst = V ( "Kestrel K3 1300" ), removed;
    std::string why;

    // 1x4, 2x4 fill the two slots
    CHECK ( M.AddRam ( inst, *s4, alpha, &removed, &why ) && M.Rig ( inst ).ramgb == 4 );
    CHECK ( M.AddRam ( inst, *s4, alpha, &removed, &why ) && M.Rig ( inst ).ramgb == 8 && removed.empty () );
    // full: another 4 GB is refused, an 8 GB replaces one 4 GB (mixed sizes are fine)
    CHECK ( !M.AddRam ( inst, *s4, alpha, &removed, &why ) && !why.empty () );
    CHECK ( M.AddRam ( inst, *s8, alpha, &removed, &why ) && M.Rig ( inst ).ramgb == 12 && removed.size () == 1 );
    CHECK ( M.AddRam ( inst, *s8, alpha, &removed, &why ) && M.Rig ( inst ).ramgb == 16 && M.Rig ( inst ).ramsticks == 2 );
    // wrong generation is refused and nothing changes
    CHECK ( !M.AddRam ( inst, *d4, alpha, &removed, &why ) && M.Rig ( inst ).ramgb == 16 );
    // another speed replaces the whole set
    removed.clear ();
    CHECK ( M.AddRam ( inst, *f8, alpha, &removed, &why ) && removed.size () == 2 );
    CHECK ( M.Rig ( inst ).ramgb == 8 && M.Rig ( inst ).rammts == 1600 && Count ( inst, "Kestrel K3 1300" ) == 1 );

    // four slots: 4x8
    std::vector<std::string> big;
    for ( int i = 0; i < 4; ++i ) CHECK ( M.AddRam ( big, *f8, mem, NULL, NULL ) );
    CHECK ( M.Rig ( big ).ramgb == 32 && M.Rig ( big ).rambonus == 4 );
    CHECK ( !M.AddRam ( big, *f8, mem, NULL, NULL ) );

    // Moving the 4x8 into a two-slot gateway keeps two sticks; mixed speeds keep the bigger group
    RiHwFixResult r = RiHwFixGateway ( M, big, "Gateway ALPHA       ", 1, 15000 );
    CHECK ( Count ( r.installed, f8->name.c_str () ) == 2 );
    std::vector<std::string> mixed; mixed.push_back ( s4->name ); mixed.push_back ( f8->name ); mixed.push_back ( f8->name );
    r = RiHwFixGateway ( M, mixed, "Gateway ALPHA  /MEMORY ", 1, 20000 );
    CHECK ( Count ( r.installed, f8->name.c_str () ) == 2 && Count ( r.installed, s4->name.c_str () ) == 0 );
}

static void TestStorage ()
{
    // With the stock hard disk and the 1 Gq/s modem everything costs what the original did
    CHECK ( M.CopyTicks ( 450, 1, 1.0, true ) == 450 );
    CHECK ( M.CopyTicks ( 450, 1, 1.0, false ) == 450 );
    CHECK ( M.LocalTicks ( 90, 1.0 ) == 90 );
    // A faster modem alone only shortens the network part; a faster drive alone the rest
    CHECK ( M.CopyTicks ( 1000, 10, 1.0, true ) == 370 );
    CHECK ( M.CopyTicks ( 1000, 1, 5.0, true ) == 760 );
    CHECK ( M.CopyTicks ( 1000, 10, 5.0, true ) == 130 );
    // Local work ignores the modem
    CHECK ( M.CopyTicks ( 1000, 10, 1.0, false ) == 1000 );
    CHECK ( M.CopyTicks ( 1000, 1, 8.0, false ) == 125 );
    CHECK ( M.LocalTicks ( 1, 8.0 ) == 1 );                // never free

    // The rig's drive speed is the fastest drive installed; none = hard disk
    CHECK ( M.Rig ( V ( "Kestrel K3 1300" ) ).storage == 1.0 );
    std::vector<std::string> inst = V ( "Kestrel K3 1300" ); inst.push_back ( "Coreline SATA SSD" ); inst.push_back ( "Valkyr NVMe Gen4 SSD" );
    CLOSE ( M.Rig ( inst ).storage, 5.0, 1e-9 );
    int drives = 0, last = 10, lastcost = 0;
    for ( size_t i = 0; i < M.parts.size (); ++i )
        if ( M.parts[i].kind == RI_HW_STORAGE ) {
            ++drives;
            CHECK ( M.parts[i].value > last && M.parts[i].cost > lastcost );       // listed slowest first, each dearer
            last = M.parts[i].value; lastcost = M.parts[i].cost;
        }
    CHECK ( drives == 4 );

    // A drive survives a gateway change and a refit
    RiHwFixResult r = RiHwFixGateway ( M, inst, "The TRINITY-1686a gateway", 8, 125000 );
    CHECK ( Count ( r.installed, "Valkyr NVMe Gen4 SSD" ) == 1 );
}

static void TestFix ()
{
    // A new agent / an old ALPHA save
    RiHwFixResult r = RiHwFixGateway ( M, V ( "CPU ( 60 Ghz )" ), "Gateway ALPHA       ", 1, 15000 );
    CHECK ( r.changed );
    CHECK ( r.installed.size () == 3 && Count ( r.installed, "Kestrel K3 1300" ) == 1 && Count ( r.installed, "Coreline 4 GB DDR3-1333" ) == 2 );

    // Other hardware stays, in order, after the parts
    std::vector<std::string> in = V ( "CPU ( 60 Ghz )" ); in.insert ( in.begin (), "Gateway Motion Sensor" ); in.push_back ( "Task Manager Scheduler" );
    r = RiHwFixGateway ( M, in, "Gateway ALPHA       ", 1, 15000 );
    CHECK ( r.installed.size () == 5 && r.installed[3] == "Gateway Motion Sensor" && r.installed[4] == "Task Manager Scheduler" );

    // Idempotent
    RiHwFixResult again = RiHwFixGateway ( M, r.installed, "Gateway ALPHA       ", 1, 15000 );
    CHECK ( !again.changed && Same ( again.installed, r.installed ) && again.removed.empty () && again.added.empty () );

    // ZION with three Turbo 200s: three K7 2750s (closest rating, same total)
    r = RiHwFixGateway ( M, V ( "CPU ( Turbo 200 Ghz )", 3 ), "The ZION-780 series Workstation", 3, 50000 );
    CHECK ( Count ( r.installed, "Kestrel K7 2750" ) == 3 );

    // OMEGA with sixteen Turbo 200s: fewer, bigger server chips with a similar total
    r = RiHwFixGateway ( M, V ( "CPU ( Turbo 200 Ghz )", 16 ), "The OMEGA Parallel Supercomputer        ", 16, 100000 );
    {
        int n = 0; double total = 0;
        for ( size_t i = 0; i < r.installed.size (); ++i ) {
            const RiHwPart *p = M.FindPart ( r.installed[i] );
            if ( p && p->kind == RI_HW_CPU ) { ++n; total += M.CpuTotal ( *p ); }
        }
        CHECK ( n >= 2 && n < 16 );
        CHECK ( total > 3200 * 0.75 && total < 3200 * 1.3 );
    }

    // Moving to a gateway that does not take the parts: incompatible ones go, a CPU is supplied,
    // extra graphics cards are trimmed weakest first
    std::vector<std::string> rig;
    rig.push_back ( "Kestrel K7 2750" ); rig.push_back ( "Vertex GTR 1070" ); rig.push_back ( "Vertex GT 720" );
    rig.push_back ( "Valkyr 32 GB DDR4-3200" );
    r = RiHwFixGateway ( M, rig, "Gateway ALPHA       ", 1, 15000 );
    CHECK ( Count ( r.installed, "Kestrel K7 2750" ) == 0 && Count ( r.removed, "Kestrel K7 2750" ) == 1 );
    CHECK ( Count ( r.installed, "Vertex GTR 1070" ) == 1 && Count ( r.installed, "Vertex GT 720" ) == 0 );
    CHECK ( Count ( r.installed, "Valkyr 32 GB DDR4-3200" ) == 0 );
    CHECK ( Count ( r.installed, "Halcyon Celer G1830" ) == 1 );       // cheapest CPU that fits
    CHECK ( Count ( r.installed, "Coreline 4 GB DDR3-1333" ) == 2 );

    // Too many CPUs for the slots: weakest go
    std::vector<std::string> two; two.push_back ( "Kestrel K3 1300" ); two.push_back ( "Halcyon h7-4770" ); two.push_back ( "Coreline 8 GB DDR3-1333" );      // one stick is a valid set
    r = RiHwFixGateway ( M, two, "Gateway ALPHA       ", 1, 15000 );
    CHECK ( Count ( r.installed, "Halcyon h7-4770" ) == 1 && Count ( r.installed, "Kestrel K3 1300" ) == 0 );
}

static void TestPower ()
{
    // Every processor and graphics card on sale draws power; coolers and supplies have a size
    int coolers = 0, psus = 0;
    double biggestpsu = 0, biggestcooler = 0;
    for ( size_t i = 0; i < M.parts.size (); ++i ) {
        const RiHwPart &p = M.parts[i];
        if ( ( p.kind == RI_HW_CPU && !p.legacy ) || p.kind == RI_HW_GPU ) CHECK ( p.watts > 0 );
        if ( p.kind == RI_HW_COOLING ) { ++coolers; CHECK ( p.value > M.rules.stockcooling && p.upkeep > 0 ); if ( p.value > biggestcooler ) biggestcooler = p.value; }
        if ( p.kind == RI_HW_PSU )     { ++psus;    CHECK ( p.value > M.rules.stockpsu ); if ( p.value > biggestpsu ) biggestpsu = p.value; }
    }
    CHECK ( coolers >= 5 && psus >= 5 );
    CHECK ( biggestpsu >= 16 * 350 + 4 * 700 + M.rules.basewatts );       // the hungriest rig any gateway holds can be powered
    CHECK ( biggestcooler >= biggestpsu );

    // The starter gateway: stock supply and cooler are plenty, and a week flat out is free
    std::vector<std::string> start = V ( "Kestrel K3 1300" );
    start.push_back ( "Coreline 4 GB DDR3-1333" ); start.push_back ( "Coreline 4 GB DDR3-1333" );
    RiHwRig rig = M.Rig ( start );
    CLOSE ( M.FullDraw ( rig ), 80.0, 0.01 );
    CLOSE ( M.Draw ( rig, 0, 0 ), 28.0, 0.01 );
    CLOSE ( rig.cooling, 200.0, 0.01 );
    CLOSE ( rig.psu, 450.0, 0.01 );
    CHECK ( M.Throttle ( rig, M.FullDraw ( rig ) ) == 1.0 );
    CHECK ( M.Bill ( rig, M.Draw ( rig, 0, 0 ) * 24 * 7, 7 ) == 0 );
    std::vector<std::string> fit = start;
    CHECK ( !M.PowerFit ( fit, true, NULL, NULL ) && fit == start );

    // A first graphics card still runs on the stock supply and cooler
    std::vector<std::string> early = start; early.push_back ( "Kestrel Radiant R7 360" );
    rig = M.Rig ( early );
    CHECK ( M.FullDraw ( rig ) <= rig.cooling && M.FullDraw ( rig ) <= rig.psu );

    // Throttling: cooling / draw, never below the minimum
    CLOSE ( M.Throttle ( rig, 400 ), 0.5, 1e-9 );
    CLOSE ( M.Throttle ( rig, 5000 ), M.rules.throttlemin, 1e-9 );
    CHECK ( M.Throttle ( rig, 200 ) == 1.0 );

    // The bill: energy above the allowance plus the cooler's upkeep
    std::vector<std::string> cooled = early; cooled.push_back ( "Coreline Chilled Rack" );
    rig = M.Rig ( cooled );
    CLOSE ( rig.cooling, 2000.0, 0.01 );
    CHECK ( rig.upkeep == 60 );
    CHECK ( M.Bill ( rig, 1000.0 * 24 * 7, 7 ) == (int) ( ( 168 - 7 * M.rules.freekwh ) * M.rules.kwhcost + 60 * 7 + 0.5 ) );
    CHECK ( M.Bill ( rig, 0, 7 ) == 420 );

    // Fitting parts: a graphics card takes a free slot, then replaces the weakest; a supply replaces the supply
    const RiHwPlatform &alpha = M.PlatformFor ( "Gateway ALPHA" );
    std::vector<std::string> a = M.AfterInstall ( early, *M.FindPart ( "Vertex GTR 950" ), alpha, 1 );
    CHECK ( Count ( a, "Vertex GTR 950" ) == 1 && Count ( a, "Kestrel Radiant R7 360" ) == 0 );
    a = M.AfterInstall ( a, *M.FindPart ( "Coreline 650W Power Supply" ), alpha, 1 );
    a = M.AfterInstall ( a, *M.FindPart ( "Coreline 850W Power Supply" ), alpha, 1 );
    CHECK ( Count ( a, "Coreline 650W Power Supply" ) == 0 && Count ( a, "Coreline 850W Power Supply" ) == 1 );
    CLOSE ( M.Rig ( a ).psu, 850.0, 0.01 );
    a = M.AfterInstall ( a, *M.FindPart ( "Halcyon h7-4770" ), alpha, 1 );
    CHECK ( Count ( a, "Halcyon h7-4770" ) == 1 && Count ( a, "Kestrel K3 1300" ) == 0 );

    // The one-time fit for older gateways: the smallest supply and cooler that cover full load
    std::vector<std::string> big = V ( "Kestrel K9 7970", 2 );
    big.push_back ( "Halcyon Bastion 8495" ); big.push_back ( "Vertex RTR 4090" ); big.push_back ( "Vertex RTR 4090" );
    std::vector<std::string> added;
    CHECK ( M.PowerFit ( big, true, &added, NULL ) && added.size () == 2 );
    rig = M.Rig ( big );
    CLOSE ( M.FullDraw ( rig ), 15.0 + 170 + 170 + 350 + 450 + 450, 0.01 );
    CHECK ( rig.psu >= M.FullDraw ( rig ) && rig.cooling >= M.FullDraw ( rig ) );
    CHECK ( Count ( big, "Valkyr 2000W Titanium Power Supply" ) == 1 && Count ( big, "Coreline Chilled Rack" ) == 1 );
    CHECK ( !M.PowerFit ( big, true, NULL, NULL ) );

    // Coolers and supplies survive a gateway change
    RiHwFixResult r = RiHwFixGateway ( M, big, "The TRINITY-1686a gateway", 8, 500000 );
    CHECK ( Count ( r.installed, "Coreline Chilled Rack" ) == 1 && Count ( r.installed, "Valkyr 2000W Titanium Power Supply" ) == 1 );
}

static RiCpuTaskView TV ( int pid, const char *tool, double share )
{
    RiCpuTaskView v; v.pid = pid; v.tool = tool; v.share = share;
    return v;
}

static double Hold ( const std::vector<RiCpuTaskOrder> &plan, int pid )
{
    for ( size_t i = 0; i < plan.size (); ++i ) if ( plan[i].pid == pid ) return plan[i].clear ? -1.0 : plan[i].hold;
    return -2.0;
}

static void TestPresets ()
{
    // Names
    CHECK ( RiCpuPresetCleanName ( "  Cracking Run! " ) == "cracking-run" );
    CHECK ( RiCpuPresetCleanName ( "a_very_long_name_that_goes_on" ).size () == RI_CPU_PRESET_NAMELEN );
    CHECK ( RiCpuPresetCleanName ( "!!!" ).empty () && RiCpuPresetCleanName ( " - " ).empty () );

    // Capture: copies of one tool are added up
    std::vector<RiCpuTaskView> run;
    run.push_back ( TV ( 1, "Password_Breaker", 0.6 ) );
    run.push_back ( TV ( 2, "Trace_Tracker", 0.2 ) );
    run.push_back ( TV ( 3, "Log_Deleter", 0.1 ) );
    run.push_back ( TV ( 4, "Log_Deleter", 0.1 ) );
    RiCpuPreset p = RiCpuPresetCapture ( "cracking", run );
    CHECK ( p.entries.size () == 3 );
    CLOSE ( p.Find ( "Password_Breaker" )->share, 0.6, 1e-9 );
    CLOSE ( p.Find ( "Log_Deleter" )->share, 0.2, 1e-9 );
    CHECK ( RiCpuPresetSummary ( p, 2 ) == "Password Breaker 60%, Log Deleter 20%, ..." );

    // Plan, same tasks: every task held at what it had
    std::vector<RiCpuTaskOrder> plan = RiCpuPresetPlan ( p, run );
    CLOSE ( Hold ( plan, 1 ), 0.6, 1e-4 );
    CLOSE ( Hold ( plan, 2 ), 0.2, 1e-4 );
    CLOSE ( Hold ( plan, 3 ), 0.1, 1e-4 );
    double sum = 0;
    for ( size_t i = 0; i < plan.size (); ++i ) sum += plan[i].hold;
    CHECK ( sum <= 1.0 && sum > 0.9999 );

    // Only some of its tools running: they use the whole CPU in the same proportion
    std::vector<RiCpuTaskView> two;
    two.push_back ( TV ( 7, "Password_Breaker", 0.5 ) );
    two.push_back ( TV ( 8, "Trace_Tracker", 0.5 ) );
    plan = RiCpuPresetPlan ( p, two );
    CLOSE ( Hold ( plan, 7 ), 0.75, 1e-4 );
    CLOSE ( Hold ( plan, 8 ), 0.25, 1e-4 );

    // A tool the preset does not name: it is left free and room is kept for it
    two.push_back ( TV ( 9, "File_Copier", 0.0 ) );
    plan = RiCpuPresetPlan ( p, two );
    CHECK ( Hold ( plan, 9 ) == -1.0 );
    CLOSE ( Hold ( plan, 7 ), 0.6, 1e-4 );              // the preset leaves 20%: nothing to scale
    CLOSE ( Hold ( plan, 8 ), 0.2, 1e-4 );
    run.push_back ( TV ( 9, "File_Copier", 0.0 ) );     // all of the preset's tools and one more: 6% is kept
    plan = RiCpuPresetPlan ( p, run );
    CLOSE ( Hold ( plan, 1 ), 0.6 * 0.94, 1e-4 );
    CLOSE ( Hold ( plan, 3 ), 0.1 * 0.94, 1e-4 );

    // Nothing of the preset running: everything is left alone
    std::vector<RiCpuTaskView> other ( 1, TV ( 5, "IP_Probe", 1.0 ) );
    plan = RiCpuPresetPlan ( p, other );
    CHECK ( plan.size () == 1 && plan[0].clear );

    // The store: six slots, replace by name, find by name or number, active follows deletes
    RiCpuPresetStore s;
    std::string err;
    CHECK ( !s.Put ( RiCpuPreset (), &err ) && !err.empty () );
    for ( int i = 0; i < RI_CPU_PRESET_MAX; ++i ) {
        RiCpuPreset q = p;
        q.name = s.FreeName ();
        CHECK ( s.Put ( q, NULL ) );
    }
    CHECK ( (int) s.list.size () == RI_CPU_PRESET_MAX && s.list[0].name == "preset-1" );
    RiCpuPreset extra = p; extra.name = "one-too-many";
    CHECK ( !s.Put ( extra, &err ) );
    extra.name = "Preset 3";                             // same name after cleaning: replaces
    extra.entries.resize ( 1 );
    CHECK ( s.Put ( extra, NULL ) && (int) s.list.size () == RI_CPU_PRESET_MAX && s.list[2].entries.size () == 1 );
    CHECK ( s.Find ( "PRESET-4" ) == 3 && s.Find ( "2" ) == 1 && s.Find ( "nope" ) == -1 && s.Find ( "9" ) == -1 );
    s.active = 4;
    CHECK ( s.Remove ( 1 ) && s.active == 3 && s.list[3].name == "preset-5" );
    CHECK ( s.Remove ( 3 ) && s.active == -1 );
    CHECK ( s.FreeName () == "preset-2" );

    // Save and load
    s.active = 1;
    FILE *f = tmpfile ();
    CHECK ( f != NULL );
    if ( f ) {
        s.Save ( f );
        rewind ( f );
        RiCpuPresetStore t;
        CHECK ( t.Load ( f ) );
        CHECK ( t.list.size () == s.list.size () && t.active == 1 && t.list[1].name == s.list[1].name );
        CHECK ( t.list[0].entries.size () == 3 );
        CLOSE ( t.list[0].Find ( "Password_Breaker" )->share, 0.6, 1e-6 );
        RiCpuPresetStore u;
        CHECK ( !u.Load ( f ) && u.list.empty () );         // end of file: refused, left empty
        fclose ( f );
    }
}

int main ()
{
    LoadFile ( "data/hardware/base.json", false );
    LoadFile ( "data/hardware/modern.json", false );
    LoadFile ( "data/hwmodel/base.json", true );

    TestData ();
    TestArithmetic ();
    TestCompatibility ();
    TestRamSticks ();
    TestStorage ();
    TestFix ();
    TestPower ();
    TestPresets ();

    if ( failures ) { printf ( "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_hw_tests: all passed\n" );
    return 0;
}
