// ReImagined (rival trails screen): what the player has learned about each rival. See rivalintel.h.
#include <algorithm>

#include "reimagined/rivals/rivalintel.h"

int RiTrailGradeOf ( int strength )
{
    if ( strength >= RI_TRAIL_CLEAR_STRENGTH ) return RI_TRAIL_CLEAR;
    if ( strength >= RI_TRAIL_LEAD_STRENGTH ) return RI_TRAIL_LEAD;
    return RI_TRAIL_COLD;
}

static bool Unmasked ( const RiRivalWorld &w, int rival )
{
    return rival >= 0 && rival < (int) w.states.size () && ( w.states [rival].exposed || w.states [rival].allied );
}

bool RiTrailNamesRival ( const RiTraceLead &t, const RiRivalWorld &w )
{
    return t.followed || t.strength >= RI_TRAIL_LEAD_STRENGTH || Unmasked ( w, t.rival );
}

bool RiTrailFollowable ( const RiTraceLead &t, const RiRivalWorld &w )
{
    if ( t.followed || t.strength < RI_TRAIL_LEAD_STRENGTH ) return false;
    if ( t.rival < 0 || t.rival >= (int) w.states.size () ) return false;
    return !w.states [t.rival].exposed;
}

RiRivalIntel RiRivalIntelFor ( const RiRivalWorld &w, const RiGoalBook &b, int rival, long long today )
{
    RiRivalIntel in;
    if ( rival < 0 || rival >= (int) w.states.size () ) return in;
    const RiRivalState &s = w.states [rival];
    int level = Unmasked ( w, rival ) ? RI_INTEL_FULL : RI_INTEL_NONE;
    for ( size_t i = 0; i < b.traces.size (); ++i ) {
        const RiTraceLead &t = b.traces [i];
        if ( t.rival != rival ) continue;
        ++in.trails;
        bool named = RiTrailNamesRival ( t, w );
        if ( t.framed && named ) in.framedYou = true;
        if ( t.followed || ( t.strength >= RI_TRAIL_CLEAR_STRENGTH && today - t.day <= RI_INTEL_RECENT_DAYS ) ) level = std::max ( level, (int) RI_INTEL_TARGET );
        else if ( named ) level = std::max ( level, (int) RI_INTEL_KIND );
    }
    const RiGoal *g = rival < (int) b.goals.size () ? &b.goals [rival] : NULL;
    if ( g && g->kind == RI_GOAL_EARN && s.contracts > 0 ) level = std::max ( level, (int) RI_INTEL_KIND );     // their claims are on the board
    in.level = level;
    if ( !g || level == RI_INTEL_NONE ) return in;
    in.kind = g->kind;
    if ( level >= RI_INTEL_TARGET ) in.target = g->target;
    if ( level >= RI_INTEL_FULL ) { in.progress = g->progress; in.needed = g->needed; in.dueDay = g->dueDay; }
    return in;
}

namespace {
struct TrailLess
{
    const RiRivalWorld *w; const RiGoalBook *b;
    int Rank ( int i ) const
    {
        const RiTraceLead &t = b->traces [i];
        if ( RiTrailFollowable ( t, *w ) ) return 0;
        if ( t.followed ) return 1;
        return t.strength >= RI_TRAIL_LEAD_STRENGTH ? 2 : 3;
    }
    bool operator () ( int x, int y ) const
    {
        int rx = Rank ( x ), ry = Rank ( y );
        if ( rx != ry ) return rx < ry;
        if ( b->traces [x].day != b->traces [y].day ) return b->traces [x].day > b->traces [y].day;
        return x > y;
    }
};
}

void RiTrailOrder ( const RiRivalWorld &w, const RiGoalBook &b, std::vector<int> &out )
{
    out.clear ();
    for ( size_t i = 0; i < b.traces.size (); ++i ) out.push_back ( (int) i );
    TrailLess less = { &w, &b };
    std::stable_sort ( out.begin (), out.end (), less );
}

namespace {
struct FrameLess
{
    const RiGoalBook *b;
    bool operator () ( int x, int y ) const
    {
        const RiTraceLead &a = b->traces [x], &c = b->traces [y];
        if ( a.scrubbed != c.scrubbed ) return !a.scrubbed;
        if ( a.day != c.day ) return a.day > c.day;
        return x > y;
    }
};
}

void RiFrameOrder ( const RiGoalBook &b, std::vector<int> &out )
{
    out.clear ();
    for ( size_t i = 0; i < b.traces.size (); ++i ) if ( b.traces [i].framed ) out.push_back ( (int) i );
    FrameLess less = { &b };
    std::stable_sort ( out.begin (), out.end (), less );
}
