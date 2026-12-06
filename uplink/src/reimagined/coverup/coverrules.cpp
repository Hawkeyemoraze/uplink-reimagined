// ReImagined: cover-ups, the rules. See coverrules.h and docs/reimagined/COVERUP.md.

#include <string.h>

#include "reimagined/coverup/coverrules.h"
#include "reimagined/data/rijson.h"

RiCoverServer::RiCoverServer ()
    : traceSpeed ( 15 ), hackDifficulty ( 120 ), proxy ( 0 ), firewall ( 0 ), monitor ( 1 ), cypher ( false )
{
}

static RiCoverServer Server ( const char *name, int trace, int difficulty, int proxy, int firewall, int monitor, bool cypher )
{
    RiCoverServer s;
    s.name = name; s.traceSpeed = trace; s.hackDifficulty = difficulty;
    s.proxy = proxy; s.firewall = firewall; s.monitor = monitor; s.cypher = cypher;
    return s;
}

RiCoverConfig::RiCoverConfig ()
{
    servers.push_back ( Server ( "Metropolitan Police Records", 25, 90, 0, 0, 1, false ) );
    servers.push_back ( Server ( "National Crime Directorate", 12, 180, 2, 2, 3, true ) );
    servers.push_back ( Server ( "International Warrant Registry", 8, 250, 4, 4, 5, true ) );
    holders [2].push_back ( "Metropolitan Police Records" );
    holders [3].push_back ( "Metropolitan Police Records" );
    holders [4].push_back ( "National Crime Directorate" );
    holders [5].push_back ( "International Warrant Registry" );
    holders [5].push_back ( "National Crime Directorate" );
    holders [5].push_back ( "Metropolitan Police Records" );
    scrubFloorFactor = 0.5;
    caughtTierJump = 1;

    reviewHours = 24;
    gcdHeat = 10;
    systemHeat = 6;
    maxSystems = 5;
    maxHeat = 40;
    corpHeatPerSystem = 12;
    watchDays = 21;
    discoveryChance = 0.03;
    returnFraction = 0.5;
    retaliationHeat = 60;
    retaliationGrudge = 40;
    forgeryTier = 4;
    cooldownDays = 30;
}

static double Num ( const RiJson *v, double def )
{
    return v && v->IsNumber () ? v->number : def;
}

void RiCoverConfig::Apply ( const RiJson &root )
{
    const RiJson *c = root.Get ( "case_file" );
    if ( c && c->IsObject () ) {
        scrubFloorFactor = Num ( c->Get ( "scrub_floor_factor" ), scrubFloorFactor );
        caughtTierJump   = (int) Num ( c->Get ( "caught_tier_jump" ), caughtTierJump );
        const RiJson *h = c->Get ( "holders" );
        if ( h && h->IsObject () ) {
            for ( int tier = 2; tier <= RI_HEAT_TIERS; ++tier ) {
                char key [8];
                snprintf ( key, sizeof ( key ), "%d", tier );
                const RiJson *list = h->Get ( key );
                if ( !list || !list->IsArray () ) continue;
                holders [tier].clear ();
                for ( size_t i = 0; i < list->items.size (); ++i )
                    if ( list->items [i].IsString () && !list->items [i].string.empty () ) holders [tier].push_back ( list->items [i].string );
            }
        }
        const RiJson *s = c->Get ( "servers" );
        if ( s && s->IsArray () ) {
            for ( size_t i = 0; i < s->items.size (); ++i ) {
                const RiJson &one = s->items [i];
                if ( !one.IsObject () ) continue;
                std::string name = one.GetString ( "name", "" );
                if ( name.empty () ) continue;
                RiCoverServer *dst = NULL;
                for ( size_t k = 0; k < servers.size (); ++k ) if ( servers [k].name == name ) dst = &servers [k];
                if ( !dst ) { servers.push_back ( RiCoverServer () ); dst = &servers.back (); dst->name = name; }
                dst->traceSpeed     = (int) Num ( one.Get ( "trace_speed" ), dst->traceSpeed );
                dst->hackDifficulty = (int) Num ( one.Get ( "hack_difficulty" ), dst->hackDifficulty );
                dst->proxy          = (int) Num ( one.Get ( "proxy" ), dst->proxy );
                dst->firewall       = (int) Num ( one.Get ( "firewall" ), dst->firewall );
                dst->monitor        = (int) Num ( one.Get ( "monitor" ), dst->monitor );
                dst->cypher         = one.GetBool ( "cypher", dst->cypher );
            }
        }
    }
    const RiJson *f = root.Get ( "fall_guy" );
    if ( f && f->IsObject () ) {
        reviewHours       = (int) Num ( f->Get ( "review_hours" ), reviewHours );
        gcdHeat           = Num ( f->Get ( "gcd_heat" ), gcdHeat );
        systemHeat        = Num ( f->Get ( "system_heat" ), systemHeat );
        maxSystems        = (int) Num ( f->Get ( "max_systems" ), maxSystems );
        maxHeat           = Num ( f->Get ( "max_heat" ), maxHeat );
        corpHeatPerSystem = Num ( f->Get ( "corp_heat_per_system" ), corpHeatPerSystem );
        watchDays         = (int) Num ( f->Get ( "watch_days" ), watchDays );
        discoveryChance   = Num ( f->Get ( "discovery_chance_per_day" ), discoveryChance );
        returnFraction    = Num ( f->Get ( "return_fraction" ), returnFraction );
        retaliationHeat   = Num ( f->Get ( "retaliation_heat" ), retaliationHeat );
        retaliationGrudge = (int) Num ( f->Get ( "retaliation_grudge" ), retaliationGrudge );
        forgeryTier       = (int) Num ( f->Get ( "forgery_tier" ), forgeryTier );
        cooldownDays      = (int) Num ( f->Get ( "cooldown_days" ), cooldownDays );
    }
}

const RiCoverServer *RiCoverConfig::FindServer ( const char *name ) const
{
    if ( !name ) return NULL;
    for ( size_t i = 0; i < servers.size (); ++i ) if ( servers [i].name == name ) return &servers [i];
    return NULL;
}

// ---- rules ---------------------------------------------------------------------

double RiCoverScrubFactor ( const RiCoverConfig &cfg, double knob )
{
    if ( knob <= 0.0 ) knob = 1.0;
    double left = 1.0 - ( 1.0 - cfg.scrubFloorFactor ) * knob;
    if ( left < 0.1 ) left = 0.1;           // a scrub never wipes the clock
    if ( left > 1.0 ) left = 1.0;
    return left;
}

int RiCoverCaughtTier ( const RiCoverConfig &cfg, int tierNow )
{
    int tier = tierNow + ( cfg.caughtTierJump > 0 ? cfg.caughtTierJump : 0 );
    return tier > RI_HEAT_TIERS ? RI_HEAT_TIERS : tier;
}

int RiCoverForgeryTier ( const RiCoverConfig &cfg, int tierNow )
{
    int tier = tierNow + 1;
    if ( tier < cfg.forgeryTier ) tier = cfg.forgeryTier;
    return tier > RI_HEAT_TIERS ? RI_HEAT_TIERS : tier;
}

double RiCoverFedsMove ( const RiCoverConfig &cfg, int systems, double fedsHeat )
{
    if ( systems < 0 ) systems = 0;
    if ( systems > cfg.maxSystems ) systems = cfg.maxSystems;
    double move = cfg.gcdHeat + cfg.systemHeat * systems;
    if ( move > cfg.maxHeat ) move = cfg.maxHeat;
    if ( move > fedsHeat ) move = fedsHeat;
    return move < 0.0 ? 0.0 : move;
}

double RiCoverDiscoveryChance ( const RiCoverConfig &cfg, double knob, int skill )
{
    if ( knob <= 0.0 ) knob = 1.0;
    if ( skill < 0 ) skill = 0;
    if ( skill > 100 ) skill = 100;
    double chance = cfg.discoveryChance * knob * ( 0.5 + skill / 100.0 );
    if ( chance < 0.0 ) chance = 0.0;
    if ( chance > 0.5 ) chance = 0.5;
    return chance;
}

// ---- state ---------------------------------------------------------------------

RiCoverState::RiCoverState () { Reset (); }

void RiCoverState::Reset ()
{
    caseTier = 0;
    scrubbed = false;
    pending.clear ();
    scrubs = 0;
    introMailed = false;
    stage = RI_FALLGUY_NONE;
    target.clear ();
    targetIp.clear ();
    reviewAt = watchUntil = 0;
    cooldownUntil = -1;
    lastRollDay = 0;
    movedFeds = 0.0;
    movedCorp.clear ();
    systems = 0;
    framesStuck = 0;
}

bool RiCoverState::SyncCase ( const RiCoverConfig &cfg, int fedsTier )
{
    if ( fedsTier < 2 ) fedsTier = 0;
    if ( fedsTier > RI_HEAT_TIERS ) fedsTier = RI_HEAT_TIERS;
    if ( fedsTier == caseTier ) return false;
    caseTier = fedsTier;
    scrubbed = false;
    pending.clear ();
    if ( fedsTier == 0 ) return false;
    pending = cfg.holders [fedsTier];
    return !pending.empty ();
}

bool RiCoverState::CopyGone ( const char *holder )
{
    if ( !holder || scrubbed ) return false;
    for ( size_t i = 0; i < pending.size (); ++i ) {
        if ( pending [i] != holder ) continue;
        pending.erase ( pending.begin () + i );
        if ( !pending.empty () ) return false;
        scrubbed = true;
        ++scrubs;
        return true;
    }
    return false;
}

bool RiCoverState::MayFrame ( long long now ) const
{
    return stage == RI_FALLGUY_NONE && ( cooldownUntil < 0 || now >= cooldownUntil );
}

void RiCoverState::BeginFallGuy ( const RiCoverConfig &cfg, const char *name, const char *ip, long long now )
{
    stage = RI_FALLGUY_PLANTED;
    target = name ? name : "";
    targetIp = ip ? ip : "";
    reviewAt = now + (long long) cfg.reviewHours * 60;
    watchUntil = 0;
    lastRollDay = 0;
    movedFeds = 0.0;
    movedCorp.clear ();
    systems = 0;
}

void RiCoverState::EndFallGuy ( const RiCoverConfig &cfg, long long now )
{
    stage = RI_FALLGUY_NONE;
    target.clear ();
    targetIp.clear ();
    movedFeds = 0.0;
    movedCorp.clear ();
    systems = 0;
    cooldownUntil = now + (long long) cfg.cooldownDays * 24 * 60;
}

// ---- save payload (v1) ------------------------------------------------------------
//   int32 caseTier, int32 scrubbed, int32 scrubs, int32 introMailed, strings pending
//   int32 stage, string target, string targetIp, int64 reviewAt, watchUntil, cooldownUntil, lastRollDay,
//   double movedFeds, int32 systems, int32 framesStuck, int32 n, n x { string key, double heat }

static void WriteInt ( FILE *f, int v )             { fwrite ( &v, sizeof ( v ), 1, f ); }
static void WriteI64 ( FILE *f, long long v )       { fwrite ( &v, sizeof ( v ), 1, f ); }
static void WriteDbl ( FILE *f, double v )          { fwrite ( &v, sizeof ( v ), 1, f ); }
static void WriteStr ( FILE *f, const std::string &s )
{
    WriteInt ( f, (int) s.size () );
    if ( !s.empty () ) fwrite ( s.data (), 1, s.size (), f );
}
static bool ReadInt ( FILE *f, int &v )             { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static bool ReadI64 ( FILE *f, long long &v )       { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static bool ReadDbl ( FILE *f, double &v )          { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static bool ReadStr ( FILE *f, std::string &s )
{
    int len = 0;
    if ( !ReadInt ( f, len ) || len < 0 || len > 4096 ) return false;
    s.assign ( (size_t) len, '\0' );
    return len == 0 || fread ( &s [0], 1, (size_t) len, f ) == (size_t) len;
}

void RiCoverState::Save ( FILE *f ) const
{
    WriteInt ( f, caseTier );
    WriteInt ( f, scrubbed ? 1 : 0 );
    WriteInt ( f, scrubs );
    WriteInt ( f, introMailed ? 1 : 0 );
    WriteInt ( f, (int) pending.size () );
    for ( size_t i = 0; i < pending.size (); ++i ) WriteStr ( f, pending [i] );
    WriteInt ( f, stage );
    WriteStr ( f, target );
    WriteStr ( f, targetIp );
    WriteI64 ( f, reviewAt );
    WriteI64 ( f, watchUntil );
    WriteI64 ( f, cooldownUntil );
    WriteI64 ( f, lastRollDay );
    WriteDbl ( f, movedFeds );
    WriteInt ( f, systems );
    WriteInt ( f, framesStuck );
    WriteInt ( f, (int) movedCorp.size () );
    for ( size_t i = 0; i < movedCorp.size (); ++i ) { WriteStr ( f, movedCorp [i].first ); WriteDbl ( f, movedCorp [i].second ); }
}

bool RiCoverState::Load ( FILE *f )
{
    Reset ();
    int flag = 0, count = 0;
    if ( !ReadInt ( f, caseTier ) || caseTier < 0 || caseTier > RI_HEAT_TIERS ) { Reset (); return false; }
    if ( !ReadInt ( f, flag ) ) { Reset (); return false; }
    scrubbed = flag != 0;
    if ( !ReadInt ( f, scrubs ) || !ReadInt ( f, flag ) ) { Reset (); return false; }
    introMailed = flag != 0;
    if ( !ReadInt ( f, count ) || count < 0 || count > 64 ) { Reset (); return false; }
    for ( int i = 0; i < count; ++i ) {
        std::string s;
        if ( !ReadStr ( f, s ) ) { Reset (); return false; }
        pending.push_back ( s );
    }
    if ( !ReadInt ( f, stage ) || stage < RI_FALLGUY_NONE || stage > RI_FALLGUY_STANDING ) { Reset (); return false; }
    if ( !ReadStr ( f, target ) || !ReadStr ( f, targetIp ) ||
         !ReadI64 ( f, reviewAt ) || !ReadI64 ( f, watchUntil ) || !ReadI64 ( f, cooldownUntil ) || !ReadI64 ( f, lastRollDay ) ||
         !ReadDbl ( f, movedFeds ) || !ReadInt ( f, systems ) || !ReadInt ( f, framesStuck ) ||
         !ReadInt ( f, count ) || count < 0 || count > 256 ) { Reset (); return false; }
    for ( int i = 0; i < count; ++i ) {
        std::string key;
        double heat = 0.0;
        if ( !ReadStr ( f, key ) || !ReadDbl ( f, heat ) ) { Reset (); return false; }
        movedCorp.push_back ( std::make_pair ( key, heat ) );
    }
    return true;
}

RiCoverState &RiCoverStateGet ()
{
    static RiCoverState state;
    return state;
}
