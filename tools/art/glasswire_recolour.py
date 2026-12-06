#!/usr/bin/env python3
# ReImagined (GW-12): recolours the Glasswire theme's blue art (buttons, HUD
# icons, world maps) onto the slate ramp of the GW-12 look.
#
# Blue-dominant pixels are mapped by brightness onto the slate ramp below and
# blended by how blue they are, so white glyphs, teal bullets and anti-aliased
# edges keep their own colour. Runs once over the theme folder; running it
# again changes nothing (slate is not blue-dominant).
#
#   python3 tools/art/glasswire_recolour.py [--dir uplink/content/glasswire]
#
# Needs Pillow and numpy.

import argparse
import os
import sys

import numpy as np
from PIL import Image

# (brightness, colour) stops; brightness is 0.30 R + 0.59 G + 0.11 B in 0..1.
RAMP = [
    (0.00, (0x08, 0x0E, 0x11)),
    (0.07, (0x0D, 0x16, 0x1A)),   # map sea
    (0.12, (0x14, 0x1E, 0x23)),   # button bottom
    (0.30, (0x22, 0x32, 0x3A)),   # button top
    (0.48, (0x2F, 0x44, 0x4C)),   # map land
    (0.62, (0x4A, 0x64, 0x70)),   # borders
    (0.75, (0x7E, 0x96, 0xA0)),
    (1.00, (0xE5, 0xEC, 0xEF)),
]


def ramp(lum):
    xs = np.array([s[0] for s in RAMP])
    out = np.empty(lum.shape + (3,), dtype=np.float32)
    for c in range(3):
        out[..., c] = np.interp(lum, xs, np.array([s[1][c] for s in RAMP], dtype=np.float32))
    return out


def recolour(path):
    im = Image.open(path)
    mode = im.mode
    rgb = np.asarray(im.convert("RGB")).astype(np.float32)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    blueness = np.clip((b - np.maximum(r, g) - 20.0) / 80.0, 0.0, 1.0)[..., None]
    if blueness.max() <= 0.0:
        return False
    lum = (0.30 * r + 0.59 * g + 0.11 * b) / 255.0
    out = rgb * (1.0 - blueness) + ramp(lum) * blueness
    res = Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGB")
    if mode == "RGBA":
        res.putalpha(im.getchannel("A"))
    res.save(path, format="TIFF")
    return True


def darken_map(path, keep=0.45):
    """GW-13: pull the land of a world map towards the sea colour (run once)."""
    im = Image.open(path)
    rgb = np.asarray(im.convert("RGB")).astype(np.float32)
    sea = np.median(rgb.reshape(-1, 3), axis=0)
    out = sea + (rgb - sea) * keep
    Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGB").save(path, format="TIFF")


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, "..", ".."))
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", default=os.path.join(root, "uplink", "content", "glasswire"))
    ap.add_argument("--darken-maps", action="store_true",
                    help="GW-13, once only: darken the land of worldmaplarge/worldmapsmall")
    args = ap.parse_args()
    if args.darken_maps:
        for f in ("worldmaplarge.tif", "worldmapsmall.tif"):
            darken_map(os.path.join(args.dir, f))
        print("darkened the world maps in %s" % args.dir)
        return 0
    n = 0
    for dirpath, _, files in os.walk(args.dir):
        for f in files:
            if f.lower().endswith(".tif") and recolour(os.path.join(dirpath, f)):
                n += 1
    print("recoloured %d images in %s" % (n, args.dir))
    return 0


if __name__ == "__main__":
    sys.exit(main())
