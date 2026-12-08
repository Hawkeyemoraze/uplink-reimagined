// ReImagined (ZephyrOS): glass look for the Gateway / link list screens.
//
// With a glass theme the link screens get a frosted-glass window behind their title and rows (it follows the
// screen when it is moved or resized), and the rows, delete and map buttons are drawn as glass instead of
// dark strips and pixel bitmaps. All calls return false / do nothing with a classic theme.

#ifndef RI_UI_LINKSWINDOW_H
#define RI_UI_LINKSWINDOW_H

class Button;

void RiLinksPanelCreate ();
void RiLinksPanelRemove ();

// The glass window around the link screen on show (false: none drawn)
bool RiLinksWindowRect ( int &x, int &y, int &w, int &h );

// True with a glass theme: the screen's own rows must not clear the background (that would punch holes in the panel).
bool RiLinksGlass ();

// One link row: ip text, computer name, row index (zebra), hover.
bool RiLinksDrawRow ( Button *button, int index, const char *ip, const char *name, bool highlighted );
// The delete (x) button; the map button (state: 0 hidden, 1 shown, 2 coloured).
bool RiLinksDrawDelete ( Button *button, bool highlighted, bool clicked );
bool RiLinksDrawShow ( Button *button, int state, bool highlighted );

#endif
