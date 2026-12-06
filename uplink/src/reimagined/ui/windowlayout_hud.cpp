// ReImagined: "Reset windows" entry in the Ops menu. Forgets every remembered tool window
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
