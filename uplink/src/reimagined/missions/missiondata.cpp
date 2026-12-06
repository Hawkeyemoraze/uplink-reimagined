// ReImagined (D2-c): mission tables read from data/missions/*.json. See missiondata.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reimagined/missions/missiondata.h"

static const int kMaxHours = 24 * 30;

RiMissionEntryDef::RiMissionEntryDef () : paymentScale ( 1.0 ), enabled ( true )
{
    for ( int i = 0; i < RI_MISSION_RATINGS; ++i ) weight [i] = 0.0;
    params.type = RiJson::OBJECT;
}

RiMissionTwistDef::RiMissionTwistDef () : hoursMin ( 12 ), hoursMax ( 48 ), paymentScale ( 1.0 ), enabled ( true )
{
    for ( int i = 0; i < RI_MISSION_RATINGS; ++i ) chance [i] = 0.0;
}

RiMissionChainDef::RiMissionChainDef () : target ( "any" ), bonus ( 0.25 ), hoursPerStage ( 0 ), paymentScale ( 1.0 ), enabled ( true )
{
    for ( int i = 0; i < RI_MISSION_RATINGS; ++i ) weight [i] = 0.0;
}

const RiMissionEntryDef *RiMissionTables::FindEntry ( const std::string &id ) const
{
    for ( size_t i = 0; i < entries.size (); ++i ) if ( entries [i].id == id ) return &entries [i];
    return NULL;
}

const RiMissionChainDef *RiMissionTables::FindChain ( const std::string &id ) const
{
    for ( size_t i = 0; i < chains.size (); ++i ) if ( chains [i].id == id ) return &chains [i];
    return NULL;
}

// ---------------------------------------------------------------------------

static void Warn ( RiMissionTables &t, const std::string &source, int line, const std::string &msg )
{
    char buf [64];
    snprintf ( buf, sizeof ( buf ), " line %d: ", line );
    std::string w = "DATA : " + source + buf + msg;
    printf ( "%s\n", w.c_str () );
    t.warnings.push_back ( w );
}

static bool ValidId ( const std::string &id )
{
    if ( id.empty () || id.size () > 63 ) return false;
    for ( size_t i = 0; i < id.size (); ++i ) {
        char c = id [i];
        if ( !( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '_' || c == '.' || c == '-' ) ) return false;
    }
    return true;
}

bool RiMissionReadRatingTable ( const RiJson &value, double out [RI_MISSION_RATINGS] )
{
    if ( value.IsNumber () ) {
        for ( int i = 0; i < RI_MISSION_RATINGS; ++i ) out [i] = value.number;
        return true;
    }
    if ( !value.IsArray () || value.items.empty () ) return false;
    for ( size_t i = 0; i < value.items.size (); ++i ) if ( !value.items [i].IsNumber () ) return false;
    for ( int i = 0; i < RI_MISSION_RATINGS; ++i ) {
        size_t k = (size_t) i < value.items.size () ? (size_t) i : value.items.size () - 1;
        out [i] = value.items [k].number;
    }
    return true;
}

// "hours": 24 or [12, 48]
static bool ReadHours ( const RiJson &v, int &lo, int &hi )
{
    int a, b;
    if ( v.IsNumber () ) a = b = (int) v.number;
    else if ( v.IsArray () && v.items.size () == 2 && v.items [0].IsNumber () && v.items [1].IsNumber () ) {
        a = (int) v.items [0].number; b = (int) v.items [1].number;
    }
    else return false;
    if ( a < 0 || b < a || b > kMaxHours ) return false;
    lo = a; hi = b;
    return true;
}

static int NameIndex ( const std::string &s, const char *const *names, int n )
{
    for ( int i = 0; i < n; ++i ) if ( s == names [i] ) return i;
    return -1;
}

// A string or an array of strings, as a mask of 1 << index into 'names'.
static bool ReadMask ( const RiJson &v, const char *const *names, int n, unsigned &out )
{
    unsigned mask = 0;
    if ( v.IsString () ) { int i = NameIndex ( v.string, names, n ); if ( i < 0 ) return false; mask = 1u << i; }
    else if ( v.IsArray () && !v.items.empty () ) {
        for ( size_t k = 0; k < v.items.size (); ++k ) {
            if ( !v.items [k].IsString () ) return false;
            int i = NameIndex ( v.items [k].string, names, n );
            if ( i < 0 ) return false;
            mask |= 1u << i;
        }
    }
    else return false;
    out = mask;
    return true;
}

static const char *const kStressNames [] = { "flush", "tight", "crunch" };
static const char *const kLifeNames []   = { "stable", "expanding", "defensive", "ruthless", "distressed", "investigated" };
static const char *const kMoodNames []   = { "slump", "steady", "boom" };
static const char *const kStateNames []  = { "breach", "scandal", "takeover" };

static bool ReadNumber ( const RiJson &row, const char *key, double &out, bool &bad )
{
    const RiJson *v = row.Get ( key );
    if ( !v ) return false;
    if ( !v->IsNumber () || v->number < 0 ) { bad = true; return false; }
    out = v->number;
    return true;
}

static bool ReadWhen ( RiMissionTables &t, const RiJson &v, RiMissionWhen &out, const std::string &source )
{
    if ( !v.IsObject () ) { Warn ( t, source, v.line, "'when' must be an object" ); return false; }
    RiMissionWhen w;
    static const struct { const char *key; unsigned RiMissionWhen::*field; const char *const *names; int n; } masks [4] = {
        { "stress", &RiMissionWhen::stress, kStressNames, 3 }, { "life", &RiMissionWhen::life, kLifeNames, 6 },
        { "sector", &RiMissionWhen::mood, kMoodNames, 3 },     { "state", &RiMissionWhen::state, kStateNames, 3 } };
    for ( int i = 0; i < 4; ++i )
        if ( const RiJson *m = v.Get ( masks [i].key ) ) {
            if ( !ReadMask ( *m, masks [i].names, masks [i].n, w.*masks [i].field ) ) {
                Warn ( t, source, m->line, std::string ( "'when." ) + masks [i].key + "' has an unknown or badly typed value" );
                return false;
            }
        }
    bool bad = false;
    ReadNumber ( v, "budget_min", w.budgetMin, bad ); ReadNumber ( v, "budget_max", w.budgetMax, bad );
    ReadNumber ( v, "runway_min", w.runwayMin, bad ); ReadNumber ( v, "runway_max", w.runwayMax, bad );
    if ( bad ) { Warn ( t, source, v.line, "'when' budget and runway limits must be numbers of 0 or more" ); return false; }
    out = w;
    return true;
}

static bool ReadReact ( RiMissionTables &t, const RiJson &v, std::vector<RiMissionReact> &out, const std::string &source )
{
    if ( !v.IsArray () ) { Warn ( t, source, v.line, "'react' must be an array of { \"when\": {...}, \"weight\": n }" ); return false; }
    std::vector<RiMissionReact> list;
    for ( size_t i = 0; i < v.items.size (); ++i ) {
        const RiJson &r = v.items [i];
        const RiJson *w = r.IsObject () ? r.Get ( "when" ) : NULL;
        const RiJson *f = r.IsObject () ? r.Get ( "weight" ) : NULL;
        RiMissionReact rr;
        if ( !w || !f || !f->IsNumber () || f->number < 0 || f->number > 100 || !ReadWhen ( t, *w, rr.when, source ) ) {
            Warn ( t, source, r.line, "a 'react' entry needs a valid \"when\" and a \"weight\" from 0 to 100" );
            return false;
        }
        rr.weight = f->number;
        list.push_back ( rr );
    }
    out = list;
    return true;
}

bool RiMissionWhenMatch ( const RiMissionWhen &w, const RiMissionWorldView &v )
{
    if ( w.stress && !( w.stress & ( 1u << ( v.stress == RI_WSTRESS_FLUSH ? 0 : v.stress == RI_WSTRESS_TIGHT ? 1 : 2 ) ) ) ) return false;
    if ( w.life && !( w.life & ( 1u << v.life ) ) ) return false;
    if ( w.mood && !( w.mood & ( 1u << ( v.mood == RI_WMOOD_SLUMP ? 0 : v.mood == RI_WMOOD_STEADY ? 1 : 2 ) ) ) ) return false;
    if ( w.state && !( w.state & v.state ) ) return false;
    if ( w.budgetMin >= 0 && v.budget < w.budgetMin ) return false;
    if ( w.budgetMax >= 0 && v.budget > w.budgetMax ) return false;
    if ( w.runwayMin >= 0 && v.runway < w.runwayMin ) return false;
    if ( w.runwayMax >= 0 && v.runway > w.runwayMax ) return false;
    return true;
}

double RiMissionReactFactor ( const std::vector<RiMissionReact> &react, const RiMissionWorldView &view )
{
    double f = 1.0;
    for ( size_t i = 0; i < react.size (); ++i ) if ( RiMissionWhenMatch ( react [i].when, view ) ) f *= react [i].weight;
    return f;
}

static bool ReadStringList ( const RiJson &v, std::vector<std::string> &out )
{
    if ( !v.IsArray () ) return false;
    std::vector<std::string> list;
    for ( size_t i = 0; i < v.items.size (); ++i ) {
        if ( !v.items [i].IsString () ) return false;
        list.push_back ( v.items [i].string );
    }
    out = list;
    return true;
}

static bool ReadScale ( RiMissionTables &t, const RiJson &row, const char *key, double &out, const std::string &source )
{
    const RiJson *v = row.Get ( key );
    if ( !v ) return true;
    if ( !v->IsNumber () || v->number < 0.0 || v->number > 100.0 ) {
        Warn ( t, source, v->line, std::string ( "'" ) + key + "' must be a number from 0 to 100" );
        return false;
    }
    out = v->number;
    return true;
}

static void MergeParams ( RiJson &into, const RiJson &from )
{
    for ( size_t i = 0; i < from.members.size (); ++i ) {
        bool found = false;
        for ( size_t k = 0; k < into.members.size (); ++k ) {
            if ( into.members [k].first == from.members [i].first ) {
                into.members [k].second = from.members [i].second;
                found = true;
                break;
            }
        }
        if ( !found ) into.members.push_back ( from.members [i] );
    }
}

template <class T>
static int FindById ( std::vector<T> &list, const std::string &id )
{
    for ( size_t i = 0; i < list.size (); ++i ) if ( list [i].id == id ) return (int) i;
    return -1;
}

// Common start of a row: checks the id and handles "remove". Returns the row
// index to patch, or -1 when the row is done with (removed or bad).
template <class T>
static int BeginRow ( RiMissionTables &t, std::vector<T> &list, const RiJson &row, const std::string &source,
                      const char *what, bool &isnew )
{
    isnew = false;
    if ( !row.IsObject () ) { Warn ( t, source, row.line, std::string ( what ) + " entries must be objects (skipped)" ); return -1; }
    std::string id = row.GetString ( "id", "" );
    if ( !ValidId ( id ) ) {
        Warn ( t, source, row.line, std::string ( what ) + " needs an \"id\" of 1 to 63 characters from a-z 0-9 . _ - (skipped)" );
        return -1;
    }
    int index = FindById ( list, id );
    if ( row.GetBool ( "remove", false ) ) {
        if ( index >= 0 ) list.erase ( list.begin () + index );
        else Warn ( t, source, row.line, std::string ( what ) + " '" + id + "' to remove does not exist" );
        return -1;
    }
    if ( index < 0 ) {
        T def;
        def.id = id;
        list.push_back ( def );
        index = (int) list.size () - 1;
        isnew = true;
    }
    list [index].source = source;
    return index;
}

static void ApplyEntry ( RiMissionTables &t, const RiJson &row, const std::string &source )
{
    bool isnew;
    int index = BeginRow ( t, t.entries, row, source, "mission", isnew );
    if ( index < 0 ) return;
    RiMissionEntryDef e = t.entries [index];
    bool ok = true;

    if ( const RiJson *v = row.Get ( "kind" ) ) {
        if ( v->IsString () && !v->string.empty () ) e.kind = v->string;
        else { Warn ( t, source, v->line, "'kind' must be a string" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "weight" ) ) {
        if ( !RiMissionReadRatingTable ( *v, e.weight ) ) { Warn ( t, source, v->line, "'weight' must be a number or an array of numbers" ); ok = false; }
    }
    if ( !ReadScale ( t, row, "payment_scale", e.paymentScale, source ) ) ok = false;
    if ( const RiJson *v = row.Get ( "hub" ) ) {
        if ( v->IsString () && ( v->string == "legal" || v->string == "black_market" ) ) e.hub = v->string;
        else { Warn ( t, source, v->line, "'hub' must be \"legal\" or \"black_market\"" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "enabled" ) ) {
        if ( v->IsBool () ) e.enabled = v->boolean; else { Warn ( t, source, v->line, "'enabled' must be true or false" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "params" ) ) {
        if ( v->IsObject () ) MergeParams ( e.params, *v ); else { Warn ( t, source, v->line, "'params' must be an object" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "when" ) )  { if ( !ReadWhen ( t, *v, e.when, source ) ) ok = false; }
    if ( const RiJson *v = row.Get ( "react" ) ) { if ( !ReadReact ( t, *v, e.react, source ) ) ok = false; }
    if ( e.kind.empty () && !row.Has ( "kind" ) ) { Warn ( t, source, row.line, "mission '" + e.id + "' needs a \"kind\"" ); ok = false; }

    if ( ok ) t.entries [index] = e;
    else if ( isnew ) t.entries.erase ( t.entries.begin () + index );
}

static void ApplyTwist ( RiMissionTables &t, const RiJson &row, const std::string &source )
{
    bool isnew;
    int index = BeginRow ( t, t.twists, row, source, "twist", isnew );
    if ( index < 0 ) return;
    RiMissionTwistDef w = t.twists [index];
    bool ok = true;

    if ( const RiJson *v = row.Get ( "kind" ) ) {
        if ( v->IsString () && ( v->string == "timed" || v->string == "premium" ) ) w.kind = v->string;
        else { Warn ( t, source, v->line, "'kind' of a twist must be \"timed\" or \"premium\"" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "group" ) ) {
        if ( v->IsString () ) w.group = v->string; else { Warn ( t, source, v->line, "'group' must be a string" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "when" ) ) { if ( !ReadWhen ( t, *v, w.when, source ) ) ok = false; }
    if ( const RiJson *v = row.Get ( "chance" ) ) {
        if ( !RiMissionReadRatingTable ( *v, w.chance ) ) { Warn ( t, source, v->line, "'chance' must be a number or an array of numbers" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "applies_to" ) ) {
        if ( !ReadStringList ( *v, w.appliesTo ) ) { Warn ( t, source, v->line, "'applies_to' must be an array of mission ids" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "hours" ) ) {
        if ( !ReadHours ( *v, w.hoursMin, w.hoursMax ) || w.hoursMin < 1 ) {
            Warn ( t, source, v->line, "'hours' must be a number or [min, max] from 1 to 720" ); ok = false;
        }
    }
    if ( !ReadScale ( t, row, "payment_scale", w.paymentScale, source ) ) ok = false;
    if ( const RiJson *v = row.Get ( "enabled" ) ) {
        if ( v->IsBool () ) w.enabled = v->boolean; else { Warn ( t, source, v->line, "'enabled' must be true or false" ); ok = false; }
    }
    if ( w.kind.empty () && !row.Has ( "kind" ) ) { Warn ( t, source, row.line, "twist '" + w.id + "' needs \"kind\": \"timed\" or \"premium\"" ); ok = false; }

    if ( ok ) t.twists [index] = w;
    else if ( isnew ) t.twists.erase ( t.twists.begin () + index );
}

static void ApplyChain ( RiMissionTables &t, const RiJson &row, const std::string &source )
{
    bool isnew;
    int index = BeginRow ( t, t.chains, row, source, "chain", isnew );
    if ( index < 0 ) return;
    RiMissionChainDef c = t.chains [index];
    bool ok = true;

    if ( const RiJson *v = row.Get ( "weight" ) ) {
        if ( !RiMissionReadRatingTable ( *v, c.weight ) ) { Warn ( t, source, v->line, "'weight' must be a number or an array of numbers" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "stages" ) ) {
        if ( !ReadStringList ( *v, c.stages ) ) { Warn ( t, source, v->line, "'stages' must be an array of kind names" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "target" ) ) {
        if ( v->IsString () && ( v->string == "internal" || v->string == "mainframe" || v->string == "bank" || v->string == "any" ) )
            c.target = v->string;
        else { Warn ( t, source, v->line, "'target' must be \"internal\", \"mainframe\", \"bank\" or \"any\"" ); ok = false; }
    }
    if ( !ReadScale ( t, row, "bonus", c.bonus, source ) ) ok = false;
    if ( !ReadScale ( t, row, "payment_scale", c.paymentScale, source ) ) ok = false;
    if ( const RiJson *v = row.Get ( "hours_per_stage" ) ) {
        if ( v->IsNumber () && v->number >= 0 && v->number <= kMaxHours ) c.hoursPerStage = (int) v->number;
        else { Warn ( t, source, v->line, "'hours_per_stage' must be a number from 0 to 720" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "enabled" ) ) {
        if ( v->IsBool () ) c.enabled = v->boolean; else { Warn ( t, source, v->line, "'enabled' must be true or false" ); ok = false; }
    }
    if ( const RiJson *v = row.Get ( "when" ) )  { if ( !ReadWhen ( t, *v, c.when, source ) ) ok = false; }
    if ( const RiJson *v = row.Get ( "react" ) ) { if ( !ReadReact ( t, *v, c.react, source ) ) ok = false; }
    if ( c.stages.size () < 2 || c.stages.size () > RI_MISSION_CHAIN_MAX ) {
        Warn ( t, source, row.line, "chain '" + c.id + "' needs 2 to 5 \"stages\"" ); ok = false;
    }

    if ( ok ) t.chains [index] = c;
    else if ( isnew ) t.chains.erase ( t.chains.begin () + index );
}

void RiMissionTablesApplyFile ( RiMissionTables &tables, const RiJson &root, const std::string &source )
{
    static const char *lists [3] = { "missions", "twists", "chains" };
    for ( int l = 0; l < 3; ++l ) {
        const RiJson *list = root.Get ( lists [l] );
        if ( !list ) continue;
        if ( !list->IsArray () ) { Warn ( tables, source, list->line, std::string ( "'" ) + lists [l] + "' must be an array (skipped)" ); continue; }
        for ( size_t i = 0; i < list->items.size (); ++i ) {
            if      ( l == 0 ) ApplyEntry ( tables, list->items [i], source );
            else if ( l == 1 ) ApplyTwist ( tables, list->items [i], source );
            else               ApplyChain ( tables, list->items [i], source );
        }
    }
}

// ---------------------------------------------------------------------------

int RiWeightedPick ( const std::vector<double> &weights, double r )
{
    double total = 0.0;
    for ( size_t i = 0; i < weights.size (); ++i ) if ( weights [i] > 0.0 ) total += weights [i];
    if ( total <= 0.0 ) return -1;
    if ( r < 0.0 ) r = 0.0;
    double x = r * total;
    int last = -1;
    for ( size_t i = 0; i < weights.size (); ++i ) {
        if ( weights [i] <= 0.0 ) continue;
        last = (int) i;
        if ( x < weights [i] ) return (int) i;
        x -= weights [i];
    }
    return last;                                // r rounding at the top end
}

static size_t FindNumber ( const std::string &text, const char *what )
{
    // 'what' must not be part of a bigger number ("1500" inside "11500").
    size_t n = strlen ( what );
    for ( size_t at = text.find ( what ); at != std::string::npos; at = text.find ( what, at + 1 ) ) {
        bool left  = at > 0 && text [at - 1] >= '0' && text [at - 1] <= '9';
        bool right = at + n < text.size () && text [at + n] >= '0' && text [at + n] <= '9';
        if ( !left && !right ) return at;
    }
    return std::string::npos;
}

std::string RiMissionRewritePayment ( const std::string &text, int oldpayment, int newpayment )
{
    char from [48], to [48];
    snprintf ( from, sizeof ( from ), "%d credits", oldpayment );
    snprintf ( to, sizeof ( to ), "%d credits", newpayment );
    size_t at = FindNumber ( text, from );
    if ( at == std::string::npos ) {
        // Translated text: the first standalone occurrence of the number.
        snprintf ( from, sizeof ( from ), "%d", oldpayment );
        snprintf ( to, sizeof ( to ), "%d", newpayment );
        at = FindNumber ( text, from );
    }
    if ( at == std::string::npos ) return text;
    std::string out = text;
    out.replace ( at, strlen ( from ), to );
    return out;
}

int RiMissionRoundPayment ( double payment )
{
    int p = (int) ( payment / 100.0 ) * 100;
    return p < 100 ? 100 : p;
}
