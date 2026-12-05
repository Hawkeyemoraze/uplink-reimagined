// ReImagined: the F12 screenshot key.
//
// Saves the current frame as <user folder>/screenshots/uplink-YYYYMMDD-HHMMSS[-n].bmp (never overwrites
// a file) and, in a running game, tells the player where it went. The same capture
// (GciSaveScreenshot) is what the demo / smoke screenshots use. Docs: docs/reimagined/POLISH.md.

#ifndef REIMAGINED_SCREENSHOT_H
#define REIMAGINED_SCREENSHOT_H

#include <string>

// Builds a free file name in 'folder' (ends in a separator) for the local time 'when' (time_t).
// Pure; 'exists' decides what is taken. Used by the capture and by the smoke test.
std::string RiScreenshotName ( const std::string &folder, long long when, bool (*exists) ( const std::string & ) );

// Captures the frame. Returns the full path, or "" if it could not be written.
std::string RiTakeScreenshot ();

#endif
