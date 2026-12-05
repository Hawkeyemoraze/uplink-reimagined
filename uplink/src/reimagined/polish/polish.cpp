// ReImagined (P7, polish bundle): see polish.h.

#include <algorithm>
#include <ctype.h>

#include "reimagined/data/rijson.h"
#include "reimagined/polish/polish.h"

static bool NewerFirst ( const RiChangelogEntry &a, const RiChangelogEntry &b ) { return a.id > b.id; }

void RiChangelog::Sort () { std::stable_sort ( entries.begin (), entries.end (), NewerFirst ); }

int RiChangelog::NewestId () const
{
    int best = 0;
    for ( size_t i = 0; i < entries.size (); ++i ) if ( entries [i].id > best ) best = entries [i].id;
    return best;
}

void RiChangelogMergeFile ( const RiJson &root, const std::string &source, RiChangelog &log, std::vector<std::string> &warnings )
{
    const RiJson *list = root.Get ( "entries" );
    if ( !list ) return;                        // some other data file in the folder
    if ( !list->IsArray () ) { warnings.push_back ( source + ": \"entries\" must be an array" ); return; }
    for ( size_t i = 0; i < list->items.size (); ++i ) {
        const RiJson &e = list->items [i];
        RiChangelogEntry entry;
        entry.id = e.GetInt ( "id", 0 );
        if ( !e.IsObject () || entry.id <= 0 ) { warnings.push_back ( source + ": entry needs a positive whole \"id\"" ); continue; }
        entry.version = e.GetString ( "version", "" );
        entry.date = e.GetString ( "date", "" );
        const RiJson *lines = e.Get ( "lines" );
        if ( lines && lines->IsArray () )
            for ( size_t k = 0; k < lines->items.size (); ++k )
                if ( lines->items [k].IsString () ) entry.lines.push_back ( lines->items [k].string );
        bool replaced = false;
        for ( size_t k = 0; k < log.entries.size (); ++k )
            if ( log.entries [k].id == entry.id ) { log.entries [k] = entry; replaced = true; }
        if ( !replaced ) log.entries.push_back ( entry );
    }
    log.Sort ();
}

std::vector<const RiChangelogEntry *> RiChangelogSince ( const RiChangelog &log, int lastSeen, size_t limit )
{
    std::vector<const RiChangelogEntry *> out;
    for ( size_t i = 0; i < log.entries.size (); ++i ) {
        if ( log.entries [i].id <= lastSeen ) continue;
        if ( limit && out.size () >= limit ) break;
        out.push_back ( &log.entries [i] );
    }
    return out;
}

static std::string Lower ( const std::string &s )
{
    std::string r = s;
    for ( size_t i = 0; i < r.size (); ++i ) r [i] = (char) tolower ( (unsigned char) r [i] );
    return r;
}

bool RiTextMatches ( const std::string &text, const std::string &query )
{
    std::string hay = Lower ( text ), word;
    for ( size_t i = 0; i <= query.size (); ++i ) {
        if ( i < query.size () && !isspace ( (unsigned char) query [i] ) ) { word += query [i]; continue; }
        if ( word.empty () ) continue;
        if ( hay.find ( Lower ( word ) ) == std::string::npos ) return false;
        word.clear ();
    }
    return true;
}

static std::string TitleKey ( const RiManualTopic &t ) { return t.title; }

static bool TopicBefore ( const std::pair<std::string, int> &a, const std::pair<std::string, int> &b )
{
    std::string x = a.first, y = b.first;
    for ( size_t i = 0; i < x.size (); ++i ) x [i] = (char) tolower ( (unsigned char) x [i] );
    for ( size_t i = 0; i < y.size (); ++i ) y [i] = (char) tolower ( (unsigned char) y [i] );
    return x < y || ( x == y && a.second < b.second );
}

std::vector<int> RiManualSearch ( const RiManualData &data, const std::string &query )
{
    std::vector< std::pair<std::string, int> > found;
    for ( size_t i = 0; i < data.topics.size (); ++i ) {
        const RiManualTopic &t = data.topics [i];
        std::string hay = t.title;
        for ( size_t k = 0; k < t.lines.size (); ++k ) hay += "\n" + t.lines [k];
        if ( RiTextMatches ( hay, query ) ) found.push_back ( std::make_pair ( TitleKey ( t ), (int) i ) );
    }
    std::stable_sort ( found.begin (), found.end (), TopicBefore );
    std::vector<int> out;
    for ( size_t i = 0; i < found.size (); ++i ) out.push_back ( found [i].second );
    return out;
}

std::vector<RiNoteHit> RiNotesSearch ( const std::vector<RiNotePage> &pages, const std::string &query )
{
    std::vector<RiNoteHit> out;
    for ( size_t p = 0; p < pages.size (); ++p )
        for ( size_t k = 0; k < pages [p].items.size (); ++k )
            if ( RiTextMatches ( pages [p].title + "\n" + pages [p].items [k].text, query ) ) {
                RiNoteHit h; h.page = (int) p; h.item = (int) k;
                out.push_back ( h );
            }
    return out;
}
