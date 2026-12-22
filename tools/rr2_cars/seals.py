"""The gap between fitted pieces, round a mod car's lamps and windows, where RR2 has the lamp's picture end straight on the paint.

    python seals.py <car.kmc made by improve.py> <the S car's> <car.kmc to write> <the car's name, as esperanza_0_s>

The gap is a thin line of its own that lies on the surface, darkest in the middle (kind 6, a picture of its own, added last), so no triangle or picture of the car changes."""
import collections
import sys
import numpy as np
import kmc
import lamps as finder

WIDE = 0.17                 # 1/16 m units, the soft sides with it
DARK = (8, 8, 10)
DEPTH = (0, 70, 150, 225, 225, 150, 70, 0)   # how dark, across
#          across, up
PROFILE = ((-.5, .03), (0, .05), (.5, .03))


def unit(v):
    return v / max(np.linalg.norm(v), 1e-9)


def bulging(points, normals):
    """A cover's directions as if it bulged: the sky shows along its upper edge and what is behind it shows below"""
    y = points[:, 1]
    down = (y - y.min()) / max(np.ptp(y), 1e-6)
    turned = np.array(normals, float)
    turned[:, 1] += .25 + .8 * down
    return turned / np.linalg.norm(turned, axis=1)[:, None]


def outline(inside, around=None):
    """The edges only one triangle of `inside` has (and one of `around`, when it is given), as {end: [other ends]}, and each point's place and normal"""
    count, other, sides = collections.Counter(), set(), []
    where, normal = {}, collections.defaultdict(lambda: np.zeros(3))
    for group, own in ((inside, True), (around or [], False)):
        for p, vn in group:
            k = [finder.close(x) for x in p]
            for a, x, n in zip(k, p, vn):
                if own:
                    where[a] = np.asarray(x, float)
                    normal[a] += n
            for e in range(3):
                edge = frozenset((k[e], k[(e + 1) % 3]))
                if len(edge) == 2:
                    if own:
                        count[edge] += 1
                    else:
                        other.add(edge)
                        sides.append((np.asarray(p[e], float), np.asarray(p[(e + 1) % 3], float)))
    first, second = (np.array([s[i] for s in sides]).reshape(-1, 3) for i in (0, 1))

    def along(edge):   # part of a longer edge of the paint's
        for k in edge:
            t = np.clip(((where[k] - first) * (second - first)).sum(1) / np.maximum(((second - first) ** 2).sum(1), 1e-9), 0, 1)
            near = np.linalg.norm(first + (second - first) * t[:, None] - where[k], axis=1) < .06
            yield near

    links = collections.defaultdict(set)
    for edge, n in count.items():
        if n == 1 and (around is None or edge in other or np.logical_and(*along(edge)).any()):
            a, b = edge
            links[a].add(b)
            links[b].add(a)
    return links, where, normal


def lines(links):
    left = {frozenset((a, b)) for a in links for b in links[a]}

    def walk(a):
        line = [a]
        while True:
            onward = [b for b in links[line[-1]] if frozenset((line[-1], b)) in left]
            if not onward or (len(line) > 1 and len(links[line[-1]]) > 2):
                return line
            left.discard(frozenset((line[-1], onward[0])))
            line.append(onward[0])
    for a in sorted(links, key=lambda a: len(links[a]) == 2):
        while any(frozenset((a, b)) in left for b in links[a]):
            yield walk(a)


def strip(points, normals, closed):
    n = len(points)
    vertices, indices = [], []
    for i in range(n):
        before = points[i] - points[i - 1] if i or closed else None
        after = points[(i + 1) % n] - points[i] if i + 1 < n or closed else None
        u = unit(before if before is not None else after)
        v = unit(after if after is not None else before)
        up = unit(normals[i])
        side = np.cross(up, unit(u + v) if u @ v > -.9 else v)
        side = unit(side) / max(np.sqrt(max(0, (1 + u @ v) / 2)), .6)   # as wide round a corner as along its sides
        for across, high in PROFILE:
            vertices.append((points[i] + side * across * WIDE + up * high, up, (.5 + across, .5)))
    for i in range(n if closed else n - 1):
        a, b = i * 3, (i + 1) % n * 3
        for c in range(2):
            indices += [a + c, b + c, a + c + 1, a + c + 1, b + c, b + c + 1]
    return vertices, indices


# the cars whose lamps have a second place in the picture, and whose head lamps sit deep in the body
REFLECTORS = {'esperanza': (.84, .27, .912, .385)}
DEEP = ('esperanza',)


def seal(pack, pattern, car, shortest=1.0):
    """`pattern`: the same body in its plainest paint (the S car), where the lamps are found"""
    family = car.split('_')[0]
    deep = family in DEEP
    target = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 0))
    shell, cabin = (next(p for p in pattern['parts'] if (p['ws'], p['index']) == (0, n)) for n in (0, 1))
    found, body = finder.lamps(pattern, REFLECTORS.get(family))
    if deep:   # the lamp sits deep in the body: its opening is the glow's outline
        found = [t for t in found if t['p'][:, 2].mean() < 20]
    chosen = {id(t) for t in found}
    ways = [outline([(t['p'], t['vn']) for t in found], [(t['p'], t['vn']) for t in body if id(t) not in chosen])]
    if deep:
        ways.append(outline([(v['p'], v['n']) for *_, v in finder.triangles(shell, lambda p, k: k == 4) if v['p'][:, 2].mean() > 20]))
    glass = finder.drawn(pattern)
    panes = [(v['p'], v['n']) for *_, v in finder.triangles(cabin, lambda p, k: k == 3 and p == glass)]
    ways.append(outline(panes))
    vertices, indices, made = [], [], []
    for links, where, normal in ways:
        for line in lines(links):
            closed = line[0] == line[-1] and len(line) > 3
            if closed:
                line = line[:-1]
            points = [where[a] for a in line]
            if sum(np.linalg.norm(points[i + 1] - points[i]) for i in range(len(points) - 1)) < shortest:
                continue
            v, i = strip(points, [normal[a] for a in line], closed)
            indices += [len(vertices) + x for x in i]
            vertices += v
            made.append((len(points), closed))
    new = np.zeros(len(vertices), kmc.VT)
    for name, column in zip(('p', 'n', 'uv'), zip(*vertices)):
        new[name] = np.array(column)
    base, first = len(target['v']), len(target['i'])
    sealed = dict(target, v=np.concatenate([target['v'], new]), i=np.concatenate([target['i'], np.array(indices, '<u4') + base]),
                  r=target['r'] + [(first, len(indices), len(pack['pics']), 6)])
    picture = np.zeros((8, 8, 4), np.uint8)
    picture[..., :3], picture[..., 3] = DARK, DEPTH
    return dict(pack, pics=pack['pics'] + [[picture, None, 0]], parts=[sealed if p is target else p for p in pack['parts']]), made


if __name__ == '__main__':
    result, made = seal(kmc.read(sys.argv[1]), kmc.read(sys.argv[2]), sys.argv[4])
    print(made)
    kmc.write(result, sys.argv[3])
