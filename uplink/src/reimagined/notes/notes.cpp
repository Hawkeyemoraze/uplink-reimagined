// ReImagined: persistent notes, per-mission pages and checklists (task A5). See notes.h.

#include "reimagined/notes/notes.h"
#include "reimagined/core/saveext.h"

#include <stdint.h>
#include <string.h>
#include <deque>

// deque, not vector: pointers from RiNotesGetPage stay valid when another page is added.
static std::deque<RiNotePage> g_pages;
static std::string g_focus;

static void ResetNotes () { g_pages.clear (); g_focus.clear (); }
void RiNotesResetAll () { ResetNotes (); }

static std::string Clean ( const char *in, size_t max )
{
    std::string out;
    if ( !in ) return out;
    for ( const char *p = in; *p && out.size () < max; ++p ) {
        unsigned char c = (unsigned char) *p;
        out += ( c < 32 || c == 127 ) ? ' ' : (char) c;
    }
    size_t b = out.find_first_not_of ( ' ' );
    if ( b == std::string::npos ) return std::string ();
    size_t e = out.find_last_not_of ( ' ' );
    return out.substr ( b, e - b + 1 );
}

std::string RiNotesMissionKey ( const char *employer, const char *contact, const char *description )
{
    return std::string ( "m:" ) + ( employer ? employer : "" ) + "|" + ( contact ? contact : "" ) + "|" + ( description ? description : "" );
}

int RiNotesPageCount () { return (int) g_pages.size (); }

RiNotePage *RiNotesPageAt ( int index )
{
    return ( index >= 0 && index < (int) g_pages.size () ) ? &g_pages [index] : NULL;
}

RiNotePage *RiNotesFind ( const char *key )
{
    if ( !key ) return NULL;
    for ( size_t i = 0; i < g_pages.size (); ++i )
        if ( g_pages [i].key == key ) return &g_pages [i];
    return NULL;
}

RiNotePage *RiNotesGetPage ( const char *key, const char *title )
{
    if ( !key || !*key || strlen ( key ) > 300 ) return NULL;
    RiNotePage *p = RiNotesFind ( key );
    if ( p ) return p;
    if ( g_pages.size () >= RI_NOTES_PAGES_MAX ) return NULL;
    RiNotePage np;
    np.key = key;
    np.title = Clean ( title && *title ? title : key, RI_NOTES_TITLE_MAX );
    g_pages.push_back ( np );
    return &g_pages.back ();
}

bool RiNotesAddItem ( RiNotePage *page, const char *text, bool done )
{
    if ( !page || page->items.size () >= RI_NOTES_ITEMS_MAX ) return false;
    std::string t = Clean ( text, RI_NOTES_TEXT_MAX );
    if ( t.empty () ) return false;
    RiNoteItem it;
    it.text = t;
    it.done = done;
    page->items.push_back ( it );
    return true;
}

bool RiNotesRemoveItem ( RiNotePage *page, int index )
{
    if ( !page || index < 0 || index >= (int) page->items.size () ) return false;
    page->items.erase ( page->items.begin () + index );
    return true;
}

int RiNotesClearDone ( RiNotePage *page )
{
    if ( !page ) return 0;
    int removed = 0;
    for ( size_t i = page->items.size (); i > 0; --i )
        if ( page->items [i - 1].done ) { page->items.erase ( page->items.begin () + ( i - 1 ) ); ++removed; }
    return removed;
}

int RiNotesAddPasted ( RiNotePage *page, const char *clipboard )
{
    if ( !page || !clipboard ) return 0;
    int added = 0;
    std::string line;
    for ( const char *p = clipboard; ; ++p ) {
        if ( *p == '\n' || *p == '\r' || *p == '\0' ) {
            if ( !line.empty () ) {
                if ( page->items.size () >= RI_NOTES_ITEMS_MAX ) break;     // page full
                if ( RiNotesAddItem ( page, line.c_str () ) ) ++added;      // blank lines are skipped
                line.clear ();
            }
            if ( *p == '\0' ) break;
        }
        else if ( line.size () < 4 * RI_NOTES_TEXT_MAX ) line += *p;        // bounded even for a huge clipboard
    }
    return added;
}

int RiNotesOpenCount ( const RiNotePage *page )
{
    if ( !page ) return 0;
    int n = 0;
    for ( size_t i = 0; i < page->items.size (); ++i ) if ( !page->items [i].done ) ++n;
    return n;
}

void RiNotesSetFocus ( const char *key ) { g_focus = key ? key : ""; }
const std::string &RiNotesGetFocus () { return g_focus; }

// ---- save extension ---------------------------------------------------------

static void WriteInt ( FILE *f, int32_t v ) { fwrite ( &v, 4, 1, f ); }
static void WriteStr ( FILE *f, const std::string &s ) { WriteInt ( f, (int32_t) s.size () ); fwrite ( s.data (), 1, s.size (), f ); }
static bool ReadInt ( FILE *f, int32_t &v ) { return fread ( &v, 4, 1, f ) == 1; }
static bool ReadStr ( FILE *f, std::string &s )
{
    int32_t n;
    if ( !ReadInt ( f, n ) || n < 0 || n > 1024 ) return false;
    s.assign ( (size_t) n, '\0' );
    return n == 0 || fread ( &s [0], 1, (size_t) n, f ) == (size_t) n;
}

static void Notes_Save ( FILE *f )
{
    WriteInt ( f, (int32_t) g_pages.size () );
    for ( size_t i = 0; i < g_pages.size (); ++i ) {
        WriteStr ( f, g_pages [i].key );
        WriteStr ( f, g_pages [i].title );
        WriteInt ( f, (int32_t) g_pages [i].items.size () );
        for ( size_t j = 0; j < g_pages [i].items.size (); ++j ) {
            WriteInt ( f, g_pages [i].items [j].done ? 1 : 0 );
            WriteStr ( f, g_pages [i].items [j].text );
        }
    }
}

static bool Notes_Load ( FILE *f, int )
{
    int32_t n;
    if ( !ReadInt ( f, n ) || n < 0 || n > RI_NOTES_PAGES_MAX ) return false;
    for ( int32_t i = 0; i < n; ++i ) {
        RiNotePage p;
        int32_t count;
        if ( !ReadStr ( f, p.key ) || !ReadStr ( f, p.title ) || !ReadInt ( f, count ) || count < 0 || count > RI_NOTES_ITEMS_MAX ) return false;
        for ( int32_t j = 0; j < count; ++j ) {
            RiNoteItem it;
            int32_t done;
            if ( !ReadInt ( f, done ) || !ReadStr ( f, it.text ) ) return false;
            it.done = ( done != 0 );
            p.items.push_back ( it );
        }
        g_pages.push_back ( p );
    }
    return true;
}

static bool Notes_ShouldSave ()
{
    for ( size_t i = 0; i < g_pages.size (); ++i ) if ( !g_pages [i].items.empty () ) return true;
    return false;
}

static RiSaveExtRegistrar g_notesReg ( "A5.notes", 1, Notes_Save, Notes_Load, ResetNotes, Notes_ShouldSave );
