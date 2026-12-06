// ReImagined (GW-11): one blue palette for the glass themes.
//
// Every blue the Glasswire look draws comes from this short ramp, so screens
// cannot drift apart. A theme sets the ramp in theme.txt with colour lines named
// Pal<Token> (PalBase, PalCore, ...); missing ones fall back to the approved
// Glasswire Classic mockup values below. The classic theme (no glass buttons)
// keeps each screen's original colour, passed by the caller.
//
//   Base        #000108  screen background
//   Track       #00041E  dark wells: bar tracks, off cells, input boxes
//   GlassBottom #060C3C  dark end of glass panels
//   GlassTop    #182C96  light end of glass panels
//   Deep        #0A1690  button bottom, resting fills
//   Core        #2A48E0  button top, highlighted fills, bar start
//   Accent      #5A82FF  glow, live elements, background map dots
//   Edge        #7C96FF  1 px borders
//   Light       #9DB2FF  bar end, clicked fills, lit cells
//   Text        #E8EDFF  body text
//   Dim         #C5D0FF  secondary text
//   Link        #9DB2FF  GW-12: links and selectable addresses (blue in every look)

#ifndef RI_UI_THEMEPALETTE_H
#define RI_UI_THEMEPALETTE_H

#include "reimagined/ui/themedraw.h"

enum RiPalToken {
    RI_PAL_BASE, RI_PAL_TRACK, RI_PAL_GLASSBOTTOM, RI_PAL_GLASSTOP,
    RI_PAL_DEEP, RI_PAL_CORE, RI_PAL_ACCENT, RI_PAL_EDGE, RI_PAL_LIGHT,
    RI_PAL_TEXT, RI_PAL_DIM, RI_PAL_LINK,
    RI_PAL_COUNT
};

// The token's colour from the current theme (or the mockup default).
RiRGB RiPal ( RiPalToken token );

// The theme.txt name of a token ("PalCore", ...).
const char *RiPalName ( RiPalToken token );

// glColor4f with the token's colour when the theme has glass buttons, else with
// the classic colour (r, g, b) the screen always used.
void RiPalColour ( RiPalToken token, float alpha, float r, float g, float b );

// ReImagined (GW-11): the screen background behind everything, as in the mockup:
// the Base colour with two soft blue glows and a faint dotted world map. Draws
// the part inside the rectangle (so partial clears line up) and returns true;
// returns false without glass buttons so the caller draws its flat colour.
bool RiDrawThemeBackdrop ( int x, int y, int w, int h );

// ReImagined (GW-11): with glass buttons, makes the near-black surround of a
// picture button transparent (flood from the edges, soft fringe) and draws it
// blended, so art made for a black screen (the menu logo) sits on the backdrop
// without a box. Does nothing in the classic theme.
void RiGlassKeyOutBlack ( const char *buttonName );

#endif
