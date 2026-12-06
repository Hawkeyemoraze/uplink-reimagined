// ReImagined (ZephyrOS): the "connecting to the gateway" start animation in glass.
//
// The first-time start and the disconnect animations (ScriptLibrary scripts 31 and 34) used low-res
// bitmaps with baked-in labels and a flag logo. With a glass theme the nodes (your PC, the key, the
// lock, the public access server, the gateway) are drawn here as original vector glass icons, each in a
// fixed accent, with smooth text labels and anti-aliased glowing links. Classic themes keep the bitmaps.

#ifndef RI_UI_STARTDRAW_H
#define RI_UI_STARTDRAW_H

class Button;

// Replaces button_assignbitmap for the start_* buttons: a glass node (draw callback) with a glass theme,
// the bitmap otherwise. name is one of start_localhost, start_key, start_lock, start_target, start_target2.
void RiStartNodeDraw ( Button *button, bool highlighted, bool clicked );
void RiStartAssign ( char *name, char *bitmapIfClassic );

// For ScriptLibrary::DrawConnection: draws the link glowing and returns true with a glass theme.
bool RiStartLinkDraw ( Button *button );

// The nodes of the connecting animation at their final places, as the start script builds them. Used by the
// smoke mode "startscreen"; returns false if they were already there. RiStartDemoClear removes them.
bool RiStartDemoBuild ();
void RiStartDemoClear ();

#endif
