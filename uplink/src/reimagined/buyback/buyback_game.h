// ReImagined: data buy-back in the game (rules: buybackrules.h, doc: docs/reimagined/BUYBACK.md)
//
// After a "destroy file" contract, if the player still holds a copy, the victim's recovery desk
// can be mailed (recovery@<company>.net) and the data sold back. See buybackrules.h.
#ifndef _included_reimagined_buyback_game_h
#define _included_reimagined_buyback_game_h

#include <string>

#include "reimagined/core/ids.h"

#define RI_NOTIFY_BUYBACK_TICK  ( RI_NOTIFYTYPE_FIRST ( RI_SLOT_BUYBACK ) + 0 )

class Message;

// Hook in Message::Send. True when the mail was the player's to a recovery desk and was taken (deleted).
bool RiBuybackOnSend ( Message *msg );

// The recovery desk address for a company ("recovery@acmecorp.net").
std::string RiBuybackAddress ( const char *company );

// Hourly: replies, payments, expiry. Safe at any time.
void RiBuybackTick ();

#endif
