// ReImagined: unit tests for the F0-3 extension plumbing.
// No framework on purpose: one file, plain asserts with messages, exit code = failures.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "reimagined/core/ids.h"
#include "reimagined/core/objectregistry.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/core/toolregistry.h"

// Minimal stand-ins for the game classes the registries only point at.
class UplinkObject          { public: virtual ~UplinkObject () {} virtual int Kind () { return 0; } };
class UplinkTask            { public: virtual ~UplinkTask () {} int arg = 0; };
class LocalInterfaceScreen  { public: virtual ~LocalInterfaceScreen () {} int index = -1; };
class RemoteInterfaceScreen { public: virtual ~RemoteInterfaceScreen () {} };

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

static const char *TMPFILE = "ri_test_save.bin";


// ============================================================================
// Test extensions (registered statically, exactly as feature code does)

struct AlphaState { int32_t counter; char name [32]; };
static AlphaState g_alpha;
static int g_alphaResets = 0;

static void Alpha_Reset () { g_alpha.counter = -1; strcpy ( g_alpha.name, "default" ); ++g_alphaResets; }
static void Alpha_Save ( FILE *f ) { fwrite ( &g_alpha.counter, 4, 1, f ); fwrite ( g_alpha.name, sizeof ( g_alpha.name ), 1, f ); }
static bool Alpha_Load ( FILE *f, int version )
{
    if ( fread ( &g_alpha.counter, 4, 1, f ) != 1 ) return false;
    if ( version >= 2 ) { if ( fread ( g_alpha.name, sizeof ( g_alpha.name ), 1, f ) != 1 ) return false; }
    else strcpy ( g_alpha.name, "from-v1" );
    return true;
}
RI_REGISTER_SAVE_EXTENSION ( "CORE.test_alpha", 2, Alpha_Save, Alpha_Load, Alpha_Reset );

// Beta reads less than it wrote: the reader must still land on the next block.
static int32_t g_beta [4];
static void Beta_Reset () { memset ( g_beta, 0, sizeof ( g_beta ) ); }
static void Beta_Save ( FILE *f ) { fwrite ( g_beta, sizeof ( g_beta ), 1, f ); }
static bool Beta_Load ( FILE *f, int ) { return fread ( g_beta, 4, 1, f ) == 1; }   // only the first int
RI_REGISTER_SAVE_EXTENSION ( "CORE.test_beta", 1, Beta_Save, Beta_Load, Beta_Reset );

// Gamma is optional: only written when it has data.
static bool g_gammaHasData = false;
static int32_t g_gamma = 0;
static void Gamma_Reset () { g_gamma = 0; }
static void Gamma_Save ( FILE *f ) { fwrite ( &g_gamma, 4, 1, f ); }
static bool Gamma_Load ( FILE *f, int ) { return fread ( &g_gamma, 4, 1, f ) == 1; }
static bool Gamma_ShouldSave () { return g_gammaHasData; }
static RiSaveExtRegistrar g_gammaReg ( "CORE.test_gamma", 1, Gamma_Save, Gamma_Load, Gamma_Reset, Gamma_ShouldSave );

// Delta's load can be told to fail or to over-read.
static int g_deltaMode = 0;     // 0 ok, 1 fail, 2 over-read
static int32_t g_delta = 0;
static int g_deltaResets = 0;
static void Delta_Reset () { g_delta = 7; ++g_deltaResets; }
static void Delta_Save ( FILE *f ) { fwrite ( &g_delta, 4, 1, f ); }
static bool Delta_Load ( FILE *f, int )
{
    if ( g_deltaMode == 1 ) return false;
    if ( fread ( &g_delta, 4, 1, f ) != 1 ) return false;
    if ( g_deltaMode == 2 ) { int32_t extra; return fread ( &extra, 4, 1, f ) == 1; }
    return true;
}
RI_REGISTER_SAVE_EXTENSION ( "CORE.test_delta", 1, Delta_Save, Delta_Load, Delta_Reset );


// ============================================================================
// Helpers

static const int32_t PREFIX = 0x11223344;
static const int32_t SUFFIX = 0x55667788;

// Write PREFIX, the chunk, SUFFIX: the same shape as Game::Save (core data, chunk, more data).
static void WriteSave ()
{
    FILE *f = fopen ( TMPFILE, "wb" );
    fwrite ( &PREFIX, 4, 1, f );
    CHECK ( RiSaveExtWriteChunk ( f ) );
    fwrite ( &SUFFIX, 4, 1, f );
    fclose ( f );
}

// Read it back; returns the chunk result and checks we end exactly at SUFFIX.
static bool ReadSave ()
{
    FILE *f = fopen ( TMPFILE, "rb" );
    int32_t v = 0;
    CHECK ( fread ( &v, 4, 1, f ) == 1 && v == PREFIX );
    RiSaveExtResetAll ();
    bool ok = RiSaveExtReadChunk ( f );
    if ( ok ) {
        v = 0;
        CHECK ( fread ( &v, 4, 1, f ) == 1 && v == SUFFIX );
    }
    fclose ( f );
    return ok;
}

static void PutI32 ( FILE *f, int32_t v ) { fwrite ( &v, 4, 1, f ); }
static void PutBlock ( FILE *f, const char *tag, int32_t version, const void *payload, int32_t size )
{
    PutI32 ( f, (int32_t) strlen ( tag ) );
    fwrite ( tag, strlen ( tag ), 1, f );
    PutI32 ( f, version );
    PutI32 ( f, size );
    if ( size ) fwrite ( payload, (size_t) size, 1, f );
}


// ============================================================================
// Save extension tests

static void TestRoundTrip ()
{
    RiSaveExtResetAll ();
    CHECK ( g_alpha.counter == -1 && strcmp ( g_alpha.name, "default" ) == 0 );

    g_alpha.counter = 42; strcpy ( g_alpha.name, "agent" );
    g_beta[0] = 9; g_beta[3] = 99;
    g_gammaHasData = true; g_gamma = 5;
    g_deltaMode = 0; g_delta = 123;
    WriteSave ();

    CHECK ( ReadSave () );
    CHECK ( g_alpha.counter == 42 && strcmp ( g_alpha.name, "agent" ) == 0 );
    CHECK ( g_beta[0] == 9 );           // under-read is fine
    CHECK ( g_beta[3] == 0 );           // (only the first int was loaded)
    CHECK ( g_gamma == 5 );
    CHECK ( g_delta == 123 );
    CHECK ( RiSaveExtLastLoadStats ().loaded == 4 );
    CHECK ( RiSaveExtLastLoadStats ().unknown == 0 );
}

static void TestShouldSaveSkipsBlock ()
{
    g_gammaHasData = false; g_gamma = 5;
    g_deltaMode = 0;
    WriteSave ();
    CHECK ( ReadSave () );
    CHECK ( g_gamma == 0 );             // absent block -> defaults
    CHECK ( RiSaveExtLastLoadStats ().loaded == 3 );
}

static void TestUnknownAndTooNewBlocksSkipped ()
{
    // Hand-built chunk: unknown block, alpha v3 (newer than this build), alpha-like
    // block from an old v1, then delta. Followed by SUFFIX.
    FILE *f = fopen ( TMPFILE, "wb" );
    PutI32 ( f, PREFIX );
    fwrite ( "RIXC", 4, 1, f );
    PutI32 ( f, 1 );
    char junk [100]; memset ( junk, 0xAB, sizeof ( junk ) );
    PutBlock ( f, "B9.from_a_future_feature", 4, junk, sizeof ( junk ) );
    int32_t newer = 1000;
    PutBlock ( f, "CORE.test_alpha", 3, &newer, 4 );
    int32_t deltaValue = 555;
    PutBlock ( f, "CORE.test_delta", 1, &deltaValue, 4 );
    int32_t betaValue [4] = { 31, 32, 33, 34 };
    PutBlock ( f, "CORE.test_beta", 1, betaValue, sizeof ( betaValue ) );
    PutI32 ( f, 0 );
    fwrite ( "RIXE", 4, 1, f );
    PutI32 ( f, SUFFIX );
    fclose ( f );

    g_deltaMode = 0;
    CHECK ( ReadSave () );
    CHECK ( g_alpha.counter == -1 );    // too new -> stays at defaults
    CHECK ( g_delta == 555 );
    CHECK ( g_beta[0] == 31 );
    CHECK ( RiSaveExtLastLoadStats ().unknown == 1 );
    CHECK ( RiSaveExtLastLoadStats ().tooNew == 1 );
    CHECK ( RiSaveExtLastLoadStats ().loaded == 2 );
}

static void TestOlderVersionStillLoads ()
{
    FILE *f = fopen ( TMPFILE, "wb" );
    PutI32 ( f, PREFIX );
    fwrite ( "RIXC", 4, 1, f );
    PutI32 ( f, 1 );
    int32_t counter = 77;
    PutBlock ( f, "CORE.test_alpha", 1, &counter, 4 );
    PutI32 ( f, 0 );
    fwrite ( "RIXE", 4, 1, f );
    PutI32 ( f, SUFFIX );
    fclose ( f );

    CHECK ( ReadSave () );
    CHECK ( g_alpha.counter == 77 && strcmp ( g_alpha.name, "from-v1" ) == 0 );
}

static void TestFailingBlockIsIsolated ()
{
    g_alpha.counter = 1; strcpy ( g_alpha.name, "x" );
    g_delta = 900;
    g_deltaMode = 0;
    WriteSave ();

    // load() returns false
    g_deltaMode = 1;
    int resetsBefore = g_deltaResets;
    CHECK ( ReadSave () );
    CHECK ( g_delta == 7 );                         // reset to defaults
    CHECK ( g_deltaResets == resetsBefore + 2 );    // ResetAll + failure reset
    CHECK ( g_alpha.counter == 1 );                 // other blocks unaffected
    CHECK ( RiSaveExtLastLoadStats ().failed == 1 );

    // load() reads past its block
    g_deltaMode = 2;
    CHECK ( ReadSave () );
    CHECK ( g_delta == 7 );
    CHECK ( RiSaveExtLastLoadStats ().failed == 1 );
    g_deltaMode = 0;
}

static void TestDamagedChunk ()
{
    FILE *f = fopen ( TMPFILE, "wb" );
    PutI32 ( f, PREFIX );
    fwrite ( "XXXX", 4, 1, f );
    fclose ( f );
    CHECK ( !ReadSave () );

    // Truncated in the middle of a block
    f = fopen ( TMPFILE, "wb" );
    PutI32 ( f, PREFIX );
    fwrite ( "RIXC", 4, 1, f );
    PutI32 ( f, 1 );
    PutI32 ( f, 15 );
    fwrite ( "CORE.test_alpha", 15, 1, f );
    PutI32 ( f, 2 );
    PutI32 ( f, 1000 );
    fclose ( f );
    CHECK ( !ReadSave () );

    // Format from the future
    f = fopen ( TMPFILE, "wb" );
    PutI32 ( f, PREFIX );
    fwrite ( "RIXC", 4, 1, f );
    PutI32 ( f, RI_SAVEEXT_FORMAT + 1 );
    fclose ( f );
    CHECK ( !ReadSave () );
}

static void TestEmptyRegistryChunkShape ()
{
    // The chunk always has magic, format, terminator and end magic: 16 bytes minimum.
    FILE *f = fopen ( TMPFILE, "wb" );
    g_gammaHasData = false;
    RiSaveExtWriteChunk ( f );
    long size = ftell ( f );
    fclose ( f );
    CHECK ( size > 16 );
}

static void TestSaveExtRegistration ()
{
    int problems = RiRegistryProblemCount ();
    RiSaveExtension dup = { "CORE.test_alpha", 1, Alpha_Save, Alpha_Load, NULL, NULL };
    CHECK ( !RiRegisterSaveExtension ( dup ) );
    RiSaveExtension spaces = { "has space", 1, Alpha_Save, Alpha_Load, NULL, NULL };
    CHECK ( !RiRegisterSaveExtension ( spaces ) );
    RiSaveExtension noversion = { "CORE.v0", 0, Alpha_Save, Alpha_Load, NULL, NULL };
    CHECK ( !RiRegisterSaveExtension ( noversion ) );
    CHECK ( RiRegistryProblemCount () == problems + 3 );
    CHECK ( RiFindSaveExtension ( "CORE.test_beta" ) != NULL );
    CHECK ( RiFindSaveExtension ( "nope" ) == NULL );
}


// ============================================================================
// Id ranges

static void TestIdRanges ()
{
    // Vanilla ids are outside every range
    CHECK ( RiSlotForId ( RI_ID_OID, 79 ) == -1 );
    CHECK ( RiSlotForId ( RI_ID_LOCALSCREEN, 17 ) == -1 );
    CHECK ( RiSlotForId ( RI_ID_REMOTESCREEN, 37 ) == -1 );
    CHECK ( RiSlotForId ( RI_ID_NOTIFYTYPE, 14 ) == -1 );

    CHECK ( RiSlotForId ( RI_ID_OID, RI_OID_FIRST ( RI_SLOT_A5 ) ) == RI_SLOT_A5 );
    CHECK ( RiSlotForId ( RI_ID_OID, RI_OID_LAST ( RI_SLOT_A5 ) ) == RI_SLOT_A5 );
    CHECK ( RiSlotForId ( RI_ID_OID, RI_OID_LAST ( RI_SLOT_A5 ) + 1 ) == RI_SLOT_A5 + 1 );
    CHECK ( RiSlotForId ( RI_ID_LOCALSCREEN, RI_LOCALSCREEN_FIRST ( RI_SLOT_C3AI ) + 3 ) == RI_SLOT_C3AI );
    CHECK ( RiSlotForId ( RI_ID_REMOTESCREEN, RI_REMOTESCREEN_LAST ( RI_SLOT_B2 ) ) == RI_SLOT_B2 );
    CHECK ( RiSlotForId ( RI_ID_NOTIFYTYPE, RI_NOTIFYTYPE_FIRST ( RI_SLOT_B4 ) ) == RI_SLOT_B4 );
    CHECK ( RiSlotForId ( RI_ID_OID, RI_OID_LAST ( RI_SLOT_COUNT - 1 ) + 1 ) == -1 );

    CHECK ( strcmp ( RiSlotName ( RI_SLOT_A5 ), "A5" ) == 0 );
    CHECK ( strcmp ( RiSlotName ( RI_SLOT_MODS ), "MODS" ) == 0 );
    CHECK ( strcmp ( RiSlotName ( 40 ), "FREE" ) == 0 );

    // Every OID range fits in a signed 32-bit int, as saved by fwrite ( int )
    CHECK ( RI_OID_LAST ( RI_SLOT_COUNT - 1 ) < 0x7fffffff );
}


// ============================================================================
// Registries

class TestObject : public UplinkObject { public: int Kind () override { return 77; } };
#define OID_RI_TEST_OBJECT  ( RI_OID_FIRST(RI_SLOT_CORE) + 0 )
RI_REGISTER_UPLINK_OBJECT ( OID_RI_TEST_OBJECT, TestObject );

class TestTask : public UplinkTask {};
class ArgTask  : public UplinkTask { public: ArgTask ( int a ) { arg = a; } };
RI_REGISTER_TOOL      ( "Test_Tool", TestTask, RI_TOOL_NONE );
RI_REGISTER_TOOL_EXPR ( "Test_Tool_Arg", new ArgTask ( 3 ), RI_TOOL_FOLLOWMOUSE );

class TestLocal  : public LocalInterfaceScreen {};
class TestRemote : public RemoteInterfaceScreen {};
#define SCREEN_RI_TEST_LOCAL    ( RI_LOCALSCREEN_FIRST(RI_SLOT_CORE) + 0 )
#define SCREEN_RI_TEST_LOCAL2   ( RI_LOCALSCREEN_FIRST(RI_SLOT_CORE) + 1 )
#define SCREEN_RI_TEST_REMOTE   ( RI_REMOTESCREEN_FIRST(RI_SLOT_CORE) + 0 )
#define OID_RI_TEST_SCREEN      ( RI_OID_FIRST(RI_SLOT_CORE) + 1 )
RI_REGISTER_LOCAL_SCREEN       ( SCREEN_RI_TEST_LOCAL, TestLocal );
RI_REGISTER_REMOTE_SCREEN_TYPE ( SCREEN_RI_TEST_REMOTE, TestRemote );
RI_REGISTER_REMOTE_SCREEN_OID  ( OID_RI_TEST_SCREEN, TestRemote );

static LocalInterfaceScreen *MakeIndexed ( int index )
{
    if ( index < 0 ) return NULL;               // refuse
    LocalInterfaceScreen *s = new TestLocal ();
    s->index = index;
    return s;
}
RI_REGISTER_LOCAL_SCREEN_FN ( SCREEN_RI_TEST_LOCAL2, MakeIndexed );

static void TestObjectRegistry ()
{
    UplinkObject *o = RiCreateUplinkObject ( OID_RI_TEST_OBJECT );
    CHECK ( o && o->Kind () == 77 );
    delete o;
    CHECK ( RiCreateUplinkObject ( OID_RI_TEST_OBJECT + 50 ) == NULL );
    CHECK ( strcmp ( RiUplinkObjectName ( OID_RI_TEST_OBJECT ), "TestObject" ) == 0 );

    int problems = RiRegistryProblemCount ();
    CHECK ( !RiRegisterUplinkObject ( 20, []() -> UplinkObject * { return new TestObject (); }, "vanilla clash" ) );
    CHECK ( !RiRegisterUplinkObject ( OID_RI_TEST_OBJECT, []() -> UplinkObject * { return new TestObject (); }, "dup" ) );
    CHECK ( RiRegistryProblemCount () == problems + 2 );
}

static void TestToolRegistry ()
{
    const RiToolInfo *t = RiFindTool ( "Test_Tool" );
    CHECK ( t && t->flags == RI_TOOL_NONE );
    UplinkTask *task = t ? t->create () : NULL;
    CHECK ( task != NULL );
    delete task;

    t = RiFindTool ( "Test_Tool_Arg" );
    CHECK ( t && ( t->flags & RI_TOOL_FOLLOWMOUSE ) );
    task = t ? t->create () : NULL;
    CHECK ( task && task->arg == 3 );
    delete task;

    CHECK ( RiFindTool ( "test_tool" ) == NULL );   // case-sensitive, as before
    CHECK ( RiFindTool ( NULL ) == NULL );

    int problems = RiRegistryProblemCount ();
    CHECK ( !RiRegisterTool ( "Test_Tool", []() -> UplinkTask * { return new TestTask (); }, 0 ) );
    CHECK ( RiRegistryProblemCount () == problems + 1 );
}

static void TestScreenRegistry ()
{
    LocalInterfaceScreen *ls = RiCreateLocalScreen ( SCREEN_RI_TEST_LOCAL, -1 );
    CHECK ( ls != NULL );
    delete ls;

    CHECK ( RiCreateLocalScreen ( SCREEN_RI_TEST_LOCAL2, -1 ) == NULL );    // refused
    ls = RiCreateLocalScreen ( SCREEN_RI_TEST_LOCAL2, 4 );
    CHECK ( ls && ls->index == 4 );
    delete ls;

    CHECK ( RiHasLocalScreen ( SCREEN_RI_TEST_LOCAL ) );
    CHECK ( !RiHasLocalScreen ( 7 ) );          // vanilla SCREEN_STATUS is not in the registry

    RemoteInterfaceScreen *rs = RiCreateRemoteScreenByType ( SCREEN_RI_TEST_REMOTE );
    CHECK ( rs != NULL );
    delete rs;
    rs = RiCreateRemoteScreenByOID ( OID_RI_TEST_SCREEN );
    CHECK ( rs != NULL );
    delete rs;
    CHECK ( RiCreateRemoteScreenByType ( 6 ) == NULL );

    int problems = RiRegistryProblemCount ();
    CHECK ( !RiRegisterLocalScreen ( 16, []( int ) -> LocalInterfaceScreen * { return NULL; }, "vanilla IRC id" ) );
    CHECK ( !RiRegisterRemoteScreenByType ( SCREEN_RI_TEST_REMOTE, []() -> RemoteInterfaceScreen * { return NULL; }, "dup" ) );
    CHECK ( RiRegistryProblemCount () == problems + 2 );
}


int main ()
{
    // Static registrations above must not have produced any problems
    CHECK ( RiRegistryProblemCount () == 0 );

    TestIdRanges ();
    TestRoundTrip ();
    TestShouldSaveSkipsBlock ();
    TestUnknownAndTooNewBlocksSkipped ();
    TestOlderVersionStillLoads ();
    TestFailingBlockIsIsolated ();
    TestDamagedChunk ();
    TestEmptyRegistryChunkShape ();
    TestSaveExtRegistration ();
    TestObjectRegistry ();
    TestToolRegistry ();
    TestScreenRegistry ();

    remove ( TMPFILE );

    printf ( "\n%d checks, %d failures\n", g_checks, g_failures );
    return g_failures == 0 ? 0 : 1;
}
