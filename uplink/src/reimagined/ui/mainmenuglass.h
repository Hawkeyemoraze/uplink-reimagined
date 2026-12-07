// ReImagined (ZephyrOS): a frosted-glass card behind the main menu screens (login, options, saves ...).
//
// With a glass theme the title screen has the gradient desktop but its text and buttons used to sit directly on
// it. The card is one button at the back of the stack; every frame it fits itself around the menu's buttons
// (the logo and the version line stay outside) and draws glass, so each menu screen gets a window of the right
// size without knowing about it. Inert on a classic theme.
#ifndef _included_reimagined_mainmenuglass_h
#define _included_reimagined_mainmenuglass_h

void RiMainMenuGlassCreate ();
void RiMainMenuGlassRemove ();

#endif
