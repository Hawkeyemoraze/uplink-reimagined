// ReImagined (ZephyrOS): the frosted-glass window behind every remote (server) screen.
//
// RemoteInterface::RunScreen creates one button at the back of the stack that draws glass around the remote
// screen's current box (WindowLayoutRemoteBox), so the BBS, file servers, logs, menus and the rest all sit in a
// window like the Gateway screens, and it follows the screen when it is moved or resized. Inert without a glass theme.
#ifndef _included_reimagined_remoteglass_h
#define _included_reimagined_remoteglass_h

void RiRemoteGlassCreate ();
void RiRemoteGlassRemove ();

// For rows that must be dimmed but readable: the grey of a locked row (alpha 1). False on a classic theme.
bool RiRemoteLockedColour ();

// True while the glass window is behind the remote screen (rows then skip clearing the backdrop).
bool RiRemoteGlassActive ();

// The glass reaches this far past the server screen's buttons (its padding plus a gap to the screen edge and the
// menu bar strip); the window keeps that much clear when it is moved or kept on screen. 0 when no glass is drawn.
int  RiRemoteGlassMargin ();
int  RiRemoteGlassMarginY ();   // the same above and below (a strip for the window controls)
// The glass rectangle around the server screen on show, before it is cut to fit the screen (false: none drawn)
bool RiRemoteGlassRect ( int &l, int &t, int &r, int &b );

#endif
