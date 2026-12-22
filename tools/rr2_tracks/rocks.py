"""Gives the cliffs and rocks of a mod course a natural relief (scene.kcs): python rocks.py <course folder> ...

RR2's cliffs are a few flat faces, 16 m wide and more, which show as triangles and cubes: straight outlines, and a light that changes at each edge. Here the faces of the rock pictures are cut into small ones,
their edges rounded, and the surface pushed in and out by a noise of the place in the world, in proportion to the room it has. What the rock stands against (the road's walls, the ground, the tunnels) stays
where it is, and so does the rock that touches it, so no gap opens; the trees on it go with it; nothing comes nearer to the road or to the replay's cameras. The pictures, their places on the faces, the blocks and the order of
the ranges stay the same: glass.txt, slide.txt, seen.txt and untile.txt go on fitting.

Then the course is looked at from all along the road, as it was and as it is (rocks.cpp, which it compiles: a C++20 compiler, CXX, else c++). Where the sky shows through where it did not, the rock is put back,
and it looks again.

Run it last of what changes scene.kcs, before card.py, and once: it leaves a folder alone that it did already (rocks.txt).
"""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import kcs
from visible import node_points

UNIT = 16.0   # of the scene, to the metre
# The pictures by course: "rock", and "green", the slopes and woods that go on from it (they take half the relief, so that the two do not meet in a straight edge).
COURSES = {
    "advanced": {"rock": [102, 108], "green": [103]},
    "expert": {"rock": [147, 153], "green": [160]},
    "heavenandhell": {"rock": [11, 17, 18], "green": [12, 26]},
    "lakesidegate": {"rock": [5, 13, 19], "green": [7, 10]},
    "mountain": {"rock": [31, 117, 118, 119, 151, 152, 155, 158], "green": [150, 153]},
    "mythicalcoast": {"rock": [7, 12], "green": [6]},
    "novice": {"rock": [127, 134], "green": [129, 135]},
    "outofblue": {"rock": [8, 11], "green": []},
    "overpasscity": {"rock": [8, 11, 18, 19], "green": [10]},
    "plateau": {"rock": [32, 34, 36, 37, 38, 40, 41, 47], "green": [33, 39]},
    "theextremeoval": {"rock": [11, 12], "green": []},
    "wonderhill": {"rock": [8, 9, 10, 17, 21, 48], "green": [13, 18]},
}
BLENDED, CUT, SPECIAL = 1, 2, 16 | 32 | 64
SMALLEST, LARGEST, WITH_ROAD = 2.4, 20.0, 0.055     # metres: the side of the new faces, by how far they are from the road
WAVES = (64.0, 30.0, 15.0, 8.0)                     # metres: the sizes of the noise ...
HEIGHT = (0.070, 0.115, 0.130, 0.110)               # ... and how high each goes, in parts of its size
ROOM = 0.45                                         # each needs this much of its size to what stays, to have its whole height
GREEN = 0.5
BY_CARDS = 0.35                                     # the share kept beside cards that do not go with it (fences, trees on other ground)
TREE = 14.0                                         # metres: a wider card is a row of trees, which follows the rock along it
LOOKS = 8                                           # at most this many times
VIEW_STEP = 6                                       # nodes from a look to the next
COARSE = 2.0                                        # the green faces are so much larger
ROUNDS = 14                                         # of rounding the edges
KEEP = 4.0                                          # metres beside the road's edge over which the rock may not come nearer
CAMERA = 8.0
TUNNEL = 14.0                                       # metres round the road in a tunnel where nothing moves (lamps and rails hang there)


def smoothstep(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def noise(p, seed):
    """Perlin's gradient noise of points (n x 3, a cell a unit), about -1 to 1."""
    cell = np.floor(p).astype(np.int64)
    f = p - cell
    w = f * f * f * (f * (f * 6 - 15) + 10)
    total = np.zeros(len(p))
    for k in range(8):
        o = np.array([k & 1, k >> 1 & 1, k >> 2 & 1])
        c = (cell + o).astype(np.uint64)
        h = c[:, 0] * np.uint64(0x9E3779B97F4A7C15) ^ c[:, 1] * np.uint64(0xC2B2AE3D27D4EB4F) ^ c[:, 2] * np.uint64(0x165667B19E3779F9) ^ np.uint64(seed * 7919 + 1)
        h = (h ^ (h >> np.uint64(31))) * np.uint64(0xBF58476D1CE4E5B9)
        h = (h ^ (h >> np.uint64(29))) * np.uint64(0x94D049BB133111EB)
        turn, z = (h >> np.uint64(44)).astype(float) / 2 ** 20 * 2 * np.pi, (h & np.uint64(0xFFFFF)).astype(float) / 2 ** 19 - 1
        r = np.sqrt(1 - z * z)
        d = f - o
        total += np.where(o, w, 1 - w).prod(1) * (d[:, 0] * r * np.cos(turn) + d[:, 1] * r * np.sin(turn) + d[:, 2] * z)
    return total * 1.6


def weld(points, reach):
    """A number for each point; those within `reach` share it."""
    pairs = cKDTree(points).query_pairs(reach, output_type="ndarray")
    n = len(points)
    return connected_components(coo_matrix((np.ones(len(pairs)), (pairs[:, 0], pairs[:, 1])), shape=(n, n)), directed=False)[1]


def edges_of(tris):
    """The edges (each once), and for each triangle its three: k from corner k to k + 1."""
    e = np.sort(np.stack([tris, np.roll(tris, -1, 1)], 2).reshape(-1, 2), axis=1)
    edges, which, uses = np.unique(e, axis=0, return_inverse=True, return_counts=True)
    return edges, which.reshape(-1, 3), uses


class Surface:
    def __init__(self, corners, owner, amount):
        """`corners` n x 3 x 9 in metres; `owner` the range each triangle is of; `amount` how much relief it takes."""
        flat = corners[:, :, :3].reshape(-1, 3)
        places, which = np.unique(flat, axis=0, return_inverse=True)
        name = weld(places, 0.04)
        self.points = np.stack([np.bincount(name, places[:, k]) for k in range(3)], 1) / np.bincount(name)[:, None]
        self.tris, self.looks, self.owner, self.amount = name[which.reshape(-1)].reshape(-1, 3), corners[:, :, 3:].copy(), owner, amount
        self.drop_flat()

    def drop_flat(self):
        t = self.tris
        self.keep((t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 2] != t[:, 0]))

    def keep(self, some):
        self.tris, self.looks, self.owner, self.amount = self.tris[some], self.looks[some], self.owner[some], self.amount[some]

    def cut(self, at, share):
        """Cuts the triangles at their edges: `at` (triangles x 3) the point on each edge, or -1; `share` how far along it from its first corner."""
        turn = np.where((at >= 0).sum(1) == 1, (at >= 0).argmax(1), 0)            # one: that edge first
        two = (at >= 0).sum(1) == 2
        turn[two] = ((at[two] < 0).argmax(1) + 1) % 3                             # two: the whole edge last
        roll = (np.arange(3)[None] + turn[:, None]) % 3
        row = np.arange(len(at))[:, None]
        t, looks, at, share = self.tris[row, roll], self.looks[row, roll], at[row, roll], share[row, roll]
        middle = looks + (np.roll(looks, -1, 1) - looks) * share[:, :, None]
        six, sixth = np.concatenate([t, at], 1), np.concatenate([looks, middle], 1)   # corners 0 1 2, points 3 4 5 on the edges 01 12 20
        patterns = {0: [(0, 1, 2)], 1: [(0, 3, 2), (3, 1, 2)], 2: [(3, 1, 4), (0, 3, 4), (0, 4, 2)], 3: [(0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)]}
        cuts, out = (at >= 0).sum(1), []
        for count, made in patterns.items():
            here = np.where(cuts == count)[0]
            for corners in made:
                out.append((six[here][:, corners], sixth[here][:, corners], self.owner[here], self.amount[here]))
        self.tris, self.looks, self.owner, self.amount = (np.concatenate([o[k] for o in out]) for k in range(4))

    def join(self):
        """Cuts the edges that another triangle's corner lies on, so that the two sides move alike."""
        for _ in range(12):
            edges, which, _ = edges_of(self.tris)
            a, b = self.points[edges[:, 0]], self.points[edges[:, 1]]
            way = b - a
            length = np.linalg.norm(way, axis=1)
            tree, on, along = cKDTree(self.points), np.full(len(edges), -1), np.zeros(len(edges))
            used = np.zeros(len(self.points), bool)
            used[self.tris] = True
            for i, near in enumerate(tree.query_ball_point((a + b) / 2, length / 2, workers=-1)):
                near = np.array([p for p in near if used[p] and p != edges[i, 0] and p != edges[i, 1]], int)
                if len(near) == 0:
                    continue
                s = (self.points[near] - a[i]) @ way[i] / length[i] ** 2
                away = np.linalg.norm(self.points[near] - a[i] - s[:, None] * way[i], axis=1)
                good = (away < 0.05) & (s * length[i] > 0.05) & ((1 - s) * length[i] > 0.05)
                if good.any():
                    best = np.where(good)[0][np.abs(s[good] - 0.5).argmin()]
                    on[i], along[i] = near[best], s[best]
            if not (on >= 0).any():
                break
            first = self.tris == edges[which][:, :, 0]
            self.cut(on[which], np.where(first, along[which], 1 - along[which]))
            self.drop_flat()

    def refine(self, side):
        """Halves the edges longer than `side` of their middles. An edge is cut the same for all that share it."""
        for _ in range(14):
            edges, which, _ = edges_of(self.tris)
            a, b = self.points[edges[:, 0]], self.points[edges[:, 1]]
            rock = np.bincount(which.reshape(-1), np.repeat(self.amount > 0.99, 3), len(edges)) > 0
            long = np.linalg.norm(b - a, axis=1) > 1.45 * side((a + b) / 2) * np.where(rock, 1, COARSE)
            if not long.any():
                break
            number = np.full(len(edges), -1)
            number[long] = len(self.points) + np.arange(long.sum())
            self.points = np.concatenate([self.points, (a[long] + b[long]) / 2])
            self.cut(number[which], np.full(which.shape, 0.5))

    def normals(self, points):
        """Out of the rock (the scene's faces turn their back to their cross product)."""
        p = points[self.tris]
        face = -np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        out = np.stack([np.bincount(self.tris.reshape(-1), np.repeat(face[:, k], 3), len(points)) for k in range(3)], 1)
        return out / np.maximum(np.linalg.norm(out, axis=1), 1e-9)[:, None]


def spread(corners, step):
    """Points all over the triangles (n x 3 x 3), about `step` apart."""
    longest = np.linalg.norm(corners - np.roll(corners, 1, 1), axis=2).max(1)
    count, out = np.clip(np.ceil(longest / step).astype(int), 1, 80), []
    for n in np.unique(count):
        i, j = np.meshgrid(np.arange(n + 1), np.arange(n + 1))
        i, j = i[i + j <= n] / n, j[i + j <= n] / n
        out.append(np.einsum("pk,tkc->tpc", np.stack([1 - i - j, i, j], 1), corners[count == n]).reshape(-1, 3))
    return np.concatenate(out) if out else np.zeros((0, 3))


def resting(surface):
    """Places of the outline that must stay: where a sheet of rock ends on another that nothing joins it to, and its feet and sides (what is behind them is not made to be seen)."""
    edges, which, uses = edges_of(surface.tris)
    lone = uses[which] == 1
    row, k = np.where(lone)
    a, b = surface.points[surface.tris[row, k]], surface.points[surface.tris[row, (k + 1) % 3]]
    steps = np.clip(np.ceil(np.linalg.norm(b - a, axis=1) / 2).astype(int), 1, 100)
    edge = np.repeat(np.arange(len(row)), steps + 1)
    along = np.concatenate([np.arange(n + 1) / n for n in steps]) if len(steps) else np.zeros(0)
    rim = a[edge] + (b - a)[edge] * along[:, None]
    corners = surface.points[surface.tris]
    longest = np.linalg.norm(corners - np.roll(corners, 1, 1), axis=2).max(1)
    count = np.clip(np.ceil(longest / 1.5).astype(int), 1, 80)
    places, owner = [], []
    for n in np.unique(count):
        some = np.where(count == n)[0]
        made = spread(corners[some], 1.5) if n > 1 else corners[some].reshape(-1, 3)
        places.append(made), owner.append(np.repeat(some, len(made) // len(some)))
    places, owner = np.concatenate(places), np.concatenate(owner)
    away, near = cKDTree(places).query(rim, k=24, distance_upper_bound=1.6, workers=-1)
    found = np.zeros(len(rim), bool)
    for c in range(24):
        there = near[:, c] < len(places)
        mine, other = surface.tris[row[edge[there]]], surface.tris[owner[near[there, c]]]
        found[np.where(there)[0]] |= ~(mine[:, :, None] == other[:, None, :]).any((1, 2))
    # a crest has its face below it (y goes down)
    c = surface.points[surface.tris[row, (k + 2) % 3]]
    way = (b - a) / np.maximum(np.linalg.norm(b - a, axis=1), 1e-9)[:, None]
    inward = c - a - ((c - a) * way).sum(1)[:, None] * way
    crest = inward[:, 1] > 0.35 * np.linalg.norm(inward, axis=1)
    return rim[found | ~crest[edge]]


def trees_of(cards, rock, still):
    """The cards (n x 3 x 3) that stand on the rock: for each corner the place it stands at (nan: it does not), a tree's one for all its corners."""
    foot = np.full((len(cards) * 3, 3), np.nan)
    if len(cards) == 0:
        return foot.reshape(-1, 3, 3)
    flat = cards.reshape(-1, 3)
    places, which = np.unique(flat, axis=0, return_inverse=True)
    name = weld(places, 0.04)[which.reshape(-1)]
    t = name.reshape(-1, 3)
    n = name.max() + 1
    piece = connected_components(coo_matrix((np.ones(2 * len(t)), (t[:, :2].T.reshape(-1), t[:, 1:].T.reshape(-1))), shape=(n, n)), directed=False)[1][name]
    normal = np.cross(cards[:, 1] - cards[:, 0], cards[:, 2] - cards[:, 0])
    size = np.linalg.norm(normal, axis=1)
    order = np.argsort(piece, kind="stable")
    for here in np.split(order, np.where(np.diff(piece[order]))[0] + 1):
        p, faces = flat[here], np.unique(here // 3)
        if np.abs(normal[faces, 1]).sum() > 0.5 * size[faces].sum():
            continue
        low = p[p[:, 1] > p[:, 1].max() - 0.5].mean(0)
        if np.ptp(p[:, [0, 2]], axis=0).max() <= TREE:
            feet = np.repeat(low[None], len(p), 0)
        else:   # each corner over the lowest near it
            _, near = cKDTree(p[:, [0, 2]]).query(p[:, [0, 2]], k=min(8, len(p)), distance_upper_bound=1.0)
            high = np.append(p[:, 1], -np.inf)
            feet = p[np.take_along_axis(near, high[near].argmax(1)[:, None], 1)[:, 0]]
        to_rock, to_other = rock.query(feet)[0], still.query(feet)[0]
        if np.median(to_rock) < 3 and np.median(to_rock) < np.median(to_other):
            foot[here] = feet
    return foot.reshape(-1, 3, 3)


def cameras(folder):
    """The places the course's own cameras stand at, in metres."""
    out = []
    for name, first, kind in (("replay.txt", 6, 4), ("intro.txt", 5, 2)):
        path = os.path.join(folder, name)
        for line in open(path, encoding="utf-8") if os.path.exists(path) else ():
            words = line.split()
            if words and words[0] in ("view", "shot") and words[kind] == "2":
                out.append([float(w) for w in words[first:first + 3]])
                if name == "intro.txt":
                    out.append([float(w) for w in words[first + 8:first + 11]])
    return np.array(out).reshape(-1, 3) / UNIT


def rooms(pack):
    """The road's nodes (metres), and how far its edge is to the left and to the right of each."""
    at = struct.unpack_from("<I", pack, 4)[0]
    count, _, first, _ = struct.unpack_from("<IfII", pack, at)
    lanes = np.stack([np.frombuffer(pack, "<i2", 24, at + first + 64 * k + 16) for k in range(count)]).reshape(count, 6, 4)[:, :, :3] / 100.0
    return node_points(pack), np.linalg.norm(lanes[:, :, [0, 2]], axis=2).max(1)


def covered(folder, road):
    """The nodes in the tunnels."""
    path, inside = os.path.join(folder, "tunnels.txt"), np.zeros(len(road), bool)
    for line in open(path, encoding="utf-8") if os.path.exists(path) else ():
        if line.strip() and not line.startswith(";"):
            first, end = (int(w) for w in line.split()[:2])
            inside[np.arange(first, end if end > first else end + len(road)) % len(road)] = True
    return road[inside]


def sun(folder):
    for line in open(os.path.join(folder, "light.txt"), encoding="utf-8"):
        words = line.split()
        if words and words[0] == "lamp":
            way = np.array([float(w) for w in words[1:4]])
            return way / np.linalg.norm(way)
    return np.array([0.0, -1.0, 0.0])


def lists_of(folder, count):
    path = os.path.join(folder, "seen.txt")
    if not os.path.exists(path):
        return [np.arange(count, dtype="<i4")]
    with open(path, encoding="utf-8") as f:
        return [np.array(line.split()[2:], "<i4") for line in f if line.startswith("seen ")]


def write_view(path, blocks, points, lists):
    """What rocks.cpp reads: the solid faces, block by block."""
    solid = [np.concatenate([np.zeros((0, 9), "<f4")] + [b.vertices[b.indices[first:first + count]][:, :3].reshape(-1, 9) / UNIT for first, count, _, flags in b.ranges if not flags & (BLENDED | CUT)]) for b in blocks]
    ends = np.cumsum([0] + [len(s) for s in solid])
    with open(path, "wb") as f:
        f.write(struct.pack("<4i", len(points), ends[-1], len(lists), len(blocks)) + points.astype("<f4").tobytes() + np.concatenate(solid).astype("<f4").tobytes() + ends.astype("<i4").tobytes())
        for some in lists:
            f.write(struct.pack("<i", len(some)) + some.tobytes())


def relief(folder):
    if os.path.basename(os.path.normpath(folder)).removesuffix("_r") not in COURSES:
        return print(folder, "no cliffs listed")
    if os.path.exists(os.path.join(folder, "rocks.txt")):
        return print(folder, "has its relief already")
    pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        points = node_points(f.read())
    lists, stay, before = lists_of(folder, len(blocks)), np.zeros((0, 3)), sum(len(b.indices) // 3 for b in blocks)
    with tempfile.TemporaryDirectory() as work:
        program, was, now = (os.path.join(work, name) for name in ("rocks", "was", "now"))
        if (ready := os.environ.get("RR2_ROCKS")):   # compiled already (the setup's)
            program = ready
        else:
            subprocess.run([os.environ.get("CXX", "c++"), "-O3", "-std=c++20", "-pthread", os.path.join(os.path.dirname(os.path.abspath(__file__)), "rocks.cpp"), "-o", program], check=True)
        write_view(was, blocks, points, lists)
        for look in range(LOOKS):
            made, text = shape(folder, stay)
            write_view(now, made, points, lists)
            found = [line.split()[1:] for line in subprocess.run([program, was, now, str(VIEW_STEP)], check=True, capture_output=True, text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout.splitlines()]
            gaps = sum(int(f[0]) for f in found)
            print(folder, f"look {look + 1}: {gaps} pixels of gaps in {len(found)} views", flush=True)
            if not found:
                break
            stay = np.concatenate([stay] + [np.array(f[1:], float).reshape(-1, 3) for f in found])
    kcs.write(os.path.join(folder, "scene.kcs"), pictures, made)
    text = f"{before} triangles -> {sum(len(b.indices) // 3 for b in made)}; {text}; {gaps} pixels of gaps left"
    with open(os.path.join(folder, "rocks.txt"), "w", newline="\n") as f:
        f.write(f"; the scene's cliffs have their relief (tools/rr2_tracks/rocks.py): {text}\n")
    print(folder, text)


def shape(folder, stay):
    """The scene's blocks with the relief. `stay`: places (metres) round which the rock is left as it is."""
    kinds = COURSES[os.path.basename(os.path.normpath(folder)).removesuffix("_r")]
    amount_of = {**{p: 1.0 for p in kinds["rock"]}, **{p: GREEN for p in kinds["green"]}}
    _, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    corners, owner, amount, still, cards, card_at, taken = [], [], [], [], [], [], {}
    for b, block in enumerate(blocks):
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            some = block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9).astype(float)
            some[:, :, :3] /= UNIT
            if picture in amount_of and not flags & (BLENDED | CUT | SPECIAL):
                number = taken.setdefault((b, r), len(taken))
                corners.append(some), owner.append(np.full(len(some), number)), amount.append(np.full(len(some), amount_of[picture]))
            else:
                (cards if flags & (BLENDED | CUT) else still).append(some[:, :, :3])
                if flags & (BLENDED | CUT):
                    card_at.append(np.stack([np.full(len(some) * 3, b), block.indices[first:first + count]], 1).reshape(-1, 3, 2))
    surface = Surface(np.concatenate(corners), np.concatenate(owner), np.concatenate(amount))
    still, cards = np.concatenate(still), np.concatenate(cards) if cards else np.zeros((0, 3, 3))
    card_at = np.concatenate(card_at) if card_at else np.zeros((0, 3, 2), int)
    # what is laid on the rock (two corners or more its own) holds it as a wall does
    rock_places = cKDTree(surface.points)
    on = (rock_places.query(cards.reshape(-1, 3), distance_upper_bound=0.06)[0] < 0.06).reshape(-1, 3).sum(1) if len(cards) else np.zeros(0, int)
    still, cards, card_at = np.concatenate([still, cards[on >= 2]]), cards[on < 2], card_at[on < 2]
    surface.join()
    holds = np.concatenate([spread(still, 1.2), resting(surface)])
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        road, half = rooms(f.read())
    roads = cKDTree(road)
    surface.refine(lambda p: np.clip(WITH_ROAD * roads.query(p, workers=-1)[0], SMALLEST, LARGEST))

    base, tris = surface.points, surface.tris
    n = len(base)
    edges, which, uses = edges_of(tris)
    share = np.bincount(tris.reshape(-1), np.repeat(surface.amount, 3), n) / np.maximum(np.bincount(tris.reshape(-1), minlength=n), 1)
    foot = trees_of(cards, cKDTree(base), cKDTree(holds))
    stands = np.isfinite(foot[:, 0, 0])
    side = np.clip(WITH_ROAD * roads.query(base, workers=-1)[0], SMALLEST, LARGEST)
    reach = ROOM * WAVES[0]
    to_still = np.minimum(cKDTree(holds).query(base, distance_upper_bound=reach, workers=-1)[0], reach)
    to_card = np.minimum(cKDTree(spread(cards[~stands], 1.5)).query(base, distance_upper_bound=reach, workers=-1)[0], reach) if (~stands).any() else np.full(n, reach)
    held = np.maximum(to_still - 0.75, 0)   # (the places are up to so much apart)
    under = covered(folder, road)
    if len(under):
        held = np.minimum(held, np.maximum(cKDTree(under).query(base, workers=-1)[0] - TUNNEL, 0))
    if len(stay):
        held = np.minimum(held, np.maximum(cKDTree(stay).query(base, workers=-1)[0] - 1.5 * side, 0))
    # beside the road
    distance, node = roads.query(base[:, :], k=1, workers=-1)
    flat, near = cKDTree(road[:, [0, 2]]).query(base[:, [0, 2]], workers=-1)
    over = road[near, 1] - base[:, 1]
    beside = np.where((over > -3) & (over < 14), smoothstep((flat - half[near] - 0.5) / KEEP), 1.0)
    towards = np.zeros((n, 3))
    towards[:, [0, 2]] = (road[near] - base)[:, [0, 2]] / np.maximum(flat, 1e-6)[:, None]
    views = cameras(folder)
    by_camera = smoothstep((cKDTree(views).query(base)[0] - 2) / CAMERA) if len(views) else np.ones(n)

    # the edges rounded: each point goes along its normal to the middle of its neighbours; those of the outline go to the middle of their two
    lone = edges[uses == 1]
    outline = np.zeros(n, bool)
    outline[lone] = True
    def middle_of(some):
        i, j = np.concatenate([some[:, 0], some[:, 1]]), np.concatenate([some[:, 1], some[:, 0]])
        count = np.bincount(i, minlength=n)
        return lambda p: np.stack([np.bincount(i, p[j, k], n) for k in range(3)], 1) / np.maximum(count, 1)[:, None], count
    inner, count = middle_of(edges)
    outer, ends = middle_of(lone)
    free = smoothstep(held / 5.0) * by_camera
    points, most = base.copy(), 1.5 + 0.6 * side
    for _ in range(ROUNDS):
        normal = surface.normals(points)
        pull = inner(points) - points
        step = (pull * normal).sum(1)[:, None] * normal
        step[outline] = np.where((ends[outline] == 2)[:, None], outer(points)[outline] - points[outline], 0)
        step *= (0.5 * free)[:, None]
        nearer = np.maximum((step * towards).sum(1), 0) * (1 - beside)
        points = points + step - nearer[:, None] * towards
        gone = points - base
        points = base + gone * np.minimum(1, most / np.maximum(np.linalg.norm(gone, axis=1), 1e-9))[:, None]
    round_normal = surface.normals(points)
    for _ in range(4):   # the noise pushes along a slow normal, so that the pushed faces do not cross at a corner
        round_normal = round_normal + inner(round_normal)
        round_normal /= np.maximum(np.linalg.norm(round_normal, axis=1), 1e-9)[:, None]

    # the relief
    seen = np.stack([points[:, 0], points[:, 1] * 1.25, points[:, 2]], 1)
    to_outline = cKDTree(points[outline]).query(points, workers=-1)[0] if outline.any() else np.full(n, 1e3)
    push, lift = np.zeros(n), np.zeros(n)
    for k, (size, high) in enumerate(zip(WAVES, HEIGHT)):
        room = np.minimum(smoothstep(held / (ROOM * size)), BY_CARDS + (1 - BY_CARDS) * smoothstep(to_card / (ROOM * size)))
        fine = smoothstep((size / side - 1.8) / 1.5)      # waves the faces are too large for are left out
        wave = noise(seen / size + 13.7 * k, k)
        if k >= 1:                                         # boulders: round backs, with creases between
            wave = 0.45 * wave + 0.55 * (2.4 * np.abs(noise(seen / size * 0.8 + 71.3 + 5.1 * k, 20 + k)) - 0.75)
        push += wave * high * size * room * fine
        crest = noise(seen[:, [0, 2, 1]] * [1, 1, 0.3] / size * 0.9 + 37.1 * k, 40 + k)
        lift += (crest + 0.25) * 1.1 * high * size * room * fine * smoothstep(1 - to_outline / (0.8 * size))
    # a slope takes the relief of its steepness: a field stays flat
    steep = smoothstep((1 - np.abs(round_normal[:, 1])) / 0.2)
    scale = share * by_camera * np.where(share > 0.99, 1, steep)
    move = round_normal * (push * scale)[:, None] - np.array([0, 1.0, 0]) * (np.maximum(lift, 0) * scale)[:, None]
    nearer = np.maximum((move * towards).sum(1), 0) * (1 - beside)
    move -= nearer[:, None] * towards
    done = points + move

    # the trees go with what they stand on
    if stands.any():
        away, near = cKDTree(base).query(foot[stands].reshape(-1, 3), k=3)
        weight = 1 / (away + 0.05)
        shift = np.einsum("nk,nkc->nc", weight / weight.sum(1)[:, None], (done - base)[near])
        at = card_at[stands].reshape(-1, 2)
        for b in np.unique(at[:, 0]):
            here = at[:, 0] == b
            v, first = np.unique(at[here, 1], return_index=True)
            blocks[b].vertices[v, :3] += (shift[here][first] * UNIT).astype(np.float32)

    # the light painted on it, with the relief's own light and shade
    slope = ((surface.normals(done) - surface.normals(points)) @ (0.75 * sun(folder) + [0, -0.35, 0]))
    shade = np.clip(1 + 0.8 * slope, 0.55, 1.35)

    keys = {number: key for key, number in taken.items()}
    order = np.argsort(surface.owner, kind="stable")
    starts = np.searchsorted(surface.owner[order], np.arange(len(taken) + 1))
    made = {}
    for number, key in keys.items():
        here = order[starts[number]:starts[number + 1]]
        which_point = tris[here].reshape(-1)
        rows = np.concatenate([done[which_point] * UNIT, surface.looks[here].reshape(-1, 6)], 1)
        rows[:, 3:6] *= shade[which_point][:, None]
        rows = rows.astype(np.float32)
        _, first, number_of = np.unique(np.c_[which_point, np.round(rows[:, 3:] * 4096)], axis=0, return_index=True, return_inverse=True)
        made[key] = rows[first], number_of.reshape(-1).astype(np.uint32)
    for b, block in enumerate(blocks):
        if not any((b, r) in made for r in range(len(block.ranges))):
            continue
        vertices, indices, ranges, at, first_index = [], [], [], 0, 0
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            if (b, r) in made:
                v, i = made[b, r]
            else:
                used, i = np.unique(block.indices[first:first + count], return_inverse=True)
                v, i = block.vertices[used], i.reshape(-1).astype(np.uint32)
            vertices.append(v), indices.append(i + np.uint32(at)), ranges.append((first_index, len(i), picture, flags))
            at, first_index = at + len(v), first_index + len(i)
        block.vertices, block.indices, block.ranges = np.concatenate(vertices), np.concatenate(indices), ranges
    moved = np.linalg.norm(done - base, axis=1)
    return blocks, f"moved {np.median(moved):.2f} m (half), {np.percentile(moved, 95):.2f} m (95 %), {moved.max():.2f} m (most); {stands.sum()} of {len(cards)} card faces moved with it"


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for course in sys.argv[1:]:
        relief(course)
