"""Gives the Raggio EXTRA the glass engine cover of the STANDARD: python cover.py <car.kmc of raggio_1_x> <car.kmc of raggio_0_x> <car.kmc to write>

RR2 closes the EXTRA's engine bay with a flat sheet of carbon, with nothing behind it. From the chase camera it reads as a black pane that neither lets one see in nor reflects. The sheet goes, and the glass, the engine and
the bay of the STANDARD take its place: the two cars' openings are the same, but the EXTRA's body lies 2 cm lower. Last step, on two finished cars; a car without the sheet is left as it is."""
import sys
import numpy as np
import kmc

SHEET = (333, 128, 427, 213)            # the carbon in the EXTRA's body picture, in texels of a 512 one
LOWER = .32                             # units (16 to a metre) from the STANDARD's opening down to the EXTRA's
BAY = ((-8.35, -12.75, .1), (8.35, -4.8, 18.7))
SHELL, CABIN, TRIM, GLASS = 0, 1, 6, 3
GUTTER = 4


def triangles(part, r):
    return part['v'][part['i'][r[0]:r[0] + r[1]]].reshape(-1, 3)


def in_bay(t):
    p = t['p']
    lip = (p[..., 1].max(1) < -8.95) & (p[..., 2].max(1) < 3.4)        # the body's edge behind the glass
    return ((p >= BAY[0]) & (p <= BAY[1])).all((1, 2)) & ~lip


def on_sheet(t, picture):
    h, w = picture.shape[:2]
    uv = t['uv'] * (512, 512 * h / w)
    return ((uv >= SHEET[:2]) & (uv <= SHEET[2:])).all((1, 2))


def boxes(tris, size):
    """the texel boxes that hold the triangles' parts of a picture, those that touch made one"""
    out = [[*np.floor(t['uv'].min(0) * size), *np.ceil(t['uv'].max(0) * size)] for t in tris]
    out = [b for b in map(lambda b: list(map(int, b)), {tuple(b): 0 for b in out})]
    joined = True
    while joined:
        joined = False
        for i in range(len(out)):
            for j in range(i + 1, len(out)):
                a, b = out[i], out[j]
                if a[0] <= b[2] and b[0] <= a[2] and a[1] <= b[3] and b[1] <= a[3]:
                    out[i] = [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]
                    del out[j]
                    joined = True
                    break
            if joined:
                break
    return sorted(out, key=lambda b: b[1] - b[3])


def crop(picture, tris):
    """a small picture with only what the triangles show, and the triangles' places in it"""
    h, w = picture.shape[:2]
    size = np.array([w, h])
    rects = boxes(tris, size)
    wide = 256
    while wide < max(b[2] - b[0] for b in rects) + 2 * GUTTER:
        wide *= 2
    x = y = shelf = 0
    places = []
    for b in rects:
        bw, bh = b[2] - b[0] + 2 * GUTTER, b[3] - b[1] + 2 * GUTTER
        if x + bw > wide:
            x, y, shelf = 0, y + shelf, 0
        places.append((x, y))
        x, shelf = x + bw, max(shelf, bh)
    high = 16
    while high < y + shelf:
        high *= 2
    out = np.zeros((high, wide, 4), np.uint8)
    for b, (x, y) in zip(rects, places):
        rows = np.clip(np.arange(b[1] - GUTTER, b[3] + GUTTER), 0, h - 1)
        cols = np.clip(np.arange(b[0] - GUTTER, b[2] + GUTTER), 0, w - 1)
        out[y:y + len(rows), x:x + len(cols)] = picture[np.ix_(rows, cols)]
    moved = tris.copy()
    for t in moved:
        texel = t['uv'] * size
        for b, place in zip(rects, places):
            if (texel >= np.array(b[:2]) - .01).all() and (texel <= np.array(b[2:]) + .01).all():
                t['uv'] = (texel - b[:2] + GUTTER + place) / (wide, high)
                break
    return out, moved


def take(part, kinds):
    """the bay's triangles in a part, by picture and kind"""
    out = {}
    for r in part['r']:
        t = triangles(part, r)
        inside = in_bay(t)
        if r[3] not in kinds or not inside.any() or (r[3] == 0 and not inside.all()):       # paint that is only partly in the bay is the shell
            continue
        out.setdefault((r[2], r[3]), []).append(t[inside])
    return {k: np.concatenate(v) for k, v in out.items()}


def rebuild(part, keep, added):
    """the part with the ranges kept as they stand, then the added ones (trim before glass)"""
    index, ranges, vertices, n = [], [], [part['v']], len(part['v'])
    at = 0

    def put(i, picture, kind):
        nonlocal at
        ranges.append((at, len(i), picture, kind))
        index.append(i)
        at += len(i)

    def put_new(picture, kind, t):
        nonlocal n
        v, i = np.unique(t.reshape(-1), return_inverse=True)
        vertices.append(v)
        put(i.astype('<u4').reshape(-1) + n, picture, kind)
        n += len(v)
    trim = [a for a in added if a[1] != GLASS]
    glass = [a for a in added if a[1] == GLASS]
    for r, k in zip(part['r'], keep):
        if r[3] == GLASS and trim:
            for a in trim:
                put_new(*a)
            trim = []
        i = part['i'][r[0]:r[0] + r[1]].reshape(-1, 3)[k].reshape(-1)
        if len(i):
            put(i, r[2], r[3])
    for a in trim + glass:
        put_new(*a)
    part.update(v=np.concatenate(vertices), i=np.concatenate(index), r=ranges)


def open_bay(pack, donor):
    theirs = {(p['ws'], p['index']): p for p in donor['parts']}
    ours = {(p['ws'], p['index']): p for p in pack['parts']}
    cut = {}
    for at, part in ours.items():
        keep = [~on_sheet(triangles(part, r), pack['pics'][r[2]][0]) if r[2] == 3 and r[3] == TRIM else np.ones(r[1] // 3, bool) for r in part['r']]
        if at[0] == 0 and not all(k.all() for k in keep):
            cut[at] = keep
    near = [(shell, shell + 1) for shell in (0, 2) if (0, shell) in cut]
    if not near:
        return []
    pieces = {}                 # donor picture -> [(part, kind, triangles)]
    for shell, cabin in near:
        for index in (shell, cabin):
            for (picture, kind), t in take(theirs[(0, index)], (0, GLASS, TRIM)).items():
                t['p'][..., 1] += LOWER
                pieces.setdefault(picture, []).append(((0, index), GLASS if kind == GLASS else TRIM, t))
    added = {}
    for picture, found in sorted(pieces.items()):
        if picture == 0 and np.array_equal(donor['pics'][0][0], pack['pics'][0][0]):        # both cars have the same cabin picture
            place, moved = 0, np.concatenate([t for _, _, t in found])
        else:
            small, moved = crop(donor['pics'][picture][0], np.concatenate([t for _, _, t in found]))
            place = len(pack['pics'])
            pack['pics'].append([small, None, 0])
        start = 0
        for at, kind, t in found:
            added.setdefault(at, []).append((place, kind, moved[start:start + len(t)]))
            start += len(t)
    for at in sorted({*added, *(a for a in cut if a[1] in (0, 2))}):
        part = ours[at]
        rebuild(part, cut.get(at, [np.ones(r[1] // 3, bool) for r in part['r']]), added.get(at, []))
    return sorted(added)


if __name__ == '__main__':
    car = kmc.read(sys.argv[1])
    print(sys.argv[1], 'glass cover in parts', open_bay(car, kmc.read(sys.argv[2])))
    kmc.write(car, sys.argv[3])
