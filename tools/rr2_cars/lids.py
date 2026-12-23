"""Closes a car's pop-up lamps flush with the hood: python lids.py <car.kmc> <car.kmc to write>

RR2's lids lie some degrees too low when they are shut (the Fatalita's front edge is 2 cm under the hood), which leaves a step round them. The lids are turned about their hinges until their edges meet the
opening's, and the hinges' swing is less by the same angle, so that open lamps stand as high as they did. After swing.py; a second run finds nothing left to turn."""
import sys
import numpy as np
import kmc
from swing import SOLARE

NEAR = .7        # units (16 to a metre) round the lid in which an open edge of the shell is the opening's
SLACK = .15      # how far past a triangle, as a share of it, its plane is still read


def about_x(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def about_y(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def opening(shell, low, high):
    """the corners of the shell's open edges near the box"""
    count = {}
    for t in shell:
        q = [tuple(np.round(x, 2)) for x in t]
        for a, b in zip(q, q[1:] + q[:1]):
            count[tuple(sorted((a, b)))] = count.get(tuple(sorted((a, b))), 0) + 1
    corners = np.array(sorted({p for edge, n in count.items() if n == 1 for p in edge}))
    fits = ((corners > low - NEAR) & (corners < high + NEAR))[:, [0, 2]].all(1)
    return corners[fits & (corners[:, 1] < high[1])]


def gaps(lid, rim):
    """how far under each place of the rim the lid's top lies"""
    n = np.cross(lid[:, 1] - lid[:, 0], lid[:, 2] - lid[:, 0])
    top = lid[np.abs(n[:, 1]) > .6 * np.maximum(np.linalg.norm(n, axis=1), 1e-9)]
    out = []
    for x, y, z in rim:
        best = None
        for a, b, c in top:
            m = np.array([[b[0] - a[0], c[0] - a[0]], [b[2] - a[2], c[2] - a[2]]])
            if abs(np.linalg.det(m)) < 1e-6:
                continue
            s = np.linalg.solve(m, [x - a[0], z - a[2]])
            if s.min() > -SLACK and s.sum() < 1 + SLACK:
                high = a[1] + s[0] * (b[1] - a[1]) + s[1] * (c[1] - a[1])
                best = high if best is None else min(best, high)
        out.append(np.nan if best is None else best - y)
    return np.array(out)


def close(pack):
    parts = {(p['ws'], p['index']): p for p in pack['parts']}
    shell = parts[(0, 0)]
    shell = shell['v']['p'][shell['i']].reshape(-1, 3, 3).astype(float)

    def fit(turn):
        found = []
        for hinge in pack['hinges']:
            part = parts[(0, 15 + hinge[0])]
            lid = (part['v']['p'].astype(float) @ (about_y(hinge[5]) @ about_x(turn)).T + hinge[1:4])[part['i']].reshape(-1, 3, 3)
            rim = opening(shell, lid.min((0, 1)), lid.max((0, 1))) if turn == 0 else rims[hinge[0]]
            rims[hinge[0]] = rim
            found.append(gaps(lid, rim))
        return np.concatenate(found)
    rims = {}
    before = fit(0)
    turns = np.radians(np.arange(-6, 6.01, .1))
    left = [np.nanmean(np.minimum(np.abs(fit(t)), .4)) for t in turns]
    turn = turns[int(np.argmin(left))]
    after = fit(turn)
    for (ws, index), part in parts.items():
        if ws == 0 and 15 <= index < 15 + 4 * len(pack['hinges']):      # the lids at every level of detail
            for name in ('p', 'n'):
                part['v'][name] = part['v'][name].astype(float) @ about_x(turn).T
    pack['hinges'] = [h[:4] + (h[4] - abs(np.degrees(turn)) / SOLARE,) + h[5:] for h in pack['hinges']]
    return np.degrees(turn), before, after


if __name__ == '__main__':
    pack = kmc.read(sys.argv[1])
    if not pack['hinges']:
        raise SystemExit('no pop-up lamps')
    turn, before, after = close(pack)
    print(f'{turn:.1f} degrees; under the hood by {np.nanmax(before):.3f} at most before, {np.nanmax(np.abs(after)):.3f} after')
    kmc.write(pack, sys.argv[2])
