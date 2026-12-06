// ReImagined (C6 opening): starting backgrounds and events used by the day-one story.
#ifndef _included_reimagined_opening_h
#define _included_reimagined_opening_h

#include <string>

#include "reimagined/opening/openingrules.h"

class Button;
class Person;

const RiOpeningData &RiOpeningGetData ();
int RiOpeningChoiceCount ();                         // includes None at index 0
std::string RiOpeningChoiceId ( int index );
int RiOpeningPendingIndex ();
void RiOpeningCyclePending ();
void RiOpeningPanelCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) );
void RiOpeningPanelRemove ();
void RiOpeningRegistrationCreate ( const char *screenSubtitle );   // adds the control to "Create your agent profile" (rows y 230, y 255 is reserved for the starting location)

void RiOpeningOnNewGame ();                          // forget any earlier pending choice; the choice is made on the registration screen and latched by RiOpeningApplyBackground
void RiOpeningApplyBackground ();                    // after the player account and gateway exist
std::string RiOpeningBackground ();                  // saved id, "" for none / old saves
std::string RiOpeningBackgroundTitle ();             // localized, "None" when empty

// Successful player actions. Conditions inspect counters, so actions taken early still count.
void RiOpeningOnBankTransfer ( Person *person, int amount );
void RiOpeningOnSoftwarePurchase ();
void RiOpeningOnHardwarePurchase ();

#endif
