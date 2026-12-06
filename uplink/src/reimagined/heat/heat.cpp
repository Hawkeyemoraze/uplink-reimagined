// ReImagined: heat table (F-HEAT). See heat.h.

#include <string.h>

#include <algorithm>
#include <map>

#include "reimagined/heat/heat.h"
#include "reimagined/tutorial/training.h"

static std::map<std::string, double> &Table ()
{
    static std::map<std::string, double> table;
    return table;
}

struct TierState
{
    int     tier;
    double  daysLeft;
};

static std::map<std::string, TierState> &Tiers ()
{
    static std::map<std::string, TierState> tiers;
    return tiers;
}

static RiHeatTierConfig &TierCfg ()
{
    static RiHeatTierConfig cfg;
    return cfg;
}

static bool &Loading ()
{
    static bool loading = false;
    return loading;
}

static RiHeatTierHook &TierHook ()
{
    static RiHeatTierHook hook = NULL;
    return hook;
}

RiHeatTierConfig::RiHeatTierConfig ()
{
    enabled = false;
    const double e [RI_HEAT_TIERS + 1] = { 0, 1, 20, 40, 60, 80 };
    const double d [RI_HEAT_TIERS + 1] = { 0, 9, 4, 2.5, 1.5, 0.75 };
    const double f [RI_HEAT_TIERS + 1] = { 0, 0, 10, 20, 40, 90 };
    for ( int i = 0; i <= RI_HEAT_TIERS; ++i ) { entry [i] = e [i]; decay [i] = d [i]; floorDays [i] = f [i]; }
}

static double Clamp ( double v )
{
    return v < 0.0 ? 0.0 : ( v > RI_HEAT_MAX ? (double) RI_HEAT_MAX : v );
}

static bool ValidKey ( const char *key )
{
    return key && key [0] && strlen ( key ) < RI_HEAT_KEY_MAX;
}

int RiHeatGet ( const char *key )
{
    if ( !ValidKey ( key ) ) return 0;
    std::map<std::string, double>::const_iterator it = Table ().find ( key );
    return it == Table ().end () ? 0 : (int) ( it->second + 0.5 );
}

void RiHeatSet ( const char *key, double value )
{
    if ( !ValidKey ( key ) ) return;
    value = Clamp ( value );
    if ( value <= 0.0 ) {
        Table ().erase ( key );
        Tiers ().erase ( key );
        return;
    }
    if ( TierCfg ().enabled && RiHeatTiered ( key ) ) {
        std::map<std::string, TierState>::iterator ts = Tiers ().find ( key );
        if ( ts != Tiers ().end () && ts->second.daysLeft > 0.0 && ts->second.tier >= 2 ) {
            double floor = TierCfg ().entry [ts->second.tier];
            if ( value < floor ) value = floor;
        }
        Table () [key] = value;
        int tier = RiHeatTierOf ( value );
        int from = ts == Tiers ().end () ? 0 : ts->second.tier;
        if ( tier > from ) {
            TierState st;
            st.tier = tier;
            st.daysLeft = TierCfg ().floorDays [tier];
            Tiers () [key] = st;
            if ( TierHook () && !Loading () ) TierHook () ( key, from, tier );
        }
        return;
    }
    Table () [key] = value;
}

void RiHeatAdd ( const char *key, double amount, const char *reason )
{
    if ( !ValidKey ( key ) ) return;
    if ( !strncmp ( key, "corp:", 5 ) && RiIsTrainingCompany ( key + 5 ) ) return;       // C6: nothing on the range is noticed
    std::map<std::string, double>::const_iterator it = Table ().find ( key );
    double now = it == Table ().end () ? 0.0 : it->second;
    RiHeatSet ( key, now + amount );
    if ( reason ) printf ( "ReImagined: heat %s %+d (%s), now %d\n", key, (int) amount, reason, RiHeatGet ( key ) );
}

void RiHeatRaiseTo ( const char *key, double value )
{
    if ( !ValidKey ( key ) ) return;
    if ( !strncmp ( key, "corp:", 5 ) && RiIsTrainingCompany ( key + 5 ) ) return;
    std::map<std::string, double>::const_iterator it = Table ().find ( key );
    if ( it == Table ().end () || it->second < value ) RiHeatSet ( key, value );
}

int RiHeatCount ()
{
    return (int) Table ().size ();
}

static bool Hotter ( const RiHeatEntry &a, const RiHeatEntry &b )
{
    if ( a.heat != b.heat ) return a.heat > b.heat;
    return a.key < b.key;
}

int RiHeatTop ( int n, std::vector<RiHeatEntry> &out )
{
    out.clear ();
    for ( std::map<std::string, double>::const_iterator it = Table ().begin (); it != Table ().end (); ++it ) {
        RiHeatEntry e;
        e.key = it->first;
        e.heat = it->second;
        out.push_back ( e );
    }
    std::sort ( out.begin (), out.end (), Hotter );
    if ( n >= 0 && (int) out.size () > n ) out.resize ( n );
    return (int) out.size ();
}

int RiHeatTotal ()
{
    std::vector<RiHeatEntry> top;
    RiHeatTop ( 3, top );
    double total = 0.0, weight = 1.0;
    for ( size_t i = 0; i < top.size (); ++i ) {
        total += top [i].heat * weight;
        weight *= 0.5;
    }
    return (int) ( Clamp ( total ) + 0.5 );
}

void RiHeatDecay ( double amount )
{
    std::map<std::string, double> &t = Table ();
    for ( std::map<std::string, double>::iterator it = t.begin (); it != t.end (); ) {
        if ( TierCfg ().enabled && RiHeatTiered ( it->first.c_str () ) ) { ++it; continue; }     // cooled by RiHeatTierDaily
        it->second -= amount;
        if ( it->second <= 0.0 ) t.erase ( it++ );
        else ++it;
    }
}

void RiHeatClear ()
{
    Table ().clear ();
    Tiers ().clear ();
}

// ---- tiers ----------------------------------------------------------------------

void RiHeatTierConfigSet ( const RiHeatTierConfig &cfg ) { TierCfg () = cfg; }
const RiHeatTierConfig &RiHeatTierConfigGet () { return TierCfg (); }
void RiHeatTierSetHook ( RiHeatTierHook hook ) { TierHook () = hook; }

bool RiHeatTiered ( const char *key )
{
    int kind = RiHeatKind ( key );
    return kind == RI_HEAT_KIND_FEDS || kind == RI_HEAT_KIND_CORP;
}

int RiHeatTierOf ( double heat )
{
    for ( int t = RI_HEAT_TIERS; t >= 1; --t )
        if ( heat >= TierCfg ().entry [t] ) return t;
    return 0;
}

int RiHeatTier ( const char *key )
{
    if ( !ValidKey ( key ) ) return 0;
    std::map<std::string, TierState>::const_iterator it = Tiers ().find ( key );
    return it == Tiers ().end () ? 0 : it->second.tier;
}

double RiHeatFloorDaysLeft ( const char *key )
{
    if ( !ValidKey ( key ) ) return 0.0;
    std::map<std::string, TierState>::const_iterator it = Tiers ().find ( key );
    return it == Tiers ().end () ? 0.0 : it->second.daysLeft;
}

void RiHeatRaiseToTier ( const char *key, int tier, const char *reason )
{
    if ( !ValidKey ( key ) || tier < 1 || tier > RI_HEAT_TIERS ) return;
    if ( !strncmp ( key, "corp:", 5 ) && RiIsTrainingCompany ( key + 5 ) ) return;
    RiHeatRaiseTo ( key, TierCfg ().entry [tier] );
    if ( reason ) printf ( "ReImagined: heat %s jumps to tier %d (%s)\n", key, tier, reason );
}

void RiHeatTierDaily ( double coolingScale, double floorScale )
{
    if ( !TierCfg ().enabled ) return;
    if ( coolingScale <= 0.0 ) coolingScale = 1.0;
    if ( floorScale <= 0.0 ) floorScale = 1.0;
    std::vector<std::string> keys;
    for ( std::map<std::string, double>::const_iterator it = Table ().begin (); it != Table ().end (); ++it )
        if ( RiHeatTiered ( it->first.c_str () ) ) keys.push_back ( it->first );

    for ( size_t i = 0; i < keys.size (); ++i ) {
        const std::string &key = keys [i];
        double heat = Table () [key];
        TierState st;
        std::map<std::string, TierState>::iterator ts = Tiers ().find ( key );
        if ( ts == Tiers ().end () ) { st.tier = RiHeatTierOf ( heat ); st.daysLeft = TierCfg ().floorDays [st.tier < 1 ? 1 : st.tier]; }
        else st = ts->second;
        if ( st.tier < 1 ) st.tier = 1;

        double floor = ( st.tier >= 2 && st.daysLeft > 0.0 ) ? TierCfg ().entry [st.tier] : 0.0;
        heat -= TierCfg ().decay [st.tier] * coolingScale;
        if ( heat < floor ) heat = floor;

        if ( st.tier >= 2 ) {
            st.daysLeft -= floorScale;
            if ( st.daysLeft <= 0.0 ) {         // the floor lapses: one tier down
                int below = RiHeatTierOf ( heat );
                st.tier = st.tier - 1 < below ? st.tier - 1 : below;
                if ( st.tier < 1 ) st.tier = 1;
                st.daysLeft = TierCfg ().floorDays [st.tier];
            }
        }
        if ( heat <= 0.0 ) { Table ().erase ( key ); Tiers ().erase ( key ); continue; }
        Table () [key] = heat;
        Tiers () [key] = st;
    }
    // Keys that no longer have heat have no tier.
    for ( std::map<std::string, TierState>::iterator it = Tiers ().begin (); it != Tiers ().end (); ) {
        if ( Table ().find ( it->first ) == Table ().end () ) Tiers ().erase ( it++ );
        else ++it;
    }
}

void RiHeatForget ( const char *key )
{
    if ( !ValidKey ( key ) ) return;
    Table ().erase ( key );
    Tiers ().erase ( key );
}

void RiHeatFloorScale ( const char *key, double factor )
{
    if ( !ValidKey ( key ) ) return;
    std::map<std::string, TierState>::iterator ts = Tiers ().find ( key );
    if ( ts == Tiers ().end () ) return;
    if ( factor < 0.0 ) factor = 0.0;
    if ( factor > 1.0 ) factor = 1.0;
    ts->second.daysLeft *= factor;
}

double RiHeatMoveOff ( const char *key, double amount )
{
    if ( !ValidKey ( key ) || amount <= 0.0 ) return 0.0;
    std::map<std::string, double>::iterator it = Table ().find ( key );
    if ( it == Table ().end () ) return 0.0;
    double before = it->second;
    double after = before - amount;
    if ( after <= 0.0 ) { Table ().erase ( it ); Tiers ().erase ( key ); return before; }
    it->second = after;
    std::map<std::string, TierState>::iterator ts = Tiers ().find ( key );
    if ( ts != Tiers ().end () ) {
        int tier = RiHeatTierOf ( after );
        if ( tier < 1 ) tier = 1;
        if ( tier < ts->second.tier ) {
            ts->second.tier = tier;
            if ( ts->second.daysLeft > TierCfg ().floorDays [tier] ) ts->second.daysLeft = TierCfg ().floorDays [tier];
        }
    }
    return amount;
}

void RiHeatTierClear ()
{
    Tiers ().clear ();
}

// ---- tier save payload: int32 count, then { int32 keylen, key, int32 tier, double daysLeft } ----

void RiHeatTierSave ( FILE *file )
{
    int count = (int) Tiers ().size ();
    fwrite ( &count, sizeof ( count ), 1, file );
    for ( std::map<std::string, TierState>::const_iterator it = Tiers ().begin (); it != Tiers ().end (); ++it ) {
        int len = (int) it->first.size ();
        fwrite ( &len, sizeof ( len ), 1, file );
        fwrite ( it->first.data (), 1, len, file );
        fwrite ( &it->second.tier, sizeof ( int ), 1, file );
        fwrite ( &it->second.daysLeft, sizeof ( double ), 1, file );
    }
}

bool RiHeatTierLoad ( FILE *file )
{
    Tiers ().clear ();
    int count = 0;
    if ( fread ( &count, sizeof ( count ), 1, file ) != 1 || count < 0 || count > 100000 ) return false;
    for ( int i = 0; i < count; ++i ) {
        int len = 0;
        if ( fread ( &len, sizeof ( len ), 1, file ) != 1 || len <= 0 || len >= RI_HEAT_KEY_MAX ) return false;
        char key [RI_HEAT_KEY_MAX];
        if ( fread ( key, 1, len, file ) != (size_t) len ) return false;
        key [len] = '\0';
        TierState st;
        if ( fread ( &st.tier, sizeof ( int ), 1, file ) != 1 || fread ( &st.daysLeft, sizeof ( double ), 1, file ) != 1 ) return false;
        if ( st.tier < 1 || st.tier > RI_HEAT_TIERS || !RiHeatTiered ( key ) ) continue;
        Tiers () [key] = st;
    }
    return true;
}

int RiHeatKind ( const char *key )
{
    if ( !key ) return RI_HEAT_KIND_OTHER;
    if ( strcmp ( key, "feds" ) == 0 )             return RI_HEAT_KIND_FEDS;
    if ( strncmp ( key, "agent:", 6 ) == 0 )       return RI_HEAT_KIND_AGENT;
    if ( strncmp ( key, "corp:", 5 ) == 0 )        return RI_HEAT_KIND_CORP;
    if ( strncmp ( key, "faction:", 8 ) == 0 )     return RI_HEAT_KIND_FACTION;
    return RI_HEAT_KIND_OTHER;
}

std::string RiHeatName ( const char *key )
{
    if ( !key ) return "";
    const char *colon = strchr ( key, ':' );
    return colon ? std::string ( colon + 1 ) : std::string ( key );
}

std::string RiHeatKey ( int kind, const char *name )
{
    switch ( kind ) {
        case RI_HEAT_KIND_FEDS:     return "feds";
        case RI_HEAT_KIND_AGENT:    return std::string ( "agent:" ) + ( name ? name : "" );
        case RI_HEAT_KIND_CORP:     return std::string ( "corp:" ) + ( name ? name : "" );
        case RI_HEAT_KIND_FACTION:  return std::string ( "faction:" ) + ( name ? name : "" );
        default:                    return name ? name : "";
    }
}

// ---- save payload: int32 count, then { int32 keylen, key, double heat } -------

void RiHeatSave ( FILE *file )
{
    int count = (int) Table ().size ();
    fwrite ( &count, sizeof ( count ), 1, file );
    for ( std::map<std::string, double>::const_iterator it = Table ().begin (); it != Table ().end (); ++it ) {
        int len = (int) it->first.size ();
        fwrite ( &len, sizeof ( len ), 1, file );
        fwrite ( it->first.data (), 1, len, file );
        fwrite ( &it->second, sizeof ( double ), 1, file );
    }
}

bool RiHeatLoad ( FILE *file )
{
    Table ().clear ();
    Loading () = true;
    bool ok = true;
    int count = 0;
    if ( fread ( &count, sizeof ( count ), 1, file ) != 1 || count < 0 || count > 100000 ) ok = false;
    for ( int i = 0; ok && i < count; ++i ) {
        int len = 0;
        if ( fread ( &len, sizeof ( len ), 1, file ) != 1 || len <= 0 || len >= RI_HEAT_KEY_MAX ) { ok = false; break; }
        char key [RI_HEAT_KEY_MAX];
        if ( fread ( key, 1, len, file ) != (size_t) len ) { ok = false; break; }
        key [len] = '\0';
        double heat = 0.0;
        if ( fread ( &heat, sizeof ( double ), 1, file ) != 1 ) { ok = false; break; }
        RiHeatSet ( key, heat );
    }
    Loading () = false;
    return ok;
}
