// ReImagined (C6): difficulty presets and lowering. See difficultyrules.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sstream>

#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficultyrules.h"

const RiDiffKnobDef *RiDiffData::FindKnob ( const std::string &id ) const
{
    for ( size_t i = 0; i < knobs.size (); ++i ) if ( knobs [i].id == id ) return &knobs [i];
    return NULL;
}

const RiDiffPresetDef *RiDiffData::FindPreset ( const std::string &id ) const
{
    for ( size_t i = 0; i < presets.size (); ++i ) if ( presets [i].id == id ) return &presets [i];
    return NULL;
}

static double Num ( const RiJson &j, const char *key, double def )
{
    const RiJson *v = j.Get ( key );
    return v && v->IsNumber () ? v->number : def;
}

static bool GoodId ( const std::string &id )
{
    if ( id.empty () || id.size () > 40 ) return false;
    for ( size_t i = 0; i < id.size (); ++i ) if ( id [i] == ' ' || id [i] == '=' || id [i] == '\n' ) return false;
    return true;
}

void RiDiffDataMerge ( const RiJson &root, const std::string &source, RiDiffData &data, std::vector<std::string> &warnings )
{
    const RiJson *knobs = root.Get ( "knobs" );
    if ( knobs && knobs->IsObject () ) {
        for ( size_t i = 0; i < knobs->members.size (); ++i ) {
            const std::string &id = knobs->members [i].first;
            const RiJson &k = knobs->members [i].second;
            if ( !GoodId ( id ) || !k.IsObject () ) { warnings.push_back ( source + ": bad knob \"" + id + "\" (skipped)" ); continue; }
            RiDiffKnobDef def;
            const RiDiffKnobDef *old = data.FindKnob ( id );
            if ( old ) def = *old;
            def.id = id;
            def.label = k.GetString ( "label", def.label.empty () ? id.c_str () : def.label.c_str () );
            def.key = k.GetString ( "key", def.key.c_str () );
            def.minValue = (float) Num ( k, "min", def.minValue );
            def.maxValue = (float) Num ( k, "max", def.maxValue );
            def.defaultValue = (float) Num ( k, "default", def.defaultValue );
            def.step = (float) Num ( k, "step", def.step );
            def.harderIsHigher = !( k.GetString ( "harder", def.harderIsHigher ? "up" : "down" ) == std::string ( "down" ) );
            if ( def.minValue > def.maxValue ) { warnings.push_back ( source + ": knob \"" + id + "\" has min above max (skipped)" ); continue; }
            if ( def.step <= 0.0f ) def.step = 0.05f;
            if ( def.defaultValue < def.minValue ) def.defaultValue = def.minValue;
            if ( def.defaultValue > def.maxValue ) def.defaultValue = def.maxValue;
            if ( old ) { for ( size_t n = 0; n < data.knobs.size (); ++n ) if ( data.knobs [n].id == id ) data.knobs [n] = def; }
            else data.knobs.push_back ( def );
        }
    }
    const RiJson *presets = root.Get ( "presets" );
    if ( presets && presets->IsArray () ) {
        for ( size_t i = 0; i < presets->items.size (); ++i ) {
            const RiJson &p = presets->items [i];
            std::string id = p.GetString ( "id", "" );
            if ( !GoodId ( id ) || id == "custom" ) { warnings.push_back ( source + ": preset needs an \"id\" without spaces, and not \"custom\" (skipped)" ); continue; }
            size_t at = 0;
            while ( at < data.presets.size () && data.presets [at].id != id ) ++at;
            if ( p.GetBool ( "remove", false ) ) { if ( id != "agent" && at < data.presets.size () ) data.presets.erase ( data.presets.begin () + at ); continue; }
            RiDiffPresetDef def;
            if ( at < data.presets.size () ) def = data.presets [at];
            def.id = id;
            def.label = p.GetString ( "label", def.label.empty () ? id.c_str () : def.label.c_str () );
            def.rank = p.GetInt ( "rank", def.rank );
            const RiJson *v = p.Get ( "values" );
            if ( v && v->IsObject () ) {
                for ( size_t n = 0; n < v->members.size (); ++n ) {
                    if ( !v->members [n].second.IsNumber () ) { warnings.push_back ( source + ": preset \"" + id + "\" value \"" + v->members [n].first + "\" is not a number (skipped)" ); continue; }
                    def.values [v->members [n].first] = (float) v->members [n].second.number;
                }
            }
            if ( at < data.presets.size () ) data.presets [at] = def; else data.presets.push_back ( def );
        }
    }
}

float RiDiffClampKnob ( const RiDiffData &data, const std::string &knob, float value )
{
    const RiDiffKnobDef *k = data.FindKnob ( knob );
    if ( !k ) return value;
    if ( value < k->minValue ) value = k->minValue;
    if ( value > k->maxValue ) value = k->maxValue;
    return value;
}

RiDiffTable RiDiffResolve ( const RiDiffData &data, const std::string &presetId )
{
    RiDiffTable t;
    for ( size_t i = 0; i < data.knobs.size (); ++i ) t [data.knobs [i].id] = data.knobs [i].defaultValue;
    const RiDiffPresetDef *p = data.FindPreset ( presetId );
    if ( !p ) p = data.FindPreset ( "agent" );
    if ( p ) for ( std::map<std::string, float>::const_iterator it = p->values.begin (); it != p->values.end (); ++it ) {
        if ( !data.FindKnob ( it->first ) ) continue;       // a preset can only set knobs that exist
        t [it->first] = RiDiffClampKnob ( data, it->first, it->second );
    }
    return t;
}

void RiDiffApplyCustom ( const RiDiffData &data, RiDiffTable &table, const std::map<std::string, float> &values )
{
    for ( std::map<std::string, float>::const_iterator it = values.begin (); it != values.end (); ++it )
        if ( data.FindKnob ( it->first ) ) table [it->first] = RiDiffClampKnob ( data, it->first, it->second );
}

static float TableValue ( const RiDiffData &data, const RiDiffTable &t, const RiDiffKnobDef &k )
{
    RiDiffTable::const_iterator it = t.find ( k.id );
    (void) data;
    return it == t.end () ? k.defaultValue : it->second;
}

bool RiDiffNoHarder ( const RiDiffData &data, const RiDiffTable &a, const RiDiffTable &b )
{
    for ( size_t i = 0; i < data.knobs.size (); ++i ) {
        float x = TableValue ( data, a, data.knobs [i] ), y = TableValue ( data, b, data.knobs [i] );
        if ( data.knobs [i].harderIsHigher ? ( x > y + 1e-4f ) : ( x < y - 1e-4f ) ) return false;
    }
    return true;
}

static const RiDiffPresetDef *HardestNoHarderThan ( const RiDiffData &data, const RiDiffTable &table, bool strictlyBelow )
{
    const RiDiffPresetDef *best = NULL;
    for ( size_t i = 0; i < data.presets.size (); ++i ) {
        RiDiffTable t = RiDiffResolve ( data, data.presets [i].id );
        if ( !RiDiffNoHarder ( data, t, table ) ) continue;
        if ( strictlyBelow && RiDiffNoHarder ( data, table, t ) ) continue;           // the same difficulty is not "lower"
        if ( !best || data.presets [i].rank > best->rank ) best = &data.presets [i];
    }
    return best;
}

std::string RiDiffLowerTarget ( const RiDiffData &data, const std::string &presetId, const RiDiffTable &table )
{
    if ( presetId == "custom" || !data.FindPreset ( presetId ) ) {
        const RiDiffPresetDef *p = HardestNoHarderThan ( data, table, true );
        const RiDiffPresetDef *ag = data.FindPreset ( "agent" );     // ReImagined: pick 4C, never below Agent
        return p && ( !ag || p->rank >= ag->rank ) ? p->id : "";
    }
    int rank = data.FindPreset ( presetId )->rank;
    const RiDiffPresetDef *agent = data.FindPreset ( "agent" );
    int agentRank = agent ? agent->rank : 0;           // ReImagined: owner pick 4C, lowering never goes below Agent
    const RiDiffPresetDef *best = NULL;
    for ( size_t i = 0; i < data.presets.size (); ++i )
        if ( data.presets [i].rank < rank && data.presets [i].rank >= agentRank && ( !best || data.presets [i].rank > best->rank ) ) best = &data.presets [i];
    return best ? best->id : "";
}

int RiDiffRank ( const RiDiffData &data, const std::string &presetId, const RiDiffTable &table )
{
    const RiDiffPresetDef *p = presetId == "custom" ? NULL : data.FindPreset ( presetId );
    if ( p ) return p->rank;
    p = HardestNoHarderThan ( data, table, false );
    return p ? p->rank : 0;
}

std::string RiDiffTableToText ( const RiDiffTable &t )
{
    std::ostringstream out;
    for ( RiDiffTable::const_iterator it = t.begin (); it != t.end (); ++it ) out << it->first << " " << it->second << "\n";
    return out.str ();
}

void RiDiffTableFromText ( const std::string &text, std::map<std::string, float> &out )
{
    std::istringstream in ( text );
    std::string line;
    while ( std::getline ( in, line ) ) {
        size_t sp = line.find ( ' ' );
        if ( sp == std::string::npos || sp == 0 ) continue;
        char *end = NULL;
        double v = strtod ( line.c_str () + sp + 1, &end );
        if ( end == line.c_str () + sp + 1 ) continue;
        out [line.substr ( 0, sp )] = (float) v;
    }
}

int RiDiffSecurityLevel ( int level, int add )
{
    if ( add == 0 || level <= 0 ) return level;
    int v = level + add;
    return v < 1 ? 1 : v > 5 ? 5 : v;
}
