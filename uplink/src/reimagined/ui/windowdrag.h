// ReImagined (A8): window behaviour for the tool windows of the task manager.
//
// A tool window (Password Breaker, Log Deleter, Trace Tracker ...) is a handful of
// Eclipse buttons that belong together. In the Dev CD it only came to the front,
// and could only be moved, by picking it up with a click on its border, which
// glues it to the mouse pointer. Now:
//
//   - a click anywhere inside a tool window brings the whole window to the front;
//   - holding the mouse button and moving drags the window from any part of it
//     that is not a text field, scroll bar or other press-driven control;
//   - a plain click still does what it always did (close, pick up as the
//     program to use on a target, and so on).
//
// app/opengl.cpp calls these from its mouse handlers.

#ifndef _included_reimagined_windowdrag_h
#define _included_reimagined_windowdrag_h

#include <string>
#include <vector>

// Left button went down on this button (NULL: on no button). Brings its window to the front and
// gets ready for a drag.
void WindowDragMouseDown ( char *buttonname, int x, int y );

// The mouse moved (button held or not).
void WindowDragMouseMove ( int x, int y );

// Left button released. Returns true if the window was dragged, in which case
// the release must not be treated as a click on the button under the mouse.
bool WindowDragMouseUp ();

// True while a window is being dragged
bool WindowDragInProgress ();

// For bots and smoke checks. The pointer shape (GCI_CURSOR_*) over (x, y) with no button down.
int WindowDragCursorAt ( int x, int y );
// Panel 0 (the sidebar screen) or 1 (the remote screen) on show now: its layout key, the box the
// player sees (its buttons on screen plus the frame drawn around them), and whether it lays itself
// out (WindowLayoutPanelBox). False when that panel is not on show.
bool WindowLayoutPanelInfo ( int which, std::string &key, int &x, int &y, int &w, int &h, bool &native );
// How far the panel is from where its screen built it (moved, or kept clear of the menu bar and dock)
bool WindowLayoutPanelOffset ( int which, int &dx, int &dy );
// The buttons of that panel on show now (not its grips)
bool WindowLayoutPanelMembers ( int which, std::vector<std::string> &names );

// Remembered window positions: a tool window dragged by the player comes back at the same
// offset next time it opens (kept per kind of tool in windowlayout.txt). Apply is called once
// the tool has found its target and placed itself; Reset forgets every offset and puts the panels on show back.
void WindowLayoutApply ( int pid );
void WindowLayoutReset ();

// The main panels (the sidebar screens) can be dragged too, remembered per screen. "Snap lock" makes edges snap to the screen and to
// other windows while dragging; it is stored in windowlayout.txt.
void WindowLayoutPanelBegin ();					// just before the screen's Create
void WindowLayoutApplyPanel ( int screencode );	// just after it
//
// Panels can also be resized: a corner grip (bottom-left and bottom-right) or a press within a few
// pixels of an edge drags that edge. How each button follows comes from data/layout/*.json, else
// "auto": across, buttons near an edge follow it and the middle stretches; down, tall parts take the
// extra height and the rest keeps its spacing. The panel's whole box is remembered as "panel_<screen> dx dy dw dh" (older files that
// only have "dx dy" still load). A panel is never narrower than it was built, nor shorter than its lists and
// text areas allow (a list screen: down to 55%, with fewer rows); a native panel (WindowLayoutPanelBox) has its
// own minimum. Buttons with no size at the screen's origin are markers: never moved, not part of the box.
//
// The remote screen (the connected server's screen) is a second panel with the same behaviour, kept
// per kind of screen ("remote_<kind>"): RemoteInterface::RunScreen calls these around Create.
void WindowLayoutRemoteBegin ( int screenkind );		// object id, or 1000 + type for generic screens
void WindowLayoutApplyRemote ( int screenkind );
// For list screens: how many rows to show, baserows plus as many as the player's resize of this kind
// of remote screen adds (never fewer than 3). Call it wherever the screen used its fixed row count;
// a screen that does is built again at its new size when a resize ends.
int WindowLayoutRemoteRows ( int baserows, int rowheight );
// The remote screen's box now (false when none is on show).
bool WindowLayoutRemoteBox ( int &x, int &y, int &w, int &h );
//
// A screen that lays itself out at any size (a "native" panel, local or remote) calls this from its
// Create with the box it takes by default and the smallest box it works in. It gets back the box the
// player gave it: moved, resized, no smaller than the minimum, wholly on screen. Lay everything out
// inside it, including rows added later. Such a screen is never stretched: it is built again in its
// new box while an edge is dragged, and after a move or a nudge.
void WindowLayoutPanelBox ( int &x, int &y, int &w, int &h, int minw, int minh );
//
// Buttons a moved or resized (not native) panel's screen makes after it was built, or builds again,
// are put where the panel has them now, the same way as its first buttons (WindowLayoutToolsTick).
//
// A strip at the top of the screen kept clear, e.g. for a menu bar (0 = none, at most 200). Windows,
// panels and remote screens never go above it: they are placed below it when built, dragging and
// resizing stop at it and snap to it. Panels on show move down at once. Not saved.
void WindowLayoutSetReservedTop ( int px );
int  WindowLayoutReservedTop ();
//
// The same at the bottom of the screen, e.g. for a dock: windows never slide under it when moved,
// stretched or built, and panels on show move up at once. Not saved.
void WindowLayoutSetReservedBottom ( int px );
int  WindowLayoutReservedBottom ();
//
// A remote screen that draws a frame around its buttons (a glass window) says how wide, from its
// Create: the frame grabs the window like its title bar does, its outer edge resizes it, and it stays
// on screen with the window. Every RemoteBegin forgets it.
void WindowLayoutSetRemoteFrame ( int marginx, int marginy );
//
// Every drag, nudge and remembered position keeps a window wholly on screen: Eclipse draws no button
// left of or above the screen's edge, so a window half off screen would lose those parts. A press on
// empty space inside a window's frame picks the window up, and every mouse move sets the system
// pointer's shape (GciSetCursorShape): resize arrows on edges and grips, the move pointer on title
// bars, a text beam in text fields, a hand on anything that clicks.
//
// Layout edit mode (Ops > Edit layout): the last window pressed is selected, and the arrow keys
// nudge it one pixel (ten with Shift); every nudge is remembered like a drag. Presets keep whole
// layouts in numbered slots (windowlayout_<slot>.txt); loading one rebuilds the screens on show.
bool WindowLayoutEditMode ();
void WindowLayoutSetEditMode ( bool on );
bool WindowLayoutSelection ( std::string &label, int &x, int &y, int &w, int &h );	// false: nothing selected
bool WindowLayoutNudge ( int dx, int dy );
bool WindowLayoutNudgeKey ( int key, bool big );	// arrow keys; true if the key was used
bool WindowLayoutSavePreset ( int slot );			// slot 1..9
bool WindowLayoutLoadPreset ( int slot );
bool WindowLayoutHasPreset ( int slot );
//
// Tool windows resize by a grip in their bottom-right corner (or their right and bottom edges); the
// tool keeps drawing in its own sizes and is scaled into the window's size every frame. The size is
// remembered per kind of tool like its position. Called once a frame from the feature tick.
void WindowLayoutToolsTick ();
bool WindowLayoutSnapLock ();
void WindowLayoutSetSnapLock ( bool on );

#endif
