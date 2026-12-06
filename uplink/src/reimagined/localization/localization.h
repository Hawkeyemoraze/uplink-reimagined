// ReImagined (D1-core): string localization.
//
// Every player-visible string goes through UT():
//
//     EclRegisterButton ( x, y, w, h, UT("mainmenu.login.newuser", "New User"),
//                         UT("mainmenu.login.newuser_tip", "Create a new user's account"),
//                         "newgame_text" );
//
// The key names the string; the English text sits right next to it in the code,
// so the code stays readable and English needs no locale file at all. Other
// languages live in JSON files, locales/<code>.json (see docs/reimagined/LOCALIZATION.md).
//
// Lookup order for the active locale, e.g. "pt-BR":
//   pt-BR.json -> its "_meta.fallback" (or "pt" by stripping the region) -> English default.
//
// Strings with values in them use numbered placeholders instead of printf
// conversions, so translators can reorder them:
//
//     char msg [256];
//     UtFormat ( msg, sizeof(msg),
//                UT("mainmenu.login.retire_confirm", "Are you sure you want to remove '{1}' from the roster?"),
//                agentname );
//
// Text is UTF-8. Gucci renders UTF-8 and still accepts the Dev CD's 8-bit text.
//
// Rules for keys: lower case, dot-separated "area.screen.item", stable once
// shipped (translations are matched by key). Never use a translated string as a
// lookup key or compare it with strcmp; compare keys or ids instead.

#ifndef _included_reimagined_localization_h
#define _included_reimagined_localization_h

#include <string>
#include <stddef.h>

#define UT_ENGLISH  "en"     // built in: the defaults in the code
#define UT_PSEUDO   "qps"    // built in: pseudo-locale for testing (accents, padding, [brackets])

// ---- lookup ------------------------------------------------------------------

// Returns the translation of key in the active locale, or `english` if there is
// none. The result stays valid for the whole run (even after a locale switch)
// and must not be modified; the return type is char* only because most of the
// Dev CD's APIs (EclRegisterButton, ...) take char*.
char *UT ( const char *key, const char *english );

// True if the active locale (or one of its fallbacks) has its own text for key.
bool UtHasTranslation ( const char *key );

// ---- formatting --------------------------------------------------------------

// Small helper to pass numbers to UtFormat:  UtFormat(buf, n, tmpl, UtArg(credits))
struct UtArg
{
	std::string text;                       // no length limit
	UtArg ( int value );
	UtArg ( unsigned int value );
	UtArg ( long value );
	UtArg ( double value, int decimals = 2 );
	UtArg ( const char *value );            // copies the whole string
	operator const char * () const { return text.c_str (); }
};

// Copies tmpl into dst replacing {1}..{9} with the matching argument ({{ and }}
// give literal braces). Missing arguments become empty. Never cuts a multi-byte
// UTF-8 character in half. Returns dst.
char *UtFormat ( char *dst, size_t dstsize, const char *tmpl,
                 const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL,
                 const char *a4 = NULL, const char *a5 = NULL, const char *a6 = NULL );

// Same as UtFormat but returns a std::string, so nothing is ever cut off. Prefer this
// over UtFormat into a fixed char buffer.
std::string UtFormatStr ( const char *tmpl,
                          const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL,
                          const char *a4 = NULL, const char *a5 = NULL, const char *a6 = NULL );

// ---- locales -----------------------------------------------------------------

// Call once at start-up, after the .dat archives are loaded (Load_Data) and
// before any screen is built. Reads <userpath>locale.cfg, or the command-line
// override (UtParseCommandLine), and activates that locale.
void UtInitialise ( const char *userpath );
void UtShutdown ();

// Handles "!locale <code>" on the command line. Call for argv[i]; returns true
// (and advances *i past the value) if it consumed the argument.
bool UtParseCommandLine ( int argc, char **argv, int *i );

// Switches the active locale at runtime. Returns false (and keeps the current
// locale) if the locale can't be loaded. persist = write it to locale.cfg.
// Listeners are notified after a successful switch. Screens already on screen
// keep their old text until they are rebuilt.
bool UtSetLocale ( const char *code, bool persist = true );

const char *UtGetLocale ();                   // e.g. "en", "de"
const char *UtGetLocaleName ( const char *code );   // display name ("Deutsch"); the code if unknown
const char *UtGetLocaleFont ();               // font file for the active locale, or NULL for the default

// Available locales: English, every locales/*.json found in the user folder,
// next to the exe and inside the .dat archives, and the pseudo-locale in
// TESTGAME/_DEBUG builds or when it was selected explicitly.
int         UtNumLocales ();
const char *UtGetLocaleCode ( int index );
const char *UtNextLocale ( const char *code );     // cycles through the list (for a "Language" button)
void        UtRefreshLocaleList ();                // re-scan (e.g. after a mod was mounted)

// Called after every successful locale switch.
typedef void (*UtLocaleListener) ();
void UtAddLocaleListener    ( UtLocaleListener listener );
void UtRemoveLocaleListener ( UtLocaleListener listener );

#endif
