// ReImagined (D2-a): start-up entry point for mods and data-driven content.

#ifdef WIN32
#include <windows.h>
#endif

#include <stdio.h>

#include <string>

#include "reimagined/data/datastartup.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/mods/modloader.h"
#include "reimagined/story/story_game.h"
#include "reimagined/world/worlddata.h"
#include "reimagined/platform/nodialogs.h"

bool RiLoadModsAndGameData ( const char *apppath, const char *userpath )
{
    RiModsMountAll ( apppath, userpath );

    std::string error;
    if ( RiGameDataLoad ( error ) ) {
        RiWorldDataLoad ();          // D2-b: companies, servers, LANs (warnings only)
        RiStoryInit ();              // F-COND, F-MAIL, F-BEATS: contacts and storylines (warnings only)
        return true;
    }

    printf ( "\nAn error occured in Uplink\n%s\n", error.c_str () );
#ifdef WIN32
    std::string message = "An error occured in Uplink.\n\n" + error;
    if ( !RiNoDialogs () ) MessageBoxA ( NULL, message.c_str (), "Uplink Error", MB_ICONEXCLAMATION | MB_OK );
#endif
    return false;
}
