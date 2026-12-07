// ReImagined: bot command "newagent [handle] [background=<id>] [city=<name>]" (docs/reimagined/BOT.md).
// Does what the login screen's New Game plus the registration page do, so a scripted run needs no saved agent:
// new world, register the agent, optional starting background (C6) and gateway city (list: "newagent cities").
#include "stdafx.h"
#include <string.h>
#ifndef _WIN32
#include <strings.h>
#endif
#include <stdlib.h>
#include <string>
#include <vector>
#include "eclipse.h"
#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/scriptlibrary.h"
#include "game/data/data.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "mainmenu/mainmenu.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "reimagined/bot/bot.h"
#include "reimagined/opening/opening.h"

#ifdef _WIN32
#define RI_STRICMP _stricmp
#else
#define RI_STRICMP strcasecmp
#endif

namespace {

static void SetCaption ( const char *name, const char *text )
{
    Button *b = EclGetButton ( (char *) name );
    if ( b ) b->SetCaption ( (char *) text );
}

static std::string BotNewAgent ( const std::string &args )
{
    // tokens: first bare word = handle; background=<id>; city=<name with underscores for spaces>
    std::string handle = "BotAgent", background, city;
    size_t i = 0;
    while ( i < args.size () ) {
        size_t j = args.find ( ' ', i ); if ( j == std::string::npos ) j = args.size ();
        std::string t = args.substr ( i, j - i ); i = j + 1;
        if ( t.empty () ) continue;
        if ( t == "cities" ) {
            std::string out;
            bool def = game && game->GetWorldMapType () == Game::defconworldmap;
            int n = def ? NUM_PHYSICALGATEWAYLOCATIONS_DEFCON : NUM_PHYSICALGATEWAYLOCATIONS;
            for ( int k = 0; k < n; ++k ) { out += def ? PHYSICALGATEWAYLOCATIONS_DEFCON [k].city : PHYSICALGATEWAYLOCATIONS [k].city; out += "\n"; }
            return out;
        }
        if ( t.compare ( 0, 11, "background=" ) == 0 ) background = t.substr ( 11 );
        else if ( t.compare ( 0, 5, "city=" ) == 0 ) { city = t.substr ( 5 ); for ( size_t k = 0; k < city.size (); ++k ) if ( city [k] == '_' ) city [k] = ' '; }
        else handle = t.substr ( 0, 20 );
    }
    if ( !game ) return "error: no game object";
    // A first run (and the start-up of every run) is still setting itself up for a few seconds: the login menu is not up yet, or
    // the first-run intro game has not started. A world made now is replaced by the intro game a moment later, leaving a "NEWAGENT"
    // with no money, so every bot step after it fails. Wait for the menu or the intro game (the caller retries).
    {
        bool menuUp = app && app->GetMainMenu () && app->GetMainMenu ()->InScreen () == MAINMENU_LOGIN && ( EclGetButton ( (char *) "newgame" ) || EclGetButton ( (char *) "newgame_text" ) );
        bool introGame = game->IsRunning () && game->GetWorld () && game->GetWorld ()->GetPlayer () && strcmp ( game->GetWorld ()->GetPlayer ()->handle, "NEWAGENT" ) == 0;
        if ( !menuUp && !introGame && !( game->IsRunning () && game->GetWorld () && game->GetWorld ()->GetPlayer () ) ) return "error: the game is still starting (retry in a moment)";
    }
    if ( game->IsRunning () && game->GetWorld () && game->GetWorld ()->GetPlayer () && strcmp ( game->GetWorld ()->GetPlayer ()->handle, "NEWAGENT" ) != 0 ) return "error: a game is already running (log out to the menu first)";

    { const char *seed = getenv ( "UPLINK_SEED" ); if ( seed && *seed ) srand ( (unsigned) strtoul ( seed, NULL, 10 ) ); }   // a seeded world, so a bot session can be replayed
    ScriptLibrary::RunScript ( 90 );                  // new game, as the login screen does it
    if ( !game->IsRunning () ) return "error: new game did not start";
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 3 );   // "Create your agent profile"
    if ( !EclGetButton ( (char *) "nametext 0 0" ) ) return "error: registration screen did not appear";

    if ( !background.empty () ) {
        int n = RiOpeningChoiceCount (), k = 0;
        while ( k++ < n && RiOpeningChoiceId ( RiOpeningPendingIndex () ) != background ) RiOpeningCyclePending ();
        if ( RiOpeningChoiceId ( RiOpeningPendingIndex () ) != background ) return "error: unknown background " + background;
    }
    SetCaption ( "nametext 0 0", handle.c_str () );
    SetCaption ( "passwordtext 0 0", "bot" );
    SetCaption ( "passwordtext2 0 0", "bot" );
    ScriptLibrary::RunScript ( 33 );                  // the registration Done button
    Player *pl = game->GetWorld ()->GetPlayer ();
    if ( strcmp ( pl->handle, handle.c_str () ) != 0 ) return "error: registration did not complete";

    if ( !city.empty () ) {
        bool def = game->GetWorldMapType () == Game::defconworldmap;
        int n = def ? NUM_PHYSICALGATEWAYLOCATIONS_DEFCON : NUM_PHYSICALGATEWAYLOCATIONS;
        bool found = false;
        for ( int k = 0; k < n && !found; ++k ) {
            const PhysicalGatewayLocation &p = def ? PHYSICALGATEWAYLOCATIONS_DEFCON [k] : PHYSICALGATEWAYLOCATIONS [k];
            if ( RI_STRICMP ( p.city, city.c_str () ) == 0 ) { pl->GetLocalHost ()->SetPLocation ( p.x, p.y ); found = true; }
        }
        if ( !found ) return "error: unknown city " + city + " (agent created; see newagent cities)";
    }
    return "ok handle=" + handle + " background=" + ( background.empty () ? "none" : background ) + " city=" + ( city.empty () ? "default" : city );
}

struct NewAgentRegistrar { NewAgentRegistrar () { RiBotRegisterCommand ( "newagent", BotNewAgent ); } };
static NewAgentRegistrar g_newAgent;

} // namespace
