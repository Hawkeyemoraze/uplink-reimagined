#!/usr/bin/env python3
# ReImagined (GW-6): draws the Glasswire theme's button icons.
#
# Every icon is drawn from scratch here (no original art is used), at 8x and
# scaled down for clean edges, then written as uncompressed RGB TIFF at the
# same pixel size as the original file it replaces, so screen layouts do not
# move. The game picks these up through Options::ThemeFilename, which falls
# back to graphics/ for any file a theme does not ship.
#
#   python3 tools/art/glasswire_icons.py            # writes uplink/content/glasswire/
#   python3 tools/art/glasswire_icons.py --sheet x.png   # also writes a preview sheet
#
# Needs Pillow.

import argparse
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

SS = 8  # supersampling factor (8 x SCALE while drawing)
SCALE = 1  # output pixels per logical pixel: 1, or 2 / 3 / 4 for the @2x.. copies (GW-9)


def set_scale(scale):
    global SS, SCALE
    SCALE = scale
    SS = 8 * scale

# Palette from the B+ "Glasswire Classic" mockup.
BTN_TOP = (0x2A, 0x48, 0xE0)
BTN_BOTTOM = (0x0A, 0x16, 0x90)
BTN_BORDER = (0x7C, 0x96, 0xFF)
GLYPH = (0xE8, 0xED, 0xFF)
TEAL_TOP = (0x59, 0xD6, 0xD0)
TEAL_BOTTOM = (0x12, 0x80, 0x7E)
TEAL_BORDER = (0xA9, 0xF3, 0xEE)
BACKGROUND = (0x00, 0x01, 0x08)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def lighten(c, t):
    return mix(c, (255, 255, 255), t)


def darken(c, t):
    return mix(c, (0, 0, 0), t)


STATES = {
    # state: (top, bottom, border, glyph, highlight line alpha)
    "": (BTN_TOP, BTN_BOTTOM, BTN_BORDER, GLYPH, 0.25),
    "_h": (lighten(BTN_TOP, 0.18), lighten(BTN_BOTTOM, 0.12), lighten(BTN_BORDER, 0.35), (255, 255, 255), 0.40),
    "_c": (darken(BTN_BOTTOM, 0.15), lighten(BTN_TOP, 0.05), (255, 255, 255), (255, 255, 255), 0.10),
}

TEAL_STATES = {
    "": (TEAL_TOP, TEAL_BOTTOM, TEAL_BORDER),
    "_h": ((0xB8, 0xFF, 0xFA), (0x2C, 0xC5, 0xC0), (255, 255, 255)),
    "_c": ((0x2C, 0xC5, 0xC0), (0x0A, 0x60, 0x5E), (255, 255, 255)),
}


def vgradient(draw, box, top, bottom):
    x0, y0, x1, y1 = box
    h = max(1, y1 - y0)
    for y in range(y0, y1):
        draw.line([(x0, y), (x1 - 1, y)], fill=mix(top, bottom, (y - y0) / h))


def button_base(w, h, state, top=None, bottom=None, border=None):
    """A glass button face: vertical gradient, 1 px border, top highlight."""
    t, b, br, _, hl = STATES[state]
    top = top or t
    bottom = bottom or b
    border = border or br
    W, H = w * SS, h * SS
    im = Image.new("RGB", (W, H), BACKGROUND)
    d = ImageDraw.Draw(im)
    vgradient(d, (0, 0, W, H), top, bottom)
    # inset top highlight
    d.rectangle([SS, SS, W - SS - 1, SS + SS // 2], fill=mix(top, (255, 255, 255), hl))
    # border, 1 output pixel wide
    d.rectangle([0, 0, W - 1, H - 1], outline=border, width=SS)
    return im, d


class Pen:
    """Draws in unit coordinates (0..1 across the icon's inner area)."""

    def __init__(self, draw, w, h, colour, pad=0.22):
        self.d = draw
        self.colour = colour
        self.ox = w * SS * pad
        self.oy = h * SS * pad
        self.sx = w * SS * (1 - 2 * pad)
        self.sy = h * SS * (1 - 2 * pad)
        self.unit = min(self.sx, self.sy)

    def p(self, x, y):
        return (self.ox + x * self.sx, self.oy + y * self.sy)

    def width(self, wpx):
        return max(1, int(round(wpx * SS)))

    def line(self, pts, w=1.3, colour=None):
        pts = [self.p(*q) for q in pts]
        lw = self.width(w)
        self.d.line(pts, fill=colour or self.colour, width=lw, joint="curve")
        r = lw / 2
        for (x, y) in (pts[0], pts[-1]):
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=colour or self.colour)

    def poly(self, pts, colour=None, outline=None, w=1.0):
        pts = [self.p(*q) for q in pts]
        self.d.polygon(pts, fill=colour if colour is not None else self.colour,
                       outline=outline, width=self.width(w) if outline else 0)

    def rect(self, x0, y0, x1, y1, w=1.2, fill=None, colour=None):
        a, b = self.p(x0, y0), self.p(x1, y1)
        self.d.rectangle([a, b], outline=colour or self.colour, width=self.width(w), fill=fill)

    def frect(self, x0, y0, x1, y1, colour=None):
        a, b = self.p(x0, y0), self.p(x1, y1)
        self.d.rectangle([a, b], fill=colour or self.colour)

    def circle(self, cx, cy, r, w=1.2, fill=None, colour=None):
        x, y = self.p(cx, cy)
        rr = r * self.unit
        self.d.ellipse([x - rr, y - rr, x + rr, y + rr], outline=colour or self.colour,
                       width=self.width(w), fill=fill)

    def arc(self, cx, cy, r, a0, a1, w=1.2, colour=None):
        x, y = self.p(cx, cy)
        rr = r * self.unit
        self.d.arc([x - rr, y - rr, x + rr, y + rr], a0, a1, fill=colour or self.colour, width=self.width(w))


# ---- glyphs -----------------------------------------------------------------

def g_close(pen):
    pen.line([(0.1, 0.1), (0.9, 0.9)], 1.4)
    pen.line([(0.9, 0.1), (0.1, 0.9)], 1.4)


def g_add(pen):
    pen.line([(0.5, 0.05), (0.5, 0.95)], 1.4)
    pen.line([(0.05, 0.5), (0.95, 0.5)], 1.4)


def g_back(pen):
    pen.line([(0.65, 0.05), (0.2, 0.5), (0.65, 0.95)], 1.4)


def g_up(pen):
    pen.poly([(0.5, 0.15), (0.95, 0.85), (0.05, 0.85)])


def g_down(pen):
    pen.poly([(0.05, 0.15), (0.95, 0.15), (0.5, 0.85)])


def g_link(pen):
    pen.circle(0.32, 0.5, 0.28, 1.2)
    pen.circle(0.68, 0.5, 0.28, 1.2)


def g_pause(pen):
    pen.frect(0.15, 0.05, 0.38, 0.95)
    pen.frect(0.62, 0.05, 0.85, 0.95)


def g_play(pen):
    pen.poly([(0.2, 0.05), (0.9, 0.5), (0.2, 0.95)])


def g_fast(pen):
    pen.poly([(0.0, 0.1), (0.5, 0.5), (0.0, 0.9)])
    pen.poly([(0.5, 0.1), (1.0, 0.5), (0.5, 0.9)])


def g_fastest(pen):
    for x in (0.0, 0.34, 0.68):
        pen.poly([(x - 0.04, 0.12), (x + 0.32, 0.5), (x - 0.04, 0.88)])


def g_analyser(pen):
    # three nodes joined by a route, like a network map
    pen.line([(0.18, 0.2), (0.18, 0.6), (0.82, 0.6), (0.82, 0.85)], 1.1)
    pen.line([(0.18, 0.6), (0.5, 0.25)], 1.1)
    for (x, y) in ((0.18, 0.18), (0.5, 0.25), (0.82, 0.85)):
        pen.rect(x - 0.13, y - 0.13, x + 0.13, y + 0.13, 1.0, fill=BTN_BOTTOM)


def g_email(pen):
    pen.rect(0.0, 0.18, 1.0, 0.82, 1.2)
    pen.line([(0.02, 0.2), (0.5, 0.58), (0.98, 0.2)], 1.2)


def g_newmail(pen):
    pen.rect(0.0, 0.38, 1.0, 0.95, 1.2)
    pen.line([(0.0, 0.38), (0.5, 0.02), (1.0, 0.38)], 1.2)
    pen.line([(0.02, 0.4), (0.5, 0.72), (0.98, 0.4)], 1.2)


def g_finance(pen):
    pen.arc(0.5, 0.33, 0.24, 160, 360 + 10, 1.4)
    pen.arc(0.5, 0.67, 0.24, -20, 200, 1.4)
    pen.line([(0.28, 0.4), (0.72, 0.6)], 1.4)
    pen.line([(0.5, 0.0), (0.5, 1.0)], 1.1)


def g_hardware(pen):
    pen.rect(0.05, 0.05, 0.95, 0.68, 1.2)
    pen.line([(0.5, 0.7), (0.5, 0.85)], 1.2)
    pen.line([(0.22, 0.92), (0.78, 0.92)], 1.3)


def g_memory(pen):
    # memory chip
    pen.rect(0.18, 0.12, 0.82, 0.88, 1.2)
    for y in (0.25, 0.42, 0.58, 0.75):
        pen.line([(0.0, y), (0.14, y)], 1.0)
        pen.line([(0.86, y), (1.0, y)], 1.0)


def g_mission(pen):
    pen.line([(0.12, 0.0), (0.66, 0.0), (0.88, 0.22), (0.88, 1.0), (0.12, 1.0), (0.12, 0.0)], 1.2)
    for y in (0.38, 0.56, 0.74):
        pen.line([(0.3, y), (0.7, y)], 1.0)


def g_status(pen):
    pen.circle(0.5, 0.3, 0.2, 1.2)
    pen.arc(0.5, 1.05, 0.45, 200, 340, 1.3)


def g_software(pen):
    # a satellite dish, the original's idea, in thin strokes
    pen.arc(0.45, 0.55, 0.42, 110, 300, 1.6)
    pen.line([(0.16, 0.24), (0.76, 0.84)], 1.4)
    pen.line([(0.45, 0.55), (0.78, 0.22)], 1.2)
    pen.circle(0.8, 0.2, 0.06, 1.2, fill=pen.colour)
    pen.line([(0.45, 0.6), (0.3, 0.98), (0.7, 0.98), (0.55, 0.65)], 1.3)


ICONS = [
    # (file, size, glyph, pad)
    ("close.tif", (13, 13), g_close, 0.28),
    ("add.tif", (13, 13), g_add, 0.25),
    ("back.tif", (13, 13), g_back, 0.25),
    ("link.tif", (13, 13), g_link, 0.18),
    ("up.tif", (15, 15), g_up, 0.22),
    ("down.tif", (15, 15), g_down, 0.22),
    ("hud/speed0.tif", (15, 15), g_pause, 0.27),
    ("hud/speed1.tif", (15, 15), g_play, 0.27),
    ("hud/speed2.tif", (15, 15), g_fast, 0.25),
    ("hud/speed3.tif", (15, 15), g_fastest, 0.22),
    ("hud/analyser.tif", (24, 24), g_analyser, 0.2),
    ("hud/email.tif", (24, 24), g_email, 0.2),
    ("hud/newmail.tif", (24, 24), g_newmail, 0.2),
    ("hud/finance.tif", (24, 24), g_finance, 0.2),
    ("hud/hardware.tif", (24, 24), g_hardware, 0.2),
    ("hud/memory.tif", (24, 24), g_memory, 0.2),
    ("hud/mission.tif", (24, 24), g_mission, 0.2),
    ("hud/status.tif", (24, 24), g_status, 0.2),
    ("hud/software.tif", (53, 53), g_software, 0.18),
]


def make_icon(size, glyph, pad, state):
    w, h = size
    im, d = button_base(w, h, state)
    pen = Pen(d, w, h, STATES[state][3], pad)
    glyph(pen)
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


def make_bullet(state):
    """The square bullet beside remote menu options (16x16), teal as in the mockup."""
    w = h = 16
    top, bottom, border = TEAL_STATES[state]
    W = w * SS
    im = Image.new("RGB", (W, W), BACKGROUND)
    d = ImageDraw.Draw(im)
    inset = 2 * SS
    # diagonal gradient, like the mockup's 135deg fill
    face = Image.new("RGB", (W - 2 * inset, W - 2 * inset))
    fd = ImageDraw.Draw(face)
    n = face.size[0]
    for k in range(2 * n):
        fd.line([(k, 0), (0, k)], fill=mix(top, bottom, k / (2 * n)))
    if state == "_h":
        glow = Image.new("RGB", (W, W), BACKGROUND)
        gd = ImageDraw.Draw(glow)
        gd.rectangle([inset // 2, inset // 2, W - inset // 2, W - inset // 2], fill=mix(BACKGROUND, TEAL_TOP, 0.55))
        im = glow.filter(ImageFilter.GaussianBlur(SS * 1.2))
        d = ImageDraw.Draw(im)
    im.paste(face, (inset, inset))
    d.rectangle([inset, inset, W - inset - 1, W - inset - 1], outline=border, width=SS)
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


# Text badges. The original files bake these English words into the image, so
# these do too (same words, new style); they are not new strings.
BADGES = [
    # (file, size, text, top, bottom, border, text colour)
    ("accessdenied.tif", (100, 20), "ACCESS DENIED", (0xE0, 0x30, 0x3A), (0x8E, 0x0E, 0x18), (0xFF, 0x9A, 0xA0), (255, 255, 255)),
    ("accessgranted.tif", (100, 20), "ACCESS GRANTED", (0x2C, 0xC0, 0x6A), (0x0C, 0x6A, 0x34), (0x9A, 0xFF, 0xC4), (255, 255, 255)),
]


def font(root, size, weight=b"SemiBold"):
    f = ImageFont.truetype(os.path.join(root, "fonts", "Exo2-Variable.ttf"), size)
    try:
        f.set_variation_by_name(weight)
    except Exception:
        pass
    return f


def make_badge(root, size, text, top, bottom, border, ink, inset_hl=0.25):
    w, h = size
    W, H = w * SS, h * SS
    im = Image.new("RGB", (W, H), BACKGROUND)
    d = ImageDraw.Draw(im)
    vgradient(d, (0, 0, W, H), top, bottom)
    d.rectangle([SS, SS, W - SS - 1, SS + SS // 2], fill=mix(top, (255, 255, 255), inset_hl))
    d.rectangle([0, 0, W - 1, H - 1], outline=border, width=SS)
    # letter spacing like the mockup's small caps labels; shrink to fit
    px = int(h * SS * 0.55)
    while True:
        f = font(root, px)
        spacing = px * 0.08
        widths = [d.textlength(c, font=f) for c in text]
        total = sum(widths) + spacing * (len(text) - 1)
        if total <= W - 6 * SS or px <= SS * 6:
            break
        px -= SS // 2
    x = (W - total) / 2
    y = H / 2
    for c, cw in zip(text, widths):
        d.text((x, y), c, font=f, fill=ink, anchor="lm")
        x += cw + spacing
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


# ---- GW-9: the rest of the theme's images ------------------------------------

# Images drawn with imagebutton_draw_blend lose the area joined to their border
# that has the theme's Background colour (0.0 0.004 0.03, as bytes 0 1 7).
TRANSPARENT = (0, 1, 7)
INK = (0xB8, 0xC8, 0xFF)          # outline art without a button face (LAN, gateway parts)


def g_gear(pen):
    teeth = 8
    pts = []
    for i in range(teeth * 4):
        a = math.pi * 2 * i / (teeth * 4)
        r = 0.5 if ( i // 2 ) % 2 == 0 else 0.38
        pts.append((0.5 + r * math.cos(a), 0.5 + r * math.sin(a)))
    pen.line(pts + [pts[0]], 1.3)
    pen.circle(0.5, 0.5, 0.14, 1.3)


def g_newgame(pen):
    pen.circle(0.38, 0.3, 0.18, 1.3)
    pen.arc(0.38, 1.0, 0.4, 200, 340, 1.4)
    pen.line([(0.82, 0.45), (0.82, 0.85)], 1.5)
    pen.line([(0.62, 0.65), (1.02, 0.65)], 1.5)


def g_loadgame(pen):
    pen.line([(0.0, 0.2), (0.35, 0.2), (0.45, 0.32), (1.0, 0.32), (1.0, 0.92), (0.0, 0.92), (0.0, 0.2)], 1.3)
    pen.line([(0.5, 0.45), (0.5, 0.8)], 1.4)
    pen.line([(0.34, 0.64), (0.5, 0.8), (0.66, 0.64)], 1.4)


def g_sliders(pen):
    for x, k in ((0.2, 0.3), (0.5, 0.7), (0.8, 0.45)):
        pen.line([(x, 0.0), (x, 1.0)], 1.1)
        pen.frect(x - 0.11, k - 0.07, x + 0.11, k + 0.07)


def g_graphics(pen):
    pen.rect(0.0, 0.08, 1.0, 0.72, 1.2)
    pen.poly([(0.1, 0.64), (0.38, 0.3), (0.58, 0.52), (0.7, 0.4), (0.9, 0.64)])
    pen.circle(0.76, 0.24, 0.06, 1.0, fill=pen.colour)
    pen.line([(0.3, 0.92), (0.7, 0.92)], 1.3)


def g_sound(pen):
    pen.poly([(0.0, 0.36), (0.22, 0.36), (0.5, 0.1), (0.5, 0.9), (0.22, 0.64), (0.0, 0.64)])
    pen.arc(0.5, 0.5, 0.22, -50, 50, 1.2)
    pen.arc(0.5, 0.5, 0.4, -50, 50, 1.2)


def g_sound_off(pen):
    pen.poly([(0.0, 0.36), (0.22, 0.36), (0.5, 0.1), (0.5, 0.9), (0.22, 0.64), (0.0, 0.64)])
    pen.line([(0.66, 0.32), (1.0, 0.68)], 1.2)
    pen.line([(1.0, 0.32), (0.66, 0.68)], 1.2)


def g_globe(pen):
    pen.circle(0.5, 0.5, 0.48, 1.2)
    pen.line([(0.02, 0.5), (0.98, 0.5)], 1.0)
    pen.arc(0.5, 0.5, 0.48, 0, 360, 1.0)
    x, y = pen.p(0.5, 0.5)
    r = 0.48 * pen.unit
    pen.d.ellipse([x - r * 0.45, y - r, x + r * 0.45, y + r], outline=pen.colour, width=pen.width(1.0))
    pen.line([(0.12, 0.25), (0.88, 0.25)], 0.9)
    pen.line([(0.12, 0.75), (0.88, 0.75)], 0.9)


def g_power(pen):
    pen.arc(0.5, 0.55, 0.42, -60, 240, 1.5)
    pen.line([(0.5, 0.0), (0.5, 0.5)], 1.5)


def g_theme(pen):
    # a drop of paint split light / dark
    pen.poly([(0.5, 0.0), (0.82, 0.5), (0.5, 1.0), (0.18, 0.5)], colour=None, outline=pen.colour, w=1.3)
    pen.poly([(0.5, 0.0), (0.82, 0.5), (0.5, 1.0)])


def g_pi(pen):
    pen.line([(0.0, 0.15), (1.0, 0.15)], 1.3)
    pen.line([(0.3, 0.15), (0.25, 1.0)], 1.3)
    pen.line([(0.7, 0.15), (0.72, 0.85), (0.85, 1.0)], 1.3)


def g_fan(pen):
    pen.circle(0.5, 0.5, 0.48, 1.1)
    for a in range(0, 360, 90):
        pen.arc(0.5 + 0.18 * math.cos(math.radians(a)), 0.5 + 0.18 * math.sin(math.radians(a)), 0.22, a + 20, a + 200, 1.3)
    pen.circle(0.5, 0.5, 0.08, 1.0, fill=pen.colour)


def g_chip(pen):
    pen.rect(0.2, 0.2, 0.8, 0.8, 1.2)
    pen.frect(0.36, 0.36, 0.64, 0.64)
    for t in (0.32, 0.5, 0.68):
        pen.line([(t, 0.0), (t, 0.16)], 1.0)
        pen.line([(t, 0.84), (t, 1.0)], 1.0)
        pen.line([(0.0, t), (0.16, t)], 1.0)
        pen.line([(0.84, t), (1.0, t)], 1.0)


def g_exit(pen):
    pen.line([(0.55, 0.0), (0.0, 0.0), (0.0, 1.0), (0.55, 1.0)], 1.3)
    pen.line([(0.35, 0.5), (1.0, 0.5)], 1.4)
    pen.line([(0.78, 0.28), (1.0, 0.5), (0.78, 0.72)], 1.4)


def g_ram(pen):
    pen.rect(0.0, 0.25, 1.0, 0.7, 1.2)
    for x in (0.12, 0.34, 0.56, 0.78):
        pen.frect(x, 0.36, x + 0.12, 0.56)
    for i in range(9):
        x = 0.06 + i * 0.11
        pen.line([(x, 0.74), (x, 0.88)], 0.8)


def g_signal(pen):
    pen.line([(0.5, 0.45), (0.5, 1.0)], 1.3)
    pen.circle(0.5, 0.4, 0.06, 1.0, fill=pen.colour)
    for r in (0.22, 0.4):
        pen.arc(0.5, 0.4, r, 200, 340, 1.2)
        pen.arc(0.5, 0.4, r, 20, 160, 1.2) if False else None


def g_bolt(pen):
    pen.poly([(0.6, 0.0), (0.15, 0.58), (0.45, 0.58), (0.35, 1.0), (0.85, 0.4), (0.55, 0.4)])


def g_shield(pen):
    pen.line([(0.5, 0.0), (0.95, 0.15), (0.9, 0.55), (0.5, 1.0), (0.1, 0.55), (0.05, 0.15), (0.5, 0.0)], 1.3)
    pen.line([(0.3, 0.5), (0.45, 0.66), (0.72, 0.36)], 1.4)


def g_lock(pen):
    pen.rect(0.15, 0.45, 0.85, 1.0, 1.2, fill=pen.colour)
    pen.arc(0.5, 0.45, 0.24, 180, 360, 1.4)
    pen.line([(0.26, 0.45), (0.26, 0.42)], 1.4)
    pen.line([(0.74, 0.45), (0.74, 0.42)], 1.4)


def g_key(pen):
    pen.circle(0.25, 0.5, 0.2, 1.3)
    pen.line([(0.45, 0.5), (1.0, 0.5)], 1.3)
    pen.line([(0.82, 0.5), (0.82, 0.72)], 1.2)
    pen.line([(0.94, 0.5), (0.94, 0.66)], 1.2)


def g_question(pen):
    pen.arc(0.5, 0.3, 0.24, 180, 360 + 60, 1.4)
    pen.line([(0.62, 0.5), (0.5, 0.6), (0.5, 0.72)], 1.4)
    pen.circle(0.5, 0.9, 0.05, 1.0, fill=pen.colour)


def g_monitor(pen):
    pen.rect(0.0, 0.05, 1.0, 0.7, 1.2)
    pen.line([(0.5, 0.72), (0.5, 0.86)], 1.2)
    pen.line([(0.25, 0.92), (0.75, 0.92)], 1.3)


def g_monitor_home(pen):
    g_monitor(pen)
    pen.line([(0.3, 0.45), (0.5, 0.25), (0.7, 0.45)], 1.1)
    pen.line([(0.38, 0.4), (0.38, 0.56), (0.62, 0.56), (0.62, 0.4)], 1.1)


def g_monitor_remote(pen):
    g_monitor(pen)
    pen.circle(0.5, 0.38, 0.17, 1.0)
    pen.line([(0.33, 0.38), (0.67, 0.38)], 0.9)


def g_chat(pen):
    pen.line([(0.0, 0.1), (1.0, 0.1), (1.0, 0.68), (0.45, 0.68), (0.2, 0.92), (0.25, 0.68), (0.0, 0.68), (0.0, 0.1)], 1.2)
    for x in (0.27, 0.5, 0.73):
        pen.circle(x, 0.39, 0.05, 1.0, fill=pen.colour)


def g_lan(pen):
    pen.rect(0.35, 0.0, 0.65, 0.28, 1.1)
    pen.line([(0.5, 0.28), (0.5, 0.5)], 1.1)
    pen.line([(0.12, 0.5), (0.88, 0.5)], 1.1)
    for x in (0.12, 0.5, 0.88):
        pen.line([(x, 0.5), (x, 0.7)], 1.1)
        pen.rect(x - 0.12, 0.7, x + 0.12, 0.95, 1.0)


def g_play_small(pen):
    pen.poly([(0.15, 0.0), (0.95, 0.5), (0.15, 1.0)])


def g_pause_small(pen):
    pen.frect(0.1, 0.0, 0.38, 1.0)
    pen.frect(0.62, 0.0, 0.9, 1.0)


# LAN diagram and gateway parts: outline art on the background, no button face.

def g_lan_terminal(pen):
    g_monitor(pen)


def g_lan_server(pen):
    pen.rect(0.0, 0.0, 0.42, 1.0, 1.1)
    for y in (0.15, 0.32, 0.49):
        pen.line([(0.08, y), (0.34, y)], 1.0)
    pen.circle(0.21, 0.8, 0.05, 1.0, fill=pen.colour)
    pen.rect(0.52, 0.12, 1.0, 0.66, 1.1)
    pen.line([(0.76, 0.66), (0.76, 0.82)], 1.0)
    pen.line([(0.62, 0.88), (0.9, 0.88)], 1.1)


def g_lan_auth(pen):
    g_monitor(pen)
    pen.rect(0.38, 0.33, 0.62, 0.58, 1.0, fill=pen.colour)
    pen.arc(0.5, 0.33, 0.09, 180, 360, 1.0)


def g_lan_mail(pen):
    g_monitor(pen)
    pen.rect(0.25, 0.22, 0.75, 0.55, 1.0)
    pen.line([(0.25, 0.22), (0.5, 0.42), (0.75, 0.22)], 1.0)


def g_lan_hub(pen):
    pen.rect(0.0, 0.1, 1.0, 0.9, 1.1)
    for i in range(6):
        x = 0.1 + i * 0.15
        pen.frect(x, 0.45, x + 0.08, 0.7)
    pen.circle(0.08, 0.28, 0.04, 1.0, fill=(0x6C, 0xF0, 0x9C))


def g_lan_router(pen):
    pen.rect(0.0, 0.45, 1.0, 0.95, 1.1)
    pen.line([(0.2, 0.45), (0.12, 0.0)], 1.1)
    pen.line([(0.8, 0.45), (0.88, 0.0)], 1.1)
    for i in range(4):
        pen.circle(0.2 + i * 0.12, 0.7, 0.04, 1.0, fill=pen.colour)


def g_lan_modem(pen):
    pen.rect(0.0, 0.35, 1.0, 0.85, 1.1)
    for i in range(3):
        pen.circle(0.2 + i * 0.2, 0.6, 0.05, 1.0, fill=(0x6C, 0xF0, 0x9C) if i == 0 else pen.colour)
    pen.arc(0.82, 0.32, 0.12, 200, 340, 1.0)


def g_lan_isolation(pen):
    pen.circle(0.5, 0.5, 0.45, 1.3)
    pen.line([(0.18, 0.82), (0.82, 0.18)], 1.4)


def g_lan_radio(pen, rx):
    pen.line([(0.5, 0.35), (0.3, 1.0)], 1.1)
    pen.line([(0.5, 0.35), (0.7, 1.0)], 1.1)
    pen.line([(0.38, 0.72), (0.62, 0.72)], 1.0)
    pen.circle(0.5, 0.3, 0.05, 1.0, fill=pen.colour)
    for r in (0.16, 0.3):
        if rx:
            pen.arc(0.5, 0.3, r, 200, 340, 1.0)
        else:
            pen.arc(0.5, 0.3, r, 120, 240, 1.0)
            pen.arc(0.5, 0.3, r, -60, 60, 1.0)


def g_part_modem(pen):
    pen.rect(0.0, 0.1, 1.0, 0.9, 1.1)
    for i in range(4):
        pen.circle(0.12 + i * 0.1, 0.5, 0.03, 1.0, fill=(0x6C, 0xF0, 0x9C) if i < 2 else pen.colour)
    pen.line([(0.6, 0.5), (0.9, 0.5)], 1.0)


def g_part_power(pen):
    pen.rect(0.0, 0.0, 1.0, 1.0, 1.1)
    pen.circle(0.3, 0.5, 0.2, 1.0)
    pen.poly([(0.72, 0.15), (0.58, 0.55), (0.7, 0.55), (0.64, 0.85), (0.84, 0.42), (0.72, 0.42)])


def g_part_memory(pen):
    pen.rect(0.0, 0.0, 1.0, 1.0, 1.0)
    for y in (0.15, 0.4, 0.65):
        pen.frect(0.25, y, 0.75, y + 0.14)


def make_plain(size, glyph, pad, colour=INK, bg=BACKGROUND):
    w, h = size
    im = Image.new("RGB", (w * SS, h * SS), bg)
    pen = Pen(ImageDraw.Draw(im), w, h, colour, pad)
    glyph(pen)
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


def make_diamond(size, glyph, pad, state, top=None, bottom=None):
    """Diamond glass badge (the analyser's secure / nonsecure / unknown), on the blend colour."""
    w, h = size
    t, b, br, ink, _ = STATES[state]
    top = top or t
    bottom = bottom or b
    W, H = w * SS, h * SS
    face = Image.new("RGB", (W, H))
    vgradient(ImageDraw.Draw(face), (0, 0, W, H), top, bottom)
    mask = Image.new("L", (W, H), 0)
    md = ImageDraw.Draw(mask)
    poly = [(W / 2, SS), (W - SS, H / 2), (W / 2, H - SS), (SS, H / 2)]
    md.polygon(poly, fill=255)
    im = Image.new("RGB", (W, H), TRANSPARENT)
    im.paste(face, (0, 0), mask)
    d = ImageDraw.Draw(im)
    d.line(poly + [poly[0]], fill=br, width=SS)
    pen = Pen(d, w, h, ink, pad)
    glyph(pen)
    # downscale without letting the edge blend into the transparent colour's neighbours
    out = im.resize((w * SCALE, h * SCALE), Image.LANCZOS)
    m = mask.resize((w * SCALE, h * SCALE), Image.LANCZOS).point(lambda v: 255 if v > 40 else 0)
    flat = Image.new("RGB", out.size, TRANSPARENT)
    flat.paste(out, (0, 0), m)
    return flat


def make_light(size, colour):
    w, h = size
    W = w * SS
    im = Image.new("RGB", (W, W), BACKGROUND)
    d = ImageDraw.Draw(im)
    r = W * 0.42
    c = W / 2
    for i in range(int(r), 0, -1):
        t = i / r
        d.ellipse([c - i, c - i, c + i, c + i], fill=mix(lighten(colour, 0.55), darken(colour, 0.35), t))
    d.ellipse([c - r, c - r, c + r, c + r], outline=lighten(colour, 0.4), width=max(1, SS // 2))
    d.ellipse([c - r * 0.45, c - r * 0.7, c + r * 0.15, c - r * 0.2], fill=lighten(colour, 0.75))
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


def make_text_button(root, size, text, state, fontfile="Michroma-Regular.ttf", rel=0.5):
    w, h = size
    im, d = button_base(w, h, state)
    f = ImageFont.truetype(os.path.join(root, "fonts", fontfile), int(h * SS * rel))
    d.text((w * SS / 2, h * SS / 2), text, font=f, fill=STATES[state][3], anchor="mm")
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


def make_checkbox(size, checked):
    w, h = size
    im, d = button_base(w, h, "")
    if checked:
        pen = Pen(d, w, h, (255, 255, 255), 0.2)
        pen.line([(0.05, 0.55), (0.38, 0.88), (0.95, 0.12)], 1.6)
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


def make_login_panel(root, size, title, fields):
    """passwordscreen.tif / userid.tif: a glass panel with the title and dark input slots
    exactly where the screen puts its text boxes (fields: (label, x, y, w, h))."""
    w, h = size
    W, H = w * SS, h * SS
    im = Image.new("RGB", (W, H), BACKGROUND)
    d = ImageDraw.Draw(im)
    vgradient(d, (0, 0, W, H), (0x18, 0x2C, 0x96), (0x06, 0x0C, 0x3C))
    d.rectangle([SS, SS, W - SS - 1, SS + SS // 2], fill=(0x3A, 0x4E, 0xB8))
    d.rectangle([0, 0, W - 1, H - 1], outline=(0x78, 0x96, 0xFF), width=SS)
    tf = font(root, int(11 * SS))
    d.text((W / 2, 12 * SS), title, font=tf, fill=(0xE8, 0xED, 0xFF), anchor="mm")
    lf = font(root, int(10 * SS), b"Regular")
    for label, x, y, fw, fh in fields:
        if label:
            d.text(((x - 6) * SS, (y + fh / 2) * SS), label, font=lf, fill=(0xC5, 0xD0, 0xFF), anchor="rm")
        d.rectangle([(x - 1) * SS, (y - 1) * SS, (x + fw + 1) * SS, (y + fh + 1) * SS], fill=(0x00, 0x04, 0x1E), outline=(0x78, 0x96, 0xFF), width=SS)
    return im.resize((w * SCALE, h * SCALE), Image.LANCZOS)


# (file, size, glyph, pad); each gets normal, _h and _c copies like the originals.
ICONS += [
    ("mainmenu/newgame.tif", (32, 32), g_newgame, 0.22),
    ("mainmenu/loadgame.tif", (32, 32), g_loadgame, 0.22),
    ("mainmenu/options.tif", (32, 32), g_gear, 0.2),
    ("mainmenu/gameoptions.tif", (32, 32), g_sliders, 0.24),
    ("mainmenu/graphicsoptions.tif", (32, 32), g_graphics, 0.2),
    ("mainmenu/soundoptions.tif", (32, 32), g_sound, 0.22),
    ("mainmenu/networkoptions.tif", (32, 32), g_globe, 0.2),
    ("mainmenu/exitgame.tif", (32, 32), g_power, 0.22),
    ("mainmenu/theme.tif", (32, 32), g_theme, 0.2),
    ("mainmenu/pi.tif", (16, 16), g_pi, 0.25),
    ("upgrades/cooling.tif", (32, 32), g_fan, 0.18),
    ("upgrades/cpu.tif", (32, 32), g_chip, 0.2),
    ("upgrades/exit.tif", (32, 32), g_exit, 0.24),
    ("upgrades/memory.tif", (32, 32), g_ram, 0.16),
    ("upgrades/modem.tif", (32, 32), g_signal, 0.2),
    ("upgrades/power.tif", (32, 32), g_bolt, 0.22),
    ("upgrades/security.tif", (32, 32), g_shield, 0.2),
    ("analyser/localhost.tif", (40, 40), g_monitor_home, 0.18),
    ("analyser/remotehost.tif", (40, 40), g_monitor_remote, 0.18),
    ("hud/irc.tif", (24, 24), g_chat, 0.2),
    ("hud/lan.tif", (24, 24), g_lan, 0.18),
    ("software/play.tif", (15, 15), g_play_small, 0.28),
    ("software/pause.tif", (12, 12), g_pause_small, 0.28),
    ("software/audioon.tif", (20, 13), g_sound, 0.2),
    ("software/audiooff.tif", (20, 13), g_sound_off, 0.2),
]

DIAMONDS = [
    # (file, glyph, states)
    ("analyser/secure.tif", g_lock, ("", "_h", "_c")),
    ("analyser/nonsecure.tif", g_key, ("", "_h", "_c")),
    ("analyser/unknown.tif", g_question, ("",)),
]

PLAIN = [
    # (file, size, glyph, pad)
    ("gateway/cpu.tif", (32, 32), g_chip, 0.12),
    ("gateway/security.tif", (32, 32), g_shield, 0.14),
    ("gateway/modem.tif", (50, 20), g_part_modem, 0.1),
    ("gateway/power.tif", (40, 30), g_part_power, 0.1),
    ("gateway/memory.tif", (10, 25), g_part_memory, 0.1),
    ("lan/terminal.tif", (38, 37), g_lan_terminal, 0.12),
    ("lan/centralsystem.tif", (72, 51), g_lan_server, 0.1),
    ("lan/authentication.tif", (48, 51), g_lan_auth, 0.12),
    ("lan/mailserver.tif", (48, 51), g_lan_mail, 0.12),
    ("lan/hub.tif", (48, 20), g_lan_hub, 0.08),
    ("lan/router.tif", (48, 32), g_lan_router, 0.1),
    ("lan/modem.tif", (32, 32), g_lan_modem, 0.12),
    ("lan/isolation.tif", (32, 32), g_lan_isolation, 0.12),
    ("lan/lock.tif", (32, 32), g_lock, 0.2),
    ("lan/key.tif", (32, 32), g_key, 0.16),
    ("lan/radiotrans.tif", (32, 32), lambda p: g_lan_radio(p, False), 0.1),
    ("lan/radiorec.tif", (32, 32), lambda p: g_lan_radio(p, True), 0.1),
]

LIGHTS = [
    ("software/greenlight.tif", (0x30, 0xE0, 0x70)),
    ("software/redlight.tif", (0xFF, 0x40, 0x50)),
    ("software/greylight.tif", (0x90, 0x98, 0xB0)),
]

DIGITS = ["one", "two", "three", "four", "five", "six", "seven", "eight", "nine"]

# Small program title tags (20 x 15), words as in the originals.
TAGS = [("software/cpy.tif", "CPY"), ("software/dec.tif", "DEC"), ("software/del.tif", "DEL"),
        ("software/enc.tif", "ENC"), ("software/go.tif", "GO"), ("software/log.tif", "LOG"),
        ("software/lan.tif", "LAN"), ("software/proxy.tif", "P")]


def save_tif(im, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.convert("RGB").save(path, format="TIFF", compression="tiff_lzw")   # lossless, built into libtiff


def scaled_name(path, scale):
    if scale == 1:
        return path
    base, ext = os.path.splitext(path)
    return "%s@%dx%s" % (base, scale, ext)


def build(out, root):
    """Every image, at the current SCALE. Returns [(relative path, image)]."""
    made = []
    for name, size, glyph, pad in ICONS:
        base, ext = os.path.splitext(name)
        for state in ("", "_h", "_c"):
            made.append((base + state + ext, make_icon(size, glyph, pad, state)))
    for state in ("", "_h", "_c"):
        made.append(("menuscreenoption" + state + ".tif", make_bullet(state)))
    for name, size, text, top, bottom, border, ink in BADGES:
        made.append((name, make_badge(root, size, text, top, bottom, border, ink)))
    for state in ("", "_h", "_c"):
        top, bottom, border = TEAL_STATES[state]
        if state == "_c":
            top, bottom = bottom, top
        made.append(("proceed" + state + ".tif", make_badge(root, (80, 15), "PROCEED", top, bottom, border, (255, 255, 255), 0.35)))
    for name, glyph, states in DIAMONDS:
        base, ext = os.path.splitext(name)
        for state in states:
            made.append((base + state + ext, make_diamond((32, 32), glyph, 0.32, state)))
    for name, size, glyph, pad in PLAIN:
        made.append((name, make_plain(size, glyph, pad)))
    for name, colour in LIGHTS:
        made.append((name, make_light((12, 12), colour)))
    for i, word in enumerate(DIGITS):
        for state in ("", "_h"):
            made.append(("dialler/%s%s.tif" % (word, state), make_text_button(root, (29, 29), str(i + 1), state)))
    for name, text in TAGS:
        size = (12, 12) if name.endswith("proxy.tif") else (20, 15)
        made.append((name, make_text_button(root, size, text, "", "Exo2-Variable.ttf", 0.62)))
    made.append(("software/proxybypass.tif", make_icon((32, 32), g_shield, 0.2, "")))
    made.append(("mainmenu/optionyes.tif", make_checkbox((15, 15), True)))
    made.append(("mainmenu/optionno.tif", make_checkbox((15, 15), False)))
    made.append(("passwordscreen.tif", make_login_panel(root, (220, 110), "Enter Password to continue",
                                                         [("", 38, 66, 145, 14)])))
    made.append(("userid.tif", make_login_panel(root, (220, 120), "User authorisation required",
                                                 [("Name", 59, 55, 148, 15), ("Code", 59, 81, 148, 15)])))
    return made


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, "..", ".."))
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(root, "uplink", "content", "glasswire"))
    ap.add_argument("--sheet", help="also write an enlarged preview sheet (PNG) of the @4x images")
    args = ap.parse_args()

    count = 0
    sheet_items = []
    for scale in (1, 2, 3, 4):
        set_scale(scale)
        for rel, im in build(args.out, args.out):
            save_tif(im, os.path.join(args.out, scaled_name(rel, scale)))
            count += 1
            if scale == 4:
                sheet_items.append(im)
    set_scale(1)

    if args.sheet:
        cell = 140
        cols = 10
        rows = (len(sheet_items) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * cell, rows * cell), (40, 0, 40))
        for i, im in enumerate(sheet_items):
            im = im.copy()
            im.thumbnail((cell - 8, cell - 8))
            sheet.paste(im, ((i % cols) * cell + 4, (i // cols) * cell + 4))
        sheet.save(args.sheet)

    print("wrote %d images to %s" % (count, args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
