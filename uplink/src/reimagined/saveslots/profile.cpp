// ReImagined: per-profile A3 state and App hooks. See profile.h.

#include "reimagined/saveslots/profile.h"
#include "reimagined/saveslots/slotfiles.h"
#include "reimagined/core/saveext.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/endgame/endgame.h"        // ReImagined (E5)

#include <ctime>
#include <cstdio>
#include <filesystem>

#include "stdafx.h"
#include "app/app.h"
#include "app/globals.h"
#include "options/options.h"

static bool g_hardcore = false;
static bool g_lastDeathSoft = false;

static void EnsureStats ( const char *userdir )
{
    static bool done = false;
    if ( done ) return;
    done = true;
    RiStatsSetFile ( ( std::string ( userdir ) + "lifetime_stats.txt" ).c_str () );
}

bool RiProfileIsHardcore () { return g_hardcore; }
void RiProfileSetHardcore ( bool hardcore ) { g_hardcore = hardcore; }

// ---- extension chunk -------------------------------------------------------

static void Profile_Reset () { g_hardcore = false; }

static void Profile_Save ( FILE *file )
{
    int v = g_hardcore ? 1 : 0;
    fwrite ( &v, sizeof ( v ), 1, file );
}

static bool Profile_Load ( FILE *file, int /*version*/ )
{
    int v = 0;
    if ( fread ( &v, sizeof ( v ), 1, file ) != 1 ) return false;
    g_hardcore = ( v != 0 );
    return true;
}

RI_REGISTER_SAVE_EXTENSION ( "A3.profile", 1, Profile_Save, Profile_Load, Profile_Reset );

// ---- App hooks -------------------------------------------------------------

void RiSaveGameBefore ( const char *userdir, const char *handle )
{
    namespace fs = std::filesystem;
    std::error_code ec;
    EnsureStats ( userdir );
    const bool firstSave = !fs::exists ( fs::path ( userdir ) / ( std::string ( handle ) + ".usr" ), ec );
    if ( firstSave ) {
        // new profile: latch the login-screen option
        g_hardcore = app->GetOptions ()->GetOption ( "game_hardcore" ) &&
                     app->GetOptions ()->GetOptionValue ( "game_hardcore" ) != 0;
        RiStatAdd ( "a3.profiles_created", 1 );
        if ( g_hardcore ) RiStatAdd ( "a3.hardcore_profiles_created", 1 );
    }
    else if ( !g_hardcore ) {
        // rotating backups of the last good live save (not for hardcore, which has no undo)
        RiBackupMaybe ( userdir, handle, RI_BACKUP_INTERVAL, RI_BACKUP_KEEP, std::time ( NULL ) );
    }
    RiHardcoreMarkWrite ( userdir, handle, g_hardcore );
}

void RiSaveGameAfter ( const char *userdir, const char * /*handle*/ )
{
    EnsureStats ( userdir );
    RiStatAdd ( "a3.saves", 1 );
    RiStatsFlush ();
}

bool RiDeathIsSoft () { return !g_hardcore; }

void RiNoteDeath ( bool soft )
{
    g_lastDeathSoft = soft;
    EnsureStats ( app->userpath );
    RiStatAdd ( soft ? "a3.deaths_normal" : "a3.deaths_hardcore", 1 );
    RiEndgameOnDeath ( soft );                              // ReImagined (E5): a Hardcore death enters the Hall of Agents
    RiStatsFlush ();
}

bool RiLastDeathWasSoft () { return g_lastDeathSoft; }
