#ifndef _included_reimagined_rivals_interface_h
#define _included_reimagined_rivals_interface_h
#include <string>
#include "interface/localinterface/localinterfacescreen.h"

// ReImagined: the Rivals screen, a ZephyrOS window (opened from the Missions dock menu or Utilities > Rivals).
// Each rival's goal as far as the player has learned it, the trails they left and where they lead (Follow),
// and the frames planted against the player. Design: docs/reimagined/RIVALGOALS.md, "Rivals screen".
class RivalsInterface : public LocalInterfaceScreen
{
public:
    void Create (); void Remove (); void Update (); bool IsVisible (); int ScreenID ();
};

// What the screen shows, one line per row (bot "rivals screen", smoke checks). Works with the screen closed.
std::string RiRivalsScreenText ();
// Opens or closes the screen.
void RiRivalsScreenShow ( bool open );
#endif
