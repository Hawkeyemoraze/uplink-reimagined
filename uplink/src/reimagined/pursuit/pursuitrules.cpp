// ReImagined: real-time trace pursuit, the rules.

#include <math.h>
#include <string.h>

#include "reimagined/pursuit/pursuitrules.h"

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : v > hi ? hi : v; }

double RiPursuitSecurityFactor ( int securitySystems, int heatTier )
{
    if ( heatTier < 2 || securitySystems <= 0 ) return 1.0;
    return 1.0 - 0.05 * Clamp ( securitySystems, 0, 5 );
}

double RiPursuitCpuFactor ( int gatewayCpu )
{
    if ( gatewayCpu <= 60 ) return 1.0;
    return 1.0 + Clamp ( 0.12 * log ( gatewayCpu / 60.0 ) / log ( 2.0 ), 0.0, 0.4 );
}

double RiPursuitHeatFactor ( int heatTier )
{
    if ( heatTier <= 1 ) return 1.0;
    return 1.0 - 0.05 * ( Clamp ( heatTier, 2, 5 ) - 1 );
}

double RiPursuitFactor ( const RiPursuitInputs &in )
{
    double f = RiPursuitSecurityFactor ( in.securitySystems, in.heatTier ) * RiPursuitHeatFactor ( in.heatTier ) * RiPursuitCpuFactor ( in.gatewayCpu );
    if ( in.compromised ) f *= RI_PURSUIT_COMPROMISED_MULT;
    return Clamp ( f, in.compromised ? 0.1 : RI_PURSUIT_MIN_FACTOR, RI_PURSUIT_MAX_FACTOR );
}

double RiPursuitCompromiseChance ( int heatTier )
{
    if ( heatTier < 2 ) return 0.0;
    return 0.05 * Clamp ( heatTier, 2, 5 );
}

int RiPursuitPickResponse ( double roll, int heatTier, int securitySystems )
{
    if ( heatTier < 1 ) return RI_PURSUIT_RESP_NONE;
    // a response happens with this chance, then the kind is picked by the same roll
    double chance = Clamp ( 0.25 + 0.1 * heatTier + 0.05 * securitySystems, 0.0, 0.95 );
    if ( roll >= chance ) return RI_PURSUIT_RESP_NONE;
    double r = roll / chance;
    if ( r < 0.4 ) return RI_PURSUIT_RESP_TIPOFF;
    if ( r < 0.75 ) return RI_PURSUIT_RESP_REROUTE;
    return heatTier >= 3 ? RI_PURSUIT_RESP_LOCKOUT : RI_PURSUIT_RESP_TIPOFF;
}

const char *RiPursuitResponseName ( int response )
{
    switch ( response ) {
        case RI_PURSUIT_RESP_TIPOFF:  return "tipoff";
        case RI_PURSUIT_RESP_REROUTE: return "reroute";
        case RI_PURSUIT_RESP_LOCKOUT: return "lockout";
        default: return "none";
    }
}

int RiPursuitResponseFromName ( const char *name )
{
    if ( !name ) return RI_PURSUIT_RESP_NONE;
    if ( strcmp ( name, "tipoff" ) == 0 )  return RI_PURSUIT_RESP_TIPOFF;
    if ( strcmp ( name, "reroute" ) == 0 ) return RI_PURSUIT_RESP_REROUTE;
    if ( strcmp ( name, "lockout" ) == 0 ) return RI_PURSUIT_RESP_LOCKOUT;
    return RI_PURSUIT_RESP_NONE;
}
