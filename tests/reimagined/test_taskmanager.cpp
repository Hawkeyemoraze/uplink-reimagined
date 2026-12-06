// ReImagined (A7): tests for the CPU share model and the Task Manager tier rules.

#include <stdio.h>
#include <stdint.h>
#include <math.h>

#include "vanbakel/cpumodel.h"
#include "reimagined/taskmanager/taskmodel.h"
#include "reimagined/taskmanager/softwarerules.h"
#include <string.h>
#include "reimagined/taskmanager/dnsrules.h"
#include "reimagined/world/phonerules.h"
#include "reimagined/taskmanager/devicerules.h"
#include "reimagined/c3/taprules.h"
#include "reimagined/c3/serules.h"

static int failures = 0;

#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)
#define NEAR(a,b) CHECK ( fabs ( (a) - (b) ) < 1e-6 )

static SvbCpuEntry E ( double w, double f = 0.0, double c = 1.0 )
{
    SvbCpuEntry e; e.weight = w; e.floor = f; e.ceiling = c; e.share = 0; e.starved = false; return e;
}

static double Total ( SvbCpuEntry *e, int n ) { double t = 0; for ( int i = 0; i < n; ++i ) t += e [i].share; return t; }

static void TestSolver ()
{
    // Plain weights: split by weight, total 100%
    { SvbCpuEntry e [] = { E(1), E(3) };
      SvbCpuSolve ( e, 2 );
      NEAR ( e[0].share, 0.25 ); NEAR ( e[1].share, 0.75 ); NEAR ( Total ( e, 2 ), 1.0 );
      CHECK ( !e[0].starved && !e[1].starved ); }

    // Zero weights: equal split
    { SvbCpuEntry e [] = { E(0), E(0), E(0), E(0) };
      SvbCpuSolve ( e, 4 );
      for ( int i = 0; i < 4; ++i ) NEAR ( e[i].share, 0.25 ); }

    // Ceiling: capped task keeps its cap, the rest goes to the others
    { SvbCpuEntry e [] = { E(1,0,0.1), E(1), E(1) };
      SvbCpuSolve ( e, 3 );
      NEAR ( e[0].share, 0.1 ); NEAR ( e[1].share, 0.45 ); NEAR ( e[2].share, 0.45 );
      CHECK ( !e[0].starved ); }

    // Floor: a small weight is lifted to its floor
    { SvbCpuEntry e [] = { E(0.01,0.4), E(1) };
      SvbCpuSolve ( e, 2 );
      NEAR ( e[0].share, 0.4 + 0.6 * 0.01 / 1.01 ); NEAR ( Total ( e, 2 ), 1.0 );
      CHECK ( e[0].share >= 0.4 ); }

    // All ceilings below 100%: the rest idles
    { SvbCpuEntry e [] = { E(1,0,0.2), E(1,0,0.3) };
      SvbCpuSolve ( e, 2 );
      NEAR ( e[0].share, 0.2 ); NEAR ( e[1].share, 0.3 ); }

    // Hold: floor == ceiling
    { SvbCpuEntry e [] = { E(1,0.5,0.5), E(1), E(1) };
      SvbCpuSolve ( e, 3 );
      NEAR ( e[0].share, 0.5 ); NEAR ( e[1].share, 0.25 ); NEAR ( e[2].share, 0.25 ); }

    // Over-committed floors are scaled together and everyone short is starved
    { SvbCpuEntry e [] = { E(1,0.8), E(1,0.8), E(1) };
      SvbCpuSolve ( e, 3 );
      NEAR ( e[0].share, 0.5 ); NEAR ( e[1].share, 0.5 ); NEAR ( e[2].share, 0.0 );
      CHECK ( e[0].starved && e[1].starved && e[2].starved ); }

    // Too little CPU is starved, unless the task was capped low on purpose
    { SvbCpuEntry e [] = { E(0.01), E(1,0,0.02) , E(1) };
      SvbCpuSolve ( e, 3 );
      CHECK ( e[0].starved ); CHECK ( !e[1].starved ); CHECK ( !e[2].starved ); }

    // Nonsense in, sane out
    { SvbCpuEntry e [] = { E(-5,-1,-1), E(1e300,2,7) };
      SvbCpuSolve ( e, 2 );
      for ( int i = 0; i < 2; ++i ) CHECK ( e[i].share >= 0.0 && e[i].share <= 1.0 );
      CHECK ( Total ( e, 2 ) <= 1.0 + 1e-9 ); }
    SvbCpuSolve ( 0, 3 ); SvbCpuSolve ( 0, 0 );

    // Many tasks never exceed 100% and never crash
    { SvbCpuEntry e [300];
      for ( int i = 0; i < 300; ++i ) e [i] = E ( i + 1 );
      SvbCpuSolve ( e, 300 );
      CHECK ( Total ( e, 300 ) <= 1.0 + 1e-9 ); }
}

static void TestTiers ()
{
    CHECK ( RiTaskTierInfo ( 0 ).maxtasks == 8 );
    CHECK ( RiTaskTierInfo ( 3 ).maxtasks == 16 );
    CHECK ( RiTaskTierInfo ( 99 ).maxtasks == 16 );
    CHECK ( RiTaskTierInfo ( -4 ).maxtasks == 8 );
    CHECK ( !RiTaskTierInfo ( 0 ).limitcontrols );
    CHECK ( RiTaskTierInfo ( 1 ).limitcontrols );

    CHECK ( RiTaskMaxCopies ( "IP_Lookup", 3 ) == 1 );
    CHECK ( RiTaskMaxCopies ( "Password_Breaker", 0 ) == 2 );
    CHECK ( RiTaskMaxCopies ( "Password_Breaker", 2 ) == 4 );
    CHECK ( RiTaskMaxCopies ( "File_Copier", 0 ) == 3 );
    CHECK ( RiTaskMaxCopies ( "Some_Mod_Tool", 1 ) == 4 );

    CHECK ( RiTaskCanStart ( "File_Copier", 0, 0, 0 ) == 0 );
    CHECK ( RiTaskCanStart ( "File_Copier", 0, 8, 0 ) == 1 );
    CHECK ( RiTaskCanStart ( "File_Copier", 1, 8, 0 ) == 0 );
    CHECK ( RiTaskCanStart ( "Password_Breaker", 0, 3, 2 ) == 2 );
    CHECK ( RiTaskCanStart ( "Password_Breaker", 1, 3, 2 ) == 0 );
    CHECK ( RiTaskCanStart ( "IP_Lookup", 3, 3, 1 ) == 2 );
    CHECK ( RiTaskCanStart ( "Revelation", 0, 20, 5 ) == 0 );            // story tools are never refused
}

static void TestSoftwareRules ()
{
    // ReImagined: File_Copier / File_Deleter speed by version, mission file sizes
    NEAR ( RiFileToolSpeed ( 1.0f ), 1.0 ); NEAR ( RiFileToolSpeed ( 2.0f ), 1.5 ); NEAR ( RiFileToolSpeed ( 4.0f ), 3.0 ); NEAR ( RiFileToolSpeed ( 0.0f ), 1.0 );
    CHECK ( RiFileToolTicks ( 45, 1.0f ) == 45 && RiFileToolTicks ( 90, 2.0f ) == 60 && RiFileToolTicks ( 1, 4.0f ) == 1 );
    CHECK ( RiMissionFileSize ( 2, false, 1 ) == 1 && RiMissionFileSize ( 2, true, 1 ) == 1 && RiMissionFileSize ( 5, false, 0 ) == 2 && RiMissionFileSize ( 5, true, 0 ) == 6 );
    CHECK ( RiMissionFileSize ( 10, false, 1 ) <= 4 );
    // Dictionary Hacker speed by version
    NEAR ( RiDictionaryHackerSpeed ( 1.0f ), 1.0 );
    NEAR ( RiDictionaryHackerSpeed ( 2.0f ), 1.5 );
    NEAR ( RiDictionaryHackerSpeed ( 3.0f ), 2.0 );
    NEAR ( RiDictionaryHackerSpeed ( 4.0f ), 3.0 );
    NEAR ( RiDictionaryHackerSpeed ( 9.0f ), 3.0 );
    NEAR ( RiDictionaryHackerSpeed ( 0.0f ), 1.0 );
    NEAR ( RiDictionaryHackerSpeed ( -3.0f ), 1.0 );
    NEAR ( RiDictionaryHackerSpeed ( 1.9999f ), 1.5 );             // float noise around V2
    CHECK ( fabs ( RiDictionaryHackerTicksPerWord ( 0.2f, 2.0f ) - 0.2 / 1.5 ) < 1e-6 );
    // faster versions always need fewer ticks per word
    CHECK ( RiDictionaryHackerTicksPerWord ( 0.2f, 4.0f ) < RiDictionaryHackerTicksPerWord ( 0.2f, 3.0f ) );
    CHECK ( RiDictionaryHackerTicksPerWord ( 0.2f, 3.0f ) < RiDictionaryHackerTicksPerWord ( 0.2f, 2.0f ) );
    CHECK ( RiDictionaryHackerTicksPerWord ( 0.2f, 2.0f ) < RiDictionaryHackerTicksPerWord ( 0.2f, 1.0f ) );

    // Log text
    char b [128];
    RiSecurityToolLogText ( RI_LOGKIND_FIREWALL, b, sizeof ( b ) );
    CHECK ( strstr ( b, "Firewall" ) != 0 );
    RiSecurityToolLogText ( RI_LOGKIND_PROXY, b, sizeof ( b ) );
    CHECK ( strstr ( b, "Proxy" ) != 0 );
    RiSecurityToolLogText ( RI_LOGKIND_DICTIONARY, b, sizeof ( b ) );
    CHECK ( strstr ( b, "dictionary" ) != 0 );
    RiSecurityToolLogText ( 99, b, sizeof ( b ) );
    CHECK ( strlen ( b ) > 0 );
    char tiny [4];
    RiSecurityToolLogText ( RI_LOGKIND_DICTIONARY, tiny, sizeof ( tiny ) );
    CHECK ( strlen ( tiny ) == 3 );                                 // truncated and terminated
    RiSecurityToolLogText ( 0, 0, 10 ); RiSecurityToolLogText ( 0, b, 0 );
}

static void TestDevice ()
{
    char t [64];
    CHECK ( RiDeviceTrackText ( 0, 1.0f, "London", "14:32, 3 - 2 - 2010", t, sizeof ( t ) ) == RI_TRACK_OK );
    CHECK ( strcmp ( t, "London" ) == 0 );
    CHECK ( RiDeviceTrackText ( 0, 2.0f, "London", "14:32, 3 - 2 - 2010", t, sizeof ( t ) ) == RI_TRACK_OK );
    CHECK ( strcmp ( t, "London, 14:32" ) == 0 );
    CHECK ( RiDeviceTrackText ( 1, 2.0f, "London", "14:32", t, sizeof ( t ) ) == RI_TRACK_OFFLINE && t [0] == 0 );
    CHECK ( RiDeviceTrackText ( 2, 1.0f, "London", "14:32", t, sizeof ( t ) ) == RI_TRACK_OFFLINE );
    CHECK ( RiDeviceTrackText ( 0, 1.0f, 0, 0, t, sizeof ( t ) ) == RI_TRACK_NODATA );
    CHECK ( RiDeviceTrackText ( 0, 2.0f, "Tokyo", 0, t, sizeof ( t ) ) == RI_TRACK_OK && strcmp ( t, "Tokyo" ) == 0 );
}

static void TestSocial ()
{
    RiSeProfile a, b, a2;
    RiSeCompanyProfile ( "Acme Systems", &a );
    RiSeCompanyProfile ( "ACME systems", &a2 );
    RiSeCompanyProfile ( "Globex", &b );
    bool differ = false, same = true;
    for ( int i = 0; i < RI_SE_PRETEXTS; ++i ) {
        CHECK ( a.trait [i] >= 20 && a.trait [i] <= 80 );
        if ( a.trait [i] != a2.trait [i] ) same = false;
        if ( a.trait [i] != b.trait [i] ) differ = true;
    }
    CHECK ( same && differ );

    RiSeProfile p; for ( int i = 0; i < RI_SE_PRETEXTS; ++i ) p.trait [i] = 50;
    int email1 = RiSeChance ( 1.0f, RI_SE_EMAIL, 0, p, 0 );
    CHECK ( email1 == 10 + 25 + 5 );
    CHECK ( RiSeChance ( 1.0f, RI_SE_PHONE, 0, p, 0 ) == email1 + 10 );
    CHECK ( RiSeChance ( 3.0f, RI_SE_EMAIL, 0, p, 0 ) == email1 + 10 );
    CHECK ( RiSeChance ( 1.0f, RI_SE_EMAIL, 0, p, 1 ) == email1 - 10 );
    CHECK ( RiSeChance ( 1.0f, RI_SE_EMAIL, 0, p, 99 ) == 5 );
    p.trait [1] = 80;
    CHECK ( RiSeChance ( 3.0f, RI_SE_PHONE, 1, p, 0 ) <= 90 );
    CHECK ( RiSeChance ( 1.0f, RI_SE_EMAIL, 7, p, 0 ) == 5 );
    CHECK ( RiSeMinSecurity ( 1.0f ) == 3 && RiSeMinSecurity ( 2.0f ) == 2 && RiSeMinSecurity ( 3.0f ) == 1 );
    CHECK ( RiSeActionForSuspicion ( 1 ) == RI_SE_ACTION_NONE );
    CHECK ( RiSeActionForSuspicion ( 2 ) == RI_SE_ACTION_PASSWORDCHANGE );
    CHECK ( RiSeActionForSuspicion ( 3 ) == RI_SE_ACTION_ALERT && RiSeActionForSuspicion ( 8 ) == RI_SE_ACTION_ALERT );
    CHECK ( RiSeDay ( 1, 2, 2010 ) > RiSeDay ( 31, 1, 2010 ) );

    RiSeClear ();
    int d = RiSeDay ( 10, 5, 2010 );
    CHECK ( RiSeSuspicion ( "Acme", d ) == 0 );
    CHECK ( RiSeAddSuspicion ( "Acme", d ) == 1 );
    CHECK ( RiSeAddSuspicion ( "acme", d ) == 2 );
    CHECK ( RiSeSuspicion ( "ACME", d + 1 ) == 2 );
    CHECK ( RiSeSuspicion ( "Acme", d + 2 ) == 1 );
    CHECK ( RiSeSuspicion ( "Acme", d + 4 ) == 0 );
    // C6 knob: decay twice as fast / not at all
    CHECK ( RiSeSuspicion ( "Acme", d + 1, 2.0f ) == 1 && RiSeSuspicion ( "Acme", d + 2, 2.0f ) == 0 );
    CHECK ( RiSeSuspicion ( "Acme", d + 4, 0.0f ) == 2 );
    RiSeAddSuspicion ( "Globex", d );
    FILE *f = tmpfile ();
    CHECK ( f != 0 );
    if ( f ) {
        RiSeSave ( f );
        RiSeClear ();
        CHECK ( !RiSeHasState () );
        rewind ( f );
        CHECK ( RiSeLoad ( f ) && RiSeHasState () );
        CHECK ( RiSeSuspicion ( "acme", d ) == 2 && RiSeSuspicion ( "globex", d ) == 1 );
        fclose ( f );
    }
    RiSeClear ();
}

static void TestTaps ()
{
    CHECK ( RiTapTier ( 0.5f ) == 1 && RiTapTier ( 2.0f ) == 2 && RiTapTier ( 9.0f ) == 3 );
    CHECK ( RiTapMaxTaps ( 3.0f ) == 3 );
    CHECK ( RiTapCaptureChance ( 1.0f ) < RiTapCaptureChance ( 3.0f ) );
    CHECK ( RiTapDiscoveryChance ( 1.0f, 0 ) > RiTapDiscoveryChance ( 3.0f, 0 ) );
    CHECK ( RiTapDiscoveryChance ( 1.0f, 0 ) < RiTapDiscoveryChance ( 1.0f, 50 ) );
    CHECK ( RiTapDiscoveryChance ( 1.0f, 100000 ) <= 40 );
    CHECK ( RiTapFine ( 2.0f ) == 2000 );
    for ( int r = 0; r < 20; ++r ) {
        CHECK ( RiTapPickKind ( 1.0f, r ) == RI_TAPKIND_EMAIL );
        CHECK ( RiTapPickKind ( 2.0f, r ) <= RI_TAPKIND_LOGIN );
    }
    bool sawrival = false;
    for ( int r = 0; r < 20; ++r ) if ( RiTapPickKind ( 3.0f, r ) == RI_TAPKIND_RIVAL ) sawrival = true;
    CHECK ( sawrival );
    CHECK ( RiTapRouteCheck ( 0, 4 ) == RI_TAPINSTALL_NOTROUTE && RiTapRouteCheck ( 3, 4 ) == RI_TAPINSTALL_NOTROUTE );
    CHECK ( RiTapRouteCheck ( 1, 4 ) == RI_TAPINSTALL_OK && RiTapRouteCheck ( 2, 4 ) == RI_TAPINSTALL_OK );
    CHECK ( RiTapRouteCheck ( -1, 4 ) == RI_TAPINSTALL_NOTROUTE );

    RiTapClear ();
    CHECK ( RiTapInstall ( "1.1.1.1", 1.0f, 1, 4 ) == RI_TAPINSTALL_OK );
    CHECK ( RiTapInstall ( "1.1.1.1", 1.0f, 1, 4 ) == RI_TAPINSTALL_EXISTS );
    CHECK ( RiTapInstall ( "2.2.2.2", 1.0f, 2, 4 ) == RI_TAPINSTALL_LIMIT );
    CHECK ( RiTapInstall ( "2.2.2.2", 2.0f, 0, 4 ) == RI_TAPINSTALL_NOTROUTE );
    CHECK ( RiTapInstall ( "2.2.2.2", 2.0f, 2, 4 ) == RI_TAPINSTALL_OK );
    RiTapAgeAll ();
    RiTapSetSweepScheduled ( true );

    FILE *f = tmpfile ();
    CHECK ( f != 0 );
    if ( f ) {
        RiTapSave ( f );
        RiTapClear ();
        CHECK ( RiTapCount () == 0 && !RiTapSweepScheduled () );
        rewind ( f );
        CHECK ( RiTapLoad ( f ) );
        CHECK ( RiTapCount () == 2 && RiTapSweepScheduled () );
        CHECK ( RiTapAt ( 1 ) && RiTapAt ( 1 )->ip == "2.2.2.2" && RiTapAt ( 1 )->version == 2 && RiTapAt ( 1 )->age == 1 );
        fclose ( f );
    }
    RiTapRemove ( 0 );
    CHECK ( RiTapCount () == 1 );
    RiTapClear ();

    // scripted captures: ordered per tap, saved, refused when malformed
    CHECK ( !RiTapAddCapture ( "", "s", "b" ) && !RiTapAddCapture ( "1.1.1.1", "", "b" ) );
    CHECK ( RiTapAddCapture ( "1.1.1.1", "first", "body one" ) && RiTapAddCapture ( "2.2.2.2", "other", "x" ) && RiTapAddCapture ( "1.1.1.1", "second", "body two" ) );
    FILE *g = tmpfile ();
    CHECK ( g != 0 );
    if ( g ) {
        RiTapSave ( g );
        RiTapClear ();
        CHECK ( RiTapScriptedCount () == 0 );
        rewind ( g );
        CHECK ( RiTapLoad ( g, 2 ) && RiTapScriptedCount () == 3 );
        fclose ( g );
    }
    std::string subj, body;
    CHECK ( RiTapTakeScripted ( "1.1.1.1", &subj, &body ) && subj == "first" && body == "body one" );
    CHECK ( RiTapTakeScripted ( "1.1.1.1", &subj, &body ) && subj == "second" );
    CHECK ( !RiTapTakeScripted ( "1.1.1.1", &subj, &body ) && RiTapScriptedCount () == 1 );
    RiTapClear ();
    for ( int i = 0; i < 40; ++i ) RiTapAddCapture ( "9.9.9.9", "s", "b" );
    CHECK ( RiTapScriptedCount () == 32 );
    RiTapClear ();
    // a version 1 chunk (no scripted block) still loads
    FILE *h = tmpfile ();
    if ( h ) {
        int32_t zero = 0;
        fwrite ( &zero, 4, 1, h ); fwrite ( &zero, 4, 1, h );
        rewind ( h );
        CHECK ( RiTapLoad ( h, 1 ) && RiTapScriptedCount () == 0 );
        fclose ( h );
    }
}

static void TestDnsAndPhone ()
{
    char q [64];
    RiDnsNormalise ( "  HTTP://WWW.Acme-Systems.NET/ ", q, sizeof ( q ) );
    CHECK ( strcmp ( q, "www.acme-systems.net" ) == 0 );
    RiDnsNormalise ( "host.", q, sizeof ( q ) );
    CHECK ( strcmp ( q, "host" ) == 0 );
    RiDnsNormalise ( "   ", q, sizeof ( q ) );
    CHECK ( q [0] == 0 );
    RiDnsNormalise ( "abcdefgh", q, 4 );
    CHECK ( strcmp ( q, "abc" ) == 0 );
    RiDnsNormalise ( 0, q, sizeof ( q ) );
    CHECK ( q [0] == 0 );
    CHECK ( RiDnsRootCount ( 1.0f ) == 1 && RiDnsRootCount ( 2.0f ) == 2 && RiDnsRootCount ( 5.0f ) == 2 );
    CHECK ( RiDnsMatches ( "www.acme.net", "www.acme.net", "Acme Public Access" ) );
    CHECK ( RiDnsMatches ( "acme public access", "www.acme.net", "Acme Public Access" ) );
    CHECK ( !RiDnsMatches ( "www.other.net", "www.acme.net", "Acme Public Access" ) );
    CHECK ( !RiDnsMatches ( "", "www.acme.net", 0 ) );

    CHECK ( RiPhoneOutcomeForStatus ( 0 ).answers );
    RiPhoneOutcome jail = RiPhoneOutcomeForStatus ( 1 ), dead = RiPhoneOutcomeForStatus ( 2 );
    CHECK ( !jail.answers && jail.endnote == RI_PHONE_NOTE_CUSTODY );
    CHECK ( !dead.answers && dead.endnote == RI_PHONE_NOTE_NOSERVICE && dead.minrings < jail.minrings );
    CHECK ( !RiPhoneOutcomeForStatus ( 99 ).answers );
}

int main ()
{
    TestDnsAndPhone ();
    TestDevice ();
    TestTaps ();
    TestSocial ();
    TestSoftwareRules ();
    TestSolver ();
    TestTiers ();
    if ( failures ) { printf ( "%d failure(s)\n", failures ); return 1; }
    printf ( "ri_a7_tests: all passed\n" );
    return 0;
}
