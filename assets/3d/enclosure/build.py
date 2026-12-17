"""Concept pendant case for the Buddy prototype, built from the sizes below (mm).

Run from anywhere:  blender -b --factory-startup -P build.py [-- --render]
Writes enclosure.blend and stl/. --render also writes renders/.

x = width, y = height (loop at 0, USB-C at H), z = thickness (0 = back, T = front).
Sizes marked EST are estimates: measure the part before you print.
"""
import math, os, sys
import bpy, bmesh
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
RENDER = '--render' in sys.argv

# ---- parts ----------------------------------------------------------------
HEL_W, HEL_L, HEL_PCB = 28.0, 63.64, 1.6   # Heltec datasheet p. 16, without header pins
HEL_GPS, HEL_GPS_H = 20.0, 4.2
HEL_USB_OUT, HEL_USB_H = 2.2, 3.2
HEL_BELOW = 3.8                            # battery connector under the board
DIS_W, DIS_H, DIS_PCB = 35.0, 56.0, 1.6    # LCKFB wiki (same specs, type number not listed)
DIS_GLASS_W, DIS_GLASS_H = 34.0, 46.2      # EST, photo
DIS_GLASS_T = 2.9                          # EST
DIS_HOLE_X, DIS_HOLE_Y = 30.0, 51.3        # EST, photo: screw holes, centre to centre
DIS_ACT_W, DIS_ACT_H, DIS_ACT_DY = 28.03, 35.04, -2.7   # lit area; offset EST, photo
DIS_BACK = 2.0                             # EST: solder joints on the back, wires soldered flat
BAT_W, BAT_H, BAT_T = 20.0, 50.0, 10.0     # EST: 102050 LiPo, about 1000 mAh
MAG_W, MAG_H, MAG_T = 13.0, 14.8, 3.5      # GY-271 (HW-246), soldered without header pins
ANT_L, ANT_D, ANT_CRIMP = 54.0, 8.0, 6.0   # EST, photo; the cable bends after the crimp
SW_W, SW_H, SW_D = 8.5, 3.7, 3.6           # EST: SS12D00 slide switch
TACT, TACT_D = 6.0, 3.5                    # EST: 6x6 push button, stem reaches through the wall

# ---- case: a rounded square pendant, red base plate with a deep lid --------
# y = 0 is the loop side, USB-C is at y = H: hanging from the neck, the screen
# is the right way up when the wearer lifts it, and the plug stays clear of the loop.
W, H, T = 67.0, 69.0, 21.0
WALL, R, ROUND = 2.0, 10.0, 4.0
SPLIT = 3.0                                # top of the base plate
LIP, LIP_T, LIP_GAP = 2.0, 1.2, 0.2
FRONT_IN = T - WALL
WIN_W, WIN_H = DIS_ACT_W + 1.4, DIS_ACT_H + 1.4
BOSS_R, SCREW_R, PILOT_R, HEAD_R, HEAD_D = 3.0, 1.4, 1.05, 2.5, 1.8   # M2.5 x 10
BOSSES = [(6.6, 6.2), (6.6, H - 6.2)]      # screws on the battery side, hooks on the other
HOOKS = [20.0, 46.0]
HOOK_W = 7.0

DIS_CX, DIS_CY = W / 2, H / 2 - DIS_ACT_DY # puts the lit area exactly in the middle
DIS_X, DIS_Y = DIS_CX - DIS_W / 2, DIS_CY - DIS_H / 2
DIS_PCB_TOP = FRONT_IN - DIS_GLASS_T
HEL_X, HEL_Y = 24.5, H - 2.4 - HEL_L       # USB at the top edge
HEL_BOT = WALL + 0.3 + HEL_BELOW
HEL_TOP = HEL_BOT + HEL_PCB
HEL_CX = HEL_X + HEL_W / 2
USB_Z = HEL_TOP + HEL_USB_H / 2
BAT_X, BAT_Y, BAT_Z = 2.5, (H - BAT_H) / 2, WALL + 0.3
ANT_X, ANT_Y, ANT_Z = 58.4, 5.2, WALL + 0.3 + ANT_D / 2
MAG_X, MAG_Y, MAG_Z = 51.3, 10.2, 14.0     # in the lid, above the antenna whip
SW_Y, BTN_Y, SIDE_Z = 49.0, 30.0, 15.7     # left edge, above the battery
LOOP_R, LOOP_HOLE, LOOP_Y, LOOP_Z = 6.5, 2.8, -2.6, (6.0, 12.0)

# ---- helpers --------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system, sc.unit_settings.scale_length, sc.unit_settings.length_unit = 'METRIC', 0.001, 'MILLIMETERS'
COL = {}
for n in ('Case', 'Parts', 'Studio'):
    COL[n] = bpy.data.collections.new(n)
    sc.collection.children.link(COL[n])


def mat(name, rgb, rough=0.5, metal=0.0, emit=0.0):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    c = tuple(((v / 255) / 12.92 if v <= 10 else ((v / 255 + 0.055) / 1.055) ** 2.4) for v in rgb) + (1,)
    b.inputs['Base Color'].default_value = c
    b.inputs['Roughness'].default_value, b.inputs['Metallic'].default_value = rough, metal
    if emit:
        b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = c, emit
    m.diffuse_color = c
    return m


def obj(name, bm, m=None, col='Parts'):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    COL[col].objects.link(o)
    if m:
        me.materials.append(m)
    return o


def prism(name, pts, z0, z1, m=None, col='Parts', top_in=0.0, bot_in=0.0, bev=0.0):
    """Extrude a convex outline; top_in/bot_in chamfer the ends by insetting them over bev mm."""
    cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    hx, hy = max(abs(p[0] - cx) for p in pts), max(abs(p[1] - cy) for p in pts)

    def ring(z, i):
        return [bm.verts.new((cx + (x - cx) * (hx - i) / hx, cy + (y - cy) * (hy - i) / hy, z)) for x, y in pts]
    bm = bmesh.new()
    rings = []
    steps = 5
    if bot_in:
        for k in range(steps):
            a = math.pi / 2 * k / steps
            rings.append(ring(z0 + bev * (1 - math.cos(a)), bot_in * (1 - math.sin(a))))
    rings.append(ring(z0 + (bev if bot_in else 0), 0))
    rings.append(ring(z1 - (bev if top_in else 0), 0))
    if top_in:
        for k in range(1, steps + 1):
            a = math.pi / 2 * k / steps
            rings.append(ring(z1 - bev * (1 - math.sin(a)), top_in * (1 - math.cos(a))))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    n = len(pts)
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    return obj(name, bm, m, col)


def rrect(x0, y0, x1, y1, r, n=10):
    if r <= 0:
        return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    out = []
    for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        out += [(cx + r * math.cos(math.radians(a0 + 90 * k / n)), cy + r * math.sin(math.radians(a0 + 90 * k / n)))
                for k in range(n + 1)]
    return out


def circle(cx, cy, r, n=40):
    return [(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n)) for k in range(n)]


def box(name, x0, y0, z0, x1, y1, z1, m=None, r=0.0, col='Parts'):
    return prism(name, rrect(x0, y0, x1, y1, r), z0, z1, m, col)


def cyl(name, cx, cy, r, z0, z1, m=None, col='Parts'):
    return prism(name, circle(cx, cy, r), z0, z1, m, col)


def cyl_x(name, x0, x1, cy, cz, r, m=None, r1=None, col='Parts'):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=40, radius1=r, radius2=r if r1 is None else r1, depth=x1 - x0)
    o = obj(name, bm, m, col)
    for v in o.data.vertices:
        x, y, z = v.co
        v.co = (z + (x0 + x1) / 2, y + cy, -x + cz)
    return o


def cyl_y(name, y0, y1, cx, cz, r, m=None, r1=None, col='Parts'):
    o = cyl_x(name, y0, y1, 0, cz, r, m, r1, col)
    for v in o.data.vertices:
        x, y, z = v.co
        v.co = (cx - y, x, z)
    return o


def boolean(a, b, op, keep=False):
    mod = a.modifiers.new('b', 'BOOLEAN')
    mod.operation, mod.object, mod.solver = op, b, 'MANIFOLD'
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(a.evaluated_get(dg))
    a.modifiers.clear()
    old, a.data = a.data, me
    bpy.data.meshes.remove(old)
    if not keep:
        bpy.data.objects.remove(b)
    return a


def add(a, b): return boolean(a, b, 'UNION')
def cut(a, b): return boolean(a, b, 'DIFFERENCE')


PLA = mat('PLA clear', (236, 238, 248), 0.45)
_b = next(n for n in PLA.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
_b.inputs['Transmission Weight'].default_value, _b.inputs['IOR'].default_value = 0.55, 1.2
PLA_RED = mat('PLA red', (214, 22, 24), 0.5)
BLUE, BLACK = mat('PCB blue', (20, 70, 150), 0.4), mat('PCB black', (18, 18, 22), 0.4)
DARK, METAL = mat('Plastic black', (16, 16, 18), 0.5), mat('Metal', (205, 205, 210), 0.25, 1)
GOLD, CERAM = mat('Brass', (212, 170, 90), 0.3, 1), mat('Ceramic', (225, 215, 190), 0.6)
TEAL, FOIL = mat('TFT frame', (70, 200, 190), 0.5), mat('LiPo foil', (175, 180, 190), 0.35, 0.6)
GLASS = mat('Screen black', (6, 6, 10), 0.45)

# ---- case -----------------------------------------------------------------
IN = rrect(WALL, WALL, W - WALL, H - WALL, R - WALL)
OUT = rrect(0, 0, W, H, R)


def inset(d):
    return rrect(WALL + d, WALL + d, W - WALL - d, H - WALL - d, R - WALL - d)


base = prism('Base plate', OUT, 0, SPLIT, PLA_RED, 'Case', bot_in=1.2, bev=1.2)
lip = prism('lip', inset(LIP_GAP), SPLIT - 0.5, SPLIT + LIP)
cut(lip, prism('c', inset(LIP_GAP + LIP_T), SPLIT - 1, SPLIT + LIP + 1))
cut(lip, box('c', HEL_X - 0.3, H - 8, SPLIT - 1, HEL_X + HEL_W + 0.3, H + 1, SPLIT + 9))
add(base, lip)
cut(base, prism('c', inset(LIP_GAP + LIP_T), WALL, SPLIT + 1))
add(base, box('b', HEL_CX - 4.6, H - WALL, 1.5, HEL_CX + 4.6, H, HEL_TOP - 0.25))   # fills the slot under the USB-C port
cut(base, box('c', WALL + 0.15, BAT_Y - 0.5, WALL, 6, BAT_Y + BAT_H + 0.5, 9))          # the battery sits against the wall
for x, y in BOSSES:
    pad = cyl('b', x, y, BOSS_R, 1, SPLIT + 1.0)
    add(base, boolean(pad, prism('c', inset(LIP_GAP), 0, 9), 'INTERSECT'))
    cut(base, cyl('c', x, y, BOSS_R + 0.3, SPLIT + 1.0, 9))
    cut(base, cyl('c', x, y, SCREW_R, -1, 9))
    cut(base, cyl('c', x, y, HEAD_R, -1, HEAD_D))
for y in HOOKS:
    x = W - WALL - LIP_GAP
    add(base, box('h', x - LIP_T, y, 1, x, y + HOOK_W, SPLIT + 4.6))
    add(base, prism('h', rrect(x - LIP_T, y + 0.5, x + 0.9, y + HOOK_W - 0.5, 0), SPLIT + 3.0, SPLIT + 4.6, top_in=0.6, bev=0.8))
# battery stops
for y0 in (BAT_Y - 1.4, BAT_Y + BAT_H + 0.2):
    add(base, box('b', 10, y0, 1, 20, y0 + 1.2, 8))
# posts under the Heltec, clips along its long edges
for x in (HEL_X + 0.6, HEL_X + HEL_W - 2.6):
    for y in (HEL_Y + 1, H - 16.0):
        add(base, box('b', x, y, 1, x + 2, y + 3, HEL_BOT))
for y in (24.0, 42.0):
    add(base, box('c', HEL_X - 1.4, y, 1, HEL_X - 0.2, y + 5, HEL_TOP + 1.2))
    add(base, box('c', HEL_X - 1.4, y, HEL_TOP + 0.1, HEL_X + 0.5, y + 5, HEL_TOP + 1.2))
    add(base, box('c', HEL_X + HEL_W + 0.2, y, 1, HEL_X + HEL_W + 1.3, y + 5, HEL_TOP + 1.2))
    add(base, box('c', HEL_X + HEL_W - 0.5, y, HEL_TOP + 0.1, HEL_X + HEL_W + 1.3, y + 5, HEL_TOP + 1.2))
add(base, box('b', HEL_X + 8, WALL + LIP_GAP, 1, HEL_X + 20, HEL_Y - 0.06, HEL_TOP + 0.8))   # takes the push of the plug
for y in (12.0, 36.0, 52.0):
    s = box('s', ANT_X - 2.8, y, 1, ANT_X + 2.8, y + 2, ANT_Z - 1.2)
    cut(s, cyl_y('c', y - 1, y + 3, ANT_X, ANT_Z, ANT_D / 2 + 0.1))
    add(base, s)

lid = prism('Lid', OUT, SPLIT, T, PLA, 'Case', top_in=ROUND, bev=ROUND)
# loop: part of the lid, so the cord pulls on the strongest piece
loop = prism('l', circle(W / 2, LOOP_Y, LOOP_R), *LOOP_Z, None, 'Case', top_in=1.0, bot_in=1.0, bev=1.0)
add(loop, box('l', W / 2 - LOOP_R, LOOP_Y, LOOP_Z[0] + 0.5, W / 2 + LOOP_R, 1.0, LOOP_Z[1] - 0.5))
add(lid, loop)
cut(lid, prism('c', IN, SPLIT - 1, FRONT_IN, top_in=2.5, bev=2.5))
cut(lid, cyl('c', W / 2, LOOP_Y - 0.8, LOOP_HOLE, 0, T))
for x, y in BOSSES:
    add(lid, cyl('b', x, y, BOSS_R, SPLIT + 1.1, T - 2.6))
    cut(lid, cyl('c', x, y, PILOT_R, SPLIT, SPLIT + 9))
for sx in (-1, 1):
    for sy in (-1, 1):
        x, y = DIS_CX + sx * DIS_HOLE_X / 2, DIS_CY + sy * DIS_HOLE_Y / 2
        add(lid, cyl('b', x, y, 2.1, DIS_PCB_TOP, T - 1))
        cut(lid, cyl('c', x, y, 0.8, DIS_PCB_TOP - 1, T - 0.8))
wy = DIS_CY + DIS_ACT_DY
cut(lid, prism('c', rrect(DIS_CX - WIN_W / 2 - 2.2, wy - WIN_H / 2 - 2.2, DIS_CX + WIN_W / 2 + 2.2, wy + WIN_H / 2 + 2.2, 3.2),
               FRONT_IN + 0.2, T + 0.5, bot_in=2.2, bev=1.8))
cut(lid, box('c', DIS_CX - WIN_W / 2, wy - WIN_H / 2, FRONT_IN - 1, DIS_CX + WIN_W / 2, wy + WIN_H / 2, T, None, 1.0))
cut(lid, box('c', HEL_CX - 4.8, H - WALL - 1, SPLIT - 1, HEL_CX + 4.8, H + 1, USB_Z + 1.9))     # USB-C, open towards the base
cut(lid, box('c', HEL_CX - 6.2, H - 0.8, USB_Z - 3.4, HEL_CX + 6.2, H + 1, USB_Z + 3.4))         # room for the plug
for y in HOOKS:
    cut(lid, box('c', W - WALL - 0.5, y, SPLIT + 2.7, W - WALL + 0.95, y + HOOK_W, SPLIT + 5.0))
# magnetometer: two ribs on the inside of the lid, foam tape in between
for y in (MAG_Y - 1.2, MAG_Y + MAG_H + 0.2):
    add(lid, box('b', MAG_X + 1.5, y, MAG_Z + 0.5, MAG_X + 10, y + 1.0, T - 1.5))
# slide switch and push button in the left wall
for y in (SW_Y - SW_W / 2 - 1.2, SW_Y + SW_W / 2 + 0.2):
    add(lid, box('g', 1, y, SIDE_Z - 2, WALL + SW_D, y + 1.0, T - 1.5))
cut(lid, box('c', -1, SW_Y - 3, SIDE_Z - 1.2, WALL + 0.01, SW_Y + 3, SIDE_Z + 1.2))
for y in (BTN_Y - TACT / 2 - 1.2, BTN_Y + TACT / 2 + 0.2):
    add(lid, box('g', 1, y, SIDE_Z - 2, WALL + 1.5 + TACT_D, y + 1.0, T - 1.5))
cut(lid, cyl_x('c', -1, WALL + 1.0, BTN_Y, SIDE_Z, 2.0))
cut(lid, box('c', WALL, SW_Y - SW_W / 2 - 0.1, SIDE_Z - 3, WALL + SW_D, SW_Y + SW_W / 2 + 0.1, SIDE_Z + SW_H / 2 + 0.1))

# ---- parts ----------------------------------------------------------------
YU = HEL_Y + HEL_L                         # USB end of the board


def hbox(n, dx, a0, z0, dx1, a1, z1, m, r=0.0):  # a = distance from the USB end
    return box('Heltec ' + n, HEL_CX + dx, YU - a1, z0, HEL_CX + dx1, YU - a0, z1, m, r)


hp = [hbox('board', -HEL_W / 2, 0, HEL_BOT, HEL_W / 2, HEL_L, HEL_TOP, BLACK, 0.8),
      hbox('GPS antenna', -10, HEL_L - HEL_GPS, HEL_TOP, 10, HEL_L, HEL_TOP + HEL_GPS_H - 0.3, DARK, 1.5),
      hbox('GPS patch', -7.8, HEL_L - 17.8, HEL_TOP + 1, 7.8, HEL_L - 2.2, HEL_TOP + HEL_GPS_H, CERAM, 0.8),
      hbox('TFT', -8, 11, HEL_TOP, 8, 43, HEL_TOP + 2.8, TEAL, 0.8),
      hbox('TFT glass', -6, 12.5, HEL_TOP + 1, 6, 35.5, HEL_TOP + 3.0, GLASS),
      hbox('USB-C', -4.47, -HEL_USB_OUT, HEL_TOP, 4.47, 6.9, HEL_TOP + HEL_USB_H, METAL, 0.3),
      hbox('USB-C opening', -4.0, -HEL_USB_OUT - 0.02, HEL_TOP + 0.45, 4.0, 1, HEL_TOP + HEL_USB_H - 0.45, DARK),
      hbox('battery connector', -3.5, 3, HEL_BOT - HEL_BELOW, 3.5, 7.5, HEL_BOT, CERAM, 0.2),
      hbox('USER switch', 6.2, 3, HEL_TOP, 10, 6, HEL_TOP + 2, METAL, 0.3),
      hbox('RST switch', -10, 3, HEL_TOP, -6.2, 6, HEL_TOP + 2, METAL, 0.3)]
dz = DIS_PCB_TOP - DIS_PCB
dpcb = box('Display board', DIS_X, DIS_Y, dz, DIS_X + DIS_W, DIS_Y + DIS_H, DIS_PCB_TOP, BLUE, 1.0)
for sx in (-1, 1):
    for sy in (-1, 1):
        cut(dpcb, cyl('c', DIS_CX + sx * DIS_HOLE_X / 2, DIS_CY + sy * DIS_HOLE_Y / 2, 1.1, dz - 1, DIS_PCB_TOP + 1))
dp = [dpcb,
      box('Display panel', DIS_CX - DIS_GLASS_W / 2, DIS_CY - DIS_GLASS_H / 2, DIS_PCB_TOP, DIS_CX + DIS_GLASS_W / 2,
          DIS_CY + DIS_GLASS_H / 2, FRONT_IN - 0.05, GLASS, 0.5),
      box('Display solder joints', DIS_CX - 7.6, DIS_Y + 1, dz - DIS_BACK, DIS_CX + 7.6, DIS_Y + 5, dz, METAL)]
for sx in (-1, 1):
    for sy in (-1, 1):
        x, y = DIS_CX + sx * DIS_HOLE_X / 2, DIS_CY + sy * DIS_HOLE_Y / 2
        dp.append(cyl('Display screw M2', x, y, 1.9, dz - 1.4, dz, METAL))
bat = [box('Battery', BAT_X, BAT_Y, BAT_Z, BAT_X + BAT_W, BAT_Y + BAT_H, BAT_Z + BAT_T, FOIL, 2.0)]
mag = [box('Magnetometer board', MAG_X, MAG_Y, MAG_Z + 1.9, MAG_X + MAG_W, MAG_Y + MAG_H, MAG_Z + MAG_T, BLUE, 0.3),
       box('Magnetometer chip', MAG_X + 5, MAG_Y + 6, MAG_Z + 0.9, MAG_X + 8, MAG_Y + 9, MAG_Z + 1.9, DARK)]
ant = [cyl_y('Antenna whip', ANT_Y, ANT_Y + 38, ANT_X, ANT_Z, ANT_D / 2 - 0.4, DARK, ANT_D / 2 - 0.1),
       cyl_y('Antenna SMA', ANT_Y + 38, ANT_Y + ANT_L, ANT_X, ANT_Z, ANT_D / 2 - 0.5, GOLD),
       cyl_y('Antenna cable end', ANT_Y + ANT_L, ANT_Y + ANT_L + ANT_CRIMP, ANT_X, ANT_Z, 2.0, DARK)]
sw = [box('Power switch', WALL, SW_Y - SW_W / 2, SIDE_Z - SW_H / 2, WALL + SW_D, SW_Y + SW_W / 2, SIDE_Z + SW_H / 2, METAL),
      box('Power switch knob', -0.8, SW_Y + 0.4, SIDE_Z - 0.9, WALL, SW_Y + 2.4, SIDE_Z + 0.9, DARK),
      box('USER button', WALL + 1.5, BTN_Y - TACT / 2, SIDE_Z - TACT / 2, WALL + 1.5 + TACT_D, BTN_Y + TACT / 2, SIDE_Z + TACT / 2, DARK),
      cyl_x('USER button stem', -0.9, WALL + 1.5, BTN_Y, SIDE_Z, 1.75, DARK)]
scr = []
for x, y in BOSSES:
    s = cyl('Case screw M2.5x10', x, y, 2.25, 0.2, HEAD_D, METAL)
    scr.append(add(s, cyl('b', x, y, 1.0, HEAD_D - 0.5, HEAD_D + 10)))

# what the screen shows: the Kompas
bg = bpy.data.materials.new('Screen')
bg.use_nodes = True
nt = bg.node_tree
img = nt.nodes.new('ShaderNodeTexImage')
img.image = bpy.data.images.load(os.path.join(HERE, '../../../firmware-display/assets/bg_display.png'))
img.image.pack()
p = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
p.inputs['Base Color'].default_value = (0, 0, 0, 1)
p.inputs['Specular IOR Level'].default_value = 0.1
p.inputs['Emission Strength'].default_value = 2.5
nt.links.new(img.outputs['Color'], p.inputs['Emission Color'])
zs = FRONT_IN
x0, x1, y0, y1 = DIS_CX - DIS_ACT_W / 2, DIS_CX + DIS_ACT_W / 2, wy - DIS_ACT_H / 2, wy + DIS_ACT_H / 2
me = bpy.data.meshes.new('Screen image')
me.from_pydata([(x0, y0, zs), (x1, y0, zs), (x1, y1, zs), (x0, y1, zs)], [], [(0, 1, 2, 3)])
uv = me.uv_layers.new()
for i, c in enumerate(((0, 0), (1, 0), (1, 1), (0, 1))):
    uv.data[i].uv = c
me.materials.append(bg)
so = bpy.data.objects.new('Screen image', me)
COL['Parts'].objects.link(so)
ui = [so]
LINE = mat('UI line', (190, 200, 235), emit=1.0)


def flat(name, r, cx, cy, m, hole=0.0):
    bm = bmesh.new()
    a = [bm.verts.new((x, y, zs + 0.03)) for x, y in circle(cx, cy, r, 72)]
    if hole:
        b = [bm.verts.new((x, y, zs + 0.03)) for x, y in circle(cx, cy, r - hole, 72)]
        for i in range(72):
            bm.faces.new((a[i], a[(i + 1) % 72], b[(i + 1) % 72], b[i]))
    else:
        bm.faces.new(a)
    ui.append(obj(name, bm, m))


cyy = wy + 1.0
for r in (4.2, 8.2, 12.4):
    flat('UI ring', r, DIS_CX, cyy, LINE, 0.14)
flat('UI me', 1.15, DIS_CX, cyy, mat('UI me', (150, 95, 235), emit=2))
for dx, dy, c in ((3.2, 7.6, (235, 95, 110)), (-5.6, -3.2, (235, 185, 30)), (9.2, -8.0, (40, 80, 240)), (9.6, 8.0, (70, 180, 75))):
    flat('UI friend', 0.95, DIS_CX + dx, cyy + dy, mat(f'UI {c}', c, emit=2))
t = bpy.data.curves.new('UI text', 'FONT')
t.body, t.size, t.align_x = 'Jan  52m', 2.3, 'CENTER'
to = bpy.data.objects.new('UI text', t)
to.location = (DIS_CX, wy - DIS_ACT_H / 2 + 1.5, zs + 0.04)
t.materials.append(mat('UI text', (255, 255, 255), emit=1.5))
COL['Parts'].objects.link(to)
ui.append(to)

# ---- checks ---------------------------------------------------------------
bpy.context.view_layer.update()


def vol(o):
    bm = bmesh.new()
    bm.from_mesh(o.data)
    v = bm.calc_volume()
    loose = sum(1 for e in bm.edges if not e.is_manifold)
    bm.free()
    return v, loose


def overlap(a, b):
    c = a.copy()
    c.data = a.data.copy()
    COL['Parts'].objects.link(c)
    boolean(c, b, 'INTERSECT', keep=True)
    v = abs(vol(c)[0]) if len(c.data.vertices) else 0
    bpy.data.objects.remove(c)
    return v


groups = {'display': dp, 'heltec': hp, 'battery': bat, 'magnetometer': mag, 'antenna': ant, 'switch': sw}
case = [lid, base]
bad = 0
for o in case:
    v, e = vol(o)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    left, shells = set(bm.verts), 0
    while left:
        shells += 1
        st = [left.pop()]
        while st:
            for ed in st.pop().link_edges:
                for q in ed.verts:
                    if q in left:
                        left.discard(q)
                        st.append(q)
    bm.free()
    print(f'CHECK {o.name}: {v/1000:.1f} cm3, {v/1000*1.24:.0f} g PLA solid, open edges {e}, separate pieces {shells}')
    bad += e > 0 or shells != 1
names = list(groups)
for i, a in enumerate(names):
    for oa in groups[a]:
        for oc in case:
            v = overlap(oa, oc)
            if v > 0.05:
                print(f'CLASH {oa.name} x {oc.name}: {v:.2f} mm3'); bad += 1
        for b in names[i + 1:]:
            for ob in groups[b]:
                v = overlap(oa, ob)
                if v > 0.05:
                    print(f'CLASH {oa.name} x {ob.name}: {v:.2f} mm3'); bad += 1
for i, a in enumerate(case):
    for b in case[i + 1:]:
        v = overlap(a, b)
        if v > 0.05:
            print(f'CLASH {a.name} x {b.name}: {v:.2f} mm3'); bad += 1
print(f'CHECK problems: {bad}; case {W} x {H} x {T} mm')

# ---- files ----------------------------------------------------------------
os.makedirs(os.path.join(HERE, 'stl'), exist_ok=True)
for o in case:
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.ops.wm.stl_export(filepath=os.path.join(HERE, 'stl', o.name.lower().replace(' ', '-') + '.stl'), export_selected_objects=True)

# ---- studio ---------------------------------------------------------------
for o in case + [x for grp in groups.values() for x in grp] + scr:
    m0 = PLA if o is lid else PLA_RED if o is base else METAL if o in scr else None
    if m0:
        o.data.materials.clear()
        o.data.materials.append(m0)
        o.data.polygons.foreach_set('material_index', [0] * len(o.data.polygons))
w = bpy.data.worlds.new('World')
sc.world = w
w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (0.75, 0.78, 0.9, 1)
w.node_tree.nodes['Background'].inputs[1].default_value = 0.7
bm = bmesh.new()
bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=6000)
floor = obj('Floor', bm, mat('Floor', (232, 230, 240), 0.9), 'Studio')
floor.location.z = -0.1


def light(n, loc, power, size, target=(W / 2, H / 2, 10)):
    d = bpy.data.lights.new(n, 'AREA')
    d.energy, d.size = power, size
    o = bpy.data.objects.new(n, d)
    o.location = loc
    o.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    COL['Studio'].objects.link(o)


light('Key', (-140, -60, 230), 900000, 120)
light('Fill', (260, -80, 160), 320000, 160)
light('Rim', (80, 280, 180), 500000, 100)
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
cam.data.clip_end, cam.data.lens = 5000, 70
COL['Studio'].objects.link(cam)
sc.camera = cam


def look(loc, target, lens=70):
    cam.location, cam.data.lens = loc, lens
    cam.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()


# a cord through the loop, only for the pictures
CORD = mat('Cord', (30, 30, 36), 0.8)


def cord(pts):
    c = bpy.data.curves.new('Cord', 'CURVE')
    c.dimensions, c.bevel_depth, c.resolution_u = '3D', 1.3, 24
    sp = c.splines.new('NURBS')
    sp.points.add(len(pts) - 1)
    for p, q in zip(sp.points, pts):
        p.co = (*q, 1)
    sp.use_endpoint_u, sp.order_u = True, 4
    c.materials.append(CORD)
    o = bpy.data.objects.new('Cord', c)
    COL['Studio'].objects.link(o)
    return o


lz, cx0 = (LOOP_Z[0] + LOOP_Z[1]) / 2, W / 2
cords = [cord([(cx0, LOOP_Y - 1, 1.5), (cx0, LOOP_Y - 1, 8), (cx0, LOOP_Y - 1, 14), (cx0 - 1, -11, 14), (cx0 - 8, -32, 2),
               (cx0 - 34, -70, 1.3), (cx0 - 70, -130, 1.3), (cx0 - 60, -240, 1.3)]),
         cord([(cx0, LOOP_Y - 1, 1.5), (cx0, -10, 1.4), (cx0 + 4, -20, 1.3), (cx0 + 26, -60, 1.3), (cx0 + 70, -110, 1.3), (cx0 + 90, -240, 1.3)])]

MID = (W / 2, H / 2, 8)
sc.render.engine = 'CYCLES'
sc.cycles.samples, sc.cycles.use_denoising = 96, True
sc.render.resolution_x, sc.render.resolution_y = 1600, 1200
sc.view_settings.view_transform = 'AgX'
sc.view_settings.look = 'AgX - High Contrast'
sc.view_settings.exposure = -0.2
look((105, 190, 190), (W / 2, H / 2 - 6, 6))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, 'enclosure.blend'), compress=True)

if RENDER:
    os.makedirs(os.path.join(HERE, 'renders'), exist_ok=True)
    for f in os.listdir(os.path.join(HERE, 'renders')):
        os.remove(os.path.join(HERE, 'renders', f))

    def shot(n, w=1600, h=1200):
        sc.render.resolution_x, sc.render.resolution_y = w, h
        sc.render.filepath = os.path.join(HERE, 'renders', n + '.png')
        bpy.ops.render.render(write_still=True)
    look((W / 2 - 60, -150, 215), (W / 2, H / 2 - 12, 5), 62)
    shot('1-front')
    look((-120, 190, 110), (W / 2, H / 2, 8), 70)
    shot('2-usb-and-buttons')
    inner = [lid] + dp + ui + mag + sw + cords
    for o in inner:
        o.hide_render = True
    look((W / 2, H / 2 - 55, 240), MID, 75)
    shot('3-inside')
    for o in inner:
        o.hide_render = False
    for o in cords + [floor]:
        o.hide_render = True
    look((W / 2 - 70, -110, -170), MID, 62)
    light('Under', (-60, -60, -260), 500000, 160)
    shot('4-back')
    floor.hide_render = False
    floor.location.z = -55
    for o, dzv in [(lid, 92)] + [(o, 92) for o in sw] + [(o, 74) for o in mag] + [(o, 58) for o in dp + ui] + [(o, 26) for o in hp] + \
                  [(o, 12) for o in bat + ant] + [(o, -22) for o in scr]:
        o.location.z += dzv
    look((-170, -230, 170), (W / 2, H / 2, 48), 66)
    shot('5-exploded', 1400, 1600)
