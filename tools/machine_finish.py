#!/usr/bin/env python3
"""The outlines of the machine, and the surface laid over its raw render.

The render gives form and light; this adds what a moulded, used object has:
leather grain on the teal, dents and pits on the shell, lit lips where panels
meet, streaks and scanlines on the glass.  Run by machine.py, or on its own to
retouch without rendering again (keep the raw files with MACHINE_RAW=dir):

    python tools/machine_finish.py dir assets/machine.webp

Measures are pixels of a W x H drawing, y down.  GLASS and TEXT are repeated in
web/shell.html, which lays the canvas over the glass: change both together.
"""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

W, H = 1672, 941
GLASS = (831, 343, 613, 288)  # centre x, y, half width, half height
TEXT = (290, 93, 1080, 510)   # x, y, w, h: 90 x 25 cells


def rbox(x, y, cx, cy, hw, hh, r, barrel=0.0, taper=0.0):
    """Rounded box; `barrel` bows the sides out, `taper` widens it downwards."""
    u, v = x - cx, y - cy
    u = u / (1 + taper * v / hh)
    u, v = u * (1 + barrel * (v / hh) ** 2), v * (1 + barrel * (u / hw) ** 2)
    qx, qy = np.abs(u) - hw + r, np.abs(v) - hh + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def egg(x, y, cx, cy, hw, up, down, bow_up, bow_down, square=9.0):
    """Bulging rounded box: widest at cy, no straight side anywhere.

    Its sides bow with the power bow_up above cy and bow_down below, its top and
    bottom with the power `square`.  The distance is exact near the outline."""
    def level(x, y):
        v = y - cy
        side = (np.abs(v) / np.where(v < 0, up, down)) ** np.where(v < 0, bow_up, bow_down)
        return ((np.abs(x - cx) / hw) ** square + side + 1e-9) ** (1 / square)
    k = level(x, y)
    slope = np.hypot(level(x + .5, y) - level(x - .5, y), level(x, y + .5) - level(x, y - .5))
    return (k - 1) / np.maximum(slope, 1e-4)


def d_shell(x, y):
    top = egg(x, y, 830, 396, 731, 392.5, 225.5, 3.48, 2.72)
    base = rbox(x, y, 832, 814, 774.5, 123, 92, taper=0.04)
    return smin(top, base, 263)  # one skin: this wide blend is the neck


def d_face(x, y):
    return egg(x, y, 829, 335, 689.5, 303, 321, 2.97, 3.51)


def d_tray(x, y):
    return rbox(x, y, 834.5, 790, 723, 108, 58, taper=0.047)


def d_glass(x, y):
    return egg(x, y, 831, 203, 613, 148, 428.5, 2.29, 5.43)


def blur(a, sigma):
    """Gaussian blur of a float field, wrapping at its edges."""
    f = [np.exp(-2 * (np.pi * sigma * np.fft.fftfreq(n)) ** 2) for n in a.shape]
    return np.fft.ifft2(np.fft.fft2(a) * f[0][:, None] * f[1][None, :]).real


def unit(a):
    return (a - a.mean()) / a.std()


def bell(v, at, width):
    return np.exp(-((v - at) / width) ** 2)


# The room in the glass: from, to, bow, thickness on the outer and inner side,
# how sharply each end stops, strength, colour.  Drawn from the left-hand end.
WHITE, WARM, AMBER, OLIVE = (1.0, 0.95, 0.88), (1.0, 0.88, 0.71), (1.0, 0.62, 0.20), (0.80, 0.68, 0.26)
LAMPS = [
    ((396, 76), (545, 69), 1.5, 2.6, 4.2, 0.16, 0.22, 0.80, WHITE),     # ceiling
    ((1128, 69), (1266, 77), 1.5, 2.6, 4.2, 0.22, 0.16, 0.80, WHITE),
    ((420, 77), (640, 72), 1.5, 5, 9, 0.4, 0.5, 0.12, WHITE),
    ((1040, 71), (1250, 79), 1.5, 5, 9, 0.5, 0.4, 0.12, WHITE),
    ((275, 123), (320, 91), 4, 2.2, 3.6, 0.35, 0.22, 0.62, WARM),       # shoulders
    ((264, 204), (287, 146), 3, 2.8, 6.0, 0.55, 0.22, 0.95, WARM),
    ((260, 220), (290, 146), 3, 6, 11, 0.5, 0.3, 0.16, WARM),
    ((241, 210), (262, 145), 4, 1.3, 1.8, 0.45, 0.35, 0.20, WARM),
    ((1347, 95), (1388, 133), 5, 1.8, 3.0, 0.4, 0.5, 0.16, WHITE),
    ((1374, 146), (1393, 191), 2, 2.4, 4.6, 0.2, 0.3, 0.90, WARM),
    ((1370, 144), (1396, 200), 2, 5, 10, 0.4, 0.4, 0.15, WARM),
    ((1396, 152), (1412, 215), 3, 1.3, 1.8, 0.4, 0.5, 0.18, WARM),
    ((258, 271), (261, 240), 0, 1.1, 1.4, 0.3, 0.3, 0.52, AMBER),       # windows
    ((269, 272), (271, 241), 0, 1.1, 1.4, 0.3, 0.3, 0.46, AMBER),
    ((1383, 200), (1389, 230), 0, 1.4, 2.0, 0.2, 0.4, 0.48, (1.0, 0.70, 0.32)),
    ((1392, 196), (1398, 230), 0, 1.4, 2.0, 0.2, 0.4, 0.72, (1.0, 0.75, 0.42)),
    ((1387, 232), (1390, 276), 0, 1.4, 1.8, 0.3, 0.6, 0.16, OLIVE),
    ((1398, 230), (1402, 266), 0, 1.4, 1.8, 0.3, 0.6, 0.16, OLIVE),
    ((245, 350), (246, 292), 0, 1.0, 1.2, 0.5, 0.4, 0.20, OLIVE),
    ((254, 352), (255, 290), 0, 1.0, 1.3, 0.5, 0.4, 0.26, OLIVE),
    ((264, 345), (264, 294), 0, 0.9, 1.1, 0.5, 0.4, 0.13, OLIVE),
    ((1396, 290), (1397, 352), 0, 1.0, 1.3, 0.4, 0.5, 0.26, OLIVE),
    ((1411, 292), (1411, 350), 0, 0.9, 1.2, 0.4, 0.5, 0.18, OLIVE),
    ((264, 522), (256, 452), 2, 1.6, 3.0, 0.5, 0.4, 0.34, (1.0, 0.78, 0.42)),
    ((1402, 456), (1390, 522), 2, 1.6, 3.0, 0.4, 0.5, 0.46, (1.0, 0.74, 0.38)),
]


def streak(x, y, a, b, bow, outer, inner, start, stop):
    """A bent light between two points, sharper on its outer side (its left)."""
    a, b = np.array(a, float), np.array(b, float)
    n = np.hypot(*(b - a))
    ux, uy = (b - a) / n
    t = ((x - a[0]) * ux + (y - a[1]) * uy) / n
    s = -(x - a[0]) * uy + (y - a[1]) * ux + bow * 4 * t * (1 - t)
    ends = smooth(0, start, t) * smooth(1, 1 - stop, t)
    # It thins out towards its ends, as a lamp does in a curved mirror.
    width = np.where(s < 0, outer, inner) * (0.45 + 0.55 * np.sqrt(ends))
    return ends * np.exp(-np.abs(s / width) ** 2.4)


def surfaces(shape, px):
    """The texture fields, for a whole drawing at px pixels per unit."""
    rng = np.random.default_rng(42)

    def noise(sigma):
        return unit(blur(rng.standard_normal(shape), sigma * px))
    # Leather: worms of creases from the zero lines of a noise field.
    crease = noise(1.0) + 0.6 * noise(1.9)
    leather = blur(np.exp(-(crease * 1.7) ** 2), 0.32 * px)
    leather = unit(np.roll(leather, -1, 0) - np.roll(leather, 1, 0))
    peel = noise(0.9) + 0.6 * noise(1.8)
    peel = unit(np.roll(peel, -1, 0) - np.roll(peel, 1, 0))
    # Pits: rare points, dark above and lit below.
    pits = np.zeros(shape)
    n = 1500
    ys, xs = rng.integers(0, shape[0], n), rng.integers(0, shape[1], n)
    pits[ys, xs] = rng.random(n) ** 2
    pits = sum(blur(np.roll(pits, k, 1), 0.75 * px) for k in (0, round(px)))
    pits /= pits.max()
    return dict(leather=leather, peel=peel, mottle=noise(9), spark=noise(0.7),
                pits=pits, pitlit=np.roll(pits, round(1.8 * px), 0))


def dress(rgb, part, x, y, tex):
    """rgb in 0..1; part, x, y and the textures all cover the same pixels."""
    out = rgb.copy()
    lum = rgb.mean(2)
    shell, teal, glass, key, ball = (part == k for k in (1, 2, 3, 4, 5))
    dg, df, dt = d_glass(x, y), d_face(x, y), d_tray(x, y)
    inner = np.minimum(df, dt)  # >0 on the shell, <0 on the panels

    def times(mask, k):
        out[mask] *= np.broadcast_to(k, lum.shape)[mask][:, None]

    def plus(mask, k, colour):
        out[mask] += np.broadcast_to(k, lum.shape)[mask][:, None] * np.array(colour)

    # Shell: soft unevenness, orange peel, pits; darker towards the desk.
    times(shell, 1 + 0.008 * tex["mottle"] + 0.015 * tex["peel"] - 0.32 * tex["pits"] + 0.16 * tex["pitlit"])
    times(shell, 1 - 0.24 * bell(y, 672, 14) * smooth(1500, 1380, np.abs(2 * (x - GLASS[0]))))
    plus(shell, 0.08 * smooth(904, 934, y), (1.0, 0.88, 0.62))
    plus(shell, 0.20 * bell(inner, 5, 3) * smooth(886, 896, y), (1.0, 0.95, 0.85))
    plus(shell, 0.09 * bell(inner, 4, 1.6), (1.0, 0.95, 0.88))
    times(shell, 1.04 * (1 - 0.20 * smooth(893, 930, y)) * (1 - 0.14 * smooth(70, 12, y)))
    plus(shell, 0.16 * bell(inner, 5, 2.2) * smooth(430, 640, y) * smooth(690, 672, y), (1.0, 0.95, 0.85))
    times(shell, 1 - 0.75 * bell(inner, 0, 2.2) + 0.2 * bell(inner, 6, 2.6))
    times(shell, 1 - 0.18 * smooth(1360, 1490, x) * bell(y, 640, 60))
    out[shell] *= np.array([0.970, 1.022, 1.060])
    plus(shell, 0.13 * bell(d_shell(x, y), -10, 4) * smooth(330, 60, y), (0.9, 0.93, 0.95))
    knob = (part == 0) & (np.abs(x - GLASS[0]) > 700) & (np.abs(y - 339) < 85)
    out[knob] = 0.35 * out[knob] + 0.65 * lum[knob][:, None] * np.array((0.95, 1.0, 0.98))
    back = np.hypot((np.abs(x - GLASS[0]) - 733) / 8.5, (y - 339) / 72) < 1  # its inner side, away from the light
    times(knob & back, 0.35)

    # Panels: grain that shows in the light, and a bright bead round the glass.
    out[teal & (y > 676)] *= np.array((0.70, 1.28, 1.18))
    times(teal, 1 + 0.17 * smooth(690, 640, y))
    lit = np.clip(0.55 + 2.2 * lum, 0, 1.4) * (1 - 0.6 * smooth(660, 690, y))
    times(teal, 1 + 0.13 * lit * tex["leather"] + 0.015 * tex["mottle"])
    plus(teal, 0.075 * lit * np.clip(tex["spark"] - 1.5, 0, 2), (0.6, 1.0, 1.05))
    times(teal, 1 - 0.7 * bell(inner, 0, 2.4))
    plus(teal, 0.07 * bell(inner, -5, 1.6) * smooth(-0.2, 1, -np.sign(df)), (0.5, 0.9, 1.0))
    # One bead runs round the opening, brightest where it turns at the bottom.
    v = np.clip((y - GLASS[1]) / GLASS[3], -1, 1)
    at = 21 - 7 * np.abs(v) ** 3
    turn = np.maximum(bell(x, 290, 65), bell(x, 1385, 60)) * smooth(500, 590, y)
    low = 0.10 + 0.10 * smooth(420, 600, y) + 0.75 * turn + 0.12 * smooth(620, 640, y)
    plus(teal, low * bell(dg, at, 1.1) * (0.8 + 0.2 * tex["spark"].clip(-1, 1)), (1.0, 0.94, 0.85))
    plus(teal, 0.10 * low * bell(dg, at, 5), (0.3, 0.8, 0.95))
    plus(teal, 0.50 * streak(x, y, (194, 222), (218, 122), 5, 7, 5, 0.5, 0.5)
         * (0.75 + 0.25 * tex["leather"].clip(-1, 1)), (1.0, 0.80, 0.56))
    times(teal, 1 - 0.30 * smooth(at, at - 5, dg))
    times(teal, 1 - 0.85 * smooth(5, 0, dg))

    glow = (part == 0) & (np.hypot(x - 1468, y - 545) < 9)
    plus(glow, 0.6 * bell(np.hypot(x - 1467, y - 544), 0, 3.5), (0.9, 0.7, 0.5))

    # Glass: olive black, warm inside the rim, with the lamps of the room in it.
    # Painted whole, so its edge is as smooth as the outline.
    pane = np.zeros_like(rgb) + np.array((0.010, 0.030, 0.011))
    # (dg is only a distance near the outline, so this keeps to the border.)
    border = smooth(0.62, 0.80, np.maximum(np.abs(x - GLASS[0]) / GLASS[2], np.abs(y - GLASS[1]) / GLASS[3]))
    rim = border * smooth(0, -30, dg) * np.exp(-np.clip(-dg - 32, 0, None) / 30)
    pane += (0.068 * rim * (0.35 + 0.65 * smooth(400, 560, np.abs(x - GLASS[0]))))[..., None] * np.array((1.0, 1.0, 0.45))
    pane += (0.05 * border * bell(dg, -4, 1.3) * smooth(420, 120, y))[..., None] * np.array((1.0, 0.95, 0.8))
    lines = 0.5 + 0.5 * np.cos(2 * np.pi * y / 3.7)
    pane *= (1 - 0.12 * lines)[..., None]
    for a, b, bow, outer, inner, start, stop, k, colour in LAMPS:
        light = k * streak(x, y, a, b, bow, 1.25 * outer, 1.3 * inner, start, stop)
        pane += (light * (1 - 0.04 * lines))[..., None] * np.array(colour)
    cover = smooth(0.6, -0.6, dg)[..., None]
    out = out * (1 - cover) + pane * cover

    # The lamps are warm; paint is not.
    pale = smooth(0.28, 0.6, out[key][:, 1])[:, None]
    out[key] *= np.array((0.84, 1.08, 1.17)) * (1 - pale) + np.array((1.06, 1.05, 1.12)) * pale
    ink = (part == 0) & (dt < 0) & (lum > 0.4)
    out[ink] *= np.array((0.98, 1.05, 1.18))

    # Caps and ball: only enough to stop them looking computed.
    times(key, 1 + 0.007 * tex["mottle"] + 0.012 * tex["peel"])
    times(ball, 0.5)
    for bx, by, bw, bh, k, colour in ((1419, 746, 20, 12, 0.40, (0.95, 1.0, 1.0)), (1419, 752, 44, 24, 0.09, (0.9, 1, 1)),
                                      (1381, 768, 8, 8, 0.46, (1.0, 0.62, 0.32)), (1384, 770, 18, 18, 0.16, (1.0, 0.6, 0.3)),
                                      (1468, 768, 10, 16, 0.12, (1.0, 0.65, 0.35))):
        plus(ball, k * bell(x, bx, bw) * bell(y, by, bh), colour)
    times(ball, 1 + 0.05 * tex["peel"])
    plus(ball, 0.05 * lum * np.clip(tex["spark"] - 1.2, 0, 2), (1, 0.95, 0.85))
    return np.clip(out, 0, 1)


def finish(raw, out):
    def load(name):
        im = Image.open(os.path.join(raw, name + ".png")).convert("RGBA")
        a = np.asarray(im, float) / 255
        p = np.asarray(Image.open(os.path.join(raw, name + "-parts.png")).convert("RGB"), float)[:, :, 0] / 255
        # A little contrast, as a photograph would have.
        return np.minimum(1, 1.1 * a[:, :, :3] ** 1.14), a[:, :, 3], np.rint(p * 10).astype(int)

    rgb, alpha, part = load("up")
    h, w = alpha.shape
    px = w / W
    x, y = np.meshgrid((np.arange(w) + 0.5) / px, (np.arange(h) + 0.5) / px)
    tex = surfaces((h, w), px)

    def picture(rgb, part, box=None):
        s = np.s_[box[1]:box[3], box[0]:box[2]] if box else np.s_[:, :]
        a = dress(rgb[s], part[s], x[s], y[s], {k: v[s] for k, v in tex.items()})
        im = Image.fromarray(np.rint(a * 255).astype(np.uint8))
        return im.filter(ImageFilter.UnsharpMask(1.0 * px, 35, 0))

    im = picture(rgb, part)
    im.putalpha(Image.fromarray(np.rint(alpha * 255).astype(np.uint8)))
    im.save(out, quality=84, alpha_quality=90, method=6)

    with open(os.path.join(raw, "keys.json")) as f:
        keys = json.load(f)
    bx, by, bw, bh = keys["box"]
    box = [round(v * px) for v in (bx, by, bx + bw, by + bh)]
    sheet = Image.new("RGB", (box[2] - box[0], 2 * (box[3] - box[1])))
    for half in (0, 1):
        r, _, p = load("down%d" % half)
        sheet.paste(picture(r, p, box), (0, half * (box[3] - box[1])))
    stem = os.path.splitext(out)[0]
    sheet.save(stem + "-keys.webp", quality=84, method=6)
    keys["box"] = [round(v / px, 2) for v in (box[0], box[1], box[2] - box[0], box[3] - box[1])]
    with open(stem + "-keys.json", "w") as f:
        json.dump(keys, f, separators=(",", ":"))
    for f in (out, stem + "-keys.webp"):
        print(f, os.path.getsize(f) // 1024, "KB")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: machine_finish.py <raw dir> <out.webp>")
    finish(*sys.argv[1:])
