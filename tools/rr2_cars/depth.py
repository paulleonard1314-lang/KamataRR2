"""Tail lamps with something behind their cover: the picture of the lamp and its glow go into the body, dark sides close the hole, and a clear cover takes the surface.

    python depth.py <car.kmc made by improve.py> <the S car's> <car.kmc to write> <the car's name, as eo_0_r>

RR2 paints these lamps on the bodywork's own surface, so the paint's reflection lies on the bulbs. Here the lamp is real geometry behind the cover: it shifts against its frame as the
view turns. Only the near shell and glass change (bodies 0 and 1). Run it after lens.py and before seals.py."""
import collections
import sys
import numpy as np
import kmc
import lamps as finder
import seals

# how deep (1/16 m units): RRV's lamps lie .15 to .33 behind the body, and recess.py's lens adds .08; `only`: the lamp's place in its picture, where more than the lamp lies under the glow; `cover`: the only part
# that needs a cover, in a hollow lamp which has RR2's own over the rest
CARS = {'eo': dict(deep=.2), 'fatalita': dict(deep=.2, only=(.70, .54, .815, .655)), 'esperanza': dict(deep=.2, cover=(.84, .27, .912, .385))}
SMOOTH = 2.0
SIDE = (20, 18, 19, 255)
COVER = (26, 20, 21, 48)


def within(t, box):
    m = t['uv'].mean(0)
    return (m > box[:2]).all() and (m < box[2:]).all()


def rear_lamps(pattern, family):
    found, body = finder.lamps(pattern, seals.REFLECTORS.get(family))
    found = [t for t in found if t['p'][:, 2].mean() < 20]
    if 'only' in CARS[family]:
        found = [t for t in found if within(t, CARS[family]['only'])]
    chosen = {id(t) for t in found}
    return found, [t for t in body if id(t) not in chosen]


def outward(found):
    """The direction out of the lamp at any point near it"""
    middle = np.array([t['p'].mean(0) for t in found])
    way = np.array([t['n'] * t['area'] * np.sign(t['n'] @ t['vn'].astype(float).sum(0) or 1) for t in found])

    def at(p):
        w = np.exp(-((middle - p) ** 2).sum(1) / (2 * SMOOTH ** 2))
        return seals.unit((way * w[:, None]).sum(0))
    return at


def straight(found):
    """The same for a hollow lamp, whose own faces look every way: one direction, backwards"""
    way = seals.unit(sum(-t['n'] * t['area'] * np.sign(t['n'][2]) for t in found))
    return lambda p: way


def on(found, points, reach):
    """whether a triangle's middle lies on one of the lamp's"""
    c = points.mean(0)
    for t in found:
        d = (c - t['p'][0]) @ t['n']
        if abs(d) > reach:
            continue
        q, (a, b, e) = c - d * t['n'], t['p']
        s = [np.cross(v - u, q - u) @ t['n'] for u, v in ((a, b), (b, e), (e, a))]
        if min(s) > -1e-3 * t['area'] or max(s) < 1e-3 * t['area']:
            return True
    return False


def smooth(triangles, out):
    turned = collections.defaultdict(lambda: np.zeros(3))
    for t in triangles:
        n = np.cross(t[1] - t[0], t[2] - t[0])
        for p in t:
            turned[finder.close(p)] += n * (1 if n @ out(p) >= 0 else -1)
    return [(t, np.array([seals.unit(turned[finder.close(p)]) for p in t])) for t in triangles]


def sink(pack, pattern, car):
    family = car.split('_')[0]
    about = CARS[family]
    found, body = rear_lamps(pattern, family)
    shell = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 0))
    last = finder.drawn(pattern)
    cover, walls, moved, inside = [], [], {}, collections.defaultdict(list)
    vertices, indices = shell['v'].copy(), shell['i']
    kept, ranges, extra = [], [], []
    for sign in (-1, 1):
        one = [t for t in found if t['p'][:, 0].mean() * sign > 0]
        out = straight(one) if 'cover' in about else outward(one)
        down = lambda p: p - out(p) * about['deep']
        # what goes in: the lamp's own triangles, and whatever of the drawn picture lies on them
        for number, (first, count, picture, kind) in enumerate(shell['r']):
            for f in range(first, first + count, 3):
                v = shell['v'][shell['i'][f:f + 3]]
                p = v['p'].astype(float)
                if p[:, 0].mean() * sign < 0 or p[:, 2].mean() > 20:
                    continue
                own = picture == one[0]['picture'] and kind in (0, 6, 8) and on(one, p, .06)
                if own or (picture == last and kind in (0, 5, 6, 8) and on(one, p, .7)):
                    v = v.copy()
                    v['p'] = [down(x) for x in p]
                    moved[f] = True
                    inside[(picture, 6 if kind in (0, 8) else kind)].append(v)
        paint = [(t['p'], t['vn']) for t in body]
        links, where, _ = seals.outline([(t['p'], t['vn']) for t in one], paint)
        for a in links:
            for b in links[a]:
                if a < b:
                    p, q = where[a], where[b]
                    middle = np.mean([t['p'].mean(0) for t in one], 0)
                    r, s = down(p), down(q)
                    n = seals.unit(np.cross(q - p, r - p))
                    n = n if n @ (middle - p) > 0 else -n
                    walls += [(np.array([p, q, r]), np.tile(n, (3, 1))), (np.array([r, q, s]), np.tile(n, (3, 1)))]
        cover += smooth([t['p'] for t in one if 'cover' not in about or within(t, about['cover'])], out)
    for number, (first, count, picture, kind) in enumerate(shell['r']):
        start = len(kept)
        for f in range(first, first + count, 3):
            if f not in moved:
                kept += indices[f:f + 3].tolist()
        if len(kept) > start:
            ranges.append((start, len(kept) - start, picture, kind))
    pictures = pack['pics'] + [[np.full((8, 8, 4), c, np.uint8), None, 0] for c in (SIDE, COVER)]
    n = len(pack['pics'])

    def add(groups, picture, kind):
        nonlocal vertices
        ranges.append((len(kept), 3 * len(groups), picture, kind))
        kept.extend(range(len(vertices), len(vertices) + 3 * len(groups)))
        vertices = np.concatenate([vertices, *groups])

    def made(triangles):
        groups = []
        for p, normal in triangles:
            v = np.zeros(3, kmc.VT)
            v['p'], v['n'], v['uv'] = p, normal, .5
            groups.append(v)
        return groups
    add(made(walls), n, 6)
    for (picture, kind), groups in sorted(inside.items(), key=lambda i: (i[0][1] == 5, i[0])):
        add(groups, picture, kind)
    # the cover is window glass (kind 3, with the cabin): the paint's reflection would hide the lamp
    cabin = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 1))
    panes = np.concatenate(made(cover))
    panes['n'] = seals.bulging(panes['p'].astype(float), panes['n'])
    glazed = dict(cabin, v=np.concatenate([cabin['v'], panes]), i=np.concatenate([cabin['i'], np.arange(len(panes), dtype='<u4') + len(cabin['v'])]),
                  r=cabin['r'] + [(len(cabin['i']), len(panes), n + 1, 3)])
    sunk = dict(shell, v=vertices, i=np.array(kept, '<u4'), r=ranges)
    return dict(pack, pics=pictures, parts=[sunk if p is shell else glazed if p is cabin else p for p in pack['parts']]), {k: len(v) for k, v in inside.items()}, len(walls), len(cover)


if __name__ == '__main__':
    result, *told = sink(kmc.read(sys.argv[1]), kmc.read(sys.argv[2]), sys.argv[4])
    print(*told)
    kmc.write(result, sys.argv[3])
