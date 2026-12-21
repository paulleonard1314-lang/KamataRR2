"""What each stretch of a mod course sees, as Ridge Racers 2 has it: the scene's blocks made again by it (scene.kcs, glass.txt), and seen.txt.

RR2 keeps, for each 32 m square its road crosses, the pieces of the scenery drawn from there. Without it everything near enough is drawn: the far road behind a hill shows in the
sky, and so do the pieces that are only meant to be seen from afar.

Usage: python visible.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. City_N> <mod course folder> <folder out>
"""
import argparse
import os
import shutil
import struct

import numpy as np
from scipy.spatial import cKDTree

import kcs
import road
import rr2
from scene import BLENDED, CUT, TO_WORLD, flags_of

SQUARE = 32000.0
FIRST_COLUMN, FIRST_ROW = -95, -45
SECTION = 20        # the engine's lists stand for this many nodes
MOST_SEEN = 250     # and hold 255 blocks


class Seen:
    """RR2's own lists of the main view: for a place on the road, the pieces (part, node) it draws."""

    def __init__(self, files):
        data = files["MapClip"]
        head = struct.unpack_from("<30I", data, 0)
        self.regions = np.frombuffer(data, "<u4", 4 * head[3], head[2]).reshape(-1, 4).astype(int)   # order, road record, column, row
        groups = [struct.unpack_from("<I", data, head[10] + 8 * k)[0] for k in range(head[12])]
        lists = struct.unpack_from("<4I", data, head[14])[3]
        self.pieces = []
        for at in struct.unpack_from(f"<{head[3]}I", data, lists):
            seen = set()
            for part in groups if at != 0xFFFFFFFF else ():
                node = 0
                while data[at] != 0xFF:
                    skip, draw = data[at], data[at + 1]
                    seen.update((part, k) for k in range(node + skip, node + skip + draw))
                    node += skip + draw
                    at += 2
                at += 1
            self.pieces.append(seen)
        self.records = np.frombuffer(files["RoadArea"], road.ROAD_AREA)["p"].astype(float)

    def at(self, point):
        """`point`: a node's, in metres, y down. Nothing where RR2 has no square."""
        place = np.array([point[0], -point[2], -point[1]]) * 1000
        record = int(np.argmin(((self.records - place) ** 2).sum(1)))
        column, row = int(np.floor(place[0] / SQUARE)) - FIRST_COLUMN, int(np.floor(place[1] / SQUARE)) - FIRST_ROW
        here = np.where((self.regions[:, 2] == column) & (self.regions[:, 3] == row))[0]
        if len(here) == 0:
            return set()
        count = len(self.records)
        away = np.abs(self.regions[here, 1] - record)
        return self.pieces[here[np.argmin(np.minimum(away, count - away))]]


def node_points(pack):
    at = struct.unpack_from("<I", pack, 4)[0]
    count, _, first, _ = struct.unpack_from("<IfII", pack, at)
    return np.stack([np.frombuffer(pack, "<f4", 3, at + first + 64 * k) for k in range(count)]).astype(float)


def pieces_of(triangles, kinds, meshes, parts, pictures):
    """For each triangle (n x 3 x 9) of the scene, of the kinds (its blended and cut-out flags), the RR2 piece it was made from: its number in the list also given."""
    keys, owners, pieces = [], [], {}
    for mesh in meshes:
        if not parts[mesh.part].stands or len(mesh.triangles) == 0 or mesh.picture not in pictures:
            continue
        palette, indices = pictures[mesh.picture]
        alpha = palette[indices][..., 3].astype(int)
        kind = flags_of(mesh, alpha * 2 if alpha.max() <= 0x80 else alpha, mesh.vertices["c"][:, 3]) & (BLENDED | CUT)
        p, t = (mesh.vertices["p"] * TO_WORLD)[mesh.triangles].mean(1), mesh.vertices["t"][mesh.triangles].mean(1)
        keys.append(np.concatenate([p, t, np.full((len(p), 1), 100.0 * kind)], 1))
        owners.append(np.full(len(p), pieces.setdefault((mesh.part, mesh.node), len(pieces))))
    keys, owners = np.concatenate(keys), np.concatenate(owners)
    # a building and its likeness seen from afar share triangles: the first of the scene's goes to the first of RR2's, the second to the second
    same = np.unique(np.round(keys, 2), axis=0, return_inverse=True)[1].reshape(-1)
    order = np.argsort(same, kind="stable")
    starts = np.searchsorted(same[order], np.arange(same.max() + 2))
    away, nearest = cKDTree(keys).query(np.concatenate([triangles[:, :, :3].mean(1), triangles[:, :, 7:9].mean(1), 100.0 * kinds[:, None]], 1), workers=-1)
    lost = away > 1.0   # a triangle of another make: by its place alone
    if lost.any():
        nearest[lost] = cKDTree(keys[:, :3]).query(triangles[lost][:, :, :3].mean(1), workers=-1)[1]
    group, used, owner = same[nearest], {}, np.zeros(len(triangles), int)
    for k, g in enumerate(group.tolist()):
        first, count = starts[g], starts[g + 1] - starts[g]
        if count == 1:
            owner[k] = owners[order[first]]
        else:
            used[g] = turn = used.get(g, -1) + 1
            owner[k] = owners[order[first + turn % count]]
    return owner, list(pieces), lost.mean()


def merged(seen, weight, centre):
    """Fewer groups of pieces: until every section sees at most MOST_SEEN, the two least different of its groups become one. `seen`: pieces x sections."""
    names = np.unique(seen, axis=0, return_inverse=True)[1].reshape(-1)
    # the pieces seen from the same places are one group, as long as they stand near each other
    groups = {}
    for piece, name in enumerate(names):
        groups.setdefault((int(name), *np.floor(centre[piece] / 200).astype(int).tolist()), []).append(piece)
    members = list(groups.values())
    see = np.stack([seen[m[0]] for m in members])
    size = np.array([weight[m].sum() for m in members], float)
    middle = np.stack([centre[m].mean(0) for m in members])
    alive = np.ones(len(members), bool)
    while True:
        count = see[alive].sum(0)
        section = int(np.argmax(count))
        if count[section] <= MOST_SEEN:
            break
        here = np.where(alive & see[:, section])[0]
        s = see[here].astype(np.float32)
        both = s @ s.T
        each = np.diag(both)
        extra = (each[:, None] - both) * size[here][None, :] + (each[None, :] - both) * size[here][:, None]   # what would be drawn without need
        far = np.linalg.norm(middle[here][:, None] - middle[here][None], axis=2)
        cost = extra + 3 * far + 1e-3 * (size[here][:, None] + size[here][None])
        cost[np.arange(len(here)), np.arange(len(here))] = np.inf
        a, b = np.unravel_index(np.argmin(cost), cost.shape)
        a, b = here[a], here[b]
        members[a] = members[a] + members[b]
        middle[a] = (middle[a] * size[a] + middle[b] * size[b]) / (size[a] + size[b])
        size[a] += size[b]
        see[a] |= see[b]
        alive[b] = False
    return [m for m, a in zip(members, alive) if a], see[alive]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "course", "folder", "out"):
        a.add_argument(name)
    a = a.parse_args()
    archive = rr2.Archive(a.boot, a.dat)
    files = archive.files(f"Course{a.course}")
    rr2_pictures = rr2.pictures(archive.files(f"Course{a.course}_Free")["TexVram"])
    if len(files["TexMem"]) > 32:
        rr2_pictures = {**rr2.pictures(files["TexMem"]), **rr2_pictures}
    parts, meshes = rr2.parts(files["MapClip"]), rr2.meshes(files["Model"])
    pictures, blocks = kcs.read(os.path.join(a.folder, "scene.kcs"))
    glass = {}
    if os.path.exists(os.path.join(a.folder, "glass.txt")):
        for line in open(os.path.join(a.folder, "glass.txt")):
            words = line.split()
            if words and words[0] == "glass":
                glass[int(words[1]), int(words[2])] = " ".join(words[3:])
    # every triangle with its picture, its flags and its glass point
    corners, looks, look, kinds = [], {}, [], []
    for b, block in enumerate(blocks):
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            corners.append(block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9))
            look.append(np.full(count // 3, looks.setdefault((flags, picture, glass.get((b, r))), len(looks))))
            kinds.append(np.full(count // 3, flags & (BLENDED | CUT)))
    corners, look = np.concatenate(corners), np.concatenate(look)
    owner, pieces, lost = pieces_of(corners, np.concatenate(kinds), meshes, parts, rr2_pictures)

    with open(os.path.join(a.folder, "course.pack"), "rb") as f:
        points = node_points(f.read())
    n = len(points)
    lists = Seen(files)
    numbers = {piece: k for k, piece in enumerate(pieces)}
    at_node = np.zeros((n, len(pieces)), bool)
    for k in range(n):
        at_node[k, [numbers[p] for p in lists.at(points[k]) if p in numbers]] = True
    sections = (n + SECTION - 1) // SECTION
    seen = np.zeros((len(pieces), sections), bool)
    for s in range(sections):   # the camera stands a little behind the car
        seen[:, s] = at_node[np.arange(s * SECTION - 4, min(n, (s + 1) * SECTION) + 5) % n].any(0)

    weight = np.bincount(owner, minlength=len(pieces)).astype(float)
    middles = corners[:, :, :3].mean(1) / 16
    centre = np.stack([np.bincount(owner, middles[:, k], len(pieces)) for k in range(3)], 1) / np.maximum(weight, 1)[:, None]
    shown = np.where(seen.any(1) & (weight > 0))[0]
    groups, see = merged(seen[shown], weight[shown], centre[shown])
    group_of = np.full(len(pieces), -1)
    for g, members in enumerate(groups):
        group_of[shown[members]] = g
    group = group_of[owner]

    names = list(looks)
    order = np.lexsort((np.arange(len(group)), look, group))
    order = order[group[order] >= 0]
    out, glass_lines, ends = [], [], np.searchsorted(group[order], np.arange(len(groups) + 1))
    rank = {k: i for i, k in enumerate(sorted(range(len(names)), key=lambda k: (names[k][0], names[k][1], names[k][2] or "")))}
    for g in range(len(groups)):
        here = order[ends[g]:ends[g + 1]]
        here = here[np.argsort([rank[k] for k in look[here]], kind="stable")]
        cuts = [0, *(np.where(np.diff(look[here]))[0] + 1).tolist(), len(here)]
        vertices = corners[here].reshape(-1, 9)   # each range's own, one after the other: the glass's second drawing counts on it
        ranges = []
        for first, last in zip(cuts, cuts[1:]):
            flags, picture, point = names[look[here[first]]]
            if point is not None:
                glass_lines.append(f"glass {g} {len(ranges)} {point}")
            ranges.append((first * 3, (last - first) * 3, picture, flags))
        out.append(kcs.Block(tuple(middles[here].mean(0).tolist()), vertices, np.arange(len(vertices), dtype=np.uint32), ranges))

    os.makedirs(a.out, exist_ok=True)
    kcs.write(os.path.join(a.out, "scene.kcs"), pictures, out)
    if glass:
        with open(os.path.join(a.out, "glass.txt"), "w", newline="\n") as f:
            f.write("\n".join(glass_lines) + "\n")
    for name in ("course.pack", "intro.txt", "tunnels.txt"):
        source = os.path.join(a.folder, name)
        if os.path.exists(source) and os.path.abspath(a.folder) != os.path.abspath(a.out):
            shutil.copyfile(source, os.path.join(a.out, name))
    with open(os.path.join(a.out, "seen.txt"), "w", newline="\n") as f:
        f.write(f"; the blocks each {SECTION} nodes of the road see, the nearest first (tools/rr2_tracks/visible.py)\n")
        for s in range(sections):
            p = points[min(n - 1, s * SECTION + SECTION // 2)]
            here = np.where(see[:, s])[0]
            away = np.array([np.linalg.norm(np.asarray(out[g].centre) - p) for g in here])
            f.write(f"seen {s} " + " ".join(str(g) for g in here[np.argsort(away)]) + "\n")
    count = see.sum(0)
    print(f"{a.course}: {len(pieces)} pieces, {len(shown)} seen, {len(groups)} blocks; seen a section {count.min()} to {count.max()}, {np.sum(count == 0)} empty; "
          f"triangles kept {np.mean(group >= 0):.1%}, placed by place alone {lost:.1%}; glass {len(glass)} -> {len(glass_lines)}")


if __name__ == "__main__":
    main()
