// ReImagined (software balance): highest owned version of a program.

#include <string.h>

#include "stdafx.h"
#include "app/globals.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/computer/databank.h"

#include "reimagined/taskmanager/softwarerules.h"

float RiOwnedToolVersion ( const char *name )
{
    if ( !name || !game || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return 0.0f;
    DataBank &db = game->GetWorld ()->GetPlayer ()->gateway.databank;
    float best = 0.0f;
    for ( int i = 0; i < db.GetDataSize (); ++i ) {
        Data *d = db.GetDataFile ( i );
        if ( d && d->TYPE == DATATYPE_PROGRAM && strcmp ( d->title, name ) == 0 && d->version > best ) best = d->version;
    }
    return best;
}
