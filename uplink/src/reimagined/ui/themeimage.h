// ReImagined (GW-9): hi-res theme images.
//
// A theme can ship, next to an image such as glasswire/hud/email.tif, larger
// copies named email@2x.tif, email@3x.tif, email@4x.tif (2, 3, 4 pixels per
// logical pixel). When the scene is rendered at k times the logical size
// (sharp scaling, GciGetRenderScale), the copy for k is used (else the nearest
// larger one, else the nearest smaller one) and drawn at the normal logical
// size, so icons stay crisp instead of being pixel-doubled. Without copies, or
// at k = 1, the normal file is loaded exactly as before.

#ifndef RI_UI_THEMEIMAGE_H
#define RI_UI_THEMEIMAGE_H

class Image;

// Loads fullfilename (as returned by Options::ThemeFilename, e.g.
// "glasswire/hud/email.tif" or "graphics/hud/email.tif") into image, or a
// hi-res copy of it from the theme folder.
void RiLoadThemeTIF ( Image *image, const char *fullfilename );

// Pure helper (unit testable): "a/b.tif", 2 -> "a/b@2x.tif". False if no room
// or no extension.
bool RiHiResName ( const char *name, int density, char *out, int outsize );

#endif
