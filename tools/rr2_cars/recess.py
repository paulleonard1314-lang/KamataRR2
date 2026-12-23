"""Tail lamps set into the body as RRV sets its own: RRV cuts each lamp's shape out of the shell and draws the lamp a few centimetres behind it, in the shade of the edge.

    python recess.py <car.kmc> <car.kmc to write> <the car's name, as raggio_0_r>

Every lamp keeps RR2's own picture; what is new is the hole, its sides, the shade in it, and a lens that stands a little out of the body. A lamp that is one piece (the Abeille's, the Prophetie's) goes in
whole; round and slotted ones go in one by one, through the openings below; the Bayonet's and the Bisonte 1's are already deep, so only RR2's cover becomes a lens; the Himmel's, the Fatalita's and the
Esperanza's have their depth and cover from finish.py, and the cover is brought out. Only the near shell and glass change. Run it once, last of all, after glows.py. Needs shapely."""
import collections
import sys
import cv2
import numpy as np
import shapely
from shapely.geometry import Polygon
import kmc
import lantern
import lamps as finder
import seals


def disc(x, y, r, sides=28):
    a = np.arange(sides) * 2 * np.pi / sides
    return np.stack([x + r * np.cos(a), y + r * np.sin(a)], 1) / 1024


def slot(left, top, right, bottom, sides=6):
    """a bar with round ends"""
    r = (bottom - top) / 2
    a = np.linspace(-np.pi / 2, np.pi / 2, sides + 1)
    end = np.stack([right - r + r * np.cos(a), top + r + r * np.sin(a)], 1)
    return np.concatenate([end, [left + right, top + bottom] - end]) / 1024


# `deep`, `shade` in 1/16 m units. Places are in the picture the lamp is drawn in, 1024 wide. `anew`, `diodes`: the lamp gets lantern.py's picture.
# `body`: it is drawn in the body's.
# `tint`: the lens in place of the cover RR2
# has over the lamp, which lies as deep as RRV's already. `sides`: 1 where each side of the car has a drawing of its own
CARS = {
    # RRV's lamps lie .15 to .33 (1 to 2 cm) behind the shell: with the lens it comes to .28 here
    'abeille': dict(deep=.2, box=(.829, .503, .995, .622)),
    'prophetie': dict(deep=.2, box=(0, 0, .125, .17), anew=True),
    'raggio': dict(deep=.2, holes=[disc(60.5, 115, 19.5), disc(108.5, 115, 15.7)]),
    'bisonte_0': dict(deep=.2, holes=[disc(890.5, 60, 20), disc(941.5, 35, 19.7), disc(970, 94, 19.7)]),
    'bisonte_1': dict(tint=(70, 2, 14, 84)),
    'bayonet': dict(tint=(17, 17, 18, 66)),
    'fiera': dict(deep=.2, holes=[slot(a, b, c, b + 5) for a, c in ((335, 386), (391, 438), (75, 126), (23, 71)) for b in (709.4, 717.4)], sides=1),
    'eo': dict(diodes=True), 'fatalita': {}, 'esperanza': {},
    # the secret cars. The Hijack's, the Crinale's and the kids' stand on the body and the Wild Gang's lie deep behind a cover already; the Pac-Man has none
    'angelus': dict(deep=.2, body=True, holes=[np.array(h) / 1024 for h in (
        [(240, 712.5), (290, 712.5), (296, 723), (292, 729.5), (250, 729.5), (246, 735.5), (226, 735.5)],
        [(258, 733.5), (299, 733.5), (307, 726.5), (322, 726.5), (327, 741), (304, 751.5), (247, 751.5)])]),
    'crinale': dict(deep=.2, body=True, holes=[np.array([(190.5, 10.5), (194.5, 7.8), (287, 7.8), (289.5, 10.5), (274.5, 37.5), (269.5, 39.2), (195, 39.2), (190.5, 36.5)]) / 1024]),
    'yamasa_raggio': dict(deep=.2, body=True, holes=[disc(62.3, 116, 19.5), disc(110, 115.7, 15.7)]),
    'angelus_kid': None, 'crinale_kid': None,
}
COVER = (26, 20, 21, 48)                # depth.py's too
OUT, ROUND = .08, .14                   # how far a lens stands out of the body, and how wide its rounded edge is
WALL = ((74, 72, 74), (14, 12, 13))     # at the edge, at the bottom
SHADE = .5                              # how far in from the edge the shade reaches
LIFT = .02
DOME = .12                              # how far the middle of a small round lens stands out
THIN, GLINT = (26, 20, 21, 34), (196, 204, 208, 120)
CURVE = .8                              # how far its edge turns away
SIZE = 96


def about(car):
    return CARS.get(car[:-2], CARS.get(car.split('_')[0]))


class Flat:
    """The plane a lamp is seen in from behind: `out` away from the car, `down` the picture's down"""
    def __init__(self, points, out):
        self.out = seals.unit(out)
        self.right = seals.unit(np.cross(self.out, (0, 1, 0)))
        self.down = np.cross(self.right, self.out)
        self.down *= np.sign(self.down[1]) or 1
        self.at = np.mean(points, 0)

    def __call__(self, p):
        d = np.asarray(p, float) - self.at
        return np.stack([d @ self.right, d @ self.down], -1)


def twice(a, b, c):
    """twice a flat triangle's area, with its turn"""
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def pieces(shape, kind='Polygon'):
    return [g for g in getattr(shape, 'geoms', [shape]) if g.geom_type == kind and not g.is_empty]


def lens(own, flat, shape, out, high=OUT, wide=ROUND, lean=0.):
    """The cover over `shape` (flat), from the triangles it lies on: its edge on the body, the rest `high` out of it, rounded between them"""
    low, top = shape.bounds[:2], shape.bounds[2:]
    wide = min(wide, .3 * min(top[0] - low[0], top[1] - low[1]))
    middle = shape.buffer(-wide, join_style='mitre')
    edge = shape.exterior if shape.geom_type == 'Polygon' else shape.boundary
    made = []
    for v in own:
        q = flat(v['p'])
        if abs(twice(*q)) < 1e-6:
            continue
        for zone in (middle, shape.difference(middle)):
            for part in pieces(Polygon(q).intersection(zone)):
                made += cut(v, q, part)
    panes = np.concatenate(made)
    p = panes['p'].astype(float)
    spots = shapely.points(flat(p))
    away = np.clip(shapely.distance(edge, spots) / wide, 0, 1)
    on = flat(p)
    nearest = shapely.get_coordinates(shapely.line_interpolate_point(middle.boundary, shapely.line_locate_point(middle.boundary, spots)))
    side = on - nearest
    side = side / np.maximum(np.linalg.norm(side, axis=1), 1e-6)[:, None] * (1 - away)[:, None]
    ways = np.array([out(x) for x in p])
    turned = np.array([n * (np.sign(n @ w) or 1) for n, w in zip(panes['n'].astype(float), ways)])
    panes['p'] = p + ways * (high * away)[:, None]
    turned[:, 1] += lean                # a lens that looks up would show nothing but sky
    panes['n'] = [seals.unit(n) for n in seals.bulging(p, turned) + 1.1 * (side[:, :1] * flat.right + side[:, 1:] * flat.down)]
    panes['uv'] = .5
    return panes


def corner(tri, flat, q):
    """the vertices at the flat places q of the triangle `tri`"""
    a, b, c = flat
    m = np.linalg.inv(np.stack([b - a, c - a], 1))
    s = (np.asarray(q, float) - a) @ m.T
    w = np.column_stack([1 - s.sum(1), s])
    v = np.zeros(len(w), kmc.VT)
    for name in ('p', 'n', 'uv'):
        v[name] = w @ tri[name].astype(float)
    v['n'] /= np.maximum(np.linalg.norm(v['n'], axis=1), 1e-9)[:, None]
    return v


def cut(tri, flat, shape):
    """`shape` (flat) as triangles of vertices, turned as `tri` is"""
    made = []
    turn = np.sign(twice(*flat))
    if shape.is_empty or shape.area < 1e-6:
        return made
    for t in shapely.constrained_delaunay_triangles(shapely.remove_repeated_points(shape)).geoms:
        q = np.array(t.exterior.coords)[:3]
        size = twice(*q)
        if abs(size) > 1e-8:
            made.append(corner(tri, flat, q if size * turn > 0 else q[::-1]))
    return made


def shade(outline, reach=SHADE, strength=1.):
    """A picture of the shade inside an outline (flat, holding its own scale): (picture, flat place -> place in the picture). Deepest under the upper edge."""
    low, high = outline.bounds[:2], outline.bounds[2:]
    span = max(high[0] - low[0], high[1] - low[1]) * 1.08
    corner_ = (np.array(low) + high) / 2 - span / 2
    place = lambda q: (np.asarray(q) - corner_) / span
    n = SIZE * 4
    lit = np.zeros((n, n), np.uint8)
    for part in getattr(outline, 'geoms', [outline]):
        cv2.fillPoly(lit, [np.int32(place(part.exterior.coords) * n * 16)], 255, 16, 4)
    reach = min(reach, .45 * min(high[0] - low[0], high[1] - low[1]))
    scale = n / span
    near = cv2.distanceTransform((lit > 127).astype(np.uint8), cv2.DIST_L2, 5) / scale
    fallen = cv2.warpAffine(lit, np.float32([[1, 0, 0], [0, 1, reach * .7 * scale]]), (n, n))
    under = cv2.distanceTransform((fallen > 127).astype(np.uint8), cv2.DIST_L2, 5) / scale
    dark = lambda d: np.clip(1 - d / reach, 0, 1) ** 1.4
    alpha = strength * np.maximum(.75 * dark(near), .85 * dark(under))
    picture = np.zeros((SIZE, SIZE, 4), np.uint8)
    picture[..., :3] = 4
    picture[..., 3] = cv2.resize(np.float32(alpha * 255), (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    return [picture, None, 0], place


def glint(outline, tint=THIN):
    """The picture of a small round lens, which is too flat for the car's own reflections to show in it: clear in the middle, whiter at the edge, with the sky's light in a crescent under its upper edge
    and a fainter one above the lower. (picture, flat place -> place in the picture)"""
    low, high = outline.bounds[:2], outline.bounds[2:]
    span = max(high[0] - low[0], high[1] - low[1]) * 1.08
    corner_ = (np.array(low) + high) / 2 - span / 2
    place = lambda q: (np.asarray(q) - corner_) / span
    n = SIZE * 4
    lit = np.zeros((n, n), np.uint8)
    for part in pieces(outline):
        cv2.fillPoly(lit, [np.int32(place(part.exterior.coords) * n * 16)], 255, 16, 4)
    inside = cv2.distanceTransform((lit > 127).astype(np.uint8), cv2.DIST_L2, 5)
    half = inside.max()
    core = (inside > .2 * half).astype(np.uint8)

    def crescent(shift, wide):
        """what of the core is left when it is laid over itself `shift` lower or higher"""
        moved = cv2.warpAffine(core, np.float32([[1, 0, 0], [0, 1, shift * half]]), (n, n))
        return cv2.GaussianBlur(np.float32(core & (1 - moved)), (0, 0), wide * half)
    edge = np.clip(1 - inside / (.22 * half), 0, 1) * (inside > 0)
    light = np.clip(1. * crescent(.5, .1) + .35 * crescent(-.22, .08) + .45 * edge, 0, 1)
    whole_ = np.zeros((n, n, 4), np.float32)
    whole_[..., :3] = np.array(tint[:3]) * (1 - light[..., None]) + np.array(GLINT[:3]) * light[..., None]
    whole_[..., 3] = tint[3] + (GLINT[3] - tint[3]) * light
    return [np.uint8(np.rint(cv2.resize(whole_, (SIZE, SIZE), interpolation=cv2.INTER_AREA))), None, 0], place


def dome(own, flat, shape, out, place):
    """A small lens, round all the way to its middle, so that it takes the sky above and the road below as RRV's do"""
    low, top = shape.bounds[:2], shape.bounds[2:]
    half = .5 * min(top[0] - low[0], top[1] - low[1])
    zones, last = [], shape
    for inset in (.12, .3, .55, .8):
        inner = shape.buffer(-inset * half)
        zones.append(last.difference(inner))
        last = inner
    zones.append(last)
    made = []
    for v in own:
        q = flat(v['p'])
        if abs(twice(*q)) < 1e-6:
            continue
        for zone in zones:
            for part in pieces(Polygon(q).intersection(zone)):
                made += cut(v, q, part)
    panes = np.concatenate(made)
    on = flat(panes['p'])
    spots = shapely.points(on)
    t = np.clip(shapely.distance(shape.exterior, spots) / half, 0, 1)
    spine = shape.buffer(-.8 * half).exterior
    side = on - shapely.get_coordinates(shapely.line_interpolate_point(spine, shapely.line_locate_point(spine, spots)))
    side = side / np.maximum(np.linalg.norm(side, axis=1), 1e-6)[:, None] * (1 - t)[:, None] * (t < .8)[:, None]
    ways = np.array([out(x) for x in panes['p'].astype(float)])
    panes['p'] = panes['p'] + ways * (DOME * np.sqrt(1 - (1 - t) ** 2))[:, None]
    panes['n'] = [seals.unit(n) for n in ways + CURVE * (side[:, :1] * flat.right + side[:, 1:] * flat.down)]
    panes['uv'] = place(on)
    return panes


def rim():
    t = np.linspace(0, 1, 16)[:, None]
    row = (1 - t) * WALL[0] + t * WALL[1]
    picture = np.full((16, 8, 4), 255, np.uint8)
    picture[..., :3] = row[:, None]
    return [picture, None, 0]


def sides(edges, inner, sink):
    """The hole's sides, under each edge (p, q); `inner`: a point in the hole"""
    made = []
    for p, q in edges:
        r, s = sink(p), sink(q)
        n = seals.unit(np.cross(q - p, r - p))
        n = n if n @ (inner - p) > 0 else -n
        for three, down in (((p, q, r), (0, 0, 1)), ((r, q, s), (1, 0, 1))):
            v = np.zeros(3, kmc.VT)
            v['p'], v['n'], v['uv'] = three, n, [(.5, .04 + .92 * d) for d in down]
            made.append(v)
    return made


class Work:
    """The near shell as single triangles, by range, and what is laid on top"""
    def __init__(self, pack):
        self.pack = pack
        self.shell = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 0))
        self.cabin = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 1))
        s = self.shell
        self.ranges = [(r[2], r[3], [s['v'][t] for t in s['i'][r[0]:r[0] + r[1]].reshape(-1, 3)]) for r in s['r']]
        self.pictures, self.laid, self.lights, self.panes, self.tint = [], [], [], [], COVER
        self.lenses = []                    # (picture, triangles) of those with one of their own

    def add(self, picture):
        self.pictures.append(picture)
        return len(self.pack['pics']) + len(self.pictures) - 1

    def done(self):
        def part(old, groups):
            vertices, ranges, at = [], [], 0
            joined = []
            for picture, kind, triangles in groups:     # one range for each run of the same picture and kind
                if joined and triangles and joined[-1][:2] == (picture, kind) and kind in (5, 6) and not any(g[2] is triangles for g in self.ranges):
                    joined[-1][2].extend(triangles)
                elif triangles:
                    joined.append((picture, kind, list(triangles)))
            for picture, kind, triangles in joined:
                if triangles:
                    vertices += triangles
                    ranges.append((at, 3 * len(triangles), picture, kind))
                    at += 3 * len(triangles)
            whole = np.concatenate(vertices)
            unique, back = np.unique(whole.view('V%d' % kmc.VT.itemsize), return_inverse=True)
            return dict(old, v=unique.view(kmc.VT), i=back.ravel().astype('<u4'), r=ranges)
        shell = part(self.shell, self.ranges + self.laid + self.lights)
        c = self.cabin
        lenses = list(self.lenses)
        if self.panes:
            lenses.append((self.add([np.full((8, 8, 4), self.tint, np.uint8), None, 0]), np.concatenate(self.panes)))
        vertices, indices, ranges = c['v'], c['i'], list(c['r'])
        for picture, glass in lenses:
            ranges.append((len(indices), len(glass), picture, 3))
            indices = np.concatenate([indices, np.arange(len(glass), dtype='<u4') + len(vertices)])
            vertices = np.concatenate([vertices, glass])
        cabin = dict(c, v=vertices, i=indices, r=ranges)
        return dict(self.pack, pics=self.pack['pics'] + self.pictures, parts=[shell if p is self.shell else cabin if p is c else p for p in self.pack['parts']])


def back(v, sign):
    return v['p'][:, 2].max() < 20 and v['p'][:, 0].mean() * sign > 0


def whole(work, wanted, picture, light):
    """One lens: all of it goes in, under a clear cover"""
    walls, (left, top, right, bottom) = work.add(rim()), wanted['box']
    anew = work.add(lantern.drawn()) if wanted.get('anew') else None
    if anew is not None:
        glow, on_glow = lantern.lit(work.pack['pics'][light])
        glow = work.add(glow)
    for sign in (-1, 1):
        def mine(p, k, v):
            m = v['uv'].mean(0)
            return p == picture and k in (0, 6, 8) and back(v, sign) and left <= m[0] <= right and top <= m[1] <= bottom
        own = [v for p, k, group in work.ranges for v in group if mine(p, k, v)]
        faces = [(*facing(v), v['n'].astype(float)) for v in own]
        out, middle, way = smooth([f[:2] for f in faces])
        sink = lambda p, less=0.: p - out(p) * (wanted['deep'] - less)
        flat = Flat(middle, way.sum(0))
        outline = shapely.union_all([Polygon(flat(p)).buffer(.01) for p, _, _ in faces]).buffer(-.01)
        dark, place = shade(outline)
        dark = work.add(dark)
        overlay = []
        for number, (p, k, group) in enumerate(work.ranges):
            left_, moved = [], []
            for v in group:
                if mine(p, k, v):
                    v = v.copy()
                    low = v.copy()
                    v['p'] = [sink(x) for x in v['p'].astype(float)]
                    low['p'] = [sink(x, LIFT) for x in low['p'].astype(float)]
                    low['uv'] = place(flat(low['p']))
                    if anew is not None:
                        v['uv'] = lantern.place(v['uv'])
                    moved.append(v)
                    overlay.append(low)
                elif p == light and k == 5 and back(v, sign):
                    v = v.copy()
                    v['p'] = [sink(x) for x in v['p'].astype(float)]
                    if anew is not None:
                        v['uv'] = on_glow(v['uv'])
                    work.lights.append((p if anew is None else glow, k, [v]))
                else:
                    left_.append(v)
            work.ranges[number] = (p, k, left_)
            if moved:
                work.laid.append((p if anew is None else anew, 6, moved))
        links, where, _ = seals.outline([(p, vn) for p, _, vn in faces])
        edges = [(where[a], where[b]) for a in links for b in links[a] if a < b]
        work.laid += [(walls, 6, sides(edges, sink(flat.at), sink)), (dark, 6, overlay)]
        work.panes.append(lens(own, flat, outline, out, lean=.35))


def heights(own, flat):
    """A function: how high over the plane the triangles' surface is at a place"""
    planes = [(flat(v['p']), (v['p'].astype(float) - flat.at) @ flat.out) for v in own]
    planes = [(q[0], np.linalg.inv(np.stack([q[1] - q[0], q[2] - q[0]], 1)), h) for q, h in planes if abs(twice(*q)) > 1e-6]

    def surface(x):
        x = flat(x)
        best = []
        for a, turn, h in planes:
            s = turn @ (x - a)
            w = np.array([1 - s.sum(), *s])
            best.append((-w.min(), w @ h))
        return min(best)[1]
    return surface


def smooth(faces):
    """The direction out of a surface, near any point of it"""
    middle = np.array([p.mean(0) for p, _ in faces])
    way = np.array([n for _, n in faces])

    def out(p):
        w = np.exp(-((middle - p) ** 2).sum(1) / (2 * 2. ** 2))
        return seals.unit((way * w[:, None]).sum(0))
    return out, middle, way


def facing(v):
    """(corners, area and direction outwards)"""
    p = v['p'].astype(float)
    n = np.cross(p[1] - p[0], p[2] - p[0])
    return p, n * (np.sign(n @ v['n'].astype(float).sum(0)) or 1)


def over(own):
    """The lens in place of a flat cover, and the plane and outline it has"""
    faces = [facing(v) for v in own]
    out, middle, way = smooth(faces)
    flat = Flat(middle, way.sum(0))
    outline = shapely.union_all([Polygon(flat(p)).buffer(.02, join_style='mitre') for p, _ in faces]).buffer(-.02, join_style='mitre')
    return lens(own, flat, outline, out, lean=.35), flat, outline, out


def covered(work, wanted, light):
    """RR2's own cover, painted like the body, gives way to a lens; the glow goes in behind it"""
    work.tint = wanted['tint']
    for sign in (-1, 1):
        own = [v for p, k, group in work.ranges for v in group if p == light and k == 0 and back(v, sign)]
        panes, flat, outline, out = over(own)
        chosen = {id(v) for v in own}
        dark, place = shade(outline)
        overlay = []
        for v in own:
            low = v.copy()
            low['p'] = [x - out(x) * .1 for x in v['p'].astype(float)]
            low['uv'] = place(flat(low['p']))
            overlay.append(low)
        work.laid.append((work.add(dark), 6, overlay))
        surface = heights(own, flat)
        for number, (p, k, group) in enumerate(work.ranges):
            for v in group:
                if p == light and k == 5 and back(v, sign):     # it floated before the cover: now between it and the lens
                    v['p'] = [x + flat.out * (surface(x) + 1.5 * LIFT - (x - flat.at) @ flat.out) for x in v['p'].astype(float)]
            work.ranges[number] = (p, k, [v for v in group if id(v) not in chosen])
        work.panes.append(panes)


def diodes(work, light):
    """The Himmel's lamp, which finish.py has set in, with lantern.py's picture and light"""
    count = 0
    for number, (p, k, group) in enumerate(work.ranges):
        if k == 5 and p == light:
            work.ranges[number] = (p, k, [v for v in group if v['p'][:, 2].max() > 20])
    lamp, glow = (work.add(p) for p in lantern.fan())
    for number, (p, k, group) in enumerate(work.ranges):
        if p < 0 or k != 6 or p == light or work.pack['pics'][p][1] is None:
            continue
        mine = []
        for v in group:
            uv = lantern.in_fan(v['uv'])
            if v['p'][:, 2].max() < 20 and uv.min() > -.02 and uv.max() < 1.02:
                mine.append(v)
        if not mine:
            continue
        out = smooth([facing(v) for v in mine])[0]
        chosen = {id(v) for v in mine}
        work.ranges[number] = (p, k, [v for v in group if id(v) not in chosen])
        for v in mine:
            v['uv'] = lantern.in_fan(v['uv'])
            shine = v.copy()
            shine['p'] = [x + out(x) * LIFT * 1.5 for x in v['p'].astype(float)]
            work.laid.append((lamp, 6, [v]))
            work.lights.append((glow, 5, [shine]))
        count += len(mine)
    if count != 26:
        raise SystemExit(f'{count} triangles of the lamps')


def brought_out(work):
    """depth.py's flat cover, made a lens"""
    c, ranges, indices = work.cabin, [], []
    for first, count, picture, kind in c['r']:
        own = [c['v'][t] for t in c['i'][first:first + count].reshape(-1, 3)]
        rgba = work.pack['pics'][picture][0] if picture >= 0 else None
        if kind == 3 and rgba is not None and rgba.shape[0] == 8 and (rgba == COVER).all() and any(back(v, 1) for v in own):
            for sign in (-1, 1):
                work.panes.append(over([v for v in own if back(v, sign)])[0])
        else:
            ranges.append((len(indices), count, picture, kind))
            indices += c['i'][first:first + count].tolist()
    work.pack = dict(work.pack, parts=[dict(c, i=np.array(indices, '<u4'), r=ranges) if p is c else p for p in work.pack['parts']])
    work.cabin = next(p for p in work.pack['parts'] if (p['ws'], p['index']) == (0, 1))


def openings(work, wanted, picture, light):
    walls, deep, made = work.add(rim()), wanted['deep'], 0
    for hole in wanted['holes']:
        for sign in (-1, 1):
            bearing = []
            for number, (p, k, group) in enumerate(work.ranges):
                if p == picture and k in (0, 6, 8):
                    bearing += [v for v in group if back(v, sign) and Polygon(v['uv']).buffer(0).intersects(Polygon(hole))]
            points = []
            for u in hole:
                for v in bearing:
                    a, b, c = v['uv'].astype(float)
                    m = np.stack([b - a, c - a], 1)
                    if abs(np.linalg.det(m)) < 1e-12:
                        continue
                    s = np.linalg.solve(m, u - a)
                    if s.min() > -1e-4 and s.sum() < 1 + 1e-4:
                        points.append(np.array([1 - s.sum(), *s]) @ v['p'].astype(float))
                        break
            if not points:
                continue
            if len(points) < len(hole):
                raise SystemExit(f'an opening that is not all on the lamp: {np.round(hole.mean(0) * 1024)}, {len(points)} of {len(hole)} places')
            points = np.array(points)
            out = np.linalg.svd(points - points.mean(0))[2][2]
            out *= -np.sign(out[2])
            flat = Flat(points, out)
            shape = Polygon(flat(points)).buffer(0)
            chosen = {id(v) for v in bearing}
            surface = heights(bearing, flat)
            dark, place = shade(shape, .3, .8)
            dark = work.add(dark)
            sunk, overlay, edges = collections.defaultdict(list), [], []
            for number, (p, k, group) in enumerate(work.ranges):
                rest = []
                for v in group:
                    q = flat(v['p'])
                    high = (v['p'].astype(float) - flat.at) @ flat.out
                    size = abs(twice(*q))
                    if not back(v, sign) or size < 1e-6 or high.max() < -deep - .3 or high.min() > 1:
                        rest.append(v)
                        continue
                    inside = Polygon(q).intersection(shape)
                    if inside.is_empty or inside.area < 1e-6:
                        rest.append(v)
                        continue
                    own = id(v) in chosen
                    glow = p == light and k == 5
                    middle = corner(v, q, [inside.representative_point().coords[0]])['p'][0]
                    above = (middle - flat.at) @ flat.out
                    if not own and not glow and (above > .03 or above < -deep - .3):
                        rest.append(v)      # a cover in front, or something far behind
                        continue
                    inner = [t for part in pieces(inside) for t in cut(v, q, part)]
                    outside = Polygon(q).difference(shape)
                    rest += [t for part in pieces(outside) for t in cut(v, q, part)]
                    if own:
                        for t in inner:
                            t['p'] = t['p'] - flat.out * deep
                            low = t.copy()
                            low['p'] = low['p'] + flat.out * LIFT
                            low['uv'] = place(flat(low['p']))
                            overlay.append(low)
                        sunk[(p, 6)] += inner
                        line = Polygon(q).intersection(shape.exterior)
                        for part in pieces(line, 'LineString'):
                            e = corner(v, q, np.array(part.coords))['p'].astype(float)
                            edges += list(zip(e[:-1], e[1:]))
                    elif glow:
                        for t in inner:     # on the lamp, whatever stood between them
                            t['p'] = [x + flat.out * (surface(x) - deep + 2.5 * LIFT - (x - flat.at) @ flat.out) for x in t['p'].astype(float)]
                        work.lights.append((p, k, inner))
                work.ranges[number] = (p, k, rest)
            work.laid += [(walls, 6, sides(edges, flat.at, lambda x: x - flat.out * deep))] + [(p, k, group) for (p, k), group in sunk.items()] + [(dark, 6, overlay)]
            low, high = shape.bounds[:2], shape.bounds[2:]
            if max(high[0] - low[0], high[1] - low[1]) < 2 * min(high[0] - low[0], high[1] - low[1]):
                picture_, spot = glint(shape)
                work.lenses.append((work.add(picture_), dome(bearing, flat, shape, lambda x: flat.out, spot)))
            else:                           # a slot has no room for a dome: it would only turn grey
                work.panes.append(lens(bearing, flat, shape, lambda x: flat.out, OUT * .8))
            made += 1
    if made != wanted.get('sides', 2) * len(wanted['holes']):
        raise SystemExit(f'{made} openings')


def recess(pack, car):
    wanted = about(car)
    if wanted is None:
        return None
    work, light = Work(pack), finder.drawn(pack)
    if not wanted or 'diodes' in wanted:
        brought_out(work)
        if wanted:
            diodes(work, light)
        return work.done()
    if 'tint' in wanted:
        covered(work, wanted, light)
        return work.done()
    if wanted.get('body'):
        picture = next(n for n, (_, mask, _) in enumerate(pack['pics']) if mask is not None)
    else:       # the picture the lamp is drawn in: the one under its light
        found, _ = finder.lamps(pack)
        rear = [t['picture'] for t in found if t['p'][:, 2].mean() < 20]
        picture = collections.Counter(rear).most_common(1)[0][0]
    (whole if 'box' in wanted else openings)(work, wanted, picture, light)
    return work.done()


if __name__ == '__main__':
    result = recess(kmc.read(sys.argv[1]), sys.argv[3])
    print('nothing to do' if result is None else 'done')
    if result:
        kmc.write(result, sys.argv[2])
