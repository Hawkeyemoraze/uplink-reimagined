// ReImagined (GW-3): drawing style switches chosen by the current theme. See themestyle.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "reimagined/ui/themestyle.h"

namespace {

const int kMaxEntries = 32;

struct StyleEntry {
    char key [32];
    char value [64];
};

StyleEntry g_entries [kMaxEntries];
int g_count = 0;

bool CaseEqual ( const char *a, const char *b )
{
    for ( ; *a && *b; ++a, ++b )
        if ( tolower ( (unsigned char) *a ) != tolower ( (unsigned char) *b ) ) return false;
    return *a == *b;
}

}

void RiThemeStyleReset ()
{
    memset ( g_entries, 0, sizeof ( g_entries ) );
    g_count = 0;
}

bool RiThemeStyleParseLine ( const char *line )
{
    if ( !line ) return false;
    char keyword [16] = "", key [32] = "", value [64] = "";
    int fields = sscanf ( line, " %15s %31s %63s", keyword, key, value );
    if ( fields < 1 || !CaseEqual ( keyword, "Style" ) ) return false;
    if ( fields < 3 ) return true;

    for ( int i = 0; i < g_count; ++i ) {
        if ( CaseEqual ( g_entries [i].key, key ) ) {
            snprintf ( g_entries [i].value, sizeof ( g_entries [i].value ), "%s", value );
            return true;
        }
    }
    if ( g_count < kMaxEntries ) {
        snprintf ( g_entries [g_count].key, sizeof ( g_entries [g_count].key ), "%s", key );
        snprintf ( g_entries [g_count].value, sizeof ( g_entries [g_count].value ), "%s", value );
        ++g_count;
    }
    return true;
}

const char *RiThemeStyleGet ( const char *key )
{
    if ( !key ) return NULL;
    for ( int i = 0; i < g_count; ++i )
        if ( CaseEqual ( g_entries [i].key, key ) ) return g_entries [i].value;
    return NULL;
}

bool RiThemeStyleIs ( const char *key, const char *value )
{
    const char *v = RiThemeStyleGet ( key );
    return v && value && CaseEqual ( v, value );
}

int RiThemeStyleInt ( const char *key, int fallback )
{
    const char *v = RiThemeStyleGet ( key );
    if ( !v || !*v ) return fallback;
    char *end = NULL;
    long n = strtol ( v, &end, 10 );
    if ( !end || *end ) return fallback;
    return (int) n;
}

bool RiThemeGlassButtons ()
{
    return RiThemeStyleIs ( "buttons", "glass" );
}

bool RiThemeGlow ()
{
    return RiThemeGlassButtons () && RiThemeStyleInt ( "glow", 0 ) != 0;
}

bool RiThemeBlur ()
{
    return RiThemeGlassButtons () && RiThemeStyleInt ( "blur", 0 ) != 0;
}

float RiThemeGlassOpacity ()
{
    int pct = RiThemeStyleInt ( "opacity", 70 );
    if ( pct < 10 ) pct = 10;
    if ( pct > 100 ) pct = 100;
    return pct / 100.0f;
}

// ReImagined (GW-12)
float RiThemeShine ()
{
    int pct = RiThemeStyleInt ( "shine", 100 );
    if ( pct < 0 ) pct = 0;
    if ( pct > 100 ) pct = 100;
    return pct / 100.0f;
}
