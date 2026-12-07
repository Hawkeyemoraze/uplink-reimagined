// ReImagined: visual and interaction QA engine (docs/reimagined/UIQA.md).
//
// Geometry rules run over the live Eclipse button list, so they need no rendered frame and run
// the same on Linux (OpenGL) and Windows (Direct3D 11): the mouse-hit and layout bugs they catch
// do not depend on the renderer. The smoke modes "uitour" (every screen) and "uiinteract"
// (synthetic mouse: drag, resize, hover, click-through) call RiUiQaCheck after every step and
// write a findings report. Findings of severity 1 or 2 that are not in the known list
// (tests/reimagined/uiqa/known.txt) fail the mode.
//
// Rules (rule ids):
//   offscreen    a button sticks out of the screen (clickable ones are the worst)
//   buried       a clickable button whose sample points are all covered by other buttons: unreachable
//   under-shell  a clickable button under the ZephyrOS dock or menu bar
//   spill        a clickable button straddles the edge of a panel frame
//   drag-orphan  after a window drag, part of the window stayed behind
//   drag-lost    after a window drag, the window left the screen or vanished
//   resize-*     resize broke a layout rule
//   hit          a hit test found a different topmost button than expected

#ifndef REIMAGINED_UIQA_H
#define REIMAGINED_UIQA_H

#include <string>
#include <vector>

struct RiUiQaFinding
{
    std::string view;       // where: "tour:gateway", "drag:status->top-left" ...
    std::string rule;
    std::string button;     // button name, digits kept
    std::string detail;
    int         severity;   // 1 = blocker (cannot click it), 2 = major, 3 = minor
};

// Runs the geometry rules for the current screen; returns how many new findings it added.
int  RiUiQaCheck ( const char *view );
// Adds a finding by hand (for rules that need more than the button list).
void RiUiQaNote ( const char *view, const char *rule, const char *button, const char *detail, int severity );
const std::vector<RiUiQaFinding> &RiUiQaFindings ();
// The buttons of a window the harness just dragged somewhere: what it now covers is not "buried" (any desktop
// lets a window be put over another). Empty to clear.
void RiUiQaSetMovedWindow ( const std::vector<std::string> &names );
void RiUiQaClear ();

// Same as EclGetButtonAtCoord but returns "" for nothing.
std::string RiUiQaTopmostAt ( int x, int y );
// True for buttons that take a click (have a mouse-up handler).
bool RiUiQaClickable ( const char *buttonName );
// Screen size in logical pixels.
int  RiUiQaScreenW ();
int  RiUiQaScreenH ();

// Writes the findings as text, worst first; also JSON next to it (path + ".json").
bool RiUiQaWriteReport ( const std::string &path, const std::string &title );
// Findings with severity 1 or 2 that are not listed in the known file. Returns the count and fills `list`.
int  RiUiQaUnknownErrors ( std::string &list );

#endif
