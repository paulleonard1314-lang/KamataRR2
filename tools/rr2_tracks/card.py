"""The course card's flight over a mod course: mods/courses/<name>/card.bin, in the disc's own format (docs/formats/COURSE_CARD.md, src/assets/menu/course_card.h).

Usage: python card.py <a course card of the RR5 disc, unpacked> <course folder>...

The scenery of scene.kcs becomes flat orange faces, coloured by the way they face as RR5's are; the road's line is made from course.pack, and the START/GOAL and sector marks are the RR5 card's own,
moved to this course's line and sectors. The cards are made of the discs' art: none is kept in the repository."""
import os
import struct
import sys

import numpy as np
from scipy import ndimage, spatial

import kcs

UNIT = 16.0                       # of the models, to the metre
PARTS = 14                        # of the parts model
POINTS_PER_ROW = 60
NEAR_CUT, FADE = 10, 11           # RR5's usual ones
FAR = 520.0                       # metres: past the card's far limit
LOOK_AHEAD = 82                   # path points from the camera to its target
LONGEST = 45.0                    # metres: a face with a corner out of the window is dropped whole, so none is larger
SMALLEST = 2.5                    # square metres: what the flight, 195 m up, would not show
ROUTE_WIDTH, ROUTE_STEP = 15.0, 7 # metres, path points
LIGHT = np.radians(35.0)          # the light's way in the plane, from +x to +z
SIGN_NODE_STEP = 3
BLENDED, CUT_OUT, ADDITIVE = 1, 2, 64
CELL, GROUND_REACH = 40.0, 400.0  # metres: of the ground made under the scenery, and how far from the road it goes
GROUND_UNDER = 2.5                # metres below the lowest there
ABOVE_WATER = 15.0                # metres: scenery that stands higher over the water has no ground under it
SEA = 50000.0                     # square metres of a flat, blended, blue picture: water, which the RR5's cards leave out


def sections(pack):
    count = struct.unpack_from("<I", pack, 0)[0]
    at = list(struct.unpack_from(f"<{count}I", pack, 4)) + [len(pack)]
    return [pack[at[i]:at[i + 1]] for i in range(count)]


def path_of(section):
    count, _, first, _ = struct.unpack_from("<IfII", section, 0)
    return np.stack([np.frombuffer(section, "<f4", 3, first + 64 * k) for k in range(count)]).astype(float)


def strips_of(model, part):
    at = struct.unpack_from("<I", model, 4 + 4 * part)[0]
    count, out = struct.unpack_from("<H", model, at)[0], []
    at += 4
    for _ in range(count):
        n = struct.unpack_from("<I", model, at)[0]
        out.append((np.frombuffer(model, "<f4", n * 4, at + 4).reshape(n, 4)[:, :3].astype(float), np.frombuffer(model, np.uint8, n * 16, at + 4).reshape(n, 16)[:, 12:].copy()))
        at += 4 + 16 * n
    return out


def model_of(parts):
    """`parts`: for each, its strips as bytes (the vertices only) with their vertex counts."""
    out, offsets = b"", []
    for strips in parts:
        offsets.append(4 + 4 * len(parts) + len(out))
        out += struct.pack("<HH", len(strips), 0) + b"".join(struct.pack("<I", n) + data for n, data in strips)
    return struct.pack("<I", len(parts)) + struct.pack(f"<{len(parts)}I", *offsets) + out


def faces(blocks):
    """The solid triangles of the scenery, in metres."""
    out = []
    for b in blocks:
        for first, count, _, flags in b.ranges:
            if not flags & (BLENDED | CUT_OUT | ADDITIVE):
                out.append(b.vertices[b.indices[first:first + count].reshape(-1, 3)][:, :, :3])
    return np.concatenate(out).astype(float)


def water(pictures, blocks):
    """The seas and lakes: the flat triangles of the blended pictures bluer than red that cover much."""
    flat = {}
    for b in blocks:
        for first, count, picture, flags in b.ranges:
            if flags & BLENDED and not flags & ADDITIVE:
                t = b.vertices[b.indices[first:first + count].reshape(-1, 3)][:, :, :3].astype(float) / UNIT
                normals, areas = outward(t)
                flat.setdefault(picture, []).append((t[np.abs(normals[:, 1]) > 0.97], areas[np.abs(normals[:, 1]) > 0.97].sum()))
    out = [np.zeros((0, 3, 3))]
    for picture, found in flat.items():
        p = pictures[picture]
        colour = (p.palette[p.indices.ravel()] if p.palette is not None else p.indices.reshape(-1, 4))[:, :3].astype(float).mean(axis=0)
        if sum(a for _, a in found) > SEA and colour[2] > colour[0]:
            out += [t for t, _ in found]
    return np.concatenate(out)


def spread(triangles, step):
    """Points all over the triangles, no farther apart than `step` in the plane."""
    points = [triangles.reshape(-1, 3)]
    size = np.ceil(np.abs(triangles - np.roll(triangles, -1, axis=1))[:, :, [0, 2]].max(axis=(1, 2)) / step).astype(int)
    for n in np.unique(size[size > 1]):
        t = triangles[size == n]
        u, v = np.meshgrid(np.arange(n + 1), np.arange(n + 1))
        u, v = u[u + v <= n] / n, v[u + v <= n] / n
        points.append((t[:, None, 0] + u[None, :, None] * (t[:, 1] - t[:, 0])[:, None] + v[None, :, None] * (t[:, 2] - t[:, 0])[:, None]).reshape(-1, 3))
    return np.concatenate(points)


def ground(triangles, sea, path):
    """The ground RR2 leaves out, for no one sees it from the road: a sheet under the lowest of the scenery, but over water."""
    low = path[:, [0, 2]].min(axis=0) - GROUND_REACH
    nx, nz = np.ceil((path[:, [0, 2]].max(axis=0) + GROUND_REACH - low) / CELL).astype(int) + 1
    x, z = np.meshgrid(np.arange(nx) * CELL + low[0], np.arange(nz) * CELL + low[1], indexing="ij")

    def cell_of(points):
        at = np.round((points[:, [0, 2]] - low) / CELL).astype(int)
        inside = ((at >= 0) & (at < [nx, nz])).all(axis=1)
        return at[inside], points[inside, 1]

    height = np.full((nx, nz), -np.inf)
    at, y = cell_of(spread(triangles, CELL / 3))
    np.maximum.at(height, (at[:, 0], at[:, 1]), y)
    height = ndimage.maximum_filter(height, 3)
    known = np.isfinite(height)
    height = height[tuple(ndimage.distance_transform_edt(~known, return_indices=True)[1])]
    smooth = ndimage.gaussian_filter(height, 2)
    height = np.where(known, np.maximum(height, smooth), ndimage.gaussian_filter(np.maximum(height, smooth), 2)) + GROUND_UNDER
    wet = np.zeros((nx, nz), bool)
    at, y = cell_of(spread(sea, CELL / 2))
    level = np.full((nx, nz), np.inf)
    np.minimum.at(level, (at[:, 0], at[:, 1]), y)
    wet[at[:, 0], at[:, 1]] = True
    wet &= ~(known & (height > level - ABOVE_WATER))   # a plane of water goes on under the land
    near = spatial.cKDTree(path[:, [0, 2]]).query(np.stack([x, z], -1))[0] < GROUND_REACH
    corner = np.stack([x, height, z], -1)
    dry = near & ~wet
    a, b, c, d = corner[:-1, :-1], corner[1:, :-1], corner[:-1, 1:], corner[1:, 1:]
    whole = dry[:-1, :-1] & dry[1:, :-1] & dry[:-1, 1:] & dry[1:, 1:]
    return np.concatenate([np.stack([a, b, c], 2)[whole], np.stack([b, d, c], 2)[whole]])


def split(triangles, longest):
    """The triangles, halved across their longest edge until none is longer."""
    done = []
    while len(triangles):
        edges = np.linalg.norm(triangles - np.roll(triangles, -1, axis=1), axis=2)
        long = edges.max(axis=1) > longest
        done.append(triangles[~long])
        t, k = triangles[long], edges[long].argmax(axis=1)
        rows = np.arange(len(t))
        a, b, c = t[rows, k], t[rows, (k + 1) % 3], t[rows, (k + 2) % 3]
        middle = (a + b) / 2
        triangles = np.concatenate([np.stack([a, middle, c], 1), np.stack([middle, b, c], 1)])
    return np.concatenate(done)


def outward(triangles):
    n = -np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
    size = np.linalg.norm(n, axis=1)
    return n / np.maximum(size, 1e-9)[:, None], size / 2


def colours(normals):
    """RR5's ramp: (38, 2, 0) in the shade, the walls to the light (230, 90, 0), what lies flat (255, 127, 0)."""
    wall = normals[:, 0] * np.cos(LIGHT) + normals[:, 2] * np.sin(LIGHT)
    lit = np.clip(0.7 * np.maximum(wall, 0) + np.abs(normals[:, 1]), 0, 1)
    out = np.zeros((len(normals), 4), np.uint8)
    out[:, 0], out[:, 1], out[:, 3] = 38 + 217 * np.minimum(1, lit * 1.3), 2 + 125 * lit, 0x80
    return out


def groups(centres, count, rounds=12):
    """The faces in `count` groups by place."""
    rng = np.random.default_rng(5)
    at = centres[rng.choice(len(centres), count, replace=False)]
    for _ in range(rounds):
        own = np.argmin(((centres[:, None] - at[None]) ** 2).sum(axis=2), axis=1)
        for g in range(count):
            if (own == g).any():
                at[g] = centres[own == g].mean(axis=0)
    return own


def heading(path, node):
    """The way of travel (the nodes count down along it)."""
    d = path[(node - SIGN_NODE_STEP) % len(path)] - path[(node + SIGN_NODE_STEP) % len(path)]
    d[1] = 0
    return d / np.linalg.norm(d)


def route(path):
    n = len(path)
    nodes = [i % n for i in range(0, n + ROUTE_STEP, ROUTE_STEP) if i < n] + [0]
    corners = []
    for i in nodes:
        d = heading(path, i)
        across = np.array([-d[2], 0, d[0]]) * ROUTE_WIDTH / 2
        corners += [path[i] - across, path[i] + across]
    v = np.zeros((len(corners), 4), "<i2")
    v[:, :3] = np.round(np.clip(np.array(corners) * UNIT, -32768, 32767))
    return model_of([[(len(v), v.tobytes())]])


def marks(card, path):
    """The RR5 card's three marks at this course's line (path point 0) and at a third and two thirds of its lap."""
    own, base = path_of(card[0]), card[3]
    parts = []
    for part, share in ((0, 0.0), (1, 1 / 3), (2, 2 / 3)):
        strips = strips_of(base, part)
        points = np.concatenate([p for p, _ in strips]) / UNIT
        centre = (points.min(axis=0) + points.max(axis=0)) / 2
        there = int(np.argmin(np.linalg.norm(own[:, [0, 2]] - centre[[0, 2]], axis=1)))
        here = int(round(-share * len(path))) % len(path)
        a, b = heading(own, there), heading(path, here)
        turn = np.array([[a[0] * b[0] + a[2] * b[2], a[0] * b[2] - a[2] * b[0]], [a[2] * b[0] - a[0] * b[2], a[0] * b[0] + a[2] * b[2]]])
        out = []
        for p, colour in strips:
            q = p / UNIT
            q[:, [0, 2]] = (q[:, [0, 2]] - own[there][[0, 2]]) @ turn + path[here][[0, 2]]
            q[:, 1] += path[here][1] - own[there][1]
            data = np.zeros(len(q), [("p", "<f4", 3), ("c", np.uint8, 4)])
            data["p"], data["c"] = q * UNIT, colour
            out.append((len(q), data.tobytes()))
        parts.append(out)
    return model_of(parts)


def make(card, folder):
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        nodes = sections(f.read())[0]
    path = path_of(nodes)
    pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    triangles = faces(blocks) / UNIT
    triangles = triangles[spatial.cKDTree(path[:, [0, 2]]).query(triangles.mean(axis=1)[:, [0, 2]])[0] < FAR]
    under = ground(triangles, water(pictures, blocks), path)
    triangles = np.concatenate([split(triangles[outward(triangles)[1] > SMALLEST], LONGEST), under])
    normals, _ = outward(triangles)
    centres = triangles.mean(axis=1)[:, [0, 2]]
    own, shade = groups(centres, PARTS), colours(normals)
    parts = []
    for g in range(PARTS):
        t, c = triangles[own == g], shade[own == g]
        data = np.zeros((len(t), 3), [("p", "<f4", 3), ("c", np.uint8, 4)])
        data["p"], data["c"] = t * UNIT, c[:, None]
        parts.append([(3, row.tobytes()) for row in data])
    if max(len(p) for p in parts) > 65535:
        raise ValueError(f"{folder}: a part of more than 65535 faces")
    rows = -(-len(path) // POINTS_PER_ROW)
    table = np.zeros((rows, 16), np.uint8)
    table[:, 0], table[:, 1] = NEAR_CUT, FADE
    for r in range(rows):
        for at in range(r * POINTS_PER_ROW, min((r + 1) * POINTS_PER_ROW + 1, len(path)), 15):
            away = centres - path[at][[0, 2]]
            seen = (np.linalg.norm(away, axis=1) < FAR) & (away @ heading(path, at)[[0, 2]] > -60)
            table[r, 2 + np.unique(own[seen])] = 1
    out = [nodes, route(path), struct.pack("<II", rows, POINTS_PER_ROW) + table.tobytes(), marks(card, path), model_of(parts)]
    out = [s + b"\0" * (-len(s) % 16) for s in out]
    at, head = 32, [len(out)]
    for s in out:
        head.append(at)
        at += len(s)
    head = struct.pack(f"<{len(head)}I", *head).ljust(32, b"\0")
    with open(os.path.join(folder, "card.bin"), "wb") as f:
        f.write(head + b"".join(out))
    return len(triangles), at, len(path)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        rr5 = sections(f.read())
    for name in sys.argv[2:]:
        print("%s: %d faces, %d bytes, %d path points" % (name, *make(rr5, name)))
