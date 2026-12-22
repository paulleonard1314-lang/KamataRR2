"""Curves the near model of a mod car (car.kmc) without touching what sits on it.

A pack's near parts are the shell (body 0), the cabin and glass (body 1) and the wheels (0 to 7). Only the shell's paint and trim and the wheels' rings are refined:
edges are split where the surface turns, the new points on the curve the normals describe. Every original corner stays where it was, bit for bit, and so does every
triangle of the lamps, lenses, glass, exhaust tips, tow hooks and cut-out pictures ("pinned"), and the shell's edges they or the glass touch."""
import collections
import numpy as np
from scipy.spatial import cKDTree

VT = np.dtype([('p', '<f4', 3), ('n', '<f4', 3), ('uv', '<f4', 2)])
MOST = 0.45          # how far a new point may leave the straight edge (1/16 m units)
THIN = 0.75          # a plate's thickness, at most
NEAR, FAR = 0.35, 1.6  # the curve fades out between these distances from a pinned piece


def key(p):
    return tuple(np.round(np.asarray(p, float) * 200).astype(int).tolist())


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else v * 0


def cut_out(picture, uv):
    """whether a triangle shows texels that are not opaque"""
    a = picture[..., 3]
    if a.min() >= 250:
        return False
    h, w = a.shape
    g = [(i / 6, j / 6, 1 - (i + j) / 6) for i in range(7) for j in range(7 - i)]
    q = np.array(g) @ uv
    x, y = np.floor(q[:, 0] * w).astype(int) % w, np.floor(q[:, 1] * h).astype(int) % h
    return bool((a[y, x] < 250).any())


def sample(tri, step=0.4):
    out = []
    for t in tri:
        n = int(np.clip(np.ceil(max(np.linalg.norm(t[1] - t[0]), np.linalg.norm(t[2] - t[0]), np.linalg.norm(t[2] - t[1])) / step), 1, 40))
        i, j = np.meshgrid(np.arange(n + 1), np.arange(n + 1))
        m = i + j <= n
        a, b = i[m] / n, j[m] / n
        out.append(t[0] * (1 - a - b)[:, None] + t[1] * a[:, None] + t[2] * b[:, None])
    return np.concatenate(out) if out else np.zeros((0, 3))


class Shell:
    def __init__(self, pack, part, others):
        self.special = len(pack['pics']) - 1
        v, i = part['v'], part['i']
        self.tris = []   # corners (3 x 8 floats), range number, pinned
        for number, (first, count, picture, kind) in enumerate(part['r']):
            for t in range(first, first + count, 3):
                c = np.concatenate([v['p'][i[t:t + 3]], v['n'][i[t:t + 3]], v['uv'][i[t:t + 3]]], 1).astype(float)
                pinned = kind not in (0, 6) or picture < 0 or picture == self.special or cut_out(pack['pics'][picture][0], c[:, 6:])
                self.tris.append((c, number, pinned))
        pins = [c[:, :3] for c, _, p in self.tris if p]
        for o in others:   # the glass and what frames it
            for first, count, picture, kind in o['r']:
                if kind == 3:
                    pins += [o['v']['p'][o['i'][t:t + 3]].astype(float) for t in range(first, first + count, 3)]
        pins += self.thin()
        self.pins = cKDTree(sample(pins)) if pins else None

    def thin(self):
        """the plates (wings, their stays, lids' lips): a face with another one close behind it, looking the other way, stays flat"""
        faces = [c for c, _, p in self.tris if not p]
        points, normals, owner = [], [], []
        for n, f in enumerate(faces):
            normal = unit(np.cross(f[1, :3] - f[0, :3], f[2, :3] - f[0, :3]))
            normal = normal * (1 if normal @ f[:, 3:6].sum(0) >= 0 else -1)   # the corners go round either way
            s = sample([f[:, :3]], 0.8)
            points.append(s), normals.append(np.repeat(normal[None], len(s), 0)), owner.append(np.full(len(s), n))
        points, normals, owner = map(np.concatenate, (points, normals, owner))
        found = np.zeros(len(faces))
        for i, near in enumerate(cKDTree(points).query_ball_point(points, THIN)):
            behind = (points[near] - points[i]) @ normals[i]
            aside = np.linalg.norm(points[near] - points[i] - behind[:, None] * normals[i], axis=1)
            found[owner[i]] += ((normals[near] @ normals[i] < -0.7) & (behind < -0.03) & (aside < 0.6)).any()
        return [f[:, :3] for f, t in zip(faces, found / np.bincount(owner)) if t > 0.5]

    def weight(self, p):
        if self.pins is None:
            return 1.0
        d = self.pins.query(p)[0]
        x = min(1, max(0, (d - NEAR) / (FAR - NEAR)))
        return x * x * (3 - 2 * x)

    def edges(self):
        e = collections.defaultdict(list)
        for t, (c, _, pinned) in enumerate(self.tris):
            if pinned:
                continue
            k = [key(x[:3]) for x in c]
            for a in range(3):
                b = (a + 1) % 3
                if k[a] != k[b]:
                    e[(min(k[a], k[b]), max(k[a], k[b]))].append((t, a, b, k[a] < k[b]))
        return e

    def step(self, angle, shortest):
        edges = self.edges()
        crease, where = set(), {}
        for k, uses in edges.items():
            ns = []
            for t, a, b, forward in uses:
                c = self.tris[t][0]
                a, b = (a, b) if forward else (b, a)
                ns.append((c[a, 3:6], c[b, 3:6]))
                where[k[0]], where[k[1]] = c[a, :3], c[b, :3]
            if len(uses) != 2 or any(np.dot(ns[0][s], ns[1][s]) < 0.985 for s in (0, 1)):
                crease.add(k)
        lines = collections.defaultdict(list)
        for a, b in crease:
            lines[a].append(b)
            lines[b].append(a)

        def tangent(at, to):   # the crease's direction at `at`, towards `to`
            d = unit(where[to] - where[at])
            others = [o for o in lines[at] if o != to]
            best = max(others, key=lambda o: np.dot(unit(where[at] - where[o]), d), default=None)
            if best is None:
                return d
            back = unit(where[at] - where[best])
            # only a line that goes on through the corner, each side the other's best, is a curve
            rival = max((o for o in lines[at] if o != best), key=lambda o: np.dot(unit(where[o] - where[at]), back))
            if np.dot(back, d) < 0.78 or rival != to:
                return d
            return unit(back + d)

        points = {}
        for k, uses in edges.items():
            a, b = where[k[0]], where[k[1]]
            length = np.linalg.norm(b - a)
            if length < shortest:
                continue
            middle = (a + b) / 2
            if k in crease:
                ta, tb = tangent(k[0], k[1]), -tangent(k[1], k[0])
                off = (ta - tb) * length / 8
                turn = np.degrees(np.arccos(np.clip(np.dot(ta, tb), -1, 1)))
            else:
                c, i0, i1 = self.tris[uses[0][0]][0], *((uses[0][1], uses[0][2]) if uses[0][3] else (uses[0][2], uses[0][1]))
                na, nb = unit(c[i0, 3:6]), unit(c[i1, 3:6])
                off = -(np.dot(b - a, na) * na + np.dot(a - b, nb) * nb) / 8
                turn = np.degrees(np.arccos(np.clip(np.dot(na, nb), -1, 1)))
            if turn < angle:
                continue
            size = np.linalg.norm(off)
            limit = min(MOST, 0.12 * length)
            if size > limit:
                off = off * limit / size
            off = off * self.weight(middle)
            if np.linalg.norm(off) > 0.012:   # under a millimetre is not worth its triangles
                points[k] = middle + off
        out = []
        for c, number, pinned in self.tris:
            k = [key(x[:3]) for x in c]
            mids = [None] * 3
            if not pinned:
                for a in range(3):
                    b = (a + 1) % 3
                    e = (min(k[a], k[b]), max(k[a], k[b]))
                    if e in points:
                        m = (c[a] + c[b]) / 2
                        m[3:6] = unit(c[a, 3:6] + c[b, 3:6])   # as the pixels between them were shaded before: no new highlight
                        m[:3] = points[e]
                        mids[a] = m
            out += [(t, number, pinned) for t in split(c, mids)]
        # T-junctions: a split edge that a longer edge runs along would open: none is made, as an edge is split for every triangle that has it
        grown = len(out) - len(self.tris)
        self.tris = out
        return grown

    def part(self, like):
        order = collections.defaultdict(list)
        for c, number, _ in self.tris:
            order[number].append(c)
        return build(like, order)


def split(c, m):
    n = sum(x is not None for x in m)
    if n == 0:
        return [c]
    T = lambda *x: np.array(x)
    if n == 3:
        return [T(c[0], m[0], m[2]), T(m[0], c[1], m[1]), T(m[2], m[1], c[2]), T(m[0], m[1], m[2])]
    if n == 1:
        a = next(i for i in range(3) if m[i] is not None)
        b, d = (a + 1) % 3, (a + 2) % 3
        return [T(c[a], m[a], c[d]), T(m[a], c[b], c[d])]
    a = next(i for i in range(3) if m[i] is None)   # the whole edge a, b; the cut corner d
    b, d = (a + 1) % 3, (a + 2) % 3
    q, r = m[b], m[d]
    head = [T(q, c[d], r)]
    if np.linalg.norm(c[a, :3] - q[:3]) < np.linalg.norm(c[b, :3] - r[:3]):
        return head + [T(c[a], c[b], q), T(c[a], q, r)]
    return head + [T(c[a], c[b], r), T(c[b], q, r)]


def build(like, order):
    """a part of the same ranges: each range's corners joined where they are the same"""
    v, i, ranges, seen = [], [], [], {}
    for number, (_, _, picture, kind) in enumerate(like['r']):
        first = len(i)
        for c in order[number]:
            for x in c.astype('<f4'):
                b = x.tobytes()
                if b not in seen:
                    seen[b] = len(v)
                    v.append(b)
                i.append(seen[b])
        ranges.append((first, len(i) - first, picture, kind))
    return dict(like, v=np.frombuffer(b''.join(v), VT).copy(), i=np.array(i, '<u4'), r=ranges)


def picture_step(c, move):
    """how far the picture's coordinates go for a move in the triangle's plane"""
    e = np.stack([c[1, :3] - c[0, :3], c[2, :3] - c[0, :3]])
    at = np.linalg.lstsq(e.T, move, rcond=1e-4)[0]
    return at @ np.stack([c[1, 6:8] - c[0, 6:8], c[2, 6:8] - c[0, 6:8]])


def wheel(part, steps=2):
    """the wheel's rings (tyre, rim lip) as rounder circles; the spokes and the hub as they are"""
    tris = []
    for number, (first, count, _, _) in enumerate(part['r']):
        for t in range(first, first + count, 3):
            x = part['v'][part['i'][t:t + 3]]
            tris.append((np.concatenate([x['p'], x['n'], x['uv']], 1).astype(float), number))
    polar = lambda p: (np.hypot(p[1], p[2]), np.arctan2(p[1], p[2]))
    widest = max(polar(x)[0] for c, _ in tris for x in c)
    most = np.radians(50)
    for _ in range(steps):
        out = []
        for c, number in tris:
            mids = [None] * 3
            for a in range(3):
                p, q = c[a], c[(a + 1) % 3]
                (r0, a0), (r1, a1) = polar(p), polar(q)
                turn = (a1 - a0 + np.pi) % (2 * np.pi) - np.pi
                if min(r0, r1) < 0.62 * widest or not np.radians(4.5) < abs(turn) < most or abs(r0 - r1) > 0.3 * widest:
                    continue
                m = (p + q) / 2
                straight = m[:3].copy()
                r, at = (r0 + r1) / 2, a0 + turn / 2
                m[1], m[2] = r * np.sin(at), r * np.cos(at)
                n0, n1 = polar(p[3:6]), polar(q[3:6])   # each normal turned to the middle's angle, then averaged
                spin = lambda n, d: np.array([n[0], n[1] * np.cos(d) + n[2] * np.sin(d), n[2] * np.cos(d) - n[1] * np.sin(d)])
                m[3:6] = unit(spin(p[3:6], turn / 2) + spin(q[3:6], -turn / 2))
                m[6:8] += picture_step(c, m[:3] - straight)   # the picture stays round: it is drawn flat on the wheel's face
                mids[a] = m
            out += [(t, number) for t in split(c, mids)]
        tris = out
        most /= 1.9
    order = collections.defaultdict(list)
    for c, number in tris:
        order[number].append(c)
    return build(part, order)


def refine(pack, angles=((9, 1.2), (9, 1.2)), wheels=True):
    parts = {(p['ws'], p['index']): p for p in pack['parts']}
    shell = Shell(pack, parts[(0, 0)], [parts[(0, 1)]])
    for a, s in angles:
        shell.step(a, s)
    made = dict(pack, parts=[])
    for p in pack['parts']:
        if (p['ws'], p['index']) == (0, 0):
            p = shell.part(p)
        elif wheels and p['ws'] and p['index'] < 8:
            p = wheel(p)
        made['parts'].append(p)
    return made
