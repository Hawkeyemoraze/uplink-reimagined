#!/usr/bin/env python3
# ReImagined (ZephyrOS, phase 1b): draws the hi-res ZephyrOS app icons and mark.
#
# Every icon is drawn from scratch here (no outside art), at 4x and scaled down
# for clean edges, then written as a 256 x 256 RGBA TIFF (LZW). The dock draws
# them as mipmapped textures, so they stay sharp from the resting 40 px tile up
# to a magnified tile at 4x render scale. Colours match the fixed per-app
# accents in uplink/src/reimagined/zephyr/zapps_default.cpp.
#
#   python3 tools/art/zephyr_icons.py                 # writes uplink/content/glasswire/zephyr/
#   python3 tools/art/zephyr_icons.py --sheet x.png   # also writes a preview sheet
#
# Needs Pillow.

import argparse
import math
import os

from PIL import Image, ImageDraw, ImageFilter

OUT = 256            # output size (px)
SS = 4               # supersampling
S = OUT * SS         # drawing size

APPS = [
    # id           accent
    ("gateway",    0x3B82F6),
    ("terminal",   0x64748B),
    ("browser",    0xF97316),
    ("mail",       0x22D3EE),
    ("network",    0x22C55E),
    ("missions",   0xEF4444),
    ("tools",      0xA855F7),
    ("monitor",    0xEC4899),
    ("market",     0xEAB308),
    ("connection", 0x14B8A6),
]

WHITE = (255, 255, 255, 255)


def rgb(hexv):
    return ((hexv >> 16) & 255, (hexv >> 8) & 255, hexv & 255)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def lighten(c, t):
    return mix(c, (255, 255, 255), t)


def darken(c, t):
    return mix(c, (0, 0, 0), t)


def P(v):
    """Fraction of the icon to drawing pixels."""
    return v * S


def vgradient(size, top, bottom):
    w, h = size
    g = Image.new("RGBA", size)
    d = ImageDraw.Draw(g)
    for y in range(h):
        t = y / max(1, h - 1)
        c = mix(top, bottom, t)
        d.line([(0, y), (w, y)], fill=c + (255,))
    return g


def squircle_mask(inset=0.0, radius=0.235):
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    a = P(inset)
    d.rounded_rectangle([a, a, S - 1 - a, S - 1 - a], radius=P(radius), fill=255)
    return m


def thick_line(d, pts, width, fill):
    """Polyline with round joints and round caps."""
    pts = [(P(x), P(y)) for x, y in pts]
    w = P(width)
    d.line(pts, fill=fill, width=int(w), joint="curve")
    r = w / 2
    for x, y in (pts[0], pts[-1]):
        d.ellipse([x - r, y - r, x + r, y + r], fill=fill)


def rrect(d, box, radius, fill=None, outline=None, width=0):
    x0, y0, x1, y1 = box
    d.rounded_rectangle([P(x0), P(y0), P(x1), P(y1)], radius=P(radius), fill=fill,
                        outline=outline, width=int(P(width)) if width else 0)


def circle(d, cx, cy, r, fill=None, outline=None, width=0):
    d.ellipse([P(cx - r), P(cy - r), P(cx + r), P(cy + r)], fill=fill, outline=outline,
              width=int(P(width)) if width else 0)


# ---- glyphs (white artwork on a transparent layer; 'deep' is the tile's dark accent) ----

def glyph_gateway(d, deep):
    rrect(d, (0.30, 0.30, 0.70, 0.70), 0.06, fill=WHITE)
    rrect(d, (0.39, 0.39, 0.61, 0.61), 0.03, fill=deep + (255,))
    # a few traces on the die
    for i in range(3):
        y = 0.445 + 0.055 * i
        d.line([(P(0.42), P(y)), (P(0.58), P(y))], fill=(255, 255, 255, 150), width=int(P(0.012)))
    for i in range(4):
        p = 0.355 + 0.097 * i
        rrect(d, (p - 0.022, 0.18, p + 0.022, 0.285), 0.012, fill=WHITE)
        rrect(d, (p - 0.022, 0.715, p + 0.022, 0.82), 0.012, fill=WHITE)
        rrect(d, (0.18, p - 0.022, 0.285, p + 0.022), 0.012, fill=WHITE)
        rrect(d, (0.715, p - 0.022, 0.82, p + 0.022), 0.012, fill=WHITE)


def glyph_terminal(d, deep):
    rrect(d, (0.16, 0.22, 0.84, 0.78), 0.06, fill=(11, 18, 32, 255), outline=(255, 255, 255, 200), width=0.018)
    d.line([(P(0.17), P(0.32)), (P(0.83), P(0.32))], fill=(255, 255, 255, 70), width=int(P(0.01)))
    for i, c in enumerate([(255, 95, 87), (254, 188, 46), (40, 200, 64)]):
        circle(d, 0.23 + 0.05 * i, 0.27, 0.014, fill=c + (255,))
    green = (52, 211, 153, 255)
    thick_line(d, [(0.27, 0.43), (0.37, 0.52), (0.27, 0.61)], 0.045, green)
    thick_line(d, [(0.43, 0.63), (0.62, 0.63)], 0.045, (255, 255, 255, 235))


def glyph_browser(d, deep):
    cx, cy, r = 0.5, 0.5, 0.29
    circle(d, cx, cy, r, fill=(255, 255, 255, 40))
    lw = 0.032
    circle(d, cx, cy, r, outline=WHITE, width=lw)
    # meridian ellipse and centre line
    d.ellipse([P(cx - r * 0.45), P(cy - r), P(cx + r * 0.45), P(cy + r)], outline=WHITE, width=int(P(lw)))
    d.line([(P(cx), P(cy - r)), (P(cx), P(cy + r))], fill=WHITE, width=int(P(lw)))
    # equator and two parallels, clipped to the globe
    for dy, half in ((0.0, r), (-0.15, math.sqrt(r * r - 0.15 * 0.15)), (0.15, math.sqrt(r * r - 0.15 * 0.15))):
        d.line([(P(cx - half + 0.01), P(cy + dy)), (P(cx + half - 0.01), P(cy + dy))], fill=WHITE, width=int(P(lw)))


def glyph_mail(d, deep):
    rrect(d, (0.18, 0.28, 0.82, 0.72), 0.05, fill=WHITE)
    # lower flaps
    d.polygon([(P(0.19), P(0.71)), (P(0.43), P(0.50)), (P(0.57), P(0.50)), (P(0.81), P(0.71))], fill=(226, 236, 244, 255))
    # top flap
    d.polygon([(P(0.18), P(0.29)), (P(0.5), P(0.54)), (P(0.82), P(0.29))], fill=(240, 246, 250, 255))
    d.line([(P(0.19), P(0.30)), (P(0.5), P(0.54)), (P(0.81), P(0.30))], fill=deep + (200,), width=int(P(0.018)), joint="curve")


def glyph_network(d, deep):
    nodes = [(0.5, 0.26), (0.24, 0.70), (0.76, 0.70), (0.5, 0.55)]
    links = [(0, 3), (1, 3), (2, 3), (0, 1), (0, 2), (1, 2)]
    for a, b in links:
        alpha = 255 if 3 in (a, b) else 150
        d.line([(P(nodes[a][0]), P(nodes[a][1])), (P(nodes[b][0]), P(nodes[b][1]))],
               fill=(255, 255, 255, alpha), width=int(P(0.03)))
    for i, (x, y) in enumerate(nodes):
        r = 0.085 if i == 3 else 0.07
        circle(d, x, y, r, fill=WHITE)
        circle(d, x, y, r * 0.48, fill=deep + (255,))


def glyph_missions(d, deep):
    cx, cy = 0.47, 0.53
    for r, col in ((0.29, WHITE), (0.225, deep + (255,)), (0.165, WHITE), (0.10, deep + (255,)), (0.045, WHITE)):
        circle(d, cx, cy, r, fill=col)
    # a dart in the bullseye, flying in from the top right
    thick_line(d, [(cx + 0.02, cy - 0.02), (0.78, 0.22)], 0.035, WHITE)
    d.polygon([(P(0.78), P(0.22)), (P(0.84), P(0.13)), (P(0.80), P(0.24)), (P(0.87), P(0.20))], fill=WHITE)
    d.polygon([(P(0.75), P(0.19)), (P(0.83), P(0.12)), (P(0.81), P(0.25)), (P(0.88), P(0.17))], fill=(255, 255, 255, 230))


def glyph_tools(d, deep):
    w = 0.06
    thick_line(d, [(0.36, 0.30), (0.20, 0.50), (0.36, 0.70)], w, WHITE)
    thick_line(d, [(0.64, 0.30), (0.80, 0.50), (0.64, 0.70)], w, WHITE)
    thick_line(d, [(0.56, 0.24), (0.44, 0.76)], w, WHITE)


def glyph_monitor(d, deep):
    rrect(d, (0.16, 0.24, 0.84, 0.76), 0.06, fill=(20, 8, 20, 170), outline=(255, 255, 255, 120), width=0.012)
    for i in range(1, 4):
        y = 0.24 + 0.13 * i
        d.line([(P(0.18), P(y)), (P(0.82), P(y))], fill=(255, 255, 255, 40), width=int(P(0.006)))
    for i in range(1, 5):
        x = 0.16 + 0.136 * i
        d.line([(P(x), P(0.26)), (P(x), P(0.74))], fill=(255, 255, 255, 40), width=int(P(0.006)))
    pts = [(0.20, 0.54), (0.34, 0.54), (0.40, 0.40), (0.48, 0.68), (0.56, 0.32), (0.62, 0.54), (0.80, 0.54)]
    thick_line(d, pts, 0.04, WHITE)


def glyph_market(d, deep):
    bars = [(0.24, 0.58), (0.43, 0.46), (0.62, 0.33)]
    for x, top in bars:
        rrect(d, (x, top, x + 0.13, 0.78), 0.03, fill=(255, 255, 255, 235))
    thick_line(d, [(0.20, 0.50), (0.40, 0.36), (0.52, 0.42), (0.74, 0.22)], 0.035, WHITE)
    d.polygon([(P(0.80), P(0.16)), (P(0.79), P(0.29)), (P(0.67), P(0.19))], fill=WHITE)


def glyph_connection(d, deep):
    for i in range(3):
        y0 = 0.20 + 0.205 * i
        rrect(d, (0.20, y0, 0.80, y0 + 0.17), 0.04, fill=WHITE)
        circle(d, 0.29, y0 + 0.085, 0.024, fill=(52, 211, 153, 255) if i != 1 else (254, 188, 46, 255))
        for k in range(3):
            x = 0.48 + 0.08 * k
            rrect(d, (x, y0 + 0.055, x + 0.05, y0 + 0.115), 0.012, fill=deep + (220,))


GLYPHS = {
    "gateway": glyph_gateway, "terminal": glyph_terminal, "browser": glyph_browser,
    "mail": glyph_mail, "network": glyph_network, "missions": glyph_missions,
    "tools": glyph_tools, "monitor": glyph_monitor, "market": glyph_market,
    "connection": glyph_connection,
}


def tile(top, bottom, glyph_fn, deep):
    mask = squircle_mask()
    face = vgradient((S, S), top, bottom)

    # soft light from the top left
    glow = Image.new("L", (S, S), 0)
    ImageDraw.Draw(glow).ellipse([P(-0.25), P(-0.35), P(0.85), P(0.55)], fill=70)
    glow = glow.filter(ImageFilter.GaussianBlur(P(0.08)))
    face = Image.composite(Image.new("RGBA", (S, S), (255, 255, 255, 255)), face, glow)

    # the artwork with a soft drop shadow
    art = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    glyph_fn(ImageDraw.Draw(art), deep)
    shadow_alpha = art.split()[3].point(lambda a: a * 0.35)
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    shadow.putalpha(shadow_alpha)
    shadow = shadow.filter(ImageFilter.GaussianBlur(P(0.018)))
    face.alpha_composite(shadow, (0, int(P(0.018))))
    face.alpha_composite(art)

    # gloss over the top half, a light rim and a darker base line
    gloss = Image.new("L", (S, S), 0)
    gd = ImageDraw.Draw(gloss)
    for y in range(int(S * 0.5)):
        gd.line([(0, y), (S, y)], fill=int(46 * (1 - y / (S * 0.5))))
    face = Image.composite(Image.new("RGBA", (S, S), (255, 255, 255, 255)), face, gloss)

    rim = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle([P(0.004), P(0.004), S - 1 - P(0.004), S - 1 - P(0.004)],
                                          radius=P(0.232), outline=(255, 255, 255, 70), width=int(P(0.012)))
    face.alpha_composite(rim)

    face.putalpha(mask)
    return face.resize((OUT, OUT), Image.LANCZOS)


def app_icon(accent):
    c = rgb(accent)
    return tile(lighten(c, 0.24), darken(c, 0.22), GLYPHS_FOR[accent], darken(c, 0.35))


def logo():
    top, bottom = rgb(0x2EE6A8), rgb(0x7C5CFF)

    def glyph(d, deep):
        # a "Z" drawn as one gust: two strokes joined by a diagonal, with a short wind trail
        thick_line(d, [(0.28, 0.30), (0.70, 0.30), (0.30, 0.70), (0.72, 0.70)], 0.075, WHITE)
        thick_line(d, [(0.16, 0.50), (0.40, 0.50)], 0.035, (255, 255, 255, 170))
        thick_line(d, [(0.60, 0.50), (0.84, 0.50)], 0.035, (255, 255, 255, 170))

    return tile(top, bottom, glyph, darken(bottom, 0.3))


GLYPHS_FOR = {accent: GLYPHS[name] for name, accent in APPS}


def save_tif(im, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path, format="TIFF", compression="tiff_lzw")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "uplink", "content", "glasswire", "zephyr"))
    ap.add_argument("--sheet", help="also write a preview sheet (PNG)")
    args = ap.parse_args()

    icons = []
    for name, accent in APPS:
        im = app_icon(accent)
        save_tif(im, os.path.join(args.out, name + ".tif"))
        icons.append(im)
    lg = logo()
    save_tif(lg, os.path.join(args.out, "logo.tif"))
    icons.append(lg)

    if args.sheet:
        pad = 24
        sheet = Image.new("RGBA", (pad + len(icons) * (OUT + pad), OUT + 2 * pad + 140), (14, 22, 28, 255))
        for i, im in enumerate(icons):
            x = pad + i * (OUT + pad)
            sheet.alpha_composite(im, (x, pad))
            small = im.resize((48, 48), Image.LANCZOS)
            sheet.alpha_composite(small, (x + (OUT - 48) // 2, OUT + pad + 40))
        sheet.save(args.sheet)


if __name__ == "__main__":
    main()
