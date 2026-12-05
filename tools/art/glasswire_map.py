#!/usr/bin/env python3
# ReImagined (GW-9): draws the Glasswire theme's world maps from public-domain data.
#
# Land shapes come from Natural Earth (naturalearthdata.com, public domain),
# 1:50m land polygons, downloaded once into a cache folder. No original map art
# is used. A thin-plate-spline warp from (longitude, latitude) to the game's
# 594 x 315 map space is fitted to landmarks: the eight gateway cities in
# uplink/content/data/gatewaylocations/base.json plus coastline points, so the
# drawn land lines up with where the game puts cities and servers.
#
#   python3 tools/art/glasswire_map.py               # writes uplink/content/glasswire/
#   python3 tools/art/glasswire_map.py --preview x.png
#
# Needs Pillow, numpy and scipy.

import argparse
import json
import os
import sys
import urllib.request

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
from scipy.interpolate import RBFInterpolator

NE_URL = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_land.geojson"
VW, VH = 594, 315          # VIRTUAL_WIDTH / VIRTUAL_HEIGHT in world/vlocation.h

# name, map x, map y, longitude, latitude
LANDMARKS = [
    ("London", 282, 69, -0.13, 51.5),
    ("Tokyo", 514, 104, 139.7, 35.7),
    ("Los Angeles", 91, 125, -118.2, 34.05),
    ("New York", 171, 98, -74.0, 40.7),
    ("Chicago", 138, 88, -87.6, 41.9),
    ("Moscow", 331, 70, 37.6, 55.75),
    ("Hong Kong", 485, 133, 114.2, 22.3),
    ("Sydney", 547, 244, 151.2, -33.9),
    ("Cape Horn", 185, 300, -67.3, -55.9),
    ("Cabo Branco", 232, 202, -34.8, -7.1),
    ("Florida", 150, 142, -80.9, 25.1),
    ("Alaska west", 36, 79, -168.0, 65.6),
    ("Newfoundland", 204, 90, -53.0, 47.5),
    ("Gibraltar", 270, 103, -5.6, 36.0),
    ("Dakar", 263, 142, -17.5, 14.7),
    ("Cape Agulhas", 320, 258, 20.0, -34.8),
    ("Cape Guardafui", 374, 160, 51.3, 11.8),
    ("Kanyakumari", 425, 165, 77.5, 8.1),
    ("Singapore", 470, 176, 103.8, 1.3),
    ("Cape York", 540, 207, 142.5, -10.7),
    ("Steep Point", 485, 240, 113.2, -26.0),
    ("Panama", 150, 170, -79.5, 9.0),
    ("Lima", 153, 213, -77.0, -12.0),
    ("Iceland", 260, 52, -19.0, 65.0),
]

# Far from the landmarks the warp follows this global fit (lon linear, lat cubic),
# so the edges of the map stay sane.
A, B, C1, C2, C3, D = 1.68096643, 291.103565, -169.437273, 4.18559942e-04, -39.1415713, 188.282655

# Colours from the B+ "Glasswire Classic" mockup.
SEA_TOP = (0x0A, 0x1C, 0x9A)
SEA_BOTTOM = (0x03, 0x0A, 0x4A)
LAND_TOP = (0x7F, 0xA6, 0xF0)
LAND_BOTTOM = (0x3F, 0x6F, 0xD8)
COAST = (0xC8, 0xD8, 0xFF)
GRID = (0x5A, 0x78, 0xE0)


def warp_function():
    G = [(lon, lat) for _, _, _, lon, lat in LANDMARKS]
    P = [(x, y) for _, x, y, _, _ in LANDMARKS]
    extra = [(lon, lat) for lon in (-180, -90, 0, 90, 180) for lat in (-80, 85)]
    extra += [(s, lat) for lat in (-60, -30, 0, 30, 60) for s in (-180, 180)]
    for lon, lat in extra:
        t = lat / 90.0
        G.append((lon, lat))
        P.append((A * lon + B, D + C1 * t + C2 * t * t + C3 * t ** 3))
    G = np.array(G, float) / [180.0, 90.0]
    return RBFInterpolator(G, np.array(P, float), kernel="thin_plate_spline", smoothing=0.5)


def load_land(cache):
    path = os.path.join(cache, "ne_50m_land.geojson")
    if not os.path.exists(path):
        os.makedirs(cache, exist_ok=True)
        print("downloading Natural Earth 1:50m land (public domain) ...")
        urllib.request.urlretrieve(NE_URL, path)
    gj = json.load(open(path))
    polys = []
    for f in gj["features"]:
        g = f["geometry"]
        for poly in ([g["coordinates"]] if g["type"] == "Polygon" else g["coordinates"]):
            rings = [np.array(r, float) for r in poly]
            if rings[0][:, 1].mean() < -60:      # Antarctica is off the game's map
                continue
            polys.append(rings)
    return polys


def land_mask(polys, warp, w, h, ss=2):
    """Land as an L image of w x h, antialiased."""
    sx, sy = w * ss / VW, h * ss / VH
    im = Image.new("L", (w * ss, h * ss), 0)
    dr = ImageDraw.Draw(im)
    for rings in polys:
        for i, r in enumerate(rings):
            r = r.copy()
            r[:, 1] = np.clip(r[:, 1], -85, 85)
            xy = warp(r / [180.0, 90.0]) * [sx, sy]
            dr.polygon([tuple(p) for p in xy], fill=255 if i == 0 else 0)
    return im.resize((w, h), Image.LANCZOS)


def vgradient(w, h, top, bottom):
    col = np.linspace(0, 1, h)[:, None, None]
    a = np.array(top, float)[None, None, :]
    b = np.array(bottom, float)[None, None, :]
    arr = np.broadcast_to(a + (b - a) * col, (h, w, 3))
    return Image.fromarray(arr.astype(np.uint8), "RGB")


def dgradient(w, h, top, bottom):
    y, x = np.mgrid[0:h, 0:w]
    t = ((x / max(1, w - 1)) * 0.35 + (y / max(1, h - 1)) * 0.65)[..., None]
    a = np.array(top, float)
    b = np.array(bottom, float)
    return Image.fromarray((a + (b - a) * t).astype(np.uint8), "RGB")


def render(polys, warp, w, h):
    unit = w / VW                      # output pixels per map pixel
    sea = dgradient(w, h, SEA_TOP, SEA_BOTTOM)

    # faint latitude / longitude grid, every 30 degrees
    grid = Image.new("L", (w, h), 0)
    gd = ImageDraw.Draw(grid)
    lw = max(1, int(round(unit * 0.5)))
    for lon in range(-180, 181, 30):
        pts = warp(np.array([[lon, lat] for lat in range(-80, 86, 5)], float) / [180.0, 90.0]) * [w / VW, h / VH]
        gd.line([tuple(p) for p in pts], fill=255, width=lw)
    for lat in range(-60, 85, 30):
        pts = warp(np.array([[lon, lat] for lon in range(-180, 181, 5)], float) / [180.0, 90.0]) * [w / VW, h / VH]
        gd.line([tuple(p) for p in pts], fill=255, width=lw)
    sea = Image.composite(Image.new("RGB", (w, h), GRID), sea, grid.point(lambda v: v * 0.18))

    mask = land_mask(polys, warp, w, h)

    # soft glow around the land, like the mockup's glass edges
    glow = mask.filter(ImageFilter.GaussianBlur(unit * 2.5))
    sea = Image.composite(Image.new("RGB", (w, h), LAND_TOP), sea, glow.point(lambda v: v * 0.30))

    land = vgradient(w, h, LAND_TOP, LAND_BOTTOM)
    out = Image.composite(land, sea, mask)

    # bright coastline: the mask minus a slightly shrunk mask
    k = max(3, int(round(unit * 0.9)) | 1)
    inner = mask.filter(ImageFilter.MinFilter(k))
    coast = ImageChops.subtract(mask, inner)
    out = Image.composite(Image.new("RGB", (w, h), COAST), out, coast.point(lambda v: v * 0.55))
    return out


def save_tif(im, path):
    # LZW: lossless, always built into libtiff, and keeps these large maps small.
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.convert("RGB").save(path, format="TIFF", compression="tiff_lzw")


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, "..", ".."))
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(root, "uplink", "content", "glasswire"))
    ap.add_argument("--cache", default=os.path.join(os.path.expanduser("~"), ".cache", "uplink-art"))
    ap.add_argument("--preview", help="also write a PNG preview of the large map")
    args = ap.parse_args()

    polys = load_land(args.cache)
    warp = warp_function()

    # Large map: a texture stretched over the map panel, so draw it at the map's
    # aspect and squeeze it into a power-of-two texture (the panel stretches it back).
    big = render(polys, warp, 2048, int(round(2048 * VH / VW)))
    save_tif(big.resize((2048, 1024), Image.LANCZOS), os.path.join(args.out, "worldmaplarge.tif"))

    # Small map: scaled to the HUD panel by the game; at 8x the logical size it
    # has the detail for any render scale (Image::Scale keeps it, see GW-9).
    small = render(polys, warp, 188 * 8, 100 * 8)
    save_tif(small, os.path.join(args.out, "worldmapsmall.tif"))

    if args.preview:
        big.resize((1188, 630), Image.LANCZOS).save(args.preview)
    print("wrote worldmaplarge.tif and worldmapsmall.tif to %s" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
