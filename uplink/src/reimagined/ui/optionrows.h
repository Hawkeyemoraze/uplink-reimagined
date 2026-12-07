// ReImagined: layout and captions for the rows of the options screens (graphics, game, sound ...).
//
// The classic screens stack one row per option upwards from the bottom right; with the options features have
// added the stack ran off the top of the screen, and the rows showed raw ids ("softwaremouse"). Rows now go
// into as many columns as the screen height needs, and the caption is a human name (UT key
// "options.caption.<option name>"; ids without an entry get their words capitalised).
#ifndef _included_reimagined_optionrows_h
#define _included_reimagined_optionrows_h

// Caption of option "<group>_<id>" (full option name), written to out (NUL terminated).
void RiOptionCaption ( const char *optionName, char *out, int size );

// Where row i of n goes: x of its name button, x of its value box, y, and where the title goes (y above the tallest column).
struct RiOptionRowPos { int nameX, valueX, y, titleX, titleY; };
RiOptionRowPos RiOptionRowAt ( int i, int n, int screenW, int screenH );

#endif
