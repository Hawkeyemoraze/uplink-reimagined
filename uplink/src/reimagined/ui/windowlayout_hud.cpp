// ReImagined: "Reset windows" and "Snap lock" entries in the Ops menu. Forgets every remembered tool window
// position (see windowdrag.h), so tools open where the game places them.

#include "stdafx.h"

#include "eclipse.h"

#include "app/opengl_interface.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ui/windowdrag.h"

static void ResetWindowsClick ( Button * )
{
    WindowLayoutReset ();
    create_msgbox ( UT ( "reimagined.ui.layout.title", "Windows" ),
                    UT ( "reimagined.ui.layout.reset", "Window positions reset. Tools open where the game places them from now on." ) );
}

static const RiHudButton kResetWindows = {
    "ri_ui_resetwindows", "Reset windows", "Forget where you dragged tool windows",
    NULL, NULL, NULL,
    0, ResetWindowsClick, NULL, 88
};
RI_REGISTER_HUD_BUTTON ( kResetWindows );

// Snap lock: while dragging, window edges snap to the screen edges and to other windows.
static void SnapLockClick ( Button * )
{
    bool on = !WindowLayoutSnapLock ();
    WindowLayoutSetSnapLock ( on );
    create_msgbox ( UT ( "reimagined.ui.layout.title", "Windows" ),
                    on ? UT ( "reimagined.ui.layout.snap_on", "Snap lock is on: dragged windows snap to the screen edges and to other windows." )
                       : UT ( "reimagined.ui.layout.snap_off", "Snap lock is off: windows go exactly where you drop them." ) );
}

static const RiHudButton kSnapLock = {
    "ri_ui_snaplock", "Snap lock", "Turn snapping of dragged windows on or off",
    NULL, NULL, NULL,
    0, SnapLockClick, NULL, 87
};
RI_REGISTER_HUD_BUTTON ( kSnapLock );
