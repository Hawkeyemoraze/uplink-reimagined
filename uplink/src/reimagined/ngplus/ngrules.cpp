// ReImagined (B3): see ngrules.h

#include "reimagined/ngplus/ngrules.h"
#include "reimagined/platform/atomicfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool RiNgProfileRead ( const std::string &path, RiNgProfile &out )
{
    out = RiNgProfile ();
    FILE *f = fopen ( path.c_str (), "rb" );
    if ( !f ) return false;
    char line [512];
    while ( fgets ( line, sizeof ( line ), f ) ) {
        size_t n = strlen ( line );
        while ( n > 0 && ( line [n - 1] == '\n' || line [n - 1] == '\r' ) ) line [--n] = 0;
        char *space = strchr ( line, ' ' );
        if ( !space ) continue;
        *space = 0;
        std::string key = line, value = space + 1;
        if ( key.compare ( 0, 7, "ending." ) == 0 && key.size () > 7 && atoi ( value.c_str () ) > 0 ) out.endings.insert ( key.substr ( 7 ) );
        else if ( key == "ngplus.max_level" ) out.maxLevel = atoi ( value.c_str () );
        else if ( key == "last.handle" ) out.lastHandle = value;
        else if ( key == "last.ending" ) out.lastEnding = value;
        else if ( key == "last.date" )   out.lastDate = value;
    }
    fclose ( f );
    return true;
}

bool RiNgProfileWrite ( const std::string &path, const RiNgProfile &p )
{
    std::string text;
    for ( std::set<std::string>::const_iterator i = p.endings.begin (); i != p.endings.end (); ++i ) text += "ending." + *i + " 1\n";
    text += "ngplus.max_level " + std::to_string ( p.maxLevel ) + "\n";
    if ( !p.lastHandle.empty () ) text += "last.handle " + p.lastHandle + "\n";
    if ( !p.lastEnding.empty () ) text += "last.ending " + p.lastEnding + "\n";
    if ( !p.lastDate.empty () )   text += "last.date " + p.lastDate + "\n";
    return RiAtomicWriteText ( path, text );                    // .tmp, flush, atomic rename (replaces on Windows too)
}

static std::string OneLine ( std::string s )
{
    for ( size_t i = 0; i < s.size (); ++i ) if ( s [i] == '\n' || s [i] == '\r' ) s [i] = ' ';
    return s;
}

bool RiNgProfileRecord ( RiNgProfile &p, const std::string &ending, int level, const std::string &handle, const std::string &date )
{
    if ( ending.empty () || ending.find ( ' ' ) != std::string::npos ) return false;
    bool changed = p.endings.insert ( ending ).second;
    if ( level < 0 ) level = 0;
    if ( level > p.maxLevel ) { p.maxLevel = level; changed = true; }
    std::string h = OneLine ( handle ), d = OneLine ( date );
    if ( p.lastHandle != h || p.lastEnding != ending || p.lastDate != d ) { p.lastHandle = h; p.lastEnding = ending; p.lastDate = d; changed = true; }
    return changed;
}

int RiNgHighestLevel ( const RiNgProfile &p, const RiNgLevels &l )
{
    if ( !p.Any () ) return 0;
    int top = p.maxLevel + 1;
    if ( top < 1 ) top = 1;
    return top > l.maxLevel ? l.maxLevel : top;
}

int RiNgPerkSlots ( const RiNgProfile &p )
{
    int n = (int) p.endings.size ();
    return n > 3 ? 3 : n;
}

int RiNgTraceSpeed ( int tracespeed, int level, const RiNgLevels &l )
{
    if ( tracespeed <= 0 || level <= 0 ) return tracespeed;
    double factor = 1.0 + l.traceSpeedPerLevel * level;
    if ( factor < 0.3 ) factor = 0.3;
    int v = (int) ( tracespeed * factor + 0.5 );
    return v < 1 ? 1 : v;
}

int RiNgSecurityLevel ( int securitylevel, int level, const RiNgLevels &l )
{
    if ( level <= 0 || securitylevel <= 0 ) return securitylevel;
    int v = securitylevel + l.securityPerLevel * level;
    if ( v > 5 ) v = securitylevel > 5 ? securitylevel : 5;
    return v;
}

int RiNgPayment ( int payment, int level, const RiNgLevels &l )
{
    if ( level <= 0 || payment <= 0 ) return payment;
    return (int) ( payment * ( 1.0 + l.paymentPerLevel * level ) + 0.5 );
}

double RiNgAggression ( int level, const RiNgLevels &l )
{
    return level <= 0 ? 1.0 : 1.0 + l.aggressionPerLevel * level;
}
