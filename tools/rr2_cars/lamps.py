"""Finds a mod car's lamps on its shell: the triangles the lamp glows lie on, and the reflectors and reversing lamps beside them."""
import collections
import numpy as np

SPOTS = np.array([(a, b, 8 - a - b) for a in range(9) for b in range(9 - a)], float) / 8


def close(p):
    return tuple(np.round(np.asarray(p, float) * 50).astype(int).tolist())


def seen(pack, picture, uv):
    rgba, mask, _ = pack['pics'][picture]
    h, w = rgba.shape[:2]
    t = SPOTS @ uv
    x, y = (np.floor(t * (w, h)).astype(int) % (w, h)).T
    return rgba[y, x].astype(float), (mask[y, x].astype(float) if mask is not None else np.zeros(len(x)))


def triangles(part, wanted):
    for number, (first, count, picture, kind) in enumerate(part['r']):
        if wanted(picture, kind):
            for t in part['i'][first:first + count].reshape(-1, 3):
                yield number, picture, kind, part['v'][t]


def drawn(pack):
    """The number of the pack's drawn picture (glass, lamps, wipers)"""
    return next(r[2] for p in pack['parts'] if (p['ws'], p['index']) == (0, 0) for r in p['r'] if r[3] in (4, 5))


def lamps(pack, reflectors=None, reach=0.45):
    """`reflectors`: (left, top, right, bottom) in the picture, 0 to 1: a second place of the lamp's picture, beside the glowing one"""
    shell = next(p for p in pack['parts'] if (p['ws'], p['index']) == (0, 0))
    last = drawn(pack)
    glow = [v['p'].astype(float) for *_, v in triangles(shell, lambda p, k: k in (4, 5))]
    body = []
    for number, picture, kind, v in triangles(shell, lambda p, k: p != last and p >= 0 and k in (0, 6, 8)):
        p = v['p'].astype(float)
        n = np.cross(p[1] - p[0], p[2] - p[0])
        area = np.linalg.norm(n) / 2
        if area > 1e-5:
            colour, mask = seen(pack, picture, v['uv'].astype(float))
            body.append(dict(p=p, uv=v['uv'], n=n / (2 * area), area=area, own=(mask < 40).mean() > .9, colour=colour[:, :3].mean(0), picture=picture, vn=v['n']))
    under = set()
    for g in glow:
        gn = np.cross(g[1] - g[0], g[2] - g[0])
        l = np.linalg.norm(gn)
        if l < 1e-6:
            continue
        gn, spots = gn / l, SPOTS @ g
        for i, t in enumerate(body):
            if i in under or not t['own'] or abs(t['n'] @ gn) < .8:
                continue
            d = (spots - t['p'][0]) @ t['n']
            near = np.abs(d) < reach
            if not near.any():
                continue
            q = spots - d[:, None] * t['n']
            a, b, c = t['p']
            in_ = near.copy()
            for u, v in ((a, b), (b, c), (c, a)):
                in_ &= (np.cross(v - u, q - u) @ t['n']) > 1e-3
            if in_.sum() >= 2:
                under.add(i)
    edges = collections.defaultdict(list)
    for i, t in enumerate(body):
        k = [close(p) for p in t['p']]
        for e in range(3):
            edges[frozenset((k[e], k[(e + 1) % 3]))].append(i)

    def beside(i):
        k = [close(p) for p in body[i]['p']]
        for e in range(3):
            for j in edges[frozenset((k[e], k[(e + 1) % 3]))]:
                if j != i:
                    yield j

    def same_island(i, j):
        a, b = body[i], body[j]
        return a['picture'] == b['picture'] and sum(np.abs(a['uv'] - u).max(1).min() < 1e-4 for u in b['uv']) >= 2

    lamp, todo = set(under), list(under)
    while todo:
        i = todo.pop()
        for j in beside(i):
            if j in lamp or abs(body[j]['n'] @ body[i]['n']) < .3:
                continue
            c = body[j]['colour']
            m = body[j]['uv'].mean(0)
            reflector = reflectors is not None and body[j]['picture'] == body[i]['picture'] and (m > reflectors[:2]).all() and (m < reflectors[2:]).all()
            if reflector or body[j]['own'] and same_island(i, j) and (c.max() > 25 or c[0] - c[2] > 8):
                lamp.add(j)
                todo.append(j)
    return [body[i] for i in sorted(lamp)], body
