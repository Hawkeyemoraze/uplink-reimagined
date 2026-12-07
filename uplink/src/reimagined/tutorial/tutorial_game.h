// ReImagined (C6-b): the interactive tutorial in the running game. Data and runner rules: tutorialrules.h.
//
// Chapters are data (data/tutorial/*.json). A step names a control to highlight and a F-COND
// condition; the runner polls it every half second and moves on when it holds. The panel
// (tutorial_panel.cpp) shows the text with Skip step, Show me and Chapters buttons.
//
// Extra conditions registered here:
//   { "route_length": { "min": 3 } }                       servers on the current route, gateway not counted
//   { "local_screen": "notes" }                            a local screen is open ("map", "notes", "manual", ...)
//   { "since_step": { "stat": "a4.routes_saved", "min": 1 } }   a lifetime counter grew by this much since the step began
//
// Hooks (one line each in original files): app/opengl.cpp after EclDrawAllButtons: RiTutHighlightDraw ().

#ifndef _included_reimagined_tutorial_game_h
#define _included_reimagined_tutorial_game_h

#include <string>

#include "reimagined/tutorial/tutorialrules.h"

const RiTutData     &RiTutGetData ();           // data/tutorial, loaded on first use
const RiTutProgress &RiTutGetProgress ();

bool RiTutStartChapter ( const char *id );      // false if unknown
void RiTutSkipStep ();
void RiTutShowMe ();                            // opens the step's screen if it names one
void RiTutStopChapter ();
void RiTutAskLater ();                          // "Later": do not ask again for this agent
void RiTutClassic ();                           // "Classic tutorial": the original Tutorial program
bool RiTutRunning ();
const RiTutStep *RiTutCurrentStep ();

// Call from the screens after anything changed.
void RiTutPanelRefresh ();
// Draws the pulsing border around the control of the running step. Called after Eclipse drew its buttons.
void RiTutHighlightDraw ();
std::string RiTutExpandHighlight ( const std::string &pattern );     // {ip:Server Name} -> its address
// The question for a new agent: Yes / Later / Classic.
void RiTutAskCreate ();
void RiTutKeepInFront ();                   // the question stays above screens opened later
void RiTutAskRemove ();

#endif
