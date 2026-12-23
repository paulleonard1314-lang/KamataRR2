"""Makes a car pack out of Ridge Racers 2's own model, for a car that has none yet: the eight secret cars came this way.

    python secret_cars.py <BOOT.BIN> <RRP.DAT> <folder out> [car ...]      writes <folder out>/<car>/car.kmc

What it writes is what cars.py makes its patch of, and what tools/rr2_cars goes on from. Only the panes of glass are drawn here; all else is the disc's.

The display lists tell most of it. The word 0x20 bytes before it is the command 0x0B for a list RR2 draws without light: opaque ones are the car's dark underside, the others the lamps' light. A list belongs to a node of the
model: 0 what has no reflections (the seat, the lamps' reflectors, the bay), none or 0x1000000 the bodywork, 1 to 4 the wheels, 5 to 8 the callipers, 13 and 14 the pop-up lamps. The alpha of the texels a triangle
shows does the rest: glass is some 70% opaque all over, a lamp's cover less, a cut-out is of both kinds.
"""
import collections
import os
import struct
import sys

import steady  # noqa: F401  before numpy
import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "rr2_cars"), os.path.join(HERE, "..", "rr2_tracks"), HERE]
import cars  # noqa: E402
import kmc  # noqa: E402
import model  # noqa: E402
import rr2  # noqa: E402

SECRET = "hijack_x", "wild_gang_x", "crinale_x", "angelus_kid_x", "crinale_kid_x", "pac_man_x", "yamasa_raggio_x"
MM = 0.016                      # a unit of the pack is 1/16 m
UNLIT = 0x0B
SHEET, FINER, GAP = 1024, 4, 6  # the drawn picture's side, how much finer than RR2's it has the lights, and the room between two pieces
CLEAR = .72                     # how much of the windows the seal leaves clear, where its width may be less than on the largest (RR5's cars: 70 to 75%)
PANE = 10.0                     # texels of the drawn picture to a unit of the car, at most
PAINT, WHEEL, PIECE, GLASS, HEAD, TAIL, MATTE, MATTE_WHEEL = range(8)
SPOTS = np.array([(a, b, 8 - a - b) for a in range(9) for b in range(9 - a)], float) / 8


def nodes(data, starts):
    """{start of a display list: its node}"""
    word = np.frombuffer(data, "<u4", len(data) // 4)
    wanted, out = {s - 0x108: s for s in starts}, {}
    for i in range(0xB0 // 4, min(starts) // 4 - 1):
        start = wanted.get(int(word[i]))
        if start is not None and start not in out:
            out[start] = int(word[i - 1])
    return out


class Lists:
    """The model's triangles: `corners` (n, 3) of the car's vertices, `node`, `unlit`, `picture`, and the least and most alpha they show"""

    def __init__(self, car, data):
        lists = model.display_lists(data)
        node = nodes(data, [s for s, _, _ in lists])
        corners, of, at = [], [], 0
        for number, (start, _, strips) in enumerate(lists):
            for _, _, count in strips:
                k = np.arange(count - 2)
                odd = k % 2
                corners.append(at + np.stack([k + odd, k + 1 - odd, k + 2], 1))
                of += [number] * len(k)
                at += count
        corners, of = np.concatenate(corners), np.array(of)
        p = car.position[corners]
        flat = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        real = (flat != 0).any(1)
        self.corners, self.list = corners[real], of[real]
        starts = [s for s, _, _ in lists]
        self.node = np.array([node.get(s, -1) for s in starts])[self.list]
        self.unlit = np.array([data[s - 0x1D] == UNLIT for s in starts])[self.list]
        self.picture = car.picture[self.corners[:, 0]]
        low, high = [], []
        for c, t in zip(self.corners, self.picture):
            rgba = car.pictures[int(t)][0]
            h, w = rgba.shape[:2]
            x, y = (np.floor(SPOTS @ car.uv[c] * (w, h)).astype(int) % (w, h)).T
            alpha = rgba[y, x, 3]
            low.append(int(alpha.min()))
            high.append(int(alpha.max()))
        self.low, self.high = np.array(low), np.array(high)


class Parts:
    """What of the car's triangles go where"""

    def __init__(self, car, centre):
        self.car, self.centre, self.out = car, centre, []

    def add(self, wheel, kind, number, groups, centred=True):
        """`groups`: (triangles as car vertices, picture's number, kind, picture coordinates or None)"""
        v, index, ranges, at = [], [], [], 0
        for corners, picture, what, uv in groups:
            if not len(corners):
                continue
            taken = corners.ravel()
            made = cars.vertices(self.car, taken, cars.SIGNS[cars.BODY], self.centre * centred)
            if uv is not None:
                made["uv"] = uv.reshape(-1, 2)
            _, first, back = np.unique(made.view(f"V{made.dtype.itemsize}"), return_index=True, return_inverse=True)
            order = np.argsort(np.argsort(first, kind="stable"), kind="stable")
            v.append(made[np.sort(first)])
            index.append(order[back.ravel()] + at)
            ranges.append((sum(map(len, index[:-1])), len(taken), picture, what))
            at += len(first)
        if not v:
            return
        self.out.append(dict(ws=wheel, kind=kind, index=number, v=np.concatenate(v), i=np.concatenate(index).astype("<u4"), r=ranges))


class Shelf:
    """Room in the drawn picture, row by row"""

    def __init__(self):
        self.x, self.y, self.tall = GAP, GAP, 0

    def room(self, w, h):
        if self.x + w + GAP > SHEET:
            self.x, self.y, self.tall = GAP, self.y + self.tall + GAP, 0
        if self.y + h + GAP > SHEET:
            raise ValueError("the drawn picture is full")
        at = np.array([self.x, self.y], float)
        self.x += w + GAP
        self.tall = max(self.tall, h)
        return at


def islands(keys):
    """Triangles that share a corner's key, together: the lists of their numbers"""
    parent = list(range(len(keys)))

    def root(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    owner = {}
    for n, three in enumerate(keys):
        for k in three:
            parent[root(n)] = root(owner.setdefault(k, n))
    out = collections.defaultdict(list)
    for n in range(len(keys)):
        out[root(n)].append(n)
    return [out[k] for k in sorted(out)]


def lights(car, corners, shelf):
    """The place in the drawn picture of the lamps' light: RR2's own picture `FINER` times as large. Triangles that show the same bit of it share one place."""
    size = np.array(car.pictures[int(car.picture[corners[0, 0]])][0].shape[1::-1], float)
    uv = car.uv[corners] * size
    boxes = [np.concatenate([uv[g].reshape(-1, 2).min(0), uv[g].reshape(-1, 2).max(0)]) for g in islands([[tuple(q) for q in np.round(t, 1).tolist()] for t in uv])]
    merged = []
    for b in sorted(boxes, key=lambda b: tuple(b)):
        for m in merged:
            if (b[:2] < m[2:] + 1).all() and (b[2:] > m[:2] - 1).all():
                m[:2], m[2:] = np.minimum(m[:2], b[:2]), np.maximum(m[2:], b[2:])
                break
        else:
            merged.append(b.copy())
    merged.sort(key=lambda b: (-(b[3] - b[1]), tuple(b)))
    out = np.zeros_like(uv)
    done = np.zeros(len(uv), bool)
    for m in merged:
        low, high = np.floor(m[:2]), np.ceil(m[2:])
        fine = min(FINER, (SHEET - 3 * GAP) / (high - low).max() / 2)
        inside = ~done & (uv >= m[:2] - .01).all((1, 2)) & (uv <= m[2:] + .01).all((1, 2))
        if inside.any():
            at = shelf.room(*(np.ceil((high - low) * fine)))
            out[inside] = at + (uv[inside] - low) * fine
            done |= inside
    return out / SHEET


def panes(car, corners, shelf, sheet):
    """The windows, drawn as RR5's: its grey, as clear in the middle, with a black seal that leaves as much of them clear. Each is laid flat and gets a place of its own."""
    p = car.position[corners] * cars.UNIT
    out = np.zeros((len(corners), 3, 2))
    groups = islands([[tuple(q) for q in np.round(t, 2).tolist()] for t in p])
    flat = []
    for g in groups:
        three = p[g]
        normal = np.cross(three[:, 1] - three[:, 0], three[:, 2] - three[:, 0])
        normal *= np.where((normal * car.normal[corners[g]].sum(1)).sum(1) < 0, -1, 1)[:, None]
        normal = normal.sum(0)
        normal /= np.sqrt((normal ** 2).sum())
        right = np.cross([0.0, 1.0, 0.0], normal)
        long = np.sqrt((right ** 2).sum())
        right = right / long if long > .05 else np.array([1.0, 0, 0])
        down = np.cross(right, normal)
        down *= -1 if down[1] > 0 else 1
        q = np.stack([three @ right, three @ down], -1)
        flat.append((g, q - q.reshape(-1, 2).min(0)))
    finer = PANE
    while sum((np.ptp(q.reshape(-1, 2), 0) * finer + 2 * GAP).prod() for _, q in flat) > .45 * SHEET * SHEET:
        finer *= .9
    drawn = []
    for g, q in sorted(flat, key=lambda f: -np.ptp(f[1][..., 1])):
        q = q * finer
        w, h = np.ceil(q.reshape(-1, 2).max(0)).astype(int) + 1
        at = shelf.room(w, h)
        out[g] = (q + at) / SHEET
        shape = np.zeros((SHEET, SHEET), np.uint8)
        for t in q + at:
            cv2.fillPoly(shape, [np.round(t).astype(np.int32)], 255)
        inside = cv2.distanceTransform(shape, cv2.DIST_L2, 5) / finer     # in units of the car
        y, x = np.nonzero(cv2.dilate(shape, np.ones((7, 7), np.uint8)))
        drawn.append((y, x, inside[y, x]))
    seal = 1.0
    while seal > .4 and (np.concatenate([deep[deep > 0] for _, _, deep in drawn]) >= seal).mean() < CLEAR:
        seal *= .95
    for y, x, deep in drawn:
        deep = deep / seal
        sheet[y, x, :3] = np.where(deep < .55, 4, np.where(deep < .75, 34, np.where(deep < 1.0, 20, 35)))[:, None]
        sheet[y, x, 3] = np.where(deep < .55, 253, np.where(deep < .75, 243, np.where(deep < 1.0, 226, 189)))
    return out


def body_picture(car):
    return next(n for n, (_, mask) in car.pictures.items() if mask is not None)


def convert(files):
    car, data = model.Car(files), files["Mdl"]
    base, front, front_hub, _, rear, rear_hub, _ = struct.unpack_from("<7f", data, 0x2C)
    centre = np.array([0.0, round(rear_hub * MM, 5), round(base * MM / 2, 5)])
    t = Lists(car, data)
    body = body_picture(car)
    wheel = next(n for n, (rgba, mask) in car.pictures.items() if mask is None and rgba.shape[:2] == (64, 256))
    ground = t.list == 0                                       # the car's shadow
    on_body = ~ground & ~((t.node >= 1) & (t.node <= 14))
    others = sorted({int(n) for n in t.picture[on_body]} - {body})
    names = others + [wheel, body]
    number = {n: k for k, n in enumerate(names)}
    drawn, sheet, shelf = len(names), np.zeros((SHEET, SHEET, 4), np.uint8), Shelf()

    opaque = t.low >= 240
    clear = ~opaque & (t.high < 240) & (t.high - t.low <= 12) & ~t.unlit & (t.picture == body) & (t.node == 0x1000000)
    glass, cover = clear & (t.low >= 150), clear & (t.low < 150)
    light = ~opaque & t.unlit & (t.picture == body)
    cut = ~opaque & ~clear & ~light
    rear_end = car.position[t.corners][:, :, 2].mean(1) > 0
    matte = t.unlit | (t.node == 0) | (t.picture != body)
    pop_up = (t.node == 13) | (t.node == 14)
    lids = {}
    if struct.unpack_from("<h", data, 6)[0]:                    # each lid: its own lists, then RR2's plain ones with its lamp, side by side
        after = np.flatnonzero(pop_up).max()
        for n in range(t.list[pop_up].min(), t.list[after] + 5):
            some = t.list == n
            if some.any() and not ((t.node[some] >= 1) & (t.node[some] <= 8)).any():
                lids[n] = car.position[t.corners[some]][:, :, 0].mean() < 0     # round its hinge a lid lies on the car's inner side
        on_body &= ~np.isin(t.list, list(lids))

    def take(some):
        return t.corners[on_body & some]

    lit = light & on_body
    place = np.zeros((len(t.corners), 3, 2))
    place[glass & on_body] = panes(car, take(glass), shelf, sheet)
    spots = light & (on_body | np.isin(t.list, list(lids)))
    if spots.any():
        place[spots] = lights(car, t.corners[spots], shelf)

    seats = [(take(opaque & (t.picture == n)), number[n], MATTE, None) for n in others] + [(take(cut & (t.picture == n)), number[n], MATTE, None) for n in others]
    shell = [(take(opaque & matte & (t.picture == body)), number[body], MATTE, None), (take(opaque & ~matte), number[body], PAINT, None), (take(cut & (t.picture == body)), number[body], MATTE, None)]
    lamps = [(end, kind) for end, kind in ((~rear_end, HEAD), (rear_end, TAIL))]
    near = shell + [(take(light & end), drawn, kind, place[lit & end]) for end, kind in lamps]
    cabin = seats + [(take(cover), number[body], GLASS, None), (take(glass), drawn, GLASS, place[glass & on_body])]
    far = seats + shell + [(take(glass), number[body], PAINT, None)] + [(take(light & end), number[body], kind, None) for end, kind in lamps]

    parts = Parts(car, centre)
    for level in 0, 2:
        parts.add(0, 6, level, near)
        parts.add(0, 6, level + 1, cabin)
    for level in 4, 5:
        parts.add(0, 6, level, far)
    for level in 0, 4:
        for k in range(4):
            parts.add(0, 2, 6 + level + k, [(t.corners[t.node == 5 + k], number[wheel], PIECE, None)], False)
    hinges = []
    if lids:
        x, y, z, _, turn = struct.unpack_from("<5f", data, 0x48)
        for level in range(3):
            for side in range(2):
                own = np.isin(t.list, [n for n, right in lids.items() if right == bool(side)])
                parts.add(0, 0, 15 + 2 * level + side, [(t.corners[own & ~light], number[body], PAINT, None), (t.corners[own & light], drawn, HEAD, place[own & light])], False)
        hinges = [(side, float(np.float32(s * x * MM)), float(np.float32(centre[1] - y * MM)), float(np.float32(centre[2] - z * MM)), 1.0, float(np.float32(s * -turn))) for side, s in ((0, 1), (1, -1))]
    for level in range(4):
        for k in range(4):
            own = np.flatnonzero(t.node == 1 + k)
            p = car.position[t.corners[own]]
            reach = np.sqrt((p[..., 1:] ** 2).sum(-1)).max(1)
            disc = np.array([np.ptp(car.position[t.corners[t.list == n]][..., 0]) == 0 and (t.list == n).sum() == 2 for n in t.list[own]])
            tyre = np.array([reach[t.list[own] == n].max() > .97 * reach.max() for n in t.list[own]]) | disc
            parts.add(1, 7, 4 * level + k, [(t.corners[own[tyre]], number[wheel], MATTE_WHEEL, None), (t.corners[own[~tyre]], number[wheel], WHEEL, None)], False)

    pack = dict(magic=b"KMC7", base=4 if hinges else 0, hinges=hinges, parts=parts.out)
    drop = (rear_hub - front_hub) / 1000
    pack["anch"] = [-front / 2000, drop, base / 1000, front / 2000, drop, base / 1000, -rear / 2000, 0.0, 0.0, rear / 2000, 0.0, 0.0]
    p = parts.out[0]["v"]["p"] / 16
    pack["ext"] = [float(p[:, 0].min()), float(p[:, 0].max()), float(p[:, 2].min()), float(p[:, 2].max())]
    pictures = [[car.pictures[n][0], car.pictures[n][1], int(n == body)] for n in names]
    pack["pics"] = pictures + [[sheet, None, 0]]
    windows = sheet[..., 3] > 0
    centre_, index = centre, collections.defaultdict(list)
    for i, q in enumerate(car.position.astype(int)):
        index[tuple(q)].append(i)
    sources = [cars.match(car, index, part["v"], cars.SIGNS[cars.BODY], centre_ * (1 if part["kind"] == 6 else 0)) for part in parts.out[:1]]
    laid = cars.sheet(car, dict(parts=parts.out[:1] + [q for q in parts.out if q["index"] in (15, 16) and not q["ws"]]),
                      sources + [cars.match(car, index, q["v"], cars.SIGNS[cars.BODY], centre_ * 0) for q in parts.out if q["index"] in (15, 16) and not q["ws"]], drawn, sheet.shape)
    sheet[~windows] = laid[~windows]
    return pack


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    archive = rr2.Archive(*sys.argv[1:3])
    for name in sys.argv[4:] or SECRET:
        pack = convert(archive.files(name + "_S"))
        os.makedirs(os.path.join(sys.argv[3], name), exist_ok=True)
        kmc.write(pack, os.path.join(sys.argv[3], name, "car.kmc"))
        print(name, {k: v for k, v in collections.Counter(r[3] for r in pack["parts"][0]["r"] + pack["parts"][1]["r"]).items()}, [round(x, 2) for x in pack["ext"]], flush=True)


if __name__ == "__main__":
    main()
