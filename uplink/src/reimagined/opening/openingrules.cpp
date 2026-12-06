// ReImagined (C6 opening): background data validation and mod merging.
#include "reimagined/opening/openingrules.h"

namespace {

bool GoodId ( const std::string &id )
{
    if ( id.empty () || id.size () > 40 ) return false;
    for ( size_t i = 0; i < id.size (); ++i )
        if ( id [i] == ' ' || id [i] == '\n' || id [i] == '=' ) return false;
    return true;
}


void ParseStats ( const RiJson *o, std::map<std::string, float> &out )
{
    if ( !o || !o->IsObject () ) return;
    for ( size_t i = 0; i < o->members.size (); ++i )
        if ( o->members [i].second.IsNumber () && o->members [i].second.number > 0 ) out [o->members [i].first] = (float) o->members [i].second.number;
}

void ParseStrings ( const RiJson *a, std::vector<std::string> &out )
{
    if ( !a || !a->IsArray () ) return;
    for ( size_t i = 0; i < a->items.size (); ++i ) if ( a->items [i].IsString () ) out.push_back ( a->items [i].string );
}

}

const RiOpeningBackgroundDef *RiOpeningData::Find ( const std::string &id ) const
{
    for ( size_t i = 0; i < backgrounds.size (); ++i ) if ( backgrounds [i].id == id ) return &backgrounds [i];
    return NULL;
}

void RiOpeningMerge ( const RiJson &root, const std::string &source, RiOpeningData &data, std::vector<std::string> &warnings )
{
    const RiJson *rows = root.Get ( "backgrounds" );
    if ( !rows || !rows->IsArray () ) return;
    for ( size_t i = 0; i < rows->items.size (); ++i ) {
        const RiJson &row = rows->items [i];
        std::string id = row.GetString ( "id", "" );
        size_t at = 0;
        while ( at < data.backgrounds.size () && data.backgrounds [at].id != id ) ++at;
        if ( row.GetBool ( "remove", false ) ) {
            if ( at < data.backgrounds.size () ) data.backgrounds.erase ( data.backgrounds.begin () + at );
            continue;
        }
        RiOpeningBackgroundDef b;
        b.id = id;
        b.title = row.GetString ( "title", "" );
        b.tip = row.GetString ( "tip", "" );
        b.money = row.GetInt ( "money", 0 );
        ParseStats ( row.Get ( "stats" ), b.stats );
        const RiJson *perks = row.Get ( "perks" );
        if ( perks && perks->IsArray () ) for ( size_t k = 0; k < perks->items.size (); ++k ) {
            const RiJson &pr = perks->items [k];
            RiOpeningPerk perk;
            perk.id = pr.GetString ( "id", "" );
            perk.title = pr.GetString ( "title", perk.id.c_str () );
            perk.tip = pr.GetString ( "tip", "" );
            perk.money = pr.GetInt ( "money", 0 );
            perk.ratingSteps = pr.GetInt ( "rating_steps", 0 );
            ParseStats ( pr.Get ( "stats" ), perk.stats );
            ParseStrings ( pr.Get ( "links" ), perk.links );
            ParseStrings ( pr.Get ( "flags" ), perk.flags );
            const RiJson *sw = pr.Get ( "software" );
            if ( sw && sw->IsArray () ) for ( size_t m = 0; m < sw->items.size (); ++m ) {
                RiOpeningTool t;
                t.name = sw->items [m].GetString ( "name", "" );
                t.type = sw->items [m].GetString ( "type", "other" );
                const RiJson *v = sw->items [m].Get ( "version" );
                if ( v && v->IsNumber () ) t.version = v->number;
                t.size = sw->items [m].GetInt ( "size", 1 );
                if ( !t.name.empty () && t.size >= 1 && t.version > 0 ) perk.software.push_back ( t );
            }
            if ( GoodId ( perk.id ) ) b.perks.push_back ( perk );
        }
        const RiJson *tool = row.Get ( "tool" );
        if ( tool && tool->IsObject () ) {
            b.tool.name = tool->GetString ( "name", "" );
            b.tool.type = tool->GetString ( "type", "other" );
            const RiJson *version = tool->Get ( "version" );
            if ( version && version->IsNumber () ) b.tool.version = version->number;
            b.tool.size = tool->GetInt ( "size", 1 );
        }
        if ( !GoodId ( id ) || b.title.empty () || b.tool.name.empty () || b.tool.size < 1 || b.tool.version <= 0 ) {
            warnings.push_back ( source + ": background needs an id, title and a valid tool (skipped)" );
            continue;
        }
        if ( at < data.backgrounds.size () ) data.backgrounds [at] = b;
        else data.backgrounds.push_back ( b );
    }
}
