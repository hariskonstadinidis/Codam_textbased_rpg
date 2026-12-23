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
GLASS = (838, 343, 617, 289)  # centre x, y, half width, half height
TEXT = (318, 93, 1023, 499)   # x, y, w, h: 92 x 26 cells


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


def d_shell(x, y):
    top = rbox(x, y, 833, 334, 741, 329, np.where(y < 334, 210, 120), barrel=0.03)
    base = rbox(x, y, 833, 797, 758, 140, 86, taper=0.08)
    return smin(top, base, 62)


def d_face(x, y):
    return rbox(x, y, 836, 342, 699, 314, np.where(y < 342, 176, 122), barrel=0.028)


def d_tray(x, y):
    return rbox(x, y, 836, 790, 714, 106, 56, taper=0.06)


def d_glass(x, y):
    return rbox(x, y, *GLASS, np.where(y < GLASS[1], 150, 135), barrel=0.025)


def blur(a, sigma):
    """Gaussian blur of a float field, wrapping at its edges."""
    f = [np.exp(-2 * (np.pi * sigma * np.fft.fftfreq(n)) ** 2) for n in a.shape]
    return np.fft.ifft2(np.fft.fft2(a) * f[0][:, None] * f[1][None, :]).real


def unit(a):
    return (a - a.mean()) / a.std()


def bell(v, at, width):
    return np.exp(-((v - at) / width) ** 2)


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
    pits = sum(blur(np.roll(pits, k, 1), 0.75 * px) for k in (0, round(px), round(2 * px)))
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
    times(shell, 1 + 0.008 * tex["mottle"] + 0.022 * tex["peel"] - 0.5 * tex["pits"] + 0.22 * tex["pitlit"])
    times(shell, 1 - 0.34 * smooth(893, 936, y))
    times(shell, 1 - 0.75 * bell(inner, 0, 2.2) + 0.2 * bell(inner, 6, 2.6))
    out[shell] *= np.array([0.965, 0.995, 1.03])

    # Panels: grain that shows in the light, and a bright bead round the glass.
    lit = np.clip(0.55 + 2.2 * lum, 0, 1.4)
    times(teal, 1 + 0.13 * lit * tex["leather"] + 0.015 * tex["mottle"])
    plus(teal, 0.075 * lit * np.clip(tex["spark"] - 1.5, 0, 2), (0.6, 1.0, 1.05))
    times(teal, 1 - 0.7 * bell(inner, 0, 2.4))
    plus(teal, 0.07 * bell(inner, -5, 1.6) * smooth(-0.2, 1, -np.sign(df)), (0.5, 0.9, 1.0))
    low = np.clip((y - 250) / 380, 0.12, 1)
    plus(teal, 0.40 * bell(dg, 12, 1.3) * low * (0.75 + 0.25 * tex["mottle"].clip(-1, 1)), (0.72, 0.86, 0.86))
    plus(teal, 0.10 * bell(dg, 17, 5) * low, (0.3, 0.8, 0.95))

    # The ring that holds the glass is in shadow.
    button = (np.hypot(x - 1472, y - 494) < 27) | (np.hypot(x - 1468, y - 545) < 12)
    times((part == 0) & (np.abs(dg) < 40) & ~button, 0.28 + 0.5 * bell(dg, 4, 1.2) * low)

    # Glass: olive black, warm at the rim, lamps bent round the corners.
    gone = 0.30 + 0.70 * np.maximum(bell(x, 480, 120), bell(x, 1200, 110))
    times(glass, 1 - (1 - gone) * smooth(130, 88, y))
    times(glass, (1 - 0.6 * smooth(480, 540, np.abs(x - GLASS[0])) * smooth(95, 130, y)) * (1 - 0.6 * smooth(560, 610, y)))
    plus(glass, 0.034 * bell(dg, -16, 26), (1.0, 0.85, 0.45))
    plus(glass, 0.8, (0.012, 0.040, 0.014))
    side = smooth(400, 540, np.abs(x - GLASS[0]))
    warm = (1.0, 0.80, 0.54)
    plus(glass, side * 0.70 * bell(dg, -36, 6.5) * bell(y, 178, 30), warm)
    plus(glass, side * 0.40 * bell(dg, -30, 5) * bell(y, 104, 12), warm)
    plus(glass, side * 0.10 * bell(dg, -21, 3) * bell(y, 205, 80), warm)
    plus(glass, side * 0.20 * (bell(dg, -24, 2.4) + bell(dg, -34, 2.4)) * bell(y, 268, 34), (1.0, 0.62, 0.2))
    plus(glass, side * 0.16 * bell(dg, -30, 6) * bell(y, 500, 42), (1.0, 0.75, 0.35))
    times(glass, 1 - 0.12 * (0.5 + 0.5 * np.cos(2 * np.pi * y / 3.7)))
    times(glass, 1 - 0.85 * bell(dg, 0, 5))

    # Caps and ball: only enough to stop them looking computed.
    times(key, 1 + 0.007 * tex["mottle"] + 0.012 * tex["peel"])
    times(ball, 1 + 0.03 * tex["peel"])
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
