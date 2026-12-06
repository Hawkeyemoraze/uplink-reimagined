// ReImagined: unit tests for trace pursuit rules (reimagined/pursuit/pursuitrules.*).

#include <stdio.h>
#include "reimagined/pursuit/pursuitrules.h"

static int g_failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { ++g_failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)

int main ()
{
    RiPursuitInputs in;
    // fair pacing: tier 0 and 1 never speed a trace up, whatever the security
    for ( int tier = 0; tier <= 1; ++tier ) for ( int sec = 0; sec <= 5; ++sec ) {
        in.heatTier = tier; in.securitySystems = sec;
        CHECK ( RiPursuitFactor ( in ) >= 1.0 );
    }
    // heat and security speed it up, bounded
    in.heatTier = 5; in.securitySystems = 5;
    CHECK ( RiPursuitFactor ( in ) >= RI_PURSUIT_MIN_FACTOR && RiPursuitFactor ( in ) < 0.7 );
    in.heatTier = 3; in.securitySystems = 2;
    double hot = RiPursuitFactor ( in );
    CHECK ( hot < 1.0 && hot >= RI_PURSUIT_MIN_FACTOR );
    // a better CPU buys time, bounded
    in.gatewayCpu = 2000;
    CHECK ( RiPursuitFactor ( in ) > hot );
    in.heatTier = 0; in.securitySystems = 0; in.gatewayCpu = 100000;
    CHECK ( RiPursuitFactor ( in ) <= RI_PURSUIT_MAX_FACTOR );
    // compromised hops are quicker
    in.gatewayCpu = 60; in.heatTier = 2; in.compromised = false;
    double clear = RiPursuitFactor ( in );
    in.compromised = true;
    CHECK ( RiPursuitFactor ( in ) < clear );
    // responses
    CHECK ( RiPursuitPickResponse ( 0.0, 0, 3 ) == RI_PURSUIT_RESP_NONE );
    CHECK ( RiPursuitPickResponse ( 0.99, 5, 5 ) == RI_PURSUIT_RESP_NONE );
    CHECK ( RiPursuitPickResponse ( 0.0, 1, 0 ) == RI_PURSUIT_RESP_TIPOFF );
    CHECK ( RiPursuitPickResponse ( 0.2, 1, 0 ) != RI_PURSUIT_RESP_LOCKOUT );     // no lockouts below tier 3
    CHECK ( RiPursuitCompromiseChance ( 1 ) == 0.0 );
    CHECK ( RiPursuitCompromiseChance ( 5 ) > RiPursuitCompromiseChance ( 2 ) );
    CHECK ( RiPursuitResponseFromName ( RiPursuitResponseName ( RI_PURSUIT_RESP_LOCKOUT ) ) == RI_PURSUIT_RESP_LOCKOUT );
    printf ( g_failures ? "%d FAILED\n" : "pursuit: ok\n", g_failures );
    return g_failures ? 1 : 0;
}
