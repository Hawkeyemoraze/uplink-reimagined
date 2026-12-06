// ReImagined: real-time trace pursuit, the rules (no engine dependencies, unit tested).
// See docs/reimagined/PURSUIT.md.
//
// A trace walks the bounce route hop by hop. The seconds each hop takes are the vanilla
// number times RiPursuitSeconds factor below:
//   * hot (heat tier 2+) targets with many security systems trace faster,
//   * a better gateway CPU slows the trace a little (more room to react),
//   * a compromised hop is passed in a fraction of the time,
//   * the whole factor is clamped, and tier 0-1 never speeds a trace up (fair pacing).

#ifndef _included_reimagined_pursuit_rules_h
#define _included_reimagined_pursuit_rules_h

#define RI_PURSUIT_MIN_FACTOR       0.5
#define RI_PURSUIT_MAX_FACTOR       1.6
#define RI_PURSUIT_COMPROMISED_MULT 0.35

#define RI_PURSUIT_RESP_NONE        0
#define RI_PURSUIT_RESP_TIPOFF      1       // the target tips off the feds: feds heat up
#define RI_PURSUIT_RESP_REROUTE     2       // a hop of the route is knocked offline
#define RI_PURSUIT_RESP_LOCKOUT     3       // the account is locked: disconnected after a short countdown

struct RiPursuitInputs
{
    int  securitySystems;       // running security systems on the tracing computer
    int  gatewayCpu;            // summed CPU speed of the player's gateway
    int  heatTier;              // feds heat tier 0 .. 5
    bool compromised;           // this hop was compromised
    RiPursuitInputs () : securitySystems ( 0 ), gatewayCpu ( 60 ), heatTier ( 0 ), compromised ( false ) {}
};

double RiPursuitSecurityFactor ( int securitySystems, int heatTier );    // <= 1
double RiPursuitCpuFactor ( int gatewayCpu );                            // >= 1
double RiPursuitHeatFactor ( int heatTier );                             // <= 1
double RiPursuitFactor ( const RiPursuitInputs &in );                    // multiplier on the hop's seconds

// Chance (0..1) that a hop becomes compromised as the trace reaches it.
double RiPursuitCompromiseChance ( int heatTier );

// Which response the target makes once the trace is half done. roll in [0,1). RESP_NONE below tier 1.
int RiPursuitPickResponse ( double roll, int heatTier, int securitySystems );

const char *RiPursuitResponseName ( int response );
int         RiPursuitResponseFromName ( const char *name );              // RI_PURSUIT_RESP_NONE if unknown

#endif
