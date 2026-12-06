// ReImagined: difficulty knobs (F-DIFF). See difficulty.h.

#include <map>
#include <vector>
#include <string>
#include <math.h>

#include "reimagined/difficulty/difficulty.h"

static std::map<std::string, float> &Knobs ()
{
    static std::map<std::string, float> knobs;
    return knobs;
}

// ReImagined (C6): which preset the knobs came from, and its rank for the "difficulty" condition.
static std::string g_preset = "agent";
static int         g_rank   = 1;

// ReImagined (starting location): per-knob multipliers on top of the preset.
typedef float (*RiScaleFn) ( const char * );
static std::vector<RiScaleFn> &Scales () { static std::vector<RiScaleFn> v; return v; }
void RiDiffAddScaleProvider ( float (*fn) ( const char * ) ) { if ( fn ) Scales ().push_back ( fn ); }

float RiDiff ( const char *knob )
{
    if ( !knob ) return 1.0f;
    std::map<std::string, float>::const_iterator it = Knobs ().find ( knob );
    float v = it == Knobs ().end () ? 1.0f : it->second;
    for ( size_t i = 0; i < Scales ().size (); ++i ) v *= Scales () [i] ( knob );     // ReImagined: starting location
    return v;
}

int RiDiffI ( const char *knob, int vanilla )
{
    int v = (int) ( vanilla * RiDiff ( knob ) + 0.5f );
    if ( vanilla >= 1 && v < 1 ) v = 1;
    return v;
}

int RiDiffAdd ( const char *knob )
{
    if ( !knob ) return 0;
    std::map<std::string, float>::const_iterator it = Knobs ().find ( knob );
    return it == Knobs ().end () ? 0 : (int) floorf ( it->second + 0.5f );
}

const char *RiDiffPreset ()
{
    return g_preset.c_str ();
}

int RiDiffRankNow ()
{
    return g_rank;
}

void RiDiffSetTable ( const std::map<std::string, float> &table, const char *preset, int rank )
{
    Knobs () = table;
    g_preset = preset && *preset ? preset : "agent";
    g_rank = rank;
}

void RiDiffSet ( const char *knob, float value )
{
    if ( knob ) Knobs () [knob] = value;
}

void RiDiffReset ()
{
    Knobs ().clear ();
    g_preset = "agent";
    g_rank = 1;
}
