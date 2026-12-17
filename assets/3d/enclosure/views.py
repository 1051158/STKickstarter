"""Line drawings of the model for docs/drawings: visible edges and cross-sections, written as JSON (mm).

Run: blender -b enclosure.blend -P views.py -- out.json
"""
import json, sys
import bpy, bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

V = Vector
# name: (right, up) on paper; the viewer looks along -(right x up)
VIEWS = {'front': (V((1, 0, 0)), V((0, 1, 0))), 'back': (V((-1, 0, 0)), V((0, 1, 0))), 'left': (V((0, 0, 1)), V((0, 1, 0))),
         'right': (V((0, 0, -1)), V((0, 1, 0))), 'usb': (V((-1, 0, 0)), V((0, 0, 1))), 'loop': (V((1, 0, 0)), V((0, 0, 1)))}
PARTS = {'display': 'Display', 'heltec': 'Heltec', 'battery': 'Battery', 'compass': 'Magnetometer', 'antenna': 'Antenna', 'screws': 'Case screw', 'switch': 'Power switch', 'button': 'USER button'}


def mesh(names):
    bm = bmesh.new()
    for o in bpy.data.objects:
        if o.type == 'MESH' and any(o.name.startswith(n) for n in names):
            bm.from_mesh(o.data)
    return bm


def edges(bm, view, sharp=0.42):
    r, u = VIEWS[view]
    d = r.cross(u)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    tree, out = BVHTree.FromBMesh(bm), []
    for e in bm.edges:
        f = [x for x in e.link_faces if x.calc_area() > 1e-5]
        if len(f) == 2:
            a, b = f[0].normal, f[1].normal
            if a.angle(b, 0) < sharp and (a.dot(d) > 1e-4) == (b.dot(d) > 1e-4): continue
            if a.angle(b, 0) < 0.02: continue
        n = sum((x.normal for x in f), V())
        p, q = e.verts[0].co, e.verts[1].co
        k = max(1, int((q - p).length / 0.4))
        start = None
        for i in range(k + 1):
            vis = i < k and tree.ray_cast(p.lerp(q, (i + 0.5) / k) + n * 0.02 + d * 0.02, d)[0] is None
            if vis and start is None: start = i
            if not vis and start is not None:
                a, b = p.lerp(q, start / k), p.lerp(q, i / k)
                s = [round(c, 2) for c in (a.dot(r), a.dot(u), b.dot(r), b.dot(u))]
                if s[:2] != s[2:]: out.append(s)
                start = None
    return out


def section(names, view, at):
    """Closed outlines where the plane through `at` (along the view direction) cuts the parts."""
    r, u = VIEWS[view]
    d, loops = r.cross(u), []
    for o in bpy.data.objects:
        if o.type != 'MESH' or not any(o.name.startswith(n) for n in names): continue
        bm = bmesh.new(); bm.from_mesh(o.data)
        cut = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=d * at, plane_no=d, dist=1e-5)['geom_cut']
        left = {e for e in cut if isinstance(e, bmesh.types.BMEdge)}
        while left:
            e = left.pop(); path = [e.verts[0], e.verts[1]]
            while path[-1] is not path[0]:
                nxt = next((x for x in path[-1].link_edges if x in left), None)
                if nxt is None: break
                left.discard(nxt); path.append(nxt.other_vert(path[-1]))
            loops.append([[round(v.co.dot(r), 2), round(v.co.dot(u), 2)] for v in path])
        bm.free()
    return loops


B, L = ['Base plate'], ['Lid']
g = {'base-in': edges(mesh(B), 'front'), 'base-back': edges(mesh(B), 'back'), 'base-right': edges(mesh(B), 'right'), 'lid-front': edges(mesh(L), 'front'), 'lid-in': edges(mesh(L), 'back'),
     'lid-switch': edges(mesh(L), 'left'), 'lid-usb': edges(mesh(L), 'usb'), 'lid-loop': edges(mesh(L), 'loop')}
x, y = 38.5, 34.5
g['long'] = {n: section([p], 'right', x) for n, p in (PARTS | {'base': 'Base plate', 'lid': 'Lid'}).items()}
g['cross'] = {n: section([p], 'loop', -y) for n, p in (PARTS | {'base': 'Base plate', 'lid': 'Lid'}).items()}
g['base-long'] = section(B, 'right', 6.6)
json.dump(g, open(sys.argv[-1], 'w'))
print({k: len(v) for k, v in g.items()})
