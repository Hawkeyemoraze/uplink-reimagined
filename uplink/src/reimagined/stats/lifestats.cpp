// ReImagined: lifetime stat counters. See lifestats.h.

#include "reimagined/stats/lifestats.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static std::map<std::string, long long> g_stats;
static std::string g_path;
static bool g_dirty = false;

static void Load ()
{
    g_stats.clear ();
    if ( g_path.empty () ) return;
    FILE *f = fopen ( g_path.c_str (), "rb" );
    if ( !f ) return;
    char line [256];
    while ( fgets ( line, sizeof ( line ), f ) ) {
        char *sp = strchr ( line, ' ' );
        if ( !sp ) continue;
        *sp = '\0';
        g_stats [line] = atoll ( sp + 1 );
    }
    fclose ( f );
}

void RiStatsSetFile ( const char *path )
{
    // ReImagined: counts recorded before the file was known (the first save of a session) are
    // kept and added to the file's totals instead of being discarded by Load ().
    std::map<std::string, long long> pending;
    if ( g_path.empty () ) pending = g_stats;
    g_path = path ? path : "";
    g_dirty = false;
    Load ();
    for ( std::map<std::string, long long>::const_iterator it = pending.begin (); it != pending.end (); ++it ) {
        g_stats [it->first] += it->second;
        g_dirty = true;
    }
}

void RiStatAdd ( const char *key, long long amount )
{
    if ( !key || !*key || strchr ( key, ' ' ) ) return;
    g_stats [key] += amount;
    g_dirty = true;
}

void RiStatMax ( const char *key, long long value )
{
    if ( !key || !*key || strchr ( key, ' ' ) ) return;
    long long &v = g_stats [key];
    if ( value > v ) { v = value; g_dirty = true; }
}

long long RiStatGet ( const char *key )
{
    std::map<std::string, long long>::const_iterator it = g_stats.find ( key ? key : "" );
    return it == g_stats.end () ? 0 : it->second;
}

const std::map<std::string, long long> &RiStatsAll () { return g_stats; }

void RiStatsFlush ()
{
    if ( !g_dirty || g_path.empty () ) return;
    std::string tmp = g_path + ".part";
    FILE *f = fopen ( tmp.c_str (), "wb" );
    if ( !f ) return;
    for ( std::map<std::string, long long>::const_iterator it = g_stats.begin (); it != g_stats.end (); ++it )
        fprintf ( f, "%s %lld\n", it->first.c_str (), it->second );
    fclose ( f );
    remove ( g_path.c_str () );
    if ( rename ( tmp.c_str (), g_path.c_str () ) == 0 ) g_dirty = false;
}
