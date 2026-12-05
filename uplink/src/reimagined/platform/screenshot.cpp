// ReImagined: the F12 screenshot key. See screenshot.h.

#include "stdafx.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <string>

#include "app/app.h"
#include "app/globals.h"
#include "gucci.h"
#include "game/game.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/localization/localization.h"
#include "reimagined/platform/screenshot.h"
#include "reimagined/platform/userpaths.h"

static bool FileExists ( const std::string &path )
{
    FILE *f = fopen ( path.c_str (), "rb" );
    if ( !f ) return false;
    fclose ( f );
    return true;
}

std::string RiScreenshotName ( const std::string &folder, long long when, bool (*exists) ( const std::string & ) )
{
    time_t t = (time_t) when;
    struct tm local;
#ifdef _WIN32
    localtime_s ( &local, &t );
#else
    localtime_r ( &t, &local );
#endif
    char stamp [64];
    strftime ( stamp, sizeof ( stamp ), "uplink-%Y%m%d-%H%M%S", &local );
    std::string name = folder + stamp + ".bmp";
    for ( int n = 2; exists && exists ( name ) && n < 1000; ++n ) {
        char suffix [16];
        snprintf ( suffix, sizeof ( suffix ), "-%d", n );
        name = folder + stamp + suffix + ".bmp";
    }
    return name;
}

std::string RiTakeScreenshot ()
{
    if ( !app ) return "";
    std::string folder = std::string ( app->userpath ) + "screenshots/";
    if ( !RiMakeDirectories ( folder.c_str () ) ) return "";

    std::string path = RiScreenshotName ( folder, (long long) time ( NULL ), FileExists );
    GciSaveScreenshot ( path.c_str () );
    if ( !FileExists ( path ) ) return "";

    if ( game && game->IsRunning () ) {
        char text [700];
        UtFormat ( text, sizeof ( text ), UT ( "reimagined.screenshot.saved", "screenshot saved: {1}" ), path.c_str () );
        RiDaemonSay ( "screenshot", text );
    }
    return path;
}
