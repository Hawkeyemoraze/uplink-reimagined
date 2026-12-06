// ReImagined: persistent named rival agents. See rivalrules.h.
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/data/rijson.h"

#include <stdlib.h>
#include <string.h>

static int ClampI ( int v, int lo, int hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
static double ClampD ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

template <class T> static bool W ( FILE *f, const T &v ) { return fwrite ( &v, sizeof ( v ), 1, f ) == 1; }
template <class T> static bool R ( FILE *f, T &v ) { return fread ( &v, sizeof ( v ), 1, f ) == 1; }
static bool WS ( FILE *f, const std::string &s )
{
    uint32_t n = (uint32_t) s.size ();
    return W ( f, n ) && ( n == 0 || fwrite ( s.data (), 1, n, f ) == n );
}
static bool RS ( FILE *f, std::string &s )
{
    uint32_t n = 0;
    if ( !R ( f, n ) || n > 1024 * 1024 ) return false;
    s.resize ( n );
    return n == 0 || fread ( &s [0], 1, n, f ) == n;
}

RiRivalDef::RiRivalDef ()
    : skill ( 50 ), aggression ( 40 ), greed ( 50 ), grudgeHolding ( 50 ), exposable ( false ) {}
RiRivalState::RiRivalState ()
    : money ( 0 ), score ( 0 ), notoriety ( 10 ), grudge ( 0 ), contracts ( 0 ), shocks ( 0 ), jobs ( 0 ),
      exposed ( false ), allied ( false ), nextJobDay ( 1 ), lastContactDay ( -1000 ), lastAttackDay ( -1000 ) {}
RiRivalTuning::RiRivalTuning ()
    : claimWindowMin ( 12 ), claimWindowMax ( 48 ), minContractsLeft ( 4 ), incomeCapPerJob ( 6000 ),
      contactCooldownDays ( 14 ), attackCooldownDays ( 21 ), maxClaimShare ( 0.20 ),
      grudgeSnoopThreshold ( 25 ), grudgeAttackThreshold ( 70 ), claimMailHours ( 72 ), contactMinRating ( 3 ) {}
RiRivalWorld::RiRivalWorld () { Reset (); }

void RiRivalWorld::Reset ()
{
    states.clear ();
    rng = 0x9e3779b97f4a7c15ULL;
    day = 0;
    offersSeen = claimsMade = 0;
    SeedMissing ();
}
void RiRivalWorld::ClearData () { defs.clear (); states.clear (); tuning = RiRivalTuning (); }

int RiRivalWorld::Find ( const char *handleOrName ) const
{
    if ( !handleOrName ) return -1;
    if ( strncmp ( handleOrName, "agent:", 6 ) == 0 ) handleOrName += 6;
    for ( size_t i = 0; i < defs.size (); ++i )
        if ( defs [i].handle == handleOrName || defs [i].name == handleOrName ) return (int) i;
    return -1;
}

void RiRivalWorld::SeedMissing ()
{
    if ( states.size () > defs.size () ) states.resize ( defs.size () );
    while ( states.size () < defs.size () ) {
        RiRivalState s;
        s.notoriety = 5 + defs [states.size ()].skill / 5;
        s.nextJobDay = day + 1 + (long long) states.size ();
        states.push_back ( s );
    }
}

uint32_t RiRivalWorld::RandInt ( uint32_t n )
{
    if ( !n ) return 0;
    rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
    return (uint32_t) ( ( ( rng * 2685821657736338717ULL ) >> 32 ) % n );
}
double RiRivalWorld::RandUnit () { return RandInt ( 1000000 ) / 1000000.0; }

bool RiRivalWorld::AddFromJson ( const RiJson &root, const std::string &source, std::string &error )
{
    ReadTuning ( root );
    const RiJson *list = root.Get ( "rivals" );
    if ( !list || !list->IsArray () ) return true;
    for ( size_t i = 0; i < list->items.size (); ++i ) {
        const RiJson &j = list->items [i];
        RiRivalDef d;
        d.id = j.GetString ( "id", "" );
        d.name = j.GetString ( "name", "" );
        d.handle = j.GetString ( "handle", "" );
        d.specialty = j.GetString ( "specialty", "" );
        d.personality = j.GetString ( "personality", "" );
        d.homeServer = j.GetString ( "home_server", "" );
        d.sector = j.GetString ( "sector", "" );
        d.taunt = j.GetString ( "taunt", "" );
        d.offer = j.GetString ( "offer", "" );
        d.warning = j.GetString ( "warning", "" );
        d.tip = j.GetString ( "tip", "" );
        d.skill = ClampI ( j.GetInt ( "skill", 50 ), 1, 100 );
        d.aggression = ClampI ( j.GetInt ( "aggression", 40 ), 0, 100 );
        d.greed = ClampI ( j.GetInt ( "greed", 50 ), 0, 100 );
        d.grudgeHolding = ClampI ( j.GetInt ( "grudge_holding", 50 ), 0, 100 );
        d.exposable = j.GetBool ( "exposable", false );
        const RiJson *turf = j.Get ( "turf" );
        if ( turf && turf->IsArray () )
            for ( size_t k = 0; k < turf->items.size (); ++k )
                if ( turf->items [k].IsString () ) d.turf.push_back ( turf->items [k].string );
        if ( d.id.empty () || d.name.empty () || d.handle.empty () || d.homeServer.empty () ) {
            error = source + ": rival needs id, name, handle and home_server";
            return false;
        }
        if ( Find ( d.handle.c_str () ) >= 0 ) { error = source + ": duplicate rival handle " + d.handle; return false; }
        defs.push_back ( d );
    }
    SeedMissing ();
    return defs.size () >= 3 && defs.size () <= 5;
}

void RiRivalWorld::ReadTuning ( const RiJson &root )
{
    const RiJson *t = root.Get ( "tuning" );
    if ( !t || !t->IsObject () ) return;
    tuning.claimWindowMin = ClampI ( t->GetInt ( "claim_window_min", tuning.claimWindowMin ), 1, 168 );
    tuning.claimWindowMax = ClampI ( t->GetInt ( "claim_window_max", tuning.claimWindowMax ), tuning.claimWindowMin, 336 );
    tuning.minContractsLeft = ClampI ( t->GetInt ( "min_contracts_left", tuning.minContractsLeft ), 1, 20 );
    tuning.claimMailHours = ClampI ( t->GetInt ( "claim_mail_hours", tuning.claimMailHours ), 0, 24 * 30 );
    tuning.contactMinRating = ClampI ( t->GetInt ( "contact_min_rating", tuning.contactMinRating ), 0, 16 );
    tuning.incomeCapPerJob = ClampI ( t->GetInt ( "income_cap_per_job", tuning.incomeCapPerJob ), 100, 50000 );
    tuning.contactCooldownDays = ClampI ( t->GetInt ( "contact_cooldown_days", tuning.contactCooldownDays ), 1, 365 );
    tuning.attackCooldownDays = ClampI ( t->GetInt ( "attack_cooldown_days", tuning.attackCooldownDays ), 1, 365 );
    if ( const RiJson *v = t->Get ( "max_claim_share" ) ) if ( v->IsNumber () ) tuning.maxClaimShare = ClampD ( v->number, 0.0, 0.24 );
    if ( const RiJson *v = t->Get ( "grudge_snoop_threshold" ) ) if ( v->IsNumber () ) tuning.grudgeSnoopThreshold = ClampD ( v->number, 1, 100 );
    if ( const RiJson *v = t->Get ( "grudge_attack_threshold" ) ) if ( v->IsNumber () ) tuning.grudgeAttackThreshold = ClampD ( v->number, 1, 100 );
}

void RiRivalWorld::AdvanceDay ( float npcSkill, float aggression, std::vector<RiRivalJob> &jobs )
{
    ++day;
    for ( size_t i = 0; i < states.size () && i < defs.size (); ++i ) {
        RiRivalState &s = states [i];
        if ( s.exposed ) continue;
        // Allies keep progressing and sending tips, but stop competing and attacking.
        if ( day >= s.nextJobDay ) {
            const RiRivalDef &d = defs [i];
            int roll = (int) RandInt ( 100 );
            int chance = ClampI ( (int) ( 45 + d.skill * 0.45 * npcSkill ), 10, 95 );
            s.nextJobDay = day + 2 + RandInt ( 4 );
            if ( roll < chance ) {
                RiRivalJob job;
                job.rival = (int) i;
                long long base = 500 + d.skill * 24 + s.score / 80;
                job.payment = (int) ( base * ( 0.75 + RandUnit () * 0.5 ) );
                if ( job.payment > tuning.incomeCapPerJob ) job.payment = tuning.incomeCapPerJob;
                job.score = 20 + d.skill / 3 + (int) RandInt ( 30 );
                s.money += job.payment;
                s.score += job.score;
                s.notoriety = ClampI ( s.notoriety + 1, 0, 100 );
                ++s.jobs;
                if ( !s.allied && d.specialty != "trace" && d.specialty != "fraud" && RandInt ( 100 ) < (uint32_t) ( 35 + d.aggression / 3 ) ) {
                    job.shockKind = d.specialty == "destroy" ? 4 : ( d.specialty == "steal" ? 1 : 0 );
                    ++s.shocks;
                }
                jobs.push_back ( job );
            }
        }
        int decay = s.grudge > 0 && ( day % ( 1 + ( 100 - defs [i].grudgeHolding ) / 20 ) ) == 0 ? 1 : 0;
        s.grudge = ClampI ( s.grudge - decay, 0, 100 );
        if ( day % 30 == 0 ) s.notoriety = ClampI ( s.notoriety - 1, 0, 100 );
        if ( aggression < 0.5f ) s.grudge = ClampI ( s.grudge - 1, 0, 100 );
    }
}

void RiRivalWorld::RecordOffer () { ++offersSeen; }

int RiRivalWorld::ChooseClaim ( int missionType, int payment, int minRating, int eligibleContracts, int pendingClaims ) const
{
    if ( eligibleContracts <= tuning.minContractsLeft || offersSeen < 4 ) return -1;
    if ( claimsMade + pendingClaims + 1 > (long long) ( offersSeen * tuning.maxClaimShare ) ) return -1;
    int best = -1, bestWeight = -1;
    for ( size_t i = 0; i < states.size () && i < defs.size (); ++i ) {
        const RiRivalState &s = states [i];
        if ( !s.Active () ) continue;
        const RiRivalDef &d = defs [i];
        int wanted = ( d.specialty == "steal" && ( missionType == 1 || missionType == 3 ) ) ||
                     ( d.specialty == "destroy" && ( missionType == 2 || missionType == 8 || missionType == 9 ) ) ||
                     ( d.specialty == "fraud" && ( missionType == 4 || missionType == 7 ) ) ||
                     ( d.specialty == "trace" && ( missionType == 5 || missionType == 6 || missionType == 10 ) );
        if ( !wanted && s.grudge < tuning.grudgeSnoopThreshold ) continue;
        int weight = s.notoriety * 3 + d.greed * payment / 5000 + ( wanted ? 80 : 0 ) + s.grudge;
        if ( i < claimBias.size () ) weight += claimBias [i];        // ReImagined (rival goals): a rival chasing contracts bids harder, one on a raid barely looks
        if ( weight < 1 ) weight = 1;
        if ( minRating > d.skill / 7 ) weight /= 2;
        if ( weight > bestWeight ) { bestWeight = weight; best = (int) i; }
    }
    return best;
}

int RiRivalWorld::ClaimWindowHours ( int rival, int payment, int playerRating ) const
{
    if ( rival < 0 || rival >= (int) defs.size () ) return tuning.claimWindowMax;
    const RiRivalDef &d = defs [rival];
    const RiRivalState &s = states [rival];
    int span = tuning.claimWindowMax - tuning.claimWindowMin;
    int h = tuning.claimWindowMin + ( span * ( 120 - d.greed - s.notoriety / 2 ) ) / 120;
    if ( payment > 10000 ) h = h * 3 / 4;
    if ( s.grudge >= tuning.grudgeSnoopThreshold && playerRating > 0 ) h = h * 3 / 4;
    return ClampI ( h, tuning.claimWindowMin, tuning.claimWindowMax );
}

void RiRivalWorld::RecordClaim ( int rival, int payment )
{
    if ( rival < 0 || rival >= (int) states.size () ) return;
    RiRivalState &s = states [rival];
    ++s.contracts;
    ++claimsMade;
    long long capped = payment < tuning.incomeCapPerJob ? payment : tuning.incomeCapPerJob;
    s.money += capped;
    s.score += 30 + defs [rival].skill / 4;
    s.notoriety = ClampI ( s.notoriety + 2, 0, 100 );
}

void RiRivalWorld::AddGrudge ( int rival, int amount )
{
    if ( rival >= 0 && rival < (int) states.size () && !states [rival].exposed && !states [rival].allied )
        states [rival].grudge = ClampI ( states [rival].grudge + amount, 0, 100 );
}
bool RiRivalWorld::Snooping ( int rival ) const
{
    return rival >= 0 && rival < (int) states.size () && states [rival].Active () && states [rival].grudge >= tuning.grudgeSnoopThreshold;
}
double RiRivalWorld::TraceRiskMultiplier () const
{
    double risk = 1.0;
    for ( size_t i = 0; i < states.size (); ++i )
        if ( Snooping ( (int) i ) ) risk += 0.01 + states [i].grudge / 5000.0;
    return risk > 1.12 ? 1.12 : risk;
}
int RiRivalWorld::ChooseCounterAttack () const
{
    int best = -1, score = -1;
    for ( size_t i = 0; i < states.size () && i < defs.size (); ++i ) {
        const RiRivalState &s = states [i];
        if ( !s.Active () || s.grudge < tuning.grudgeAttackThreshold || defs [i].aggression < 60 ||
             day - s.lastAttackDay < tuning.attackCooldownDays ) continue;
        int v = s.grudge + defs [i].aggression;
        if ( v > score ) { score = v; best = (int) i; }
    }
    return best;
}
bool RiRivalWorld::Expose ( int rival )
{
    if ( rival < 0 || rival >= (int) states.size () || states [rival].exposed || !defs [rival].exposable ) return false;
    states [rival].exposed = true; states [rival].allied = false; states [rival].grudge = 0; return true;
}
bool RiRivalWorld::Ally ( int rival )
{
    if ( rival < 0 || rival >= (int) states.size () || states [rival].exposed || states [rival].allied ) return false;
    states [rival].allied = true; states [rival].grudge = 0; return true;
}

void RiRivalWorld::Save ( FILE *f ) const
{
    W ( f, rng ); W ( f, day ); W ( f, offersSeen ); W ( f, claimsMade );
    uint32_t n = (uint32_t) states.size (); W ( f, n );
    for ( size_t i = 0; i < states.size (); ++i ) {
        WS ( f, defs [i].id );
        const RiRivalState &s = states [i];
        W ( f, s.money ); W ( f, s.score ); W ( f, s.notoriety ); W ( f, s.grudge );
        W ( f, s.contracts ); W ( f, s.shocks ); W ( f, s.jobs ); W ( f, s.exposed ); W ( f, s.allied );
        W ( f, s.nextJobDay ); W ( f, s.lastContactDay ); W ( f, s.lastAttackDay );
    }
}
bool RiRivalWorld::Load ( FILE *f, int version )
{
    if ( version != 1 || !R ( f, rng ) || !R ( f, day ) || !R ( f, offersSeen ) || !R ( f, claimsMade ) ) return false;
    uint32_t n = 0; if ( !R ( f, n ) || n > 5 ) return false;
    std::vector<RiRivalState> loaded;
    for ( uint32_t i = 0; i < n; ++i ) {
        std::string id; RiRivalState s;
        if ( !RS ( f, id ) || !R ( f, s.money ) || !R ( f, s.score ) || !R ( f, s.notoriety ) || !R ( f, s.grudge ) ||
             !R ( f, s.contracts ) || !R ( f, s.shocks ) || !R ( f, s.jobs ) || !R ( f, s.exposed ) || !R ( f, s.allied ) ||
             !R ( f, s.nextJobDay ) || !R ( f, s.lastContactDay ) || !R ( f, s.lastAttackDay ) ) return false;
        int index = -1;
        for ( size_t k = 0; k < defs.size (); ++k ) if ( defs [k].id == id ) index = (int) k;
        if ( index >= 0 ) {
            if ( loaded.size () <= (size_t) index ) loaded.resize ( index + 1 );
            loaded [index] = s;
        }
    }
    for ( size_t i = 0; i < loaded.size () && i < states.size (); ++i ) states [i] = loaded [i];
    SeedMissing ();
    return true;
}

RiRivalWorld &RiRivals () { static RiRivalWorld world; return world; }
