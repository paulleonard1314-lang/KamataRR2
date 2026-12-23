"""Mesh kit for the RR2 menu engines: builds an engine from primitives in Blender (bpy), unwraps it on one atlas,
bakes the painted look (colour, wear, grime, contact shadow, decals) and writes a KEM1 file for Kamata.
Axes while modelling: X to the engine's side, Y to its front, Z up; units are the game's (the RRV engines are about 130 x 160 x 110)."""
import math, struct
import numpy as np
import bpy
from mathutils import Matrix, Vector

V = Vector
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))


def rot(axis, deg): return Matrix.Rotation(math.radians(deg), 4, axis)
def move(x=0, y=0, z=0): return Matrix.Translation((x, y, z))


class Item:
    def __init__(s, verts, faces, mat, uvs=None, angle=35, weight=1.0, ao=True):
        s.verts, s.faces, s.mat, s.uvs, s.angle, s.weight = verts, faces, mat, uvs, angle, weight
        s.places = [Matrix.Identity(4)]


class Kit:
    def __init__(s):
        s.items, s.M, s.decals = [], Matrix.Identity(4), {}

    # ---- placing
    def at(s, M):
        k = s
        class C:
            def __enter__(c): c.old = k.M; k.M = k.M @ M
            def __exit__(c, *a): k.M = c.old
        return C()

    def mark(s): return len(s.items)

    def copies(s, start, places, keep=True):
        """The items made since `start` again at each of `places` (they share the texture)."""
        for it in s.items[start:]:
            base = list(it.places)
            it.places = (base if keep else []) + [P @ b for P in places for b in base]

    def mirror(s, start): s.copies(start, [MIRROR])

    def add(s, verts, faces, mat, uvs=None, angle=35, weight=1.0):
        flip = s.M.to_3x3().determinant() < 0
        vs = [s.M @ V(v) for v in verts]
        if flip:
            faces = [f[::-1] for f in faces]
            if uvs: uvs = [u[::-1] for u in uvs]
        s.items.append(Item(vs, faces, mat, uvs, angle, weight))
        return s.items[-1]

    # ---- primitives
    def prism(s, profile, y0, y1, mat, c=1.0, angle=35, weight=1.0, caps=(True, True), c1=None):
        """`profile` (x, z), anticlockwise seen from -Y (x right, z up), extruded along Y; the ends drawn in by c."""
        c1 = c if c1 is None else c1
        n = len(profile)
        area = sum(profile[i][0] * profile[(i + 1) % n][1] - profile[(i + 1) % n][0] * profile[i][1] for i in range(n))
        if area < 0: profile = profile[::-1]
        def inset(d):
            out = []
            for i in range(n):
                p, q, r = V(profile[i - 1]), V(profile[i]), V(profile[(i + 1) % n])
                a, b = (q - p).normalized(), (r - q).normalized()
                na, nb = V((-a.y, a.x)), V((-b.y, b.x))
                m = (na + nb)
                m = m / max(m.dot(na), .35)
                out.append(q + m * d)
            return out
        rings = []
        if c > 0: rings.append((y0, inset(c)))
        rings.append((y0 + c, profile)); rings.append((y1 - c1, profile))
        if c1 > 0: rings.append((y1, inset(c1)))
        verts = [(p[0], y, p[1]) for y, r in rings for p in r]
        faces = []
        for k in range(len(rings) - 1):
            for i in range(n):
                j = (i + 1) % n
                faces.append([k * n + i, (k + 1) * n + i, (k + 1) * n + j, k * n + j])
        if caps[0]: faces.append(list(range(n)))
        if caps[1]: faces.append([(len(rings) - 1) * n + i for i in range(n)][::-1])
        return s.add(verts, faces, mat, None, angle, weight)

    def box(s, x, y, z, mat, c=1.0, b=None, angle=35, weight=1.0):
        """x, y, z: (low, high); b: the bevel of the four long edges."""
        b = c if b is None else b
        (x0, x1), (z0, z1) = x, z
        if b > 0:
            p = [(x0 + b, z0), (x1 - b, z0), (x1, z0 + b), (x1, z1 - b), (x1 - b, z1), (x0 + b, z1), (x0, z1 - b), (x0, z0 + b)]
        else:
            p = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
        return s.prism(p, y[0], y[1], mat, c, angle, weight)

    @staticmethod
    def frame(d):
        d = V(d).normalized()
        up = V((0, 0, 1)) if abs(d.z) < .9 else V((0, 1, 0))
        a = up.cross(d).normalized()
        return a, d.cross(a), d

    def lathe(s, origin, axis, prof, mat, segs=12, angle=40, weight=1.0, phase=0.0, scale=(1, 1)):
        """`prof`: (radius, height along the axis) from the bottom up; a radius 0 closes the end."""
        a, b, d = s.frame(axis); o = V(origin)
        verts, idx = [], []
        for r, h in prof:
            if r <= 1e-6:
                idx.append([len(verts)] * segs); verts.append(o + d * h)
            else:
                idx.append([len(verts) + i for i in range(segs)])
                for i in range(segs):
                    t = 2 * math.pi * (i + phase) / segs
                    verts.append(o + d * h + a * (r * math.cos(t) * scale[0]) + b * (r * math.sin(t) * scale[1]))
        faces, uvs = [], []
        length = 0
        for k in range(len(prof) - 1):
            (r0, h0), (r1, h1) = prof[k], prof[k + 1]
            seg = math.hypot(r1 - r0, h1 - h0)
            flat = abs(h1 - h0) < abs(r1 - r0) * .5
            rr = max(r0, r1)
            for i in range(segs):
                j = (i + 1) % segs
                q = [idx[k][i], idx[k][j], idx[k + 1][j], idx[k + 1][i]]
                if flat:   # a disc: its own island seen along the axis
                    def disc(r, m):
                        t = 2 * math.pi * m / segs; return (1000 * (k + 1) + r * math.cos(t), r * math.sin(t))
                    u = [disc(r0, i), disc(r0, i + 1), disc(r1, i + 1), disc(r1, i)]
                else:
                    c = 2 * math.pi * rr / segs
                    u = [(i * c, length), ((i + 1) * c, length), ((i + 1) * c, length + seg), (i * c, length + seg)]
                f, g = [], []
                for vi, ui in zip(q, u):
                    if vi not in f: f.append(vi); g.append(ui)
                if len(f) > 2: faces.append(f); uvs.append(g)
            length += 0 if flat else seg
        return s.add(verts, faces, mat, uvs, angle, weight)

    def cyl(s, p0, p1, r, mat, segs=10, r1=None, c=0.0, caps=(True, True), weight=1.0):
        p0, p1 = V(p0), V(p1); L = (p1 - p0).length; r1 = r if r1 is None else r1
        prof = []
        if caps[0]: prof.append((0, 0))
        if c: prof.append((r - c, 0))
        prof.append((r, c)); prof.append((r1, L - c))
        if c: prof.append((r1 - c, L))
        if caps[1]: prof.append((0, L))
        return s.lathe(p0, p1 - p0, prof, mat, segs, weight=weight)

    def tube(s, pts, r, mat, segs=8, sub=3, caps=(False, False), radii=None, weight=1.0, closed=False):
        """A pipe through `pts` (Catmull-Rom, `sub` rings a span)."""
        P = [V(p) for p in pts]; n = len(P)
        path, rad = [], []
        R = radii if radii else [r] * n
        spans = n if closed else n - 1
        for i in range(spans):
            a = P[(i - 1) % n] if closed or i else P[0] * 2 - P[1]
            b, c = P[i], P[(i + 1) % n]
            d = P[(i + 2) % n] if closed or i + 2 < n else c * 2 - b
            for j in range(sub):
                t = j / sub
                path.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
                rad.append(R[i] + (R[(i + 1) % n] - R[i]) * t)
        if not closed: path.append(P[-1]); rad.append(R[-1])
        verts, faces, uvs = [], [], []
        m = len(path); prev = None; length = 0; per = 2 * math.pi * max(R) / segs
        lens = [0]
        for i in range(m):
            q = path[(i + 1) % m] if closed or i + 1 < m else path[i]
            o = path[i - 1] if closed or i else path[i]
            d = (q - o).normalized()
            if prev is None: a, b, _ = s.frame(d)
            else:
                a = (prev - d * prev.dot(d)).normalized(); b = d.cross(a)
            prev = a
            for k in range(segs):
                t = 2 * math.pi * k / segs
                verts.append(path[i] + a * (rad[i] * math.cos(t)) + b * (rad[i] * math.sin(t)))
            if i: lens.append(lens[-1] + (path[i] - path[i - 1]).length)
        for i in range(m if closed else m - 1):
            i2 = (i + 1) % m; l0, l1 = lens[i], lens[i2] if i2 else lens[-1] + (path[0] - path[-1]).length
            for k in range(segs):
                k2 = (k + 1) % segs
                faces.append([i * segs + k, i * segs + k2, i2 * segs + k2, i2 * segs + k])
                uvs.append([(k * per, l0), ((k + 1) * per, l0), ((k + 1) * per, l1), (k * per, l1)])
        for end, on in ((0, caps[0]), (m - 1, caps[1])):
            if on and not closed:
                f = [end * segs + k for k in range(segs)]
                u = [(900 + end + rad[end] * math.cos(2 * math.pi * k / segs), rad[end] * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
                faces.append(f[::-1] if end == 0 else f); uvs.append(u[::-1] if end == 0 else u)
        return s.add(verts, faces, mat, uvs, 60, weight)

    def bolts(s, points, axis, mat='bolt', r=1.3, h=1.0):
        """One bolt head shared by every point (points in the current frame)."""
        i = s.mark(); p0 = V(points[0])
        s.lathe(p0, axis, [(r, -.2), (r * .92, h), (0, h)], mat, 6)
        M = s.M
        s.copies(i, [M @ Matrix.Translation(V(p) - p0) @ M.inverted() for p in points[1:]])

    def belt(s, circles, y, width, mat='rubber', out=.8):
        """A belt round pulleys (x, z, r) in the plane y (the outer hull of the circles)."""
        pts = []
        for cx, cz, r in circles:
            for i in range(16):
                t = 2 * math.pi * i / 16; pts.append((cx + (r + out) * math.cos(t), cz + (r + out) * math.sin(t)))
        pts = sorted(set((round(a, 3), round(b, 3)) for a, b in pts))
        def half(ps):
            h = []
            for p in ps:
                while len(h) > 1 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 1e-3: h.pop()
                h.append(p)
            return h[:-1]
        hull = half(pts) + half(pts[::-1]); n = len(hull)
        verts = [(p[0], y - width / 2, p[1]) for p in hull] + [(p[0], y + width / 2, p[1]) for p in hull]
        c = (sum(p[0] for p in hull) / n, sum(p[1] for p in hull) / n)
        inner = [(p[0] + (c[0] - p[0]) * .0 - out * (p[0] - c[0]) / math.hypot(p[0] - c[0], p[1] - c[1]) * 1.6, p[1] - out * (p[1] - c[1]) / math.hypot(p[0] - c[0], p[1] - c[1]) * 1.6) for p in hull]
        verts += [(p[0], y - width / 2, p[1]) for p in inner] + [(p[0], y + width / 2, p[1]) for p in inner]
        faces = []
        for i in range(n):
            j = (i + 1) % n
            faces += [[i, j, n + j, n + i], [2 * n + j, 2 * n + i, 3 * n + i, 3 * n + j], [n + i, n + j, 3 * n + j, 3 * n + i], [j, i, 2 * n + i, 2 * n + j]]
        return s.add(verts, faces, mat, None, 40, .6)

    def pulley(s, x, z, y, r, w=5, mat='machined', segs=16, hub='dark'):
        s.lathe((x, y - w / 2, z), (0, 1, 0), [(r, 0), (r, w), (r * .86, w), (r * .78, w - 1.6), (r * .34, w - 1.6), (r * .3, w + 1), (0, w + 1)], mat, segs)

    # ---- decals
    def decal(s, base, image, centre, u, v, size):
        """A material: `base` with the picture projected at `centre` (current frame), u to its right, v up."""
        M = s.M; R = M.to_3x3()
        name = f'{base}#{len(s.decals)}'
        s.decals[name] = (base, [(image, M @ V(centre), (R @ V(u)).normalized(), (R @ V(v)).normalized(), size)])
        return name

    def more(s, name, image, centre, u, v, size):
        M = s.M; R = M.to_3x3()
        s.decals[name][1].append((image, M @ V(centre), (R @ V(u)).normalized(), (R @ V(v)).normalized(), size))

    def triangles(s): return sum(sum(len(f) - 2 for f in it.faces) * len(it.places) for it in s.items)
