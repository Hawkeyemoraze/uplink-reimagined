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
