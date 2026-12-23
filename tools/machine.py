#!/usr/bin/env python3
"""Models and renders the terminal the game sits in (assets/machine.webp).

Original art: every shape below is written here, nothing is traced or imported.
Only needed to change the picture; `make web` uses the committed file.

    uv venv -p 3.13 bl && uv pip install -p bl bpy==5.3.1 pillow numpy
    bl/bin/python tools/machine.py assets/machine.webp [width] [samples]

The outlines and the surface texture are in machine_finish.py.
"""
import json
import math
import os
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from machine_finish import GLASS, H, W, d_face, d_glass, d_shell, d_tray, finish, smooth  # noqa: E402

OUT = sys.argv[1] if len(sys.argv) > 1 else "machine.webp"
WIDTH = int(sys.argv[2]) if len(sys.argv) > 2 else 2200
SAMPLES = int(sys.argv[3]) if len(sys.argv) > 3 else 32

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def world(x, y, z=0.0):
    return ((x - W / 2) / 100, (H / 2 - y) / 100, z / 100)


# --- materials -----------------------------------------------------------------
def srgb(h):
    c = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c] + [1]


def material(name, colour, rough, coat=0.0, shine=0.5, speckle=0.0, emit=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = srgb(colour)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Specular IOR Level"].default_value = shine
    b.inputs["Coat Roughness"].default_value = 0.12
    if emit:
        b.inputs["Emission Color"].default_value = srgb(emit[0])
        b.inputs["Emission Strength"].default_value = emit[1]
    if speckle:
        pos = nt.nodes.new("ShaderNodeNewGeometry")
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 60
        noise.inputs["Detail"].default_value = 4
        nt.links.new(pos.outputs["Position"], noise.inputs["Vector"])
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        base = np.array(srgb(colour))
        ramp.color_ramp.elements[0].position = 0.3
        ramp.color_ramp.elements[1].position = 0.7
        ramp.color_ramp.elements[0].color = list(base[:3] * (1 - speckle)) + [1]
        ramp.color_ramp.elements[1].color = list(np.minimum(base[:3] * (1 + speckle), 1)) + [1]
        nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
        nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    return m


CREAM = material("cream", "#D8C9B4", 0.42, coat=0.12, speckle=0.04)
TEAL = material("teal", "#003C52", 0.42, shine=0.1, speckle=0.1)
RUBBER = material("rubber", "#0B1012", 0.45)
BLACK = material("black", "#0A0A0A", 0.33)
KNOB = material("knob", "#1D1F20", 0.4)
GLASSM = material("glass", "#020403", 0.2)
KEY = material("key", "#FFFFFF", 0.38, coat=0.12, shine=0.3)
at = KEY.node_tree.nodes.new("ShaderNodeVertexColor")  # caps are shaded by hand, below
at.layer_name = "cap"
KEY.node_tree.links.new(at.outputs["Color"], KEY.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
RIM = material("rim", "#0A5068", 0.18, coat=0.8)
WELL = material("well", "#01141B", 0.8, shine=0.05)
INK = material("ink", "#F3EEDC", 0.6)
INKD = material("inkdark", "#052429", 0.6)
LED = material("led", "#4BE04B", 0.3, emit=("#5CFF50", 5.0))


# --- flat shapes as distance fields, raised into relief ----------------------------
def relief(name, dist, height, mat, step=2.0, pad=40):
    """A height field over dist<0, its rim snapped to the exact outline."""
    xs, ys = np.arange(-pad, W + pad, step), np.arange(-pad, H + pad, step)
    x, y = np.meshgrid(xs, ys)
    d = dist(x, y)
    inside = d < 0
    keep = inside[:-1, :-1] | inside[1:, :-1] | inside[:-1, 1:] | inside[1:, 1:]
    for _ in range(3):
        d = dist(x, y)
        gx = dist(x + .5, y) - dist(x - .5, y)
        gy = dist(x, y + .5) - dist(x, y - .5)
        g = np.maximum(gx * gx + gy * gy, 1e-3)
        out = (d > 0) & (d < 3 * step)
        x = np.where(out, x - d * gx / g, x)
        y = np.where(out, y - d * gy / g, y)
    z = height(x, y, np.minimum(dist(x, y), 0))
    n = x.shape[1]
    idx = np.arange(x.size).reshape(x.shape)
    quads = np.stack([idx[1:, :-1][keep], idx[1:, 1:][keep], idx[:-1, 1:][keep], idx[:-1, :-1][keep]], 1)
    used, quads = np.unique(quads, return_inverse=True)
    quads = quads.reshape(-1, 4)
    co = np.stack([(x.ravel() - W / 2) / 100, (H / 2 - y.ravel()) / 100, z.ravel() / 100], 1)[used]
    me = bpy.data.meshes.new(name)
    me.from_pydata(co.tolist(), [], quads.tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(quads), bool))
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    return ob


TILT = math.radians(50)  # how far the keyboard leans away from facing us
TRAY_Y = 676.0           # where the desk part starts to come forward


def lean(y):
    s = 26.0  # softened corner between the upright and the tray
    t = (y - TRAY_Y) / s
    return math.tan(TILT) * s * np.logaddexp(0, t)


def tube(d, r):
    t = np.clip(-d / r, 0, 1)
    return r * np.sqrt(np.maximum(1 - (1 - t) ** 2, 0))


def z_shell(x, y, d):
    # A soft lip all round, dipping just before each inset panel.
    inner = np.minimum(d_face(x, y), d_tray(x, y))
    z = tube(d, 30) + lean(y)
    return z - 16 * smooth(11, -2, inner) - 240 * smooth(0, -8, inner)


def z_face(x, y, d):
    # A funnel: flat near the shell, falling away towards the glass.
    g = d_glass(x, y)
    return 13 + tube(d, 9) * 0.6 - 24 * smooth(60, 8, g) ** 1.2 - 10 * smooth(10, 2, g) - 240 * smooth(-4, -9, g)


def z_glass(x, y, d):
    cx, cy, hw, hh = GLASS
    u, v = (x - cx) / hw, (y - cy) / hh
    return -34 + 46 * (1 - np.abs(u) ** 2.6 * 0.5 - np.abs(v) ** 2.6 * 0.5) + tube(d, 40) * 0.6 - 26


relief("shell", d_shell, z_shell, CREAM)
relief("face", d_face, z_face, TEAL)
relief("tray", d_tray, lambda x, y, d: 4 + tube(d, 9) * 0.8 + lean(y), TEAL)
relief("gasket", lambda x, y: d_glass(x, y) - 4, lambda x, y, d: -27 + tube(d, 5), RIM)
relief("glass", d_glass, z_glass, GLASSM)


# --- solid parts -------------------------------------------------------------------
def add(name, me, mat, matrix, bevel=0.0):
    me.materials.clear()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    me.transform(matrix)  # into the mesh: an object cannot carry the shear of a key
    scene.collection.objects.link(ob)
    if bevel:
        b = ob.modifiers.new("bevel", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 4, "ANGLE"
        b.angle_limit = math.radians(25)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    return ob


def prism(rings):
    """Closed mesh from equal-length rings of points, bottom to top."""
    n = len(rings[0])
    vs = [p for r in rings for p in r]
    fs = [[k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i]
          for k in range(len(rings) - 1) for i in range(n)]
    fs += [list(range(n))[::-1], list(range((len(rings) - 1) * n, len(rings) * n))]
    me = bpy.data.meshes.new("prism")
    me.from_pydata(vs, [], fs)
    return me


FLARE = 0.00042  # the tray comes towards us, so it widens down the picture


def on_tray(x, y, lean_in=False):
    """A frame lying on the tray at drawing position x, y; +z is off the tray."""
    z = float(lean(np.float64(y))) + 4 + 7
    right = Vector((1, 0, 0))
    up = Vector((-(x - W / 2) * FLARE * math.cos(TILT) if lean_in else 0, math.cos(TILT), -math.sin(TILT)))
    out = Vector((0, math.sin(TILT), math.cos(TILT)))
    m = Matrix((right, up, out)).transposed().to_4x4()
    m.translation = Vector(world(x, y, z))
    return m


FONT = None
for p in ("/usr/share/fonts/opentype/inter/Inter-Bold.otf",
          "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"):
    if os.path.exists(p):
        FONT = bpy.data.fonts.load(p)
        break


def label(text, frame, dx, dy, size, mat):
    cu = bpy.data.curves.new("label", "FONT")
    cu.body, cu.size, cu.extrude = text, size / 100, 0.002
    cu.align_x, cu.align_y = "CENTER", "CENTER"
    if FONT:
        cu.font = FONT
    cu.materials.append(mat)
    ob = bpy.data.objects.new("label", cu)
    ob.matrix_world = frame @ Matrix.Translation((dx / 100, dy / 100, 0)) @ Matrix.Diagonal((1.14, 1, 1, 1))
    scene.collection.objects.link(ob)


KEYH = 29
KEYMAP = {}      # name -> x, y, w, h of what moves when it is pressed, half of the sheet,
                 # and how far its top edge leans sideways
KEYPARTS = []




def outline(a, b, rad, bow=0.0, dy=0.0, z=0.0):
    """A rounded rectangle as points, its front edge bowed out."""
    pts = []
    for q, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for k in range(9):
            t = math.pi / 2 * (q + k / 8)
            pts.append((sx * (a - rad) + rad * math.cos(t), sy * (b - rad) + rad * math.sin(t)))
        nx, ny = ((-1, 1), (-1, -1), (1, -1), (1, 1))[q]
        p, n = pts[-1], (nx * (a - rad if q % 2 == 0 else a), ny * (b if q % 2 == 0 else b - rad))
        for k in range(1, 8):  # along the straight side to the next corner
            pts.append((p[0] + (n[0] - p[0]) * k / 8, p[1] + (n[1] - p[1]) * k / 8))
    return [(u / 100, (v - (bow * (1 - (u / a) ** 2) if v < 0 else 0) + dy) / 100, z / 100) for u, v in pts]


# A cap from its skirt to the middle of its dished top: how far in, how high,
# corner radius, and which colour.  The thin "rim" is the edge that catches light.
CAP = [(0, -5, 5, "low"), (0.8, 4, 5.5, "low"), (3.6, 16, 6, "side"), (6.6, KEYH - 3, 6.8, "side"),
       (7.7, KEYH - 0.8, 7, "rim"), (8.3, KEYH - 0.1, 7, "rim"), (9.1, KEYH, 6.8, "top"),
       (11, KEYH - 0.6, 6, "top"), (14.5, KEYH - 1.3, 4.5, "top")]
SHADES = {  # bluer than they come out: the lamps are warm
    False: {"low": "#053643", "side": "#07586E", "rim": "#62BCCB", "top": "#067189"},
    True: {"low": "#23918F", "side": "#46BFBC", "rim": "#DEFFFF", "top": "#78DEE2"},
}


def cap(w, h, light):
    rings, tints = [], []
    for inset, z, rad, tint in CAP:
        ring = outline(w / 2 - inset * 0.92, h / 2 - inset * 0.95, rad, bow=inset * 0.28, dy=inset * 0.3, z=z)
        rings.append(ring)
        tints += [srgb(SHADES[light][tint])] * len(ring)
    me = prism(rings)
    col = me.color_attributes.new("cap", "FLOAT_COLOR", "POINT")
    col.data.foreach_set("color", [c for t in tints for c in t])
    return me


def key(x, y, w, h, text, light):
    f, flat = on_tray(x, y, True), on_tray(x, y)
    # The well the keys stand in: a dark pad under each, run together.
    base = -30, 1.2 + len(KEYMAP) * 2e-3
    add("well", prism([outline(w / 2 + 5, h / 2 + 6, 8, z=z) for z in base]), WELL, f)
    body = add("key", cap(w, h, light), KEY, f)
    top = flat @ Matrix.Translation((-(x - W / 2) * FLARE * 0.02, 0.018, (KEYH - 0.7) / 100))
    ink = INKD if light else INK
    y0 = y - VKEY / 2 * math.cos(TILT) - KEYH * math.sin(TILT)
    name = {"": "Space"}.get(text, text.split("\n")[-1])
    if name in KEYMAP:
        name += "2"  # the right-hand shift, alt and ctrl
    row = int((y - ROW0) / PITCH + 0.5)
    tall = VKEY * math.cos(TILT) + KEYH * math.sin(TILT)
    KEYMAP[name] = [round(v, 1) for v in (x - w / 2 - 1, y0, w + 2, tall + 2)] + [row % 2, round(-(x - W / 2) * FLARE * math.cos(TILT) * VKEY / 2, 1)]
    first = len(scene.collection.objects)
    if text in ARROWS:
        a = ARROWS[text]
        tri = [(math.cos(a + t) * .11, math.sin(a + t) * .11, 0) for t in (0, 2.1, -2.1)]
        me = bpy.data.meshes.new("arrow")
        me.from_pydata(tri, [], [[0, 1, 2]])
        add("arrow", me, ink, top)
    elif "\n" in text:
        a, b = text.split("\n")
        label(a, top, 0, 7.5, 16.5, ink)
        label(b, top, 0, -8, 17.5, ink)
    else:
        label(text, top, 0, 0, 31 if len(text) == 1 else 20 if light else 14.5, ink)
    KEYPARTS.extend((row, ob) for ob in [body] + list(scene.collection.objects)[first:])


ARROWS = {"<-": math.pi, "->": 0.0, "^^": math.pi / 2, "vv": -math.pi / 2}
U, ROW0, PITCH = 62, 727, 36.8
VKEY = PITCH / math.cos(TILT) - 5


def ones(names, w):
    return [(t, w) for t in names.split(" ")]


ROWS = [  # where the row starts, then legend and width in units
    (210, [("ESC", 1.05)] + ones("!\n1 @\n2 #\n3 $\n4 %\n5 ^\n6 &\n7 *\n8 (\n9 )\n0 _\n- +\n=", .975) + [("DEL", 1.25)]),
    (193, [("TAB", 1.4)] + ones("Q W E R T Y U I O P {\n[ }\n]", .985) + [("BACK", 1.35)]),
    (177, [("CAPS", 1.85)] + ones("A S D F G H J K L :\n; \"\n'", 1) + [("ENTER", 2)]),
    (167, [("SHIFT", 2.35)] + ones("Z X C V B N M <\n, >\n. ?\n/", 1.02) + [("SHIFT", 2.55)]),
    (207, [("CTRL", 1.6), ("ALT", 1.55), ("", 7.5), ("ALT", 1.5), ("CTRL", 1.65)]),
]
for r, (x, row) in enumerate(ROWS):
    for text, w in row:
        light = len(text) > 1 and "\n" not in text
        key(x + w * U / 2, ROW0 + r * PITCH, w * U - 6, VKEY, text, light)
        x += w * U
for r, pair in enumerate((("INS", "HOME"), ("PGUP", "PGDN"))):
    for c, t in enumerate(pair):
        key(1172 + r * 8 + c * 66, ROW0 + r * PITCH, 60, VKEY, t, False)
key(1231, ROW0 + 2.6 * PITCH, 54, VKEY, "^^", True)
for c, t in enumerate(("<-", "vv", "->")):
    key(1236 + (c - 1) * 57, ROW0 + 3.6 * PITCH, 54, VKEY, t, True)


def lathe(profile, seg=96, ridges=0, depth=0.0):
    """Turned around z; `ridges` cuts grooves into it."""
    rings = []
    for r, z in profile:
        ring = []
        for i in range(seg):
            a = 2 * math.pi * i / seg
            k = depth * max(0.0, math.cos(a * ridges)) ** 0.5 if ridges else 0
            ring.append(((r - k) / 100 * math.cos(a), (r - k) / 100 * math.sin(a), z / 100))
        rings.append(ring)
    return prism(rings)


BALL = (1420, 786)
f = on_tray(*BALL)
add("socket", lathe([(98, -8), (98, -2), (94, 3), (86, 3), (81, -3), (78, -8), (40, -10)]), RUBBER, f)
bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=0.79)
ball = bpy.context.object
ball.matrix_world = f @ Matrix.Translation((0, 0, -0.05))
bpy.ops.object.shade_smooth()
ball.data.materials.append(BLACK)

for side in (-1, 1):  # brightness knobs, half behind the shell
    m = Matrix.Translation(world(832 + side * 722, 339, -66)) @ Matrix.Rotation(side * math.pi / 2, 4, "Y")
    add("dial", lathe([(75, 0), (75, 44), (72, 50), (62, 52)], 432, 54, 3.6), KNOB, m)

m = Matrix.Translation(world(1472, 494, -6))
add("socket2", lathe([(26, -30), (26, 18), (23, 21), (20, 18)]), RUBBER, m)
add("button", lathe([(19, -10), (19, 27), (17, 31), (12, 33)]), KNOB, m)
add("led", lathe([(7, -10), (7, 16), (5, 20), (2, 22)], 32), LED,
    Matrix.Translation(world(1468, 545, -6))).visible_glossy = False


# --- light and camera ----------------------------------------------------------------
def area(loc, target, size, power, colour):
    li = bpy.data.lights.new("area", "AREA")
    li.shape, li.size, li.size_y, li.energy = "RECTANGLE", size[0], size[1], power
    li.color = srgb(colour)[:3]
    ob = bpy.data.objects.new("area", li)
    ob.location = loc
    ob.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(ob)
    return ob


area((-5, 13, 8), (0, 0, 0), (2.4, 1.6), 1450, "#FFF1DF")
area((5, 13, 8), (0, 0, 0), (2.4, 1.6), 1250, "#FFF1DF")
area((-17, 4, 6), (0, 0, 0), (1.6, 6), 900, "#FFC88A")
area((17, 4, 6), (0, 0, 0), (1.6, 6), 760, "#FFC88A")
area((0, 5, 22), (0, -1, 0), (12, 5), 230, "#FFF6EA").visible_glossy = False
wd = bpy.data.worlds.new("world")
scene.world = wd
wd.use_nodes = True
wd.node_tree.nodes["Background"].inputs[0].default_value = srgb("#24402E")
wd.node_tree.nodes["Background"].inputs[1].default_value = 0.4

cam = bpy.data.cameras.new("cam")
cam.type, cam.ortho_scale = "ORTHO", W / 100
co = bpy.data.objects.new("cam", cam)
co.location = (0, 0, 30)
scene.collection.objects.link(co)
scene.camera = co

scene.render.engine = "CYCLES"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 6
scene.render.film_transparent = True
scene.render.resolution_x = WIDTH
scene.render.resolution_y = round(WIDTH * H / W)
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"


# Which part each pixel shows, for the finish: a second, flat render.
PARTS = {"cream": 1, "teal": 2, "glass": 3, "key": 4, "black": 5}


def flat(on):
    for m in bpy.data.materials:
        nt = m.node_tree
        out = nt.nodes["Material Output"]
        if on:
            em = nt.nodes.get("flat") or nt.nodes.new("ShaderNodeEmission")
            em.name = "flat"
            v = PARTS.get(m.name, 0) / 10
            em.inputs["Color"].default_value = (v, v, v, 1)
            nt.links.new(em.outputs[0], out.inputs["Surface"])
        else:
            nt.links.new(nt.nodes["Principled BSDF"].outputs[0], out.inputs["Surface"])


def render(name, border=None):
    r = scene.render
    r.use_border = bool(border)
    if border:  # x, y, w, h in drawing pixels
        x, y, w, h = border
        r.border_min_x, r.border_max_x = x / W, (x + w) / W
        r.border_min_y, r.border_max_y = 1 - (y + h) / H, 1 - y / H
    r.filepath = os.path.join(RAW, name + ".png")
    bpy.ops.render.render(write_still=True)
    flat(True)
    scene.cycles.samples, scene.cycles.use_denoising = 1, False
    scene.view_settings.view_transform = "Raw"
    r.filepath = os.path.join(RAW, name + "-parts.png")
    bpy.ops.render.render(write_still=True)
    flat(False)
    scene.cycles.samples, scene.cycles.use_denoising = SAMPLES, True
    scene.view_settings.view_transform = "Standard"


RAW = os.environ.get("MACHINE_RAW") or tempfile.mkdtemp()
os.makedirs(RAW, exist_ok=True)
render("up")

# The keyboard again with keys down, for the page to cut single keys from.  Only
# every other row at a time, so the rows around a cut-out key are where they were.
down = Matrix.Translation(Vector((0, math.sin(TILT), math.cos(TILT))) * -0.12)
x0 = min(k[0] for k in KEYMAP.values()) - 4
x1 = max(k[0] + k[2] for k in KEYMAP.values()) + 4
for half in (0, 1):
    for row, ob in KEYPARTS:
        if row % 2 == half:
            ob.matrix_world = down @ ob.matrix_world
    render("down%d" % half, (x0, 684, x1 - x0, 214))
    for row, ob in KEYPARTS:
        if row % 2 == half:
            ob.matrix_world = down.inverted() @ ob.matrix_world
with open(os.path.join(RAW, "keys.json"), "w") as fh:
    json.dump({"box": (x0, 684, x1 - x0, 214), "keys": KEYMAP}, fh)
finish(RAW, OUT)
