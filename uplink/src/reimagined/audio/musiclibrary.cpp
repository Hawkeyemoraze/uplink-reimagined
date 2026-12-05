// ReImagined (D4 / A9): music library, see musiclibrary.h

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "soundgarden.h"

#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"

#include "reimagined/audio/musiclibrary.h"
#include "reimagined/platform/atomicfile.h"
#include "reimagined/platform/userpaths.h"

namespace fs = std::filesystem;

#define MAX_CUSTOM_TRACKS 512
#define CUSTOM_PREFIX "custom:"

static std::set<std::string> disabledSongs;         // song names switched off by the player
static std::string customDir;

// ---------------------------------------------------------------------------

static std::string PrefsFile ()
{
	return std::string ( app->userpath ) + "musicprefs.txt";
}

static void LoadPrefs ()
{
	disabledSongs.clear ();
	FILE *f = fopen ( PrefsFile ().c_str (), "rb" );
	if ( !f ) return;
	char line [1200];
	while ( fgets ( line, sizeof ( line ), f ) ) {
		size_t n = strlen ( line );
		while ( n > 0 && ( line [n-1] == '\n' || line [n-1] == '\r' ) ) line [--n] = '\0';
		if ( strncmp ( line, "off ", 4 ) == 0 && line [4] )
			disabledSongs.insert ( line + 4 );
	}
	fclose ( f );
}

static void SavePrefs ()
{
	std::string text;
	for ( std::set<std::string>::iterator it = disabledSongs.begin (); it != disabledSongs.end (); ++it )
		text += "off " + *it + "\n";
	RiAtomicWriteText ( PrefsFile (), text );		// crash-safe write
}

static void ApplyDisabledFlags ()
{
	int n = SgPlaylist_NumSongs ( (char *) RI_MUSIC_PLAYLIST );
	for ( int i = 0; i < n; ++i ) {
		char *song = SgPlaylist_GetSong ( (char *) RI_MUSIC_PLAYLIST, i );
		if ( song )
			SgPlaylist_SetSongEnabled ( (char *) RI_MUSIC_PLAYLIST, i, disabledSongs.count ( song ) == 0 );
	}
}

static int OptionOr ( const char *name, int fallback )
{
	Option *o = app->GetOptions ()->GetOption ( (char *) name );
	return o ? o->value : fallback;
}

// ---------------------------------------------------------------------------

bool RiMusic_IsSupportedExtension ( const char *filename )
{
	static const char *exts [] = { "ogg", "mp3", "flac", "wav", "opus", "mod", "xm", "it", "s3m", NULL };
	const char *dot = strrchr ( filename, '.' );
	if ( !dot || !dot [1] ) return false;
	for ( int i = 0; exts [i]; ++i ) {
		const char *a = dot + 1, *b = exts [i];
		while ( *a && *b && tolower ( (unsigned char) *a ) == *b ) { ++a; ++b; }
		if ( !*a && !*b ) return true;
	}
	return false;
}

const char *RiMusic_GetCustomDir ()
{
	if ( customDir.empty () ) {
		customDir = std::string ( app->userpath ) + "music/";
		RiMakeDirectories ( customDir.c_str () );
	}
	return customDir.c_str ();
}

int RiMusic_RescanCustom ()
{
	// Drop everything custom, keep the originals (they were added first)
	std::vector<std::string> originals;
	int n = SgPlaylist_NumSongs ( (char *) RI_MUSIC_PLAYLIST );
	for ( int i = 0; i < n; ++i ) {
		char *song = SgPlaylist_GetSong ( (char *) RI_MUSIC_PLAYLIST, i );
		if ( song && !RiMusic_IsCustom ( song ) ) originals.push_back ( song );
	}

	// Collect files
	std::vector<std::string> found;
	std::error_code ec;
	for ( fs::directory_iterator it ( fs::u8path ( RiMusic_GetCustomDir () ), ec ), end; !ec && it != end; it.increment ( ec ) ) {
		std::error_code ec2;
		if ( !it->is_regular_file ( ec2 ) ) continue;
		std::string name = it->path ().filename ().u8string ();
		if ( !RiMusic_IsSupportedExtension ( name.c_str () ) ) continue;
		found.push_back ( std::string ( CUSTOM_PREFIX ) + customDir + name );
		if ( (int) found.size () >= MAX_CUSTOM_TRACKS ) break;
	}
	std::sort ( found.begin (), found.end () );

	// Rebuild the playlist: originals, then custom tracks
	bool wasplaying = SgPlaylist_IsActive ();
	if ( wasplaying ) SgPlaylist_Stop ();
	SgPlaylist_Clear ( (char *) RI_MUSIC_PLAYLIST );
	for ( size_t i = 0; i < originals.size (); ++i )
		SgPlaylist_AddSong ( (char *) RI_MUSIC_PLAYLIST, (char *) originals [i].c_str () );
	for ( size_t i = 0; i < found.size (); ++i )
		SgPlaylist_AddSong ( (char *) RI_MUSIC_PLAYLIST, (char *) found [i].c_str () );
	ApplyDisabledFlags ();

	if ( wasplaying ) RiMusic_EnsurePlaying ();
	return (int) found.size ();
}

void RiMusic_Initialise ()
{
	LoadPrefs ();
	SgSetMusicGain ( OptionOr ( "sound_musicvolume", 100 ) );
	SgSetSfxGain ( OptionOr ( "sound_effectsvolume", 100 ) );
	SgPlaylist_SetShuffle ( OptionOr ( "sound_shuffle", 0 ) != 0 );
	RiMusic_RescanCustom ();
}

// ---------------------------------------------------------------------------

static void StoreOption ( const char *name, int value )
{
	app->GetOptions ()->SetOptionValue ( (char *) name, value );
}

void RiMusic_SetMusicVolume ( int percent )
{
	percent = std::max ( 0, std::min ( 100, percent ) );
	SgSetMusicGain ( percent );
	StoreOption ( "sound_musicvolume", percent );
}

void RiMusic_SetEffectsVolume ( int percent )
{
	percent = std::max ( 0, std::min ( 100, percent ) );
	SgSetSfxGain ( percent );
	StoreOption ( "sound_effectsvolume", percent );
}

int RiMusic_GetMusicVolume () { return SgGetMusicGain (); }
int RiMusic_GetEffectsVolume () { return SgGetSfxGain (); }

void RiMusic_SetShuffle ( bool enable )
{
	SgPlaylist_SetShuffle ( enable );
	StoreOption ( "sound_shuffle", enable ? 1 : 0 );
}

bool RiMusic_GetShuffle () { return SgPlaylist_GetShuffle (); }

void RiMusic_SetTrackEnabled ( int index, bool enable )
{
	char *song = SgPlaylist_GetSong ( (char *) RI_MUSIC_PLAYLIST, index );
	if ( !song ) return;
	SgPlaylist_SetSongEnabled ( (char *) RI_MUSIC_PLAYLIST, index, enable );
	if ( enable ) disabledSongs.erase ( song );
	else          disabledSongs.insert ( song );
	SavePrefs ();
}

void RiMusic_EnsurePlaying ()
{
	if ( app->GetOptions ()->IsOptionEqualTo ( "sound_musicenabled", 1 ) && !SgPlaylist_IsActive () )
		SgPlaylist_Play ( (char *) RI_MUSIC_PLAYLIST );
}

bool RiMusic_TogglePause ()
{
	if ( !SgIsModPlaying () ) {
		RiMusic_EnsurePlaying ();
		return false;
	}
	SgPauseMod ( !SgIsModPaused () );
	return SgIsModPaused ();
}

bool RiMusic_IsCustom ( const char *song )
{
	return song && strncmp ( song, CUSTOM_PREFIX, strlen ( CUSTOM_PREFIX ) ) == 0;
}

void RiMusic_DisplayName ( const char *song, char *out, size_t outsize )
{
	if ( !outsize ) return;
	out [0] = '\0';
	if ( !song ) return;

	const char *name = song;
	if ( RiMusic_IsCustom ( song ) ) name += strlen ( CUSTOM_PREFIX );
	const char *slash = strrchr ( name, '/' );
	const char *bslash = strrchr ( name, '\\' );
	if ( bslash && ( !slash || bslash > slash ) ) slash = bslash;
	if ( slash ) name = slash + 1;

	snprintf ( out, outsize, "%s", name );
	char *dot = strrchr ( out, '.' );
	if ( dot && dot != out ) *dot = '\0';
}
