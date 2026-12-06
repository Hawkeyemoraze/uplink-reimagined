// ReImagined (ZephyrOS, phase 1b): hi-res app icons.
//
// The art is drawn by tools/art/zephyr_icons.py and ships as 256 x 256 RGBA TIFFs in
// the theme folder (uplink/content/glasswire/zephyr/<name>.tif). Each is uploaded once
// as a mipmapped GL texture and drawn as a textured quad at any size, so a dock tile
// is sharp from its resting 40 px up to a magnified tile at 4x render scale. When a
// file is missing or cannot be loaded, the caller falls back to the vector icon
// (zdraw.h), so a theme without the art still works.

#ifndef RI_ZEPHYR_ZICONS_H
#define RI_ZEPHYR_ZICONS_H

#include "reimagined/zephyr/zlayout.h"

// Draws the icon art "zephyr/<name>.tif" filling r (alpha 0..1). False if there is no art.
bool ZIconDrawArt ( const char *name, const ZRect &r, float alpha );

// True when "zephyr/<name>.tif" loaded (loads it on first use).
bool ZIconHasArt  ( const char *name );

// Forgets every texture (theme change, GL context lost); they reload on next use.
void ZIconsReset  ();

#endif
