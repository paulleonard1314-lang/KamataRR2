"""The clear cover over the Esperanza's head lamps, which its pack lacks and the other cars have.

    python lens.py <car.kmc made by improve.py> <car.kmc to write>

It is the head lamps' glow surface again, just in front of it, drawn as the window glass (kind 3). Run it before seals.py."""
import sys
import cv2
import numpy as np
import kmc
import lamps as finder
import seals

OUT = 0.03
WIDTH, HEIGHT, MARGIN = 256, 128, 4
GREY, CLEAR, RIM = 34, 60, 140   # the cover's colour; its alpha in the middle and at the edge
RIM_WIDE = 7                     # texels


def cover(pack):
    parts = {(p['ws'], p['index']): p for p in pack['parts']}
    glow = [v for *_, v in finder.triangles(parts[(0, 0)], lambda p, k: k == 4) if v['p'][:, 2].mean() > 20]
    assert glow
    made = np.concatenate(glow).copy()
    p = made['p'].astype(float)
    # one smooth surface: every corner takes the mean of its triangles' directions, turned forward
    turned = {}
    for t in glow:
        q = t['p'].astype(float)
        n = np.cross(q[1] - q[0], q[2] - q[0])
        n *= 1 if n @ t['n'].astype(float).sum(0) >= 0 else -1
        for x in q:
            turned[finder.close(x)] = turned.get(finder.close(x), 0) + n
    normal = np.array([seals.unit(turned[finder.close(x)]) for x in p])
    across, down = np.abs(p[:, 0]), p[:, 1]
    left, right, top, bottom = across.min(), across.max(), down.min(), down.max()
    x = MARGIN + (across - left) / (right - left) * (WIDTH - 2 * MARGIN)
    y = MARGIN + (down - top) / (bottom - top) * (HEIGHT - 2 * MARGIN)
    made['p'], made['n'], made['uv'] = p + normal * OUT, seals.bulging(p, normal), np.stack([x / WIDTH, y / HEIGHT], 1)
    inside = np.zeros((HEIGHT, WIDTH), np.uint8)
    for t in np.stack([x, y], 1).reshape(-1, 3, 2):
        cv2.fillConvexPoly(inside, np.rint(t).astype(np.int32), 1)
    edge = np.clip(1 - cv2.distanceTransform(inside, cv2.DIST_L2, 5) / RIM_WIDE, 0, 1)
    picture = np.full((HEIGHT, WIDTH, 4), GREY, np.uint8)
    picture[..., :3] = np.rint(GREY * (1 - .6 * edge))[..., None]
    picture[..., 3] = np.rint(CLEAR + (RIM - CLEAR) * edge ** 1.5)
    number, out = len(pack['pics']), []
    for part in pack['parts']:
        if not part['ws'] and part['index'] in (1, 3):   # the near glass and the next level's
            base, first = len(part['v']), len(part['i'])
            part = dict(part, v=np.concatenate([part['v'], made]), i=np.concatenate([part['i'], np.arange(base, base + len(made), dtype='<u4')]),
                        r=part['r'] + [(first, len(made), number, 3)])
        out.append(part)
    return dict(pack, pics=pack['pics'] + [[picture, None, 0]], parts=out)


if __name__ == '__main__':
    kmc.write(cover(kmc.read(sys.argv[1])), sys.argv[2])
