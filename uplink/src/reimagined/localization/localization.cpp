// ReImagined (D1-core): string localization core. See localization.h.
//
// This file has no dependencies on the rest of the game (files are reached
// through the providers set by localization_files.cpp), so the unit tests can
// link it on its own.
//
// Keep this file 7-bit ASCII: MSVC compiles the tree with /source-charset:windows-1252.

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <algorithm>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "gucci_utf8.h"
#include "reimagined/localization/localization.h"
#include "reimagined/localization/localization_internal.h"
#include "reimagined/localization/ut_json.h"

namespace {

struct Locale
{
	std::string code;
	std::string name;
	std::string fallback;
	std::string font;
	// Node-based map: the c_str() of a value never moves once inserted, which is
	// what lets UT() hand out pointers that stay valid for the whole run.
	std::unordered_map<std::string, std::string> strings;
};

// Every table ever loaded stays alive until UtShutdown, so a pointer returned by
// UT() before a locale switch is still valid afterwards.
std::map<std::string, Locale *> loaded;
std::map<std::string, bool>     failed;            // codes that could not be loaded

std::string               activecode = UT_ENGLISH;
std::vector<Locale *>     chain;                   // active locale, then its fallbacks
bool                      pseudoactive = false;
std::unordered_map<std::string, std::string> pseudocache;

std::vector<std::string>  localelist;
bool                      localelistvalid = false;
#if defined(TESTGAME) || defined(_DEBUG)
bool                      pseudolisted = true;
#else
bool                      pseudolisted = false;
#endif

std::vector<UtLocaleListener> listeners;

UtReadLocaleFn  readlocale  = NULL;
UtListLocalesFn listlocales = NULL;
UtPersistFn     persistlocale = NULL;

bool IsValidCode ( const char *code )
{
	if ( !code || !*code ) return false;
	size_t len = strlen ( code );
	if ( len > 16 ) return false;
	for ( size_t i = 0; i < len; ++i ) {
		char c = code[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
		if ( !ok ) return false;
	}
	return true;
}

bool IsEnglish ( const std::string &code ) { return code == UT_ENGLISH || code.empty (); }

// A key segment starting with '_' is metadata or a translator comment.
bool IsHiddenKey ( const std::string &key )
{
	if ( !key.empty () && key[0] == '_' ) return true;
	return key.find ( "._" ) != std::string::npos;
}

Locale *LoadLocale ( const std::string &code )
{
	std::map<std::string, Locale *>::iterator it = loaded.find ( code );
	if ( it != loaded.end () ) return it->second;
	if ( failed.count ( code ) ) return NULL;
	if ( !IsValidCode ( code.c_str () ) || !readlocale ) { failed[code] = true; return NULL; }

	std::string text, origin;
	if ( !readlocale ( code.c_str (), text, origin ) ) {
		printf ( "Localization: no locale file for '%s'\n", code.c_str () );
		failed[code] = true;
		return NULL;
	}

	UtJsonPairs pairs;
	std::string error;
	std::vector<std::string> warnings;
	if ( !UtJsonParseFlat ( text, pairs, error, &warnings ) ) {
		printf ( "Localization: error in %s: %s\n", origin.c_str (), error.c_str () );
		failed[code] = true;
		return NULL;
	}
	for ( size_t i = 0; i < warnings.size (); ++i )
		printf ( "Localization: warning in %s: %s\n", origin.c_str (), warnings[i].c_str () );

	Locale *locale = new Locale;
	locale->code = code;
	locale->name = code;
	for ( size_t i = 0; i < pairs.size (); ++i ) {
		const std::string &key = pairs[i].first;
		if      ( key == "_meta.name" )     locale->name = pairs[i].second;
		else if ( key == "_meta.fallback" ) locale->fallback = pairs[i].second;
		else if ( key == "_meta.font" )     locale->font = pairs[i].second;
		else if ( IsHiddenKey ( key ) )     continue;
		else if ( !locale->strings.insert ( pairs[i] ).second )
			printf ( "Localization: warning in %s: duplicate key '%s'\n", origin.c_str (), key.c_str () );
	}

	printf ( "Localization: loaded '%s' (%s), %d strings, from %s\n",
	         code.c_str (), locale->name.c_str (), (int) locale->strings.size (), origin.c_str () );
	loaded[code] = locale;
	return locale;
}

// Builds active -> fallback -> ... (English is always the implicit last step).
bool BuildChain ( const std::string &code, std::vector<Locale *> &result )
{
	result.clear ();
	std::string next = code;
	for ( int guard = 0; guard < 8 && !IsEnglish ( next ); ++guard ) {

		Locale *locale = LoadLocale ( next );
		if ( !locale ) {
			if ( result.empty () ) return false;      // the requested locale itself is missing
			break;                                   // a missing fallback is just skipped
		}
		if ( std::find ( result.begin (), result.end (), locale ) != result.end () ) break;   // cycle
		result.push_back ( locale );

		if ( !locale->fallback.empty () ) {
			next = locale->fallback;
		}
		else {
			size_t dash = next.find_first_of ( "-_" );
			if ( dash == std::string::npos ) break;
			next = next.substr ( 0, dash );          // pt-BR -> pt
			if ( failed.count ( next ) ) break;
			// A missing region-less file is not an error.
			if ( !loaded.count ( next ) && readlocale ) {
				std::string t, o;
				if ( !readlocale ( next.c_str (), t, o ) ) break;
			}
		}
	}
	return true;
}

void InvalidateList () { localelistvalid = false; }

void BuildList ()
{
	if ( localelistvalid ) return;
	std::vector<std::string> codes;
	if ( listlocales ) listlocales ( codes );
	if ( pseudolisted || pseudoactive ) codes.push_back ( UT_PSEUDO );
	if ( !IsEnglish ( activecode ) ) codes.push_back ( activecode );

	std::vector<std::string> valid;
	for ( size_t i = 0; i < codes.size (); ++i )
		if ( IsValidCode ( codes[i].c_str () ) && codes[i] != UT_ENGLISH ) valid.push_back ( codes[i] );
	std::sort ( valid.begin (), valid.end () );
	valid.erase ( std::unique ( valid.begin (), valid.end () ), valid.end () );

	localelist.clear ();
	localelist.push_back ( UT_ENGLISH );
	localelist.insert ( localelist.end (), valid.begin (), valid.end () );
	localelistvalid = true;
}

} // namespace

std::string ut_commandline_locale;

// ---- lookup ------------------------------------------------------------------

char *UT ( const char *key, const char *english )
{
	if ( !english ) english = key ? key : "";
	if ( !key ) return (char *) english;

	if ( pseudoactive ) {
		std::unordered_map<std::string, std::string>::iterator it = pseudocache.find ( key );
		if ( it == pseudocache.end () )
			it = pseudocache.insert ( std::make_pair ( std::string ( key ), UtPseudoLocalise ( english ) ) ).first;
		return (char *) it->second.c_str ();
	}

	for ( size_t i = 0; i < chain.size (); ++i ) {
		std::unordered_map<std::string, std::string>::const_iterator it = chain[i]->strings.find ( key );
		if ( it != chain[i]->strings.end () ) return (char *) it->second.c_str ();
	}
	return (char *) english;
}

bool UtHasTranslation ( const char *key )
{
	if ( !key ) return false;
	for ( size_t i = 0; i < chain.size (); ++i )
		if ( chain[i]->strings.count ( key ) ) return true;
	return false;
}

// ---- formatting --------------------------------------------------------------

static std::string UtPrintf ( const char *fmt, ... )
{
	char tmp [64];
	va_list ap;
	va_start ( ap, fmt );
	vsnprintf ( tmp, sizeof ( tmp ), fmt, ap );      // numbers are always short
	va_end ( ap );
	return tmp;
}

UtArg::UtArg ( int value )            : text ( UtPrintf ( "%d", value ) ) {}
UtArg::UtArg ( unsigned int value )   : text ( UtPrintf ( "%u", value ) ) {}
UtArg::UtArg ( long value )           : text ( UtPrintf ( "%ld", value ) ) {}
UtArg::UtArg ( double value, int d )  : text ( UtPrintf ( "%.*f", d, value ) ) {}
UtArg::UtArg ( const char *value )    : text ( value ? value : "" ) {}

std::string UtFormatStr ( const char *tmpl,
                          const char *a1, const char *a2, const char *a3,
                          const char *a4, const char *a5, const char *a6 )
{
	const char *args [10] = { NULL, a1, a2, a3, a4, a5, a6, NULL, NULL, NULL };

	std::string out;
	for ( const char *p = tmpl ? tmpl : ""; *p; ++p ) {
		if ( p[0] == '{' && p[1] == '{' ) { out += '{'; ++p; continue; }
		if ( p[0] == '}' && p[1] == '}' ) { out += '}'; ++p; continue; }
		if ( p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}' ) {
			const char *arg = args [p[1] - '0'];
			if ( arg ) out += arg;
			p += 2;
			continue;
		}
		out += *p;
	}
	return out;
}

char *UtFormat ( char *dst, size_t dstsize, const char *tmpl,
                 const char *a1, const char *a2, const char *a3,
                 const char *a4, const char *a5, const char *a6 )
{
	if ( !dst || dstsize == 0 ) return dst;
	std::string out = UtFormatStr ( tmpl, a1, a2, a3, a4, a5, a6 );
	GciUtf8Copy ( dst, out.c_str (), dstsize );
	return dst;
}

// ---- pseudo-locale -----------------------------------------------------------

std::string UtPseudoLocalise ( const char *english )
{
	// Accented look-alikes that exist in Latin-1, so the original font can show
	// them. Code points, encoded to UTF-8 below.
	static const struct { char from; unsigned int to; } map[] = {
		{ 'a', 0xE1 }, { 'c', 0xE7 }, { 'e', 0xE9 }, { 'i', 0xED }, { 'n', 0xF1 },
		{ 'o', 0xF6 }, { 'u', 0xFC }, { 'y', 0xFD },
		{ 'A', 0xC5 }, { 'C', 0xC7 }, { 'E', 0xC9 }, { 'I', 0xCE }, { 'N', 0xD1 },
		{ 'O', 0xD6 }, { 'U', 0xDC }, { 'Y', 0xDD },
	};

	std::string out = "[";
	int letters = 0;
	const char *p = english ? english : "";
	while ( *p ) {
		// Leave placeholders and printf conversions untouched.
		if ( p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}' ) { out.append ( p, 3 ); p += 3; continue; }
		if ( p[0] == '%' ) {
			const char *q = p + 1;
			while ( *q && strchr ( "0123456789.-+# lh", *q ) ) ++q;
			if ( *q ) ++q;
			out.append ( p, q - p );
			p = q;
			continue;
		}
		unsigned int cp;
		int n = GciUtf8Decode ( p, &cp );
		bool mapped = false;
		for ( size_t i = 0; i < sizeof ( map ) / sizeof ( map[0] ); ++i ) {
			if ( cp == (unsigned char) map[i].from ) { GciUtf8Append ( out, map[i].to ); mapped = true; break; }
		}
		if ( !mapped ) GciUtf8Append ( out, cp );
		if ( (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ) ++letters;
		p += n;
	}

	// About 30% longer, like many real translations, to catch clipped text.
	int pad = (letters * 3 + 9) / 10;
	if ( pad > 0 ) {
		out += ' ';
		out.append ( pad, '~' );
	}
	out += ']';
	return out;
}

// ---- locales -----------------------------------------------------------------

void UtSetProviders ( UtReadLocaleFn reader, UtListLocalesFn lister, UtPersistFn persist )
{
	readlocale = reader;
	listlocales = lister;
	persistlocale = persist;
	InvalidateList ();
}

void UtSetPseudoListed ( bool listed )
{
	pseudolisted = listed;
	InvalidateList ();
}

bool UtSetLocale ( const char *code, bool persist )
{
	if ( !code || !IsValidCode ( code ) ) {
		printf ( "Localization: invalid locale code '%s'\n", code ? code : "(null)" );
		return false;
	}

	std::string requested = code;
	std::vector<Locale *> newchain;
	bool newpseudo = (requested == UT_PSEUDO);

	if ( !newpseudo && !IsEnglish ( requested ) ) {
		failed.erase ( requested );                  // allow a retry (file may have been added)
		if ( !BuildChain ( requested, newchain ) ) return false;
	}

	activecode = requested;
	chain.swap ( newchain );
	pseudoactive = newpseudo;
	InvalidateList ();

	printf ( "Localization: active locale is now '%s'\n", activecode.c_str () );

	if ( persist && persistlocale ) persistlocale ( activecode.c_str () );

	std::vector<UtLocaleListener> copy = listeners;    // listeners may unregister themselves
	for ( size_t i = 0; i < copy.size (); ++i ) copy[i] ();
	return true;
}

const char *UtGetLocale ()
{
	return activecode.c_str ();
}

const char *UtGetLocaleName ( const char *code )
{
	if ( !code ) return "";
	if ( IsEnglish ( code ) ) return "English";
	if ( strcmp ( code, UT_PSEUDO ) == 0 ) return "Pseudo";
	Locale *locale = LoadLocale ( code );
	return locale ? locale->name.c_str () : code;
}

const char *UtGetLocaleFont ()
{
	for ( size_t i = 0; i < chain.size (); ++i )
		if ( !chain[i]->font.empty () ) return chain[i]->font.c_str ();
	return NULL;
}

int UtNumLocales ()
{
	BuildList ();
	return (int) localelist.size ();
}

const char *UtGetLocaleCode ( int index )
{
	BuildList ();
	if ( index < 0 || index >= (int) localelist.size () ) return UT_ENGLISH;
	return localelist[index].c_str ();
}

const char *UtNextLocale ( const char *code )
{
	BuildList ();
	for ( size_t i = 0; i < localelist.size (); ++i )
		if ( code && localelist[i] == code )
			return localelist[(i + 1) % localelist.size ()].c_str ();
	return localelist[0].c_str ();
}

void UtRefreshLocaleList ()
{
	failed.clear ();
	InvalidateList ();
}

void UtAddLocaleListener ( UtLocaleListener listener )
{
	if ( listener && std::find ( listeners.begin (), listeners.end (), listener ) == listeners.end () )
		listeners.push_back ( listener );
}

void UtRemoveLocaleListener ( UtLocaleListener listener )
{
	listeners.erase ( std::remove ( listeners.begin (), listeners.end (), listener ), listeners.end () );
}

void UtShutdown ()
{
	// Tables are kept alive until here on purpose (see `loaded`).
	chain.clear ();
	for ( std::map<std::string, Locale *>::iterator it = loaded.begin (); it != loaded.end (); ++it )
		delete it->second;
	loaded.clear ();
	failed.clear ();
	pseudocache.clear ();
	listeners.clear ();
	activecode = UT_ENGLISH;
	pseudoactive = false;
	InvalidateList ();
}

void UtResetForTests ()
{
	UtShutdown ();
	readlocale = NULL;
	listlocales = NULL;
	persistlocale = NULL;
	ut_commandline_locale.clear ();
}
