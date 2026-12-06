// ReImagined (rival goals): see rivalgoals.h.
#include "reimagined/rivals/rivalgoals.h"

#include <string.h>

static int ClampI ( int v, int lo, int hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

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
    if ( !R ( f, n ) || n > 4096 ) return false;
    s.resize ( n );
    return n == 0 || fread ( &s [0], 1, n, f ) == n;
}

const char *RiGoalKindName ( int kind )
{
    switch ( kind ) { case RI_GOAL_EARN: return "earn"; case RI_GOAL_HIT: return "hit"; case RI_GOAL_SHADOW: return "shadow"; case RI_GOAL_FRAME: return "frame"; }
    return "none";
}
int RiGoalKindFromName ( const char *name )
{
    if ( !name ) return -1;
    for ( int k = 0; k <= RI_GOAL_FRAME; ++k ) if ( strcmp ( name, RiGoalKindName ( k ) ) == 0 ) return k;
    return -1;
}

RiGoalTuning::RiGoalTuning ()
    : huntMemoryDays ( 30 ), goalPauseMin ( 1 ), goalPauseMax ( 4 ), traceCap ( 24 ), payBase ( 600 ), payPerSize ( 300 ),
      frameHeat ( 8 ), frameMinAggression ( 55 ), frameMinGrudge ( 15 ) {}

RiGoalBook::RiGoalBook () { Reset (); }
void RiGoalBook::Reset ()
{
    goals.clear (); hunts.clear (); traces.clear ();
    completed = abandoned = framesPlanted = framesScrubbed = 0;
}
void RiGoalBook::Resize ( size_t n ) { if ( goals.size () != n ) goals.resize ( n ); }

void RiGoalBook::NoteHit ( const std::string &company, long long day )
{
    if ( company.empty () ) return;
    for ( size_t i = 0; i < hunts.size (); ++i )
        if ( hunts [i].company == company ) { if ( day > hunts [i].lastDay ) { hunts [i].lastDay = day; ++hunts [i].hits; } return; }
    RiHuntEntry h; h.company = company; h.lastDay = day; h.hits = 1;
    hunts.push_back ( h );
    if ( hunts.size () > 40 ) hunts.erase ( hunts.begin () );
}
bool RiGoalBook::Hunted ( const std::string &company, long long day ) const
{
    for ( size_t i = 0; i < hunts.size (); ++i )
        if ( hunts [i].company == company ) return day - hunts [i].lastDay <= tuning.huntMemoryDays;
    return false;
}

static const RiGoalCandidate *Find ( const std::vector<RiGoalCandidate> &c, const std::string &name )
{
    for ( size_t i = 0; i < c.size (); ++i ) if ( c [i].name == name ) return &c [i];
    return NULL;
}

static void Begin ( RiGoalBook &b, RiRivalWorld &w, int rival, int kind, const std::string &target, std::vector<RiGoalEvent> *events )
{
    RiGoal &g = b.goals [rival];
    g.kind = kind; g.target = target; g.startDay = w.day; g.progress = 0;
    int skill = w.defs [rival].skill;
    g.needed = kind == RI_GOAL_EARN ? 6 : ClampI ( 6 - skill / 25, 2, 6 );
    g.dueDay = w.day + g.needed * 3 + 4;
    if ( events ) {
        RiGoalEvent e; e.rival = rival; e.type = RI_GOALEV_STARTED; e.kind = kind; e.target = target;
        events->push_back ( e );
    }
}

bool RiGoalBook::Pick ( RiRivalWorld &w, int rival, const std::vector<RiGoalCandidate> &cands, std::vector<RiGoalEvent> &events )
{
    const RiRivalDef &d = w.defs [rival];
    const RiRivalState &s = w.states [rival];
    std::vector<const RiGoalCandidate *> prey;              // what the player hit, still worth robbing
    for ( size_t i = 0; i < hunts.size (); ++i )
        if ( Hunted ( hunts [i].company, w.day ) ) if ( const RiGoalCandidate *c = Find ( cands, hunts [i].company ) ) prey.push_back ( c );
    int roll = (int) w.RandInt ( 100 );
    int kind = RI_GOAL_EARN;
    if ( !s.allied && !prey.empty () && roll < 30 + d.aggression / 2 + d.greed / 4 )
        kind = ( d.aggression >= tuning.frameMinAggression && s.grudge >= tuning.frameMinGrudge && w.RandInt ( 100 ) < 55 ) ? RI_GOAL_FRAME : RI_GOAL_SHADOW;
    else if ( roll < 55 + d.aggression / 4 ) kind = RI_GOAL_HIT;

    std::string target;
    if ( kind == RI_GOAL_SHADOW || kind == RI_GOAL_FRAME ) {
        int best = -1, bestW = -1;
        for ( size_t i = 0; i < prey.size (); ++i ) {
            int wgt = 10 + prey [i]->size * 4 + (int) w.RandInt ( 30 ) - prey [i]->stress * 8;
            for ( size_t k = 0; k < hunts.size (); ++k ) if ( hunts [k].company == prey [i]->name ) wgt += hunts [k].hits * 5;
            if ( wgt > bestW ) { bestW = wgt; best = (int) i; }
        }
        if ( best >= 0 ) target = prey [best]->name;
    } else if ( kind == RI_GOAL_HIT ) {
        int best = -1, bestW = -1;
        for ( size_t i = 0; i < cands.size (); ++i ) {
            if ( !( ( cands [i].turfMask >> rival ) & 1u ) ) continue;
            int wgt = 10 + cands [i].size * 3 + (int) w.RandInt ( 30 ) - cands [i].stress * 15;
            if ( wgt > bestW ) { bestW = wgt; best = (int) i; }
        }
        if ( best >= 0 ) target = cands [best].name;
    }
    if ( target.empty () ) kind = RI_GOAL_EARN;
    Begin ( *this, w, rival, kind, target, &events );
    return true;
}

void RiGoalBook::Step ( RiRivalWorld &w, const std::vector<RiGoalCandidate> &cands, float npcSkill, std::vector<RiGoalEvent> &events )
{
    Resize ( w.defs.size () );
    for ( size_t i = 0; i < w.defs.size () && i < w.states.size (); ++i ) {
        RiRivalState &s = w.states [i];
        RiGoal &g = goals [i];
        if ( s.exposed ) { g.kind = RI_GOAL_NONE; continue; }
        if ( g.kind == RI_GOAL_NONE ) {
            if ( w.day >= g.nextGoalDay ) Pick ( w, (int) i, cands, events );
            continue;
        }
        if ( s.allied && ( g.kind == RI_GOAL_SHADOW || g.kind == RI_GOAL_FRAME ) ) g.kind = RI_GOAL_HIT;     // an ally stops following the player
        const RiRivalDef &d = w.defs [i];
        int chance = ClampI ( (int) ( 40 + d.skill * 0.5 * npcSkill ), 15, 95 );
        if ( (int) w.RandInt ( 100 ) < chance ) ++g.progress;
        bool lost = g.kind != RI_GOAL_EARN && !Find ( cands, g.target );        // the target went protected, suspended or away
        if ( lost || w.day > g.dueDay ) {
            RiGoalEvent e; e.rival = (int) i; e.type = RI_GOALEV_ABANDONED; e.kind = g.kind; e.target = g.target;
            events.push_back ( e );
            ++abandoned;
            g.kind = RI_GOAL_NONE; g.target.clear (); g.nextGoalDay = w.day + tuning.goalPauseMin + (int) w.RandInt ( tuning.goalPauseMax );
            continue;
        }
        if ( g.progress >= g.needed ) {
            RiGoalEvent e; e.rival = (int) i; e.type = RI_GOALEV_DONE; e.kind = g.kind; e.target = g.target;
            if ( g.kind == RI_GOAL_EARN ) e.payout = 0;
            else {
                const RiGoalCandidate *c = Find ( cands, g.target );
                e.payout = ClampI ( tuning.payBase + tuning.payPerSize * ( c ? c->size : 1 ) + d.skill * 8, 100, w.tuning.incomeCapPerJob );
            }
            events.push_back ( e );
        }
    }
}

int RiGoalBook::Complete ( RiRivalWorld &w, int rival, int paid, float npcSkill )
{
    Resize ( w.defs.size () );
    if ( rival < 0 || rival >= (int) goals.size () ) return -1;
    RiGoal g = goals [rival];
    RiRivalState &s = w.states [rival];
    goals [rival].kind = RI_GOAL_NONE; goals [rival].target.clear ();
    goals [rival].nextGoalDay = w.day + tuning.goalPauseMin + (int) w.RandInt ( tuning.goalPauseMax );
    if ( g.kind == RI_GOAL_NONE ) return -1;
    ++completed;
    s.score += 25 + w.defs [rival].skill / 4;
    if ( g.kind == RI_GOAL_EARN ) { s.notoriety = ClampI ( s.notoriety + 1, 0, 100 ); return -1; }
    s.money += paid;
    ++s.shocks;
    s.notoriety = ClampI ( s.notoriety + 2, 0, 100 );
    if ( paid <= 0 ) return -1;                                      // nothing taken: nothing worth tracing
    RiTraceLead t;
    t.rival = rival; t.company = g.target; t.day = w.day;
    int careless = (int) w.RandInt ( 45 ) - 10 + (int) ( ( npcSkill - 1.0f ) * -10 );
    t.strength = ClampI ( 100 - w.defs [rival].skill + careless, 5, 95 );
    t.framed = g.kind == RI_GOAL_FRAME;
    if ( t.framed ) { t.heat = tuning.frameHeat; ++framesPlanted; }
    traces.push_back ( t );
    if ( (int) traces.size () > tuning.traceCap ) traces.erase ( traces.begin () );
    return (int) traces.size () - 1;
}

bool RiGoalBook::Force ( RiRivalWorld &w, int rival, int kind, const std::string &target )
{
    Resize ( w.defs.size () );
    if ( rival < 0 || rival >= (int) goals.size () || kind <= RI_GOAL_NONE || kind > RI_GOAL_FRAME ) return false;
    if ( kind != RI_GOAL_EARN && target.empty () ) return false;
    Begin ( *this, w, rival, kind, target, NULL );
    return true;
}

void RiGoalBook::ClaimBias ( const RiRivalWorld &w, std::vector<int> &out ) const
{
    out.assign ( w.defs.size (), 0 );
    for ( size_t i = 0; i < goals.size () && i < out.size (); ++i )
        out [i] = goals [i].kind == RI_GOAL_EARN ? 60 : ( goals [i].kind == RI_GOAL_NONE ? 0 : -25 );
}

void RiGoalBook::Save ( FILE *f, const RiRivalWorld &w ) const
{
    W ( f, completed ); W ( f, abandoned ); W ( f, framesPlanted ); W ( f, framesScrubbed );
    uint32_t n = (uint32_t) w.defs.size (); W ( f, n );
    for ( uint32_t i = 0; i < n; ++i ) {
        RiGoal g = i < goals.size () ? goals [i] : RiGoal ();
        WS ( f, w.defs [i].id ); W ( f, g.kind ); WS ( f, g.target );
        W ( f, g.startDay ); W ( f, g.dueDay ); W ( f, g.nextGoalDay ); W ( f, g.progress ); W ( f, g.needed );
    }
    n = (uint32_t) hunts.size (); W ( f, n );
    for ( size_t i = 0; i < hunts.size (); ++i ) { WS ( f, hunts [i].company ); W ( f, hunts [i].lastDay ); W ( f, hunts [i].hits ); }
    n = (uint32_t) traces.size (); W ( f, n );
    for ( size_t i = 0; i < traces.size (); ++i ) {
        const RiTraceLead &t = traces [i];
        WS ( f, t.rival >= 0 && t.rival < (int) w.defs.size () ? w.defs [t.rival].id : std::string () );
        WS ( f, t.company ); W ( f, t.day ); W ( f, t.strength ); W ( f, t.framed ); W ( f, t.followed ); W ( f, t.scrubbed ); W ( f, t.heat ); W ( f, t.fedsHeat );
    }
}

bool RiGoalBook::Load ( FILE *f, int version, const RiRivalWorld &w )
{
    if ( version != 1 ) return false;
    RiGoalBook b;
    if ( !R ( f, b.completed ) || !R ( f, b.abandoned ) || !R ( f, b.framesPlanted ) || !R ( f, b.framesScrubbed ) ) return false;
    uint32_t n = 0;
    if ( !R ( f, n ) || n > 8 ) return false;
    b.goals.resize ( w.defs.size () );
    for ( uint32_t i = 0; i < n; ++i ) {
        std::string id; RiGoal g;
        if ( !RS ( f, id ) || !R ( f, g.kind ) || !RS ( f, g.target ) || !R ( f, g.startDay ) || !R ( f, g.dueDay ) ||
             !R ( f, g.nextGoalDay ) || !R ( f, g.progress ) || !R ( f, g.needed ) ) return false;
        if ( g.kind < RI_GOAL_NONE || g.kind > RI_GOAL_FRAME ) g.kind = RI_GOAL_NONE;
        for ( size_t k = 0; k < w.defs.size (); ++k ) if ( w.defs [k].id == id ) b.goals [k] = g;
    }
    if ( !R ( f, n ) || n > 100 ) return false;
    for ( uint32_t i = 0; i < n; ++i ) {
        RiHuntEntry h;
        if ( !RS ( f, h.company ) || !R ( f, h.lastDay ) || !R ( f, h.hits ) ) return false;
        b.hunts.push_back ( h );
    }
    if ( !R ( f, n ) || n > 100 ) return false;
    for ( uint32_t i = 0; i < n; ++i ) {
        std::string id; RiTraceLead t;
        if ( !RS ( f, id ) || !RS ( f, t.company ) || !R ( f, t.day ) || !R ( f, t.strength ) || !R ( f, t.framed ) ||
             !R ( f, t.followed ) || !R ( f, t.scrubbed ) || !R ( f, t.heat ) || !R ( f, t.fedsHeat ) ) return false;
        t.rival = w.Find ( id.c_str () );
        for ( size_t k = 0; k < w.defs.size (); ++k ) if ( w.defs [k].id == id ) t.rival = (int) k;
        if ( t.rival >= 0 ) b.traces.push_back ( t );
    }
    *this = b;
    return true;
}

RiGoalBook &RiGoals () { static RiGoalBook book; return book; }
