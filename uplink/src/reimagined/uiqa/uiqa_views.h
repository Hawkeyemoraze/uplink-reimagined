// ReImagined: the views the UI QA modes visit (docs/reimagined/UIQA.md).
#ifndef REIMAGINED_UIQA_VIEWS_H
#define REIMAGINED_UIQA_VIEWS_H

#include <string>
#include <vector>

enum RiUiQaKind { RIUIQA_K_LOCAL, RIUIQA_K_DOCK, RIUIQA_K_SERVER, RIUIQA_K_MSGBOX, RIUIQA_K_TUTORIAL, RIUIQA_K_TUTORIAL_RECONNECT, RIUIQA_K_DESKTOP };
struct RiUiQaView { std::string name; RiUiQaKind kind; int a; std::string comp; };

// Needs a running game (world and interface). Local screens, dock apps, one server screen of each kind.
void RiUiQaBuildViews ( std::vector<RiUiQaView> &views );
void RiUiQaOpenView ( const RiUiQaView &view );
// Back to a clean desktop: no local screen, no connection, no message box or tutorial question.
void RiUiQaCloseAll ();

#endif
