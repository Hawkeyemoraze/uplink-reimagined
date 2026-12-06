// ReImagined (layout system, phase 1): demo script for resized sidebar panels (see smoketest/demo.h).
//
//   RI_DEMO=layout tools/ci/smoke-linux.sh build/linux/bin build/smoke demo
//
// Each step opens a panel, drags its bottom-left grip out to make it wider and taller through the
// real drag handlers, and takes a screenshot. The last step forgets the layout again.

#include <string.h>

#include "eclipse.h"

#include "interface/localinterface/localinterface.h"

#include "reimagined/ui/windowdrag.h"
#include "reimagined/smoketest/demo.h"

namespace {

const RiDemoStep kSteps [] = {
    { SCREEN_STATUS,  "grow",  1, "status" },
    { SCREEN_HW,      "grow",  1, "hardware" },
    { SCREEN_MEMORY,  "grow",  1, "memory" },
    { SCREEN_FINANCE, "grow",  1, "finance" },
    { SCREEN_STATUS,  "shrink", 1, "status-small" },
    { SCREEN_NONE,    "reset", 0, "reset" },
};

bool Show ( int screen, const char *page, std::string &error )
{
    if ( page && strcmp ( page, "reset" ) == 0 ) { WindowLayoutReset (); return true; }
    Button *grip = EclGetButton ( (char *) "riwin_grip_l" );
    if ( !grip ) { error = "the panel has no resize grip"; return false; }
    int x = grip->x + grip->width / 2, y = grip->y + grip->height / 2;
    bool grow = page && strcmp ( page, "grow" ) == 0;
    int tx = grow ? x - 160 : x + 300, ty = grow ? y + 60 : y - 300;
    WindowDragMouseDown ( grip->name, x, y );
    WindowDragMouseMove ( ( x + tx ) / 2, ( y + ty ) / 2 );
    WindowDragMouseMove ( tx, ty );
    WindowDragMouseUp ();
    return true;
}

const RiDemoScript kScript = { "layout", "sidebar panels resized by their corner grip", NULL, Show, kSteps, 6 };
RI_REGISTER_DEMO ( kScript );

} // namespace
