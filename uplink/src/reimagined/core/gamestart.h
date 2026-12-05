// ReImagined (balance playtest): true while Game::NewGame runs the world up to the start date
// (vanilla runs it day by day from about a month before, so the BBS has work on day one).
// Features that mail the player skip that stretch: a new agent used to log in to a pile of
// digests and rival taunts dated before the agent existed.

#ifndef _included_reimagined_gamestart_h
#define _included_reimagined_gamestart_h

#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/date.h"

inline bool RiBeforeGameStart ()
{
    if ( !game || !game->GetWorld () ) return false;
    Date start;
    start.SetDate ( GAME_START_DATE );
    return game->GetWorld ()->date.Before ( &start );
}

#endif
