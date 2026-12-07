// ReImagined (ZephyrOS): the Tools window.
//
// The Tools dock app used to open the classic cascading software menu, which closed itself as soon as a
// program was picked. This is a glass window instead: every program in the gateway's memory, grouped by
// kind, one pill per version. Picking one starts it and the window stays open until its close control is
// used, so several tools can be launched in a row. It is a local screen, so it is movable, resizable and
// part of the layout presets like the other panels.
#ifndef RI_ZEPHYR_ZTOOLS_H
#define RI_ZEPHYR_ZTOOLS_H

#include <string>
#include "interface/localinterface/localinterfacescreen.h"
#include "reimagined/core/ids.h"

#define SCREEN_RI_TOOLS ( RI_LOCALSCREEN_FIRST(RI_SLOT_ZEPHYR) + 0 )

class ToolsInterface : public LocalInterfaceScreen
{
public:
    void Create (); void Remove (); void Update (); bool IsVisible (); int ScreenID ();
};

// What the window lists, one line per program ("prog|kind|name|versions"), then a "screen|..." line.
std::string RiToolsScreenText ();
// Starts program name at version from the window's own code path (what a pill click runs). False if it is not in memory.
bool RiToolsLaunch ( const char *name, float version );
// Opens or closes the window.
void RiToolsScreenShow ( bool open );

#endif
