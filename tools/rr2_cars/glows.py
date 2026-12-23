"""Gives a car's light pictures back to its lamps: python glows.py <car.kmc> <car.kmc to write>

The lamps' light is a range of its own (kind 4 head, 5 tail), which the game draws only with the lamps lit. The first conversion left some triangles of the same picture in the trim or the paint, where they are
always drawn: the red wedge over the Abeille's tail lamp. They are the ones that go on from a light range, sharing a corner, its place in the picture and the picture itself. Each goes to a range of the kind it goes on from."""
import sys
import numpy as np
import kmc

LIGHTS = (4, 5)


def corners(part, first, count):
    rows = part['v'][part['i'][first:first + count]]
    places = np.round(rows['p'].astype(float) * 50).astype(int)
    pictured = np.round(rows['uv'].astype(float) * 1000).astype(int)
    keys = [tuple(a) + tuple(b) for a, b in zip(places, pictured)]
    return [keys[n:n + 3] for n in range(0, len(keys), 3)]


def strays(part):
    """{range: {triangle: kind of light}}, grown from the light ranges corner by corner"""
    lit = {}
    for first, count, picture, kind in part['r']:
        if kind in LIGHTS:
            for corner in sum(corners(part, first, count), []):
                lit[(picture,) + corner] = kind
    found, waiting = {}, []
    for n, (first, count, picture, kind) in enumerate(part['r']):
        if kind in (0, 6) and picture >= 0:
            waiting += [(n, t, [(picture,) + c for c in tri]) for t, tri in enumerate(corners(part, first, count))]
    grown = True
    while grown:
        grown, left = False, []
        for n, t, tri in waiting:
            kinds = [lit[c] for c in tri if c in lit]
            if kinds:
                found.setdefault(n, {})[t] = kinds[0]
                for c in tri:
                    lit.setdefault(c, kinds[0])
                grown = True
            else:
                left.append((n, t, tri))
        waiting = left
    return found


def give_back(part):
    """The triangles stay in the same place of the index list, but for their order inside their own range, which is cut in up to three"""
    found, ranges = strays(part), []
    for n, (first, count, picture, kind) in enumerate(part['r']):
        mine = found.get(n)
        if not mine:
            ranges.append((first, count, picture, kind))
            continue
        tris = part['i'][first:first + count].reshape(-1, 3).copy()
        new = np.array([mine.get(t, kind) for t in range(len(tris))])
        at = first
        for k in (kind,) + LIGHTS:
            some = tris[new == k]
            if len(some):
                part['i'][at:at + some.size] = some.ravel()
                ranges.append((at, some.size, picture, k))
                at += some.size
    part['r'] = ranges
    return sum(len(m) for m in found.values())


if __name__ == '__main__':
    pack = kmc.read(sys.argv[1])
    moved = [(p['index'], give_back(p)) for p in pack['parts'] if p['ws'] == 0 and p['index'] < 6]
    print(' '.join(f'part {i}: {n}' for i, n in moved if n) or 'nothing to move')
    if any(n for _, n in moved):
        kmc.write(pack, sys.argv[2])
