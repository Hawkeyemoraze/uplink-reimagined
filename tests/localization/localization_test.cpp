// ReImagined (D1-core): unit tests for the localization core, JSON reader and UTF-8 helpers.
// Standalone (no game, no SDL). Built as `localization_test` and run by ctest.
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>

#include "gucci_utf8.h"
#include "reimagined/localization/localization.h"
#include "reimagined/localization/localization_internal.h"
#include "reimagined/localization/ut_json.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; printf ( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); } } while (0)
#define CHECK_STR(a, b) do { ++checks; if (strcmp ((a), (b)) != 0) { ++failures; printf ( "FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b) ); } } while (0)

static std::map<std::string, std::string> files;
static std::string persisted;
static int notified = 0;

static bool Reader ( const char *code, std::string &text, std::string &origin )
{
	std::map<std::string, std::string>::iterator it = files.find ( code );
	if ( it == files.end () ) return false;
	text = it->second; origin = std::string ( "mem:" ) + code; return true;
}
static void Lister ( std::vector<std::string> &codes )
{
	for ( std::map<std::string, std::string>::iterator it = files.begin (); it != files.end (); ++it ) codes.push_back ( it->first );
}
static void Persist ( const char *code ) { persisted = code; }
static void Listener () { ++notified; }

static void TestUtf8 ()
{
	unsigned int cp;
	CHECK ( GciUtf8Decode ( "A", &cp ) == 1 && cp == 'A' );
	CHECK ( GciUtf8Decode ( "\xC3\xA9", &cp ) == 2 && cp == 0xE9 );          // e acute
	CHECK ( GciUtf8Decode ( "\xE2\x82\xAC", &cp ) == 3 && cp == 0x20AC );    // euro
	CHECK ( GciUtf8Decode ( "\xF0\x9F\x98\x80", &cp ) == 4 && cp == 0x1F600 );
	CHECK ( GciUtf8Decode ( "\xE9", &cp ) == 1 && cp == 0xE9 );              // lone Latin-1 byte
	CHECK ( GciUtf8Decode ( "\x80", &cp ) == 1 && cp == 0x20AC );            // cp1252 euro
	CHECK ( GciUtf8Decode ( "\xC0\xAF", &cp ) == 1 );                        // overlong rejected
	CHECK ( GciUtf8Decode ( "\xED\xA0\x80", &cp ) == 1 );                    // surrogate rejected
	CHECK ( GciUtf8Decode ( "\xC3", &cp ) == 1 );                            // truncated

	std::string out;
	CHECK_STR ( GciNormaliseText ( "plain", out ), "plain" );
	CHECK_STR ( GciNormaliseText ( "caf\xC3\xA9", out ), "caf\xC3\xA9" );    // valid: untouched
	CHECK_STR ( GciNormaliseText ( "caf\xE9", out ), "caf\xC3\xA9" );        // Latin-1 -> UTF-8
	CHECK_STR ( GciNormaliseText ( "a\xC3\xA9 b\xE9", out ), "a\xC3\xA9 b\xC3\xA9" );   // mixed
	CHECK ( GciUtf8Length ( "caf\xC3\xA9" ) == 4 );

	const char *s = "a\xC3\xA9z";
	CHECK ( GciUtf8CharStart ( s, 0 ) == 0 );
	CHECK ( GciUtf8CharStart ( s, 1 ) == 1 );
	CHECK ( GciUtf8CharStart ( s, 2 ) == 1 );    // continuation byte -> start of char
	CHECK ( GciUtf8CharStart ( s, 3 ) == 3 );

	char buf [4];
	GciUtf8Copy ( buf, "ab\xC3\xA9", sizeof ( buf ) );     // 4 bytes won't fit in 3
	CHECK_STR ( buf, "ab" );
	GciUtf8Copy ( buf, "a\xC3\xA9", sizeof ( buf ) );
	CHECK_STR ( buf, "a\xC3\xA9" );
}

static void TestJson ()
{
	UtJsonPairs p; std::string err; std::vector<std::string> warn;
	CHECK ( UtJsonParseFlat ( "\xEF\xBB\xBF{ \"a\": { \"b\": \"x\\ny\", \"c\": \"\\u00e9\\ud83d\\ude00\" }, \"d\": \"z\", \"n\": 5, \"arr\": [1,{\"q\":2}] }", p, err, &warn ) );
	CHECK ( p.size () == 3 );
	CHECK_STR ( p[0].first.c_str (), "a.b" );  CHECK_STR ( p[0].second.c_str (), "x\ny" );
	CHECK_STR ( p[1].second.c_str (), "\xC3\xA9\xF0\x9F\x98\x80" );
	CHECK_STR ( p[2].first.c_str (), "d" );
	CHECK ( warn.size () == 2 );     // number and array ignored

	CHECK ( !UtJsonParseFlat ( "{ \"a\": \"x\" ", p, err ) );   CHECK ( err.find ( "line 1" ) == 0 );
	CHECK ( !UtJsonParseFlat ( "{ \"a\": \"x\" } junk", p, err ) );
	CHECK ( !UtJsonParseFlat ( "{ \"a\": \"\\ud83d\" }", p, err ) );          // lone surrogate
	CHECK ( !UtJsonParseFlat ( "{ \"a\": \"line\nbreak\" }", p, err ) );       // raw control char
	CHECK ( !UtJsonParseFlat ( "{ \"\": \"x\" }", p, err ) );                  // empty key
	CHECK ( UtJsonParseFlat ( "{}", p, err ) && p.empty () );
	CHECK_STR ( UtJsonEscape ( "a\"b\\c\n" ).c_str (), "a\\\"b\\\\c\\n" );
}

static void TestLookup ()
{
	UtResetForTests ();
	files.clear (); persisted.clear (); notified = 0;
	files["de"] = "{\"_meta\":{\"name\":\"Deutsch\",\"font\":\"fonts/x.ttf\"},\"menu\":{\"ok\":\"Weiter\",\"_c\":\"comment\"},\"greet\":\"Hallo {1}\"}";
	files["de-AT"] = "{\"_meta\":{\"name\":\"Oesterreich\"},\"menu\":{\"ok\":\"Weida\"}}";
	files["bad"] = "{ nope";
	files["loopa"] = "{\"_meta\":{\"fallback\":\"loopb\"},\"k\":\"A\"}";
	files["loopb"] = "{\"_meta\":{\"fallback\":\"loopa\"},\"j\":\"B\"}";
	UtSetProviders ( Reader, Lister, Persist );
	UtAddLocaleListener ( Listener );

	CHECK_STR ( UT ( "menu.ok", "OK" ), "OK" );                       // English: the default
	CHECK ( !UtHasTranslation ( "menu.ok" ) );
	CHECK_STR ( UT ( NULL, "dflt" ), "dflt" );

	CHECK ( UtSetLocale ( "de" ) );
	CHECK_STR ( persisted.c_str (), "de" );  CHECK ( notified == 1 );
	char *old = UT ( "menu.ok", "OK" );
	CHECK_STR ( old, "Weiter" );
	CHECK_STR ( UT ( "menu.missing", "Fallback" ), "Fallback" );      // missing key -> English default
	CHECK_STR ( UT ( "menu._c", "c" ), "c" );                         // hidden keys are not strings
	CHECK_STR ( UtGetLocaleFont (), "fonts/x.ttf" );
	CHECK_STR ( UtGetLocaleName ( "de" ), "Deutsch" );

	// Region fallback: de-AT overrides what it has, the rest comes from de.
	CHECK ( UtSetLocale ( "de-AT" ) );
	CHECK_STR ( UT ( "menu.ok", "OK" ), "Weida" );
	CHECK_STR ( UT ( "greet", "Hi {1}" ), "Hallo {1}" );
	CHECK_STR ( old, "Weiter" );                                      // earlier pointer still valid
	CHECK_STR ( UtGetLocaleFont (), "fonts/x.ttf" );

	// Failures keep the current locale.
	CHECK ( !UtSetLocale ( "nonexistent" ) );
	CHECK ( !UtSetLocale ( "bad" ) );
	CHECK ( !UtSetLocale ( "../etc/passwd" ) );
	CHECK_STR ( UtGetLocale (), "de-AT" );
	CHECK_STR ( UT ( "menu.ok", "OK" ), "Weida" );

	// Fallback cycles terminate.
	CHECK ( UtSetLocale ( "loopa", false ) );
	CHECK_STR ( UT ( "j", "?" ), "B" );

	// Back to English; list is English + files (+ pseudo only if listed).
	CHECK ( UtSetLocale ( "en" ) );
	CHECK_STR ( UT ( "menu.ok", "OK" ), "OK" );
	UtSetPseudoListed ( false );
	CHECK_STR ( UtGetLocaleCode ( 0 ), "en" );
	int n = UtNumLocales ();
	CHECK ( n == 1 + 5 );                                              // en + de, de-AT, bad, loopa, loopb
	CHECK_STR ( UtNextLocale ( "en" ), "bad" );
	CHECK_STR ( UtNextLocale ( UtGetLocaleCode ( n - 1 ) ), "en" );    // wraps around
}

static void TestFormatAndPseudo ()
{
	char buf [64];
	UtFormat ( buf, sizeof ( buf ), "{2} before {1}, {{literal}} {3}", "one", "two" );
	CHECK_STR ( buf, "two before one, {literal} " );
	UtFormat ( buf, sizeof ( buf ), "{1} credits", UtArg ( 1500 ) );
	CHECK_STR ( buf, "1500 credits" );
	UtFormat ( buf, sizeof ( buf ), "{1}", "caf\xC3\xA9 caf\xC3\xA9" );
	char small [7];
	UtFormat ( small, sizeof ( small ), "{1}", "caf\xC3\xA9 x" );      // cut must not split the e-acute
	CHECK_STR ( small, "caf\xC3\xA9 " );
	UtFormat ( buf, sizeof ( buf ), "unclosed {1 and {x} and {10}", "A" );
	CHECK_STR ( buf, "unclosed {1 and {x} and {10}" );

	// UtFormatStr never truncates
	std::string longarg ( 300, 'x' );
	CHECK ( UtFormatStr ( "<{1}>", longarg.c_str () ).size () == 302 );
<<<<<<< HEAD
	CHECK ( UtFormatStr ( "<{1}>", UtArg ( longarg.c_str () ) ).size () == 302 );
=======
>>>>>>> origin/main

	std::string ps = UtPseudoLocalise ( "Hello {1}, %d items" );
	CHECK ( ps.find ( "{1}" ) != std::string::npos && ps.find ( "%d" ) != std::string::npos );
	CHECK ( ps[0] == '[' && ps[ps.size () - 1] == ']' );
	CHECK ( ps.find ( "Hello" ) == std::string::npos );                // letters were accented

	UtResetForTests ();
	UtSetProviders ( Reader, Lister, Persist );
	CHECK ( UtSetLocale ( UT_PSEUDO ) );
	CHECK ( UT ( "k", "Exit" )[0] == '[' );
	CHECK ( UT ( "k", "Exit" ) == UT ( "k", "Exit" ) );                // cached: same pointer
}

int main ()
{
	TestUtf8 ();
	TestJson ();
	TestLookup ();
	TestFormatAndPseudo ();
	UtShutdown ();
	printf ( "%d checks, %d failures\n", checks, failures );
	return failures ? 1 : 0;
}
