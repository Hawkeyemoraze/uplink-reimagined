// ReImagined (E5): endgame rules. See endgamerules.h.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <sstream>

#include "reimagined/data/rijson.h"
#include "reimagined/endgame/endgamerules.h"

namespace {

bool GoodId ( const std::string &id )
{
    if ( id.empty () || id.size () > 48 ) return false;
    for ( size_t i = 0; i < id.size (); ++i ) {
        char c = id [i];
        if ( !( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '_' || c == '.' || c == '-' ) ) return false;
    }
    return true;
}

double Num ( const RiJson &j, const char *key, double def )
{
    const RiJson *v = j.Get ( key );
    return v && v->IsNumber () ? v->number : def;
}

void Strings ( const RiJson &j, const char *field, std::vector<std::string> &out )
{
    const RiJson *v = j.Get ( field );
    if ( v && v->IsArray () ) for ( size_t i = 0; i < v->items.size (); ++i ) if ( v->items [i].IsString () ) out.push_back ( v->items [i].string );
}

// Finds a row by id; 'remove' rows are dropped. Returns the index to write to (== size: append), or -1 when removed/bad.
template <class T>
int Slot ( std::vector<T> &rows, const RiJson &j, const std::string &what, const std::string &source, std::vector<std::string> &warnings, std::string &id )
{
    id = j.GetString ( "id", "" );
    if ( !GoodId ( id ) ) { warnings.push_back ( source + ": " + what + " needs a lower-case \"id\" without spaces (skipped)" ); return -1; }
    size_t at = 0;
    while ( at < rows.size () && rows [at].id != id ) ++at;
    if ( j.GetBool ( "remove", false ) ) { if ( at < rows.size () ) rows.erase ( rows.begin () + at ); return -1; }
    return (int) at;
}

template <class T>
void Put ( std::vector<T> &rows, int at, const T &row ) { if ( at < (int) rows.size () ) rows [at] = row; else rows.push_back ( row ); }

bool ReadSoftware ( const RiJson &s, RiEgSoftware &out )
{
    out.name = s.GetString ( "name", "" );
    out.type = s.GetString ( "type", "other" );
    out.version = Num ( s, "version", 1.0 );
    out.size = s.GetInt ( "size", 1 );
    return !out.name.empty () && out.name.size () < 64 && out.name.find ( ' ' ) == std::string::npos && out.size > 0 && out.version > 0.0;
}

const int kUplinkScores [17] = { 0, 1, 2, 6, 15, 35, 60, 90, 125, 160, 220, 300, 400, 600, 1000, 1500, 2500 };

std::string Clean ( const std::string &s )
{
    std::string out = s;
    for ( size_t i = 0; i < out.size (); ++i ) if ( out [i] == '\t' || out [i] == '\n' || out [i] == '\r' ) out [i] = ' ';
    return out;
}

} // namespace


const RiEgPersona *RiEgData::FindPersona ( const std::string &id ) const
{
    for ( size_t i = 0; i < personas.size (); ++i ) if ( personas [i].id == id ) return &personas [i];
    return NULL;
}

const RiEgLegacyOption *RiEgData::FindLegacy ( const std::string &id ) const
{
    for ( size_t i = 0; i < legacy.size (); ++i ) if ( legacy [i].id == id ) return &legacy [i];
    return NULL;
}

const RiEgVariant *RiEgData::FindVariant ( const std::string &id ) const
{
    for ( size_t i = 0; i < variants.size (); ++i ) if ( variants [i].id == id ) return &variants [i];
    return NULL;
}

void RiEgMerge ( const RiJson &root, const std::string &source, RiEgData &data, std::vector<std::string> &warnings )
{
    std::string id;

    const RiJson *lb = root.Get ( "leaderboard" );
    if ( lb && lb->IsObject () ) {
        data.exponent = Num ( *lb, "exponent", data.exponent );
        if ( data.exponent <= 0.0 || data.exponent > 1.5 ) { warnings.push_back ( source + ": leaderboard exponent must be in (0, 1.5] (using 0.9)" ); data.exponent = 0.9; }
        const RiJson *ps = lb->Get ( "personas" );
        if ( ps && ps->IsArray () ) for ( size_t i = 0; i < ps->items.size (); ++i ) {
            const RiJson &j = ps->items [i];
            int at = Slot ( data.personas, j, "persona", source, warnings, id );
            if ( at < 0 ) continue;
            RiEgPersona p;
            if ( at < (int) data.personas.size () ) p = data.personas [at];
            p.id = id;
            p.handle = j.GetString ( "handle", p.handle.empty () ? id.c_str () : p.handle.c_str () );
            p.start = Num ( j, "start", p.start );
            p.perDay = Num ( j, "per_day", p.perDay );
            p.exponent = Num ( j, "exponent", p.exponent );
            p.notable = j.GetBool ( "notable", p.notable );
            if ( p.start < 0.0 || p.perDay < 0.0 || p.handle.empty () || p.handle.find ( '\t' ) != std::string::npos ) {
                warnings.push_back ( source + ": persona \"" + id + "\" needs a handle and start / per_day of 0 or more (skipped)" );
                continue;
            }
            Put ( data.personas, at, p );
        }
    }

    const RiJson *raise = root.Get ( "raise" );
    if ( raise && raise->IsObject () ) {
        data.raiseTop = raise->GetInt ( "top", data.raiseTop );
        data.raiseMinScore = raise->GetInt ( "min_score", data.raiseMinScore );
    }

    const RiJson *cp = root.Get ( "competent_player" );
    if ( cp && cp->IsObject () ) {
        data.competent.missionsPerDay = Num ( *cp, "missions_per_day", data.competent.missionsPerDay );
        data.competent.gainBase = Num ( *cp, "gain_base", data.competent.gainBase );
        data.competent.gainPerGrade = Num ( *cp, "gain_per_grade", data.competent.gainPerGrade );
    }

    const RiJson *ts = root.Get ( "titles" );
    if ( ts && ts->IsArray () ) {
        for ( size_t i = 0; i < ts->items.size (); ++i ) {
            const RiJson &j = ts->items [i];
            int at = Slot ( data.titles, j, "title", source, warnings, id );
            if ( at < 0 ) continue;
            RiEgTitle t;
            if ( at < (int) data.titles.size () ) t = data.titles [at];
            t.id = id;
            t.title = j.GetString ( "title", t.title.empty () ? id.c_str () : t.title.c_str () );
            t.line = j.GetString ( "line", t.line.c_str () );
            t.score = j.GetInt ( "score", t.score );
            if ( t.score <= 0 ) { warnings.push_back ( source + ": title \"" + id + "\" needs a score above 0 (skipped)" ); continue; }
            Put ( data.titles, at, t );
        }
        std::stable_sort ( data.titles.begin (), data.titles.end (), []( const RiEgTitle &a, const RiEgTitle &b ) { return a.score < b.score; } );
    }

    const RiJson *lg = root.Get ( "legacy" );
    if ( lg && lg->IsObject () ) {
        data.legacyMinScore = lg->GetInt ( "min_score", data.legacyMinScore );
        data.legacyMaxMoney = lg->GetInt ( "max_money", data.legacyMaxMoney );
        const RiJson *os = lg->Get ( "options" );
        if ( os && os->IsArray () ) for ( size_t i = 0; i < os->items.size (); ++i ) {
            const RiJson &j = os->items [i];
            int at = Slot ( data.legacy, j, "legacy option", source, warnings, id );
            if ( at < 0 ) continue;
            RiEgLegacyOption o;
            o.id = id;
            o.title = j.GetString ( "title", id.c_str () );
            o.tip = j.GetString ( "tip", "" );
            o.money = j.GetInt ( "money", 0 );
            Strings ( j, "links", o.links );
            const RiJson *sw = j.Get ( "software" );
            if ( sw && sw->IsArray () ) for ( size_t k = 0; k < sw->items.size (); ++k ) {
                RiEgSoftware s;
                if ( ReadSoftware ( sw->items [k], s ) ) o.software.push_back ( s );
                else warnings.push_back ( source + ": legacy option \"" + id + "\" has a bad software row (skipped)" );
            }
            if ( o.money < 0 || o.money > data.legacyMaxMoney ) {
                warnings.push_back ( source + ": legacy option \"" + id + "\" gives more money than legacy.max_money (skipped)" );
                continue;
            }
            Put ( data.legacy, at, o );
        }
    }

    const RiJson *vs = root.Get ( "variants" );
    if ( vs && vs->IsArray () ) for ( size_t i = 0; i < vs->items.size (); ++i ) {
        const RiJson &j = vs->items [i];
        int at = Slot ( data.variants, j, "variant", source, warnings, id );
        if ( at < 0 ) continue;
        if ( id == "standard" ) { warnings.push_back ( source + ": variant id \"standard\" is reserved (skipped)" ); continue; }
        RiEgVariant v;
        v.id = id;
        v.title = j.GetString ( "title", id.c_str () );
        v.tip = j.GetString ( "tip", "" );
        const RiJson *k = j.Get ( "knobs" );
        if ( k && k->IsObject () ) for ( size_t n = 0; n < k->members.size (); ++n )
            if ( k->members [n].second.IsNumber () ) v.knobs [k->members [n].first] = (float) k->members [n].second.number;
        const RiJson *st = j.Get ( "start" );
        if ( st && st->IsObject () ) {
            v.heatFeds = st->GetInt ( "heat_feds", 0 );
            v.notoriety = st->GetInt ( "notoriety", 0 );
            v.zeroMoney = st->GetBool ( "zero_money", false );
            v.noPerks = st->GetBool ( "no_perks", false );
            v.keepRating = st->GetBool ( "keep_rating", false );
            Strings ( *st, "flags", v.flags );
        }
        if ( v.heatFeds < 0 ) v.heatFeds = 0;
        if ( v.heatFeds > 100 ) v.heatFeds = 100;
        Put ( data.variants, at, v );
    }
}

// ---- leaderboard -----------------------------------------------------------------------------------

double RiEgPersonaScore ( const RiEgData &data, const RiEgPersona &p, double day )
{
    if ( day < 0.0 ) day = 0.0;
    double e = p.exponent > 0.0 ? p.exponent : data.exponent;
    return p.start + p.perDay * pow ( day, e );
}

std::vector<RiEgRow> RiEgStandings ( const RiEgData &data, double day, int playerScore, const std::string &playerHandle )
{
    std::vector<RiEgRow> rows;
    for ( size_t i = 0; i < data.personas.size (); ++i ) {
        RiEgRow r;
        r.id = data.personas [i].id;
        r.handle = data.personas [i].handle;
        r.score = (int) floor ( RiEgPersonaScore ( data, data.personas [i], day ) );
        rows.push_back ( r );
    }
    RiEgRow me;
    me.id = "player";
    me.handle = playerHandle;
    me.score = playerScore;
    me.player = true;
    rows.push_back ( me );
    std::stable_sort ( rows.begin (), rows.end (), []( const RiEgRow &a, const RiEgRow &b ) {
        if ( a.score != b.score ) return a.score > b.score;
        return a.player && !b.player;
    } );
    return rows;
}

int RiEgPlayerRank ( const std::vector<RiEgRow> &rows )
{
    for ( size_t i = 0; i < rows.size (); ++i ) if ( rows [i].player ) return (int) i + 1;
    return 0;
}

int RiEgTitleIndex ( const RiEgData &data, int score )
{
    int best = -1;
    for ( size_t i = 0; i < data.titles.size (); ++i ) if ( score >= data.titles [i].score ) best = (int) i;
    return best;
}

int RiEgGradeForScore ( int score )
{
    int grade = 0;
    for ( int i = 0; i < 17; ++i ) if ( score >= kUplinkScores [i] ) grade = i;
    return grade;
}

double RiEgCompetentGain ( const RiEgData &data, int score )
{
    return data.competent.missionsPerDay * ( data.competent.gainBase + data.competent.gainPerGrade * RiEgGradeForScore ( score ) );
}

int RiEgOvertakeDay ( const RiEgData &data, double gainScale, int maxDays )
{
    double score = 1.0;         // registered
    for ( int day = 0; day <= maxDays; ++day ) {
        std::vector<RiEgRow> rows = RiEgStandings ( data, day, (int) score, "model" );
        if ( RiEgPlayerRank ( rows ) == 1 ) return day;
        score += RiEgCompetentGain ( data, (int) score ) * gainScale;
    }
    return -1;
}

// ---- raise and variants -------------------------------------------------------------------------------

bool RiEgRaiseAllowed ( const RiEgData &data, int score, int rank, bool alreadyRaised, bool hasTarget )
{
    if ( alreadyRaised || !hasTarget ) return false;
    return ( rank > 0 && rank <= data.raiseTop ) || score >= data.raiseMinScore;
}

std::string RiEgRaiseTarget ( const RiDiffData &data, const std::string &presetId, const RiDiffTable &table )
{
    if ( presetId != "custom" ) {
        const RiDiffPresetDef *now = data.FindPreset ( presetId );
        int rank = now ? now->rank : 1;
        const RiDiffPresetDef *best = NULL;
        for ( size_t i = 0; i < data.presets.size (); ++i )
            if ( data.presets [i].rank > rank && ( !best || data.presets [i].rank < best->rank ) ) best = &data.presets [i];
        return best ? best->id : std::string ();
    }
    const RiDiffPresetDef *best = NULL;
    for ( size_t i = 0; i < data.presets.size (); ++i ) {
        RiDiffTable t = RiDiffResolve ( data, data.presets [i].id );
        if ( t == table || !RiDiffNoHarder ( data, table, t ) ) continue;
        if ( !best || data.presets [i].rank < best->rank ) best = &data.presets [i];
    }
    return best ? best->id : std::string ();
}

void RiEgApplyVariant ( const RiDiffData &diff, RiDiffTable &table, const RiEgVariant &v )
{
    for ( std::map<std::string, float>::const_iterator it = v.knobs.begin (); it != v.knobs.end (); ++it ) {
        const RiDiffKnobDef *k = diff.FindKnob ( it->first );
        if ( !k ) continue;
        float now = table.count ( it->first ) ? table [it->first] : k->defaultValue;
        float next = k->step >= 1.0f ? now + it->second : now * it->second;
        table [it->first] = RiDiffClampKnob ( diff, it->first, next );
    }
}

bool RiEgLegacyEarned ( const RiEgData &data, int score ) { return score >= data.legacyMinScore; }

// ---- profile ---------------------------------------------------------------------------------------------

std::string RiEgProfileToText ( const RiEgProfile &p )
{
    std::ostringstream o;
    o << "format 1\n";
    if ( p.legacyAvailable ) o << "legacy_from " << Clean ( p.legacyFrom.empty () ? std::string ( "?" ) : p.legacyFrom ) << "\n";
    if ( p.lastScore >= 0 ) o << "last_score " << p.lastScore << "\n";
    if ( !p.lastHandle.empty () ) o << "last_handle " << Clean ( p.lastHandle ) << "\n";
    for ( size_t i = 0; i < p.hall.size (); ++i ) {
        const RiEgHallEntry &e = p.hall [i];
        o << "hall\t" << Clean ( e.handle ) << "\t" << Clean ( e.cause ) << "\t" << e.score << "\t" << e.balance << "\t"
          << e.systems << "\t" << e.people << "\t" << e.highsec << "\t" << e.days << "\t" << e.ngLevel << "\t"
          << Clean ( e.difficulty ) << "\t" << Clean ( e.variant ) << "\t" << Clean ( e.date ) << "\n";
    }
    return o.str ();
}

void RiEgProfileFromText ( const std::string &text, RiEgProfile &out )
{
    out = RiEgProfile ();
    std::istringstream in ( text );
    std::string line;
    while ( std::getline ( in, line ) ) {
        if ( !line.empty () && line [line.size () - 1] == '\r' ) line.erase ( line.size () - 1 );
        if ( line.compare ( 0, 5, "hall\t" ) == 0 ) {
            std::vector<std::string> f;
            size_t start = 5;
            for ( ;; ) {
                size_t tab = line.find ( '\t', start );
                f.push_back ( line.substr ( start, tab == std::string::npos ? std::string::npos : tab - start ) );
                if ( tab == std::string::npos ) break;
                start = tab + 1;
            }
            if ( f.size () < 12 || f [0].empty () ) continue;
            RiEgHallEntry e;
            e.handle = f [0]; e.cause = f [1];
            e.score = atoi ( f [2].c_str () ); e.balance = atoi ( f [3].c_str () );
            e.systems = atoi ( f [4].c_str () ); e.people = atoi ( f [5].c_str () ); e.highsec = atoi ( f [6].c_str () );
            e.days = atoi ( f [7].c_str () ); e.ngLevel = atoi ( f [8].c_str () );
            e.difficulty = f [9]; e.variant = f [10]; e.date = f [11];
            out.hall.push_back ( e );
            continue;
        }
        size_t sp = line.find ( ' ' );
        if ( sp == std::string::npos ) continue;
        std::string key = line.substr ( 0, sp ), value = line.substr ( sp + 1 );
        if ( key == "legacy_from" ) { out.legacyAvailable = true; out.legacyFrom = value; }
        else if ( key == "last_score" ) out.lastScore = atoi ( value.c_str () );
        else if ( key == "last_handle" ) out.lastHandle = value;
    }
}

bool RiEgProfileRead ( const std::string &path, RiEgProfile &out )
{
    std::string text;
    out = RiEgProfile ();
    if ( !RiReadWholeFile ( path.c_str (), text ) ) return false;
    RiEgProfileFromText ( text, out );
    return true;
}

bool RiEgProfileWrite ( const std::string &path, const RiEgProfile &p )
{
    std::string tmp = path + ".tmp";
    FILE *f = fopen ( tmp.c_str (), "wb" );
    if ( !f ) return false;
    std::string text = RiEgProfileToText ( p );
    bool ok = fwrite ( text.data (), 1, text.size (), f ) == text.size ();
    ok = fclose ( f ) == 0 && ok;
    if ( !ok ) { remove ( tmp.c_str () ); return false; }
    remove ( path.c_str () );
    return rename ( tmp.c_str (), path.c_str () ) == 0;
}
