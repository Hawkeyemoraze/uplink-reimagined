// ReImagined (D1-core): where locale files come from, and where the choice is kept.
//
// locales/<code>.json is looked up in this order (first hit wins):
//   1. <userpath>locales/      user-installed / work-in-progress translations
//   2. <apppath>locales/       shipped next to the exe (loose files)
//   3. the .dat archives       later archives override earlier ones (patch.dat, mods)
// The chosen locale is stored as a single line in <userpath>locale.cfg.
//
// Keep this file 7-bit ASCII: MSVC compiles the tree with /source-charset:windows-1252.

#include <stdio.h>
#include <string.h>

#ifdef WIN32
#include <io.h>
#else
#include <dirent.h>
#endif

#include <string>
#include <vector>

#include "redshirt.h"
#include "tosser.h"
#include "app/miscutils.h"

#include "reimagined/localization/localization.h"
#include "reimagined/platform/atomicfile.h"
#include "reimagined/localization/localization_internal.h"

namespace {

std::string userpath;

bool ReadWholeFile ( const char *filename, std::string &text )
{
	FILE *file = fopen ( filename, "rb" );
	if ( !file ) return false;
	text.clear ();
	char buf [4096];
	size_t n;
	while ( (n = fread ( buf, 1, sizeof ( buf ), file )) > 0 )
		text.append ( buf, n );
	fclose ( file );
	return true;
}

bool ReadLocale ( const char *code, std::string &text, std::string &origin )
{
	std::string relative = std::string ( "locales/" ) + code + ".json";

	// 1. user folder
	if ( !userpath.empty () ) {
		std::string full = userpath + relative;
		if ( ReadWholeFile ( full.c_str (), text ) ) { origin = full; return true; }
	}

	// 2 + 3. next to the exe, then the archives (RsArchiveFileOpen checks both)
	char name [256];
	snprintf ( name, sizeof ( name ), "%s", relative.c_str () );
	char *filename = RsArchiveFileOpen ( name );
	if ( !filename ) return false;
	bool ok = ReadWholeFile ( filename, text );
	RsArchiveFileClose ( name, NULL );
	if ( ok ) origin = relative;
	return ok;
}

// "locales/de.json" or "C:/x/locales/de.json" -> "de"
void AddCodeFromPath ( const char *path, std::vector<std::string> &codes )
{
	const char *base = path;
	for ( const char *p = path; *p; ++p )
		if ( *p == '/' || *p == '\\' ) base = p + 1;
	const char *dot = strrchr ( base, '.' );
	if ( !dot || strcmp ( dot, ".json" ) != 0 || dot == base ) return;
	codes.push_back ( std::string ( base, dot - base ) );
}

void ListUserFolder ( std::vector<std::string> &codes )
{
	if ( userpath.empty () ) return;
	std::string dir = userpath + "locales/";
#ifdef WIN32
	std::string pattern = dir + "*.json";
	_finddata_t found;
	intptr_t handle = _findfirst ( pattern.c_str (), &found );
	if ( handle == -1 ) return;
	do { AddCodeFromPath ( found.name, codes ); } while ( _findnext ( handle, &found ) == 0 );
	_findclose ( handle );
#else
	DIR *d = opendir ( dir.c_str () );
	if ( !d ) return;
	while ( struct dirent *entry = readdir ( d ) )
		AddCodeFromPath ( entry->d_name, codes );
	closedir ( d );
#endif
}

void ListLocales ( std::vector<std::string> &codes )
{
	ListUserFolder ( codes );

	// Archives + <apppath>locales/
	DArray <char *> *files = ListDirectory ( "locales/", ".json" );
	if ( files ) {
		for ( int i = 0; i < files->Size (); ++i ) {
			if ( files->ValidIndex ( i ) ) {
				AddCodeFromPath ( files->GetData ( i ), codes );
				delete [] files->GetData ( i );
			}
		}
		delete files;
	}
}

std::string ConfigFile () { return userpath + "locale.cfg"; }

void PersistLocale ( const char *code )
{
	if ( userpath.empty () ) return;
	// "w" text mode wrote CRLF on Windows; the reader trims line ends, so LF is fine
	if ( !RiAtomicWriteText ( ConfigFile (), std::string ( code ) + "\n" ) )
		printf ( "Localization: could not write %s\n", ConfigFile ().c_str () );
}

std::string ReadPersistedLocale ()
{
	std::string text;
	if ( userpath.empty () || !ReadWholeFile ( ConfigFile ().c_str (), text ) ) return "";
	size_t end = text.find_first_of ( " \t\r\n" );
	if ( end != std::string::npos ) text.resize ( end );
	return text;
}

} // namespace

bool UtParseCommandLine ( int argc, char **argv, int *i )
{
	if ( strcmp ( argv[*i], "!locale" ) != 0 ) return false;
	if ( *i + 1 < argc ) {
		++*i;
		ut_commandline_locale = argv[*i];
		printf ( "Parsed command line option : locale %s\n", argv[*i] );
	}
	else {
		printf ( "Error parsing command line option : !locale needs a code, e.g. !locale de\n" );
	}
	return true;
}

void UtInitialise ( const char *newuserpath )
{
	userpath = newuserpath ? newuserpath : "";
	UtSetProviders ( ReadLocale, ListLocales, PersistLocale );

	// The command line wins and is not saved; otherwise use locale.cfg.
	bool fromcommandline = !ut_commandline_locale.empty ();
	std::string code = fromcommandline ? ut_commandline_locale : ReadPersistedLocale ();
	if ( code.empty () ) code = UT_ENGLISH;

	if ( code == UT_PSEUDO ) UtSetPseudoListed ( true );

	if ( !UtSetLocale ( code.c_str (), false ) ) {
		printf ( "Localization: locale '%s' is not available, using English\n", code.c_str () );
		UtSetLocale ( UT_ENGLISH, false );
	}
}
