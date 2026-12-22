"""Lists where a mod course's road is rough (rough.txt, src/assets/mod_course.h): what the controller's rumble lets one feel (src/host/road_rumble.h).

Usage: python rough.py <course folder>...

Reads course.pack and scene.kcs, and writes only rough.txt. Run it again when either is made anew from the disc.
"""
import collections
import os
import struct
import sys

import numpy as np

import kcs
import road

# The scenes' pictures one drives on that are not smooth, by course (a reversed course has the same).
COURSES = {
    "advanced": {"s": [79]},
    "brightestnite": {"c": [6]},
    "expert": {"e": [148, 156], "s": [137]},
    "heavenandhell": {"e": [12, 26, 38, 61], "s": [62]},
    "lakesidegate": {"c": [2, 135], "e": [7, 12, 50], "s": [33]},
    "mountain": {"e": [31, 120, 150]},
    "mythicalcoast": {"c": [3, 158], "e": [18, 20], "s": [10]},
    "novice": {"e": [136], "s": [59, 174]},
    "outofblue": {"e": [9], "s": [4]},
    "overpasscity": {"c": [3, 9], "e": [5, 20], "s": [14]},
    "phantomile": {"e": [95, 96]},
    "plateau": {"e": [6, 33, 35, 132], "s": [53]},
    "theextremeoval": {"s": [10]},
    "town": {"s": [3]},
    "wonderhill": {"e": [11, 13, 30, 38, 121], "s": [37]},
}
NOT_GROUND = 1 | 2 | 64   # KCS: blended, cut out, additive
LEVEL = 0.7               # the least upright part of a ground's normal: steeper is a wall
REACH = 1.2               # metres the ground may be off the road's plane
NODE = np.dtype([("p", "<f4", 4), ("lanes", [("o", "<i2", 3), ("f", "<u2")], 6)])


def nodes_of(path):
    """The nodes' points and the road's two edges from them, in metres (y down)."""
    with open(path, "rb") as f:
        data = f.read()
    start = struct.unpack_from("<I", data, 4)[0]
    nodes = np.frombuffer(data, NODE, struct.unpack_from("<I", data, start)[0], start + 16)
    return nodes["p"][:, :3].astype(float), nodes["lanes"]["o"][:, 0] / 100.0, nodes["lanes"]["o"][:, 5] / 100.0


def ground_of(path):
    _, blocks = kcs.read(path)
    corners, pictures = [], []
    for block in blocks:
        for first, count, picture, flags in block.ranges:
            if not flags & NOT_GROUND:
                corners.append(block.vertices[block.indices[first:first + count], :3].reshape(-1, 3, 3))
                pictures.append(np.full(count // 3, picture))
    corners, pictures = np.concatenate(corners).astype(float) / 16, np.concatenate(pictures)
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    level = np.abs(normal[:, 1]) > LEVEL * np.maximum(np.linalg.norm(normal, axis=1), 1e-9)
    return corners[level], pictures[level]


def pictures_under(corners, pictures, at):
    """The picture of the ground nearest in height to each point, -1 for none."""
    out = np.full(len(at), -1)
    for i, some in enumerate(road.near(corners, at, 0.0)):
        if not len(some):
            continue
        a, b, c = (corners[some, k] for k in range(3))
        x, y, z = at[i]
        area = (b[:, 0] - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (b[:, 2] - a[:, 2])
        area = np.where(np.abs(area) > 1e-9, area, np.inf)
        u = ((x - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (z - a[:, 2])) / area
        v = ((b[:, 0] - a[:, 0]) * (z - a[:, 2]) - (x - a[:, 0]) * (b[:, 2] - a[:, 2])) / area
        off = np.abs(a[:, 1] + u * (b[:, 1] - a[:, 1]) + v * (c[:, 1] - a[:, 1]) - y)
        hit = np.isfinite(area) & (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4) & (off <= REACH)
        if hit.any():
            out[i] = pictures[some[hit][off[hit].argmin()]]
    return out


def rough(folder):
    name = os.path.basename(os.path.normpath(folder)).removesuffix("_r")
    letter = {p: k for k, some in COURSES.get(name, {}).items() for p in some}
    points, left, right = nodes_of(os.path.join(folder, "course.pack"))
    lines, metres = [], collections.Counter()
    if letter:
        width = [np.hypot(side[:, 0], side[:, 2]) for side in (left, right)]
        at, places = [], []
        after = np.roll(points, -1, 0)
        for node in range(len(points)):   # the middle of each column, half way to the next node
            middle = (points[node] + after[node]) / 2
            for column in range(-int(np.ceil(width[0][node])), int(np.ceil(width[1][node]))):
                side, wide = (left, width[0]) if column < 0 else (right, width[1])
                at.append(middle + side[node] * min(abs(column + 0.5), wide[node] - 0.05) / wide[node])
                places.append((node, column))
        rows = collections.defaultdict(dict)
        for (node, column), picture in zip(places, pictures_under(*ground_of(os.path.join(folder, "scene.kcs")), np.array(at))):
            if picture in letter:
                rows[node][column] = letter[picture]
                metres[letter[picture]] += 1
        for node, row in sorted(rows.items()):
            lines.append("%d %d %s\n" % (node, min(row), "".join(row.get(k, ".") for k in range(min(row), max(row) + 1))))
    with open(os.path.join(folder, "rough.txt"), "w", newline="\n") as f:
        f.write("; the road's rough ground: node, first column (metres across), a letter a metre: c cobbles, e earth or grass, s slabs, . smooth (tools/rr2_tracks/rough.py)\n" + "".join(lines))
    print(f"{folder}: {len(lines)} of {len(points)} nodes, columns {dict(metres)}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for course in sys.argv[1:]:
        rough(course)
