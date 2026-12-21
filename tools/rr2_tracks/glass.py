"""Marks the window glass of a mod course's scenery, so that it takes RR5's own window reflection (docs: README.md here).

RR5 draws a facade with the picture's alpha at 0 where a pane is, then draws the same triangles again with the course's reflection picture (a skyline), which shows only on those texels. The
reflection's coordinates are a cylinder round the building, and the game slides them by the direction from the camera to the building's point (render/frontend/detail/window_reflection.h).

Three things are done to a scene:
  - the pictures of `COURSES` get alpha 0 on their panes (the wall keeps 255). RR2's reflection layer (a skyline that the PSP maps by the view; its triangles hold no coordinates) becomes plain
    dark glass, the colour of the skyline's lower part, for the RR5 reflection to be drawn over;
  - the ranges that draw them get the glass flag (16), and are cut into one range a building;
  - glass.txt names each glass range's building point: `glass <block> <range> <x> <y> <z>`.

Usage: python glass.py <scene.kcs in> <folder out> --course <name> [--sheet <picture file>]
"""
import argparse
import os

import numpy as np

import kcs

GLASS = 16
BLENDED = 1
UNUSABLE = 1 | 2 | 64   # blended, cut out, additive: their alpha already means something else
CLEAR = 24      # the least alpha a see-through pane keeps: a texel of alpha 0 is not drawn, and leaves nothing for the reflection to go by
BEHIND = 64.0   # a see-through pane with glass at most this far behind it already shows that glass's reflection
POINT_ABOVE_BASE = 234.0   # RR5's building points stand this far above the building's foot (the median of its courses), in the eye's units, y down


def blue(rgb):
    return (rgb[..., 2] > rgb[..., 0] + 10) & (rgb.mean(-1) < 170)


def dark(level):
    return lambda rgb: rgb.mean(-1) < level


def windows(rgb):
    """A photographed facade's windows: half as bright as its wall, or bluer than it."""
    light, tint = rgb.mean(-1), rgb[..., 2] - rgb[..., 0]
    return (light < np.median(light) / 2) | ((tint > max(np.median(tint), 0) + 25) & (light < 190))


def each(rule, *pictures):
    return {p: rule for p in pictures}


# layer: RR2's reflection layer behind the facades; solid: such a layer that the PSP blends (nothing stands behind it, and MythicalCoast draws the same buildings opaque), drawn opaque; full: a lit interior or a curtain wall, all glass; panes: windows painted in a wall's picture, by a rule on the colour;
# clear: see-through glass and facades with see-through panes, where no reflection stands behind them; film: RR2's reflection layer, blended over a shop's inside.
COURSES = {
    "helterskelter": dict(layer=[13]),
    "outofblue": dict(layer=[18], panes={101: dark(65), 113: dark(85), 114: dark(85)}),
    "phantomile": dict(layer=[14], full=[188, 189], panes={p: blue for p in (12, 16, 20, 21, 22, 27, 39, 86, 141, 152)}),
    "heavenandhell": dict(layer=[58], panes={124: blue, 125: blue}),
    "wonderhill": dict(layer=[54]),
    "edgeoftheearth": dict(full=[7, 8, 9, 24, 26, 27, 28, 29, 30, 31, 32, 38, 40, 41, 42, 43, 45, 69, 70, 71, 73, 74, 141, 142, 143], clear=[200]),
    "brightestnite": dict(full=[9, 10, 11, 12, 67, 70, 71, 73, 74, 75, 76, 77, 92, 93, 94, 95, 96, 98, 99, 100, 101, 103, 104, 112, 225], clear=[186, 199]),
    "shootinghoops": dict(full=[3, 4, 5, 6, 8, 9, 10, 13, 14, 19, 20]),
    "mountain": dict(layer=[69], panes=each(windows, 32, 33, 101)),
    "plateau": dict(layer=[83], panes=each(windows, 44, 55, 107) | {54: dark(70)}),
    "advanced": dict(layer=[86], panes=each(windows, 16, 110, 116, 118, 125, 126, 132, 139, 147, 149, 164) | {17: dark(40), 115: dark(90), 117: dark(105), 137: dark(150), 146: dark(100), 148: blue, 150: dark(130)}, clear=[85, 128, 129, 130, 153, 165], film=[84]),
    "novice": dict(layer=[44], full=[103], panes=each(windows, 16, 65, 67, 69, 78, 79, 85, 93, 102, 104, 122) | {17: dark(40), 66: dark(90), 68: dark(105), 91: dark(150), 101: dark(100), 105: dark(130)}, clear=[81, 82, 83, 109, 123, 184], film=[183]),
    "expert": dict(layer=[6], panes=each(windows, 21, 88, 91, 93, 99, 100, 106, 126, 130) | {22: dark(40), 81: dark(50), 92: dark(130), 110: dark(100), 112: dark(90), 185: dark(90)}, clear=[89, 96, 102, 115, 142], film=[141]),
    "short": dict(layer=[84, 126], full=[154], panes=each(windows, 151, 152, 153, 155, 156, 157, 162, 164), clear=[147, 158, 161], film=[96]),
    "long": dict(layer=[64, 111], full=[150], panes=each(windows, 118, 120, 147, 148, 149, 151, 153, 155), clear=[121, 138, 152], film=[80]),
    "overpasscity": dict(layer=[58, 59], solid=[58], full=[82], panes=each(windows, 67, 73, 96, 100, 102, 105, 113, 115, 116, 117, 120, 121, 122, 123, 124, 127, 128, 132, 133, 134), clear=[85, 90], film=[89]),
    "lakesidegate": dict(layer=[52, 53], solid=[52], full=[77], panes=each(windows, 62, 68, 92, 96, 99, 100, 101, 102, 104, 107, 108, 109, 110, 111, 112, 116, 117, 118, 122), clear=[80, 85], film=[84]),
    "mythicalcoast": dict(layer=[35, 36], full=[52], panes=each(windows, 60, 61, 62, 68, 78, 105, 109, 112, 113, 114, 115, 116, 119, 123, 124, 125, 126, 127, 129, 132), clear=[75, 77], film=[164]),
    "theextremeoval": dict(layer=[37], full=[51], panes=each(windows, 59, 60, 75, 78, 83, 87, 88, 91, 92, 97, 98, 99, 102, 103, 106, 107, 108) | each(blue, 39, 43, 44), clear=[74, 118], film=[101]),
    "city": dict(full=[48, 114, 162, 163, 166, 167, 168, 169, 170, 171, 173, 177, 180, 181, 184, 185, 186, 194, 218, 219, 222], clear=[111, 212]),
    "town": dict(full=[21, 22, 23, 24, 29, 30, 31, 35, 51, 55, 64, 65, 66, 72, 76], panes=each(windows, 38, 62) | {166: dark(110)}, clear=[171]),
}


# The reversed courses ("city_r") are the same scenery with other signs. The first eight courses were converted by an earlier program, which numbered some pictures differently: old number, new number.
RENUMBERED = {
    "outofblue": {18: 20, 101: 103, 113: 115, 114: 116},
    "heavenandhell": {124: 123, 125: 124},
    "shootinghoops": {13: 12, 14: 13, 19: 18, 20: 19},
    "brightestnite": {186: 191, 199: 204, 225: 230},
    "edgeoftheearth": {200: 205},
}


def course_of(name):
    course = COURSES[name.removesuffix("_r")]
    number = RENUMBERED.get(name.removesuffix("_r"), {}) if name.endswith("_r") else {}
    return {k: {number.get(p, p): rule for p, rule in v.items()} if k == "panes" else [number.get(p, p) for p in v] for k, v in course.items()}


def mark_panes(picture, mask):
    """Alpha 0 on the masked texels. A palette entry both a pane and the wall use is given to the panes under a free entry, or else under the nearest pane colour."""
    inside, outside = np.unique(picture.indices[mask]), np.unique(picture.indices[~mask])
    free = [i for i in range(256) if i not in set(inside) | set(outside)]
    own = [i for i in inside if i not in set(outside)]
    for i in np.intersect1d(inside, outside):
        if free:
            to = free.pop()
            picture.palette[to] = picture.palette[i]
            own.append(to)
        elif own:
            distance = np.abs(picture.palette[own, :3].astype(int) - picture.palette[i, :3].astype(int)).sum(1)
            to = own[int(distance.argmin())]
        else:
            continue
        picture.indices[mask & (picture.indices == i)] = to
    picture.palette[own, 3] = 0


def plain_glass(picture):
    """RR2's reflection layer as plain dark glass: the skyline's own lower part."""
    h = picture.indices.shape[0]
    low = picture.palette[picture.indices[h * 3 // 4:]][..., :3].reshape(-1, 3)
    picture.palette[:, :3] = np.median(low, axis=0)
    picture.palette[:, 3] = 0


def backed(triangles, glass):
    """Which of the triangles have a glass wall close behind (or before) their middle."""
    faces = np.cross(glass[:, 1] - glass[:, 0], glass[:, 2] - glass[:, 0])
    faces /= np.linalg.norm(faces, axis=1)[:, None] + 1e-9
    out = np.zeros(len(triangles), bool)
    for i, t in enumerate(triangles):
        face = np.cross(t[1] - t[0], t[2] - t[0])
        middle = t.mean(0)
        away = ((middle - glass[:, 0]) * faces).sum(1)
        near = (np.abs(faces @ (face / (np.linalg.norm(face) + 1e-9))) > 0.9) & (np.abs(away) < BEHIND)
        wall, wall_face = glass[near], faces[near]
        at = middle - away[near][:, None] * wall_face
        inside = np.ones(len(wall), bool)
        for k in range(3):
            inside &= (np.cross(wall[:, (k + 1) % 3] - wall[:, k], at - wall[:, k]) * wall_face).sum(1) >= -1
        out[i] = inside.any()
    return out


def buildings(triangles):
    """A number for each triangle: the same for those joined by a corner (within 4 units)."""
    parent = list(range(len(triangles)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    seen = {}
    for i, corners in enumerate(np.round(triangles / 4).astype(int)):
        for corner in map(tuple, corners):
            parent[root(i)] = root(seen.setdefault(corner, i))
    return np.array([root(i) for i in range(len(triangles))])


def mark(pictures, blocks, course):
    layer, full, panes = course.get("layer", []), course.get("full", []), course.get("panes", {})
    for block in blocks:
        block.ranges = [(first, count, picture, flags & ~1 if picture in course.get("solid", []) else flags) for first, count, picture, flags in block.ranges]
    for p in layer:
        plain_glass(pictures[p])
    for p in full:
        pictures[p].palette[:, 3] = 0
    for p, rule in panes.items():
        mark_panes(pictures[p], rule(pictures[p].palette[pictures[p].indices][..., :3].astype(int)))
    glass = {*layer, *full, *panes}
    clear = {*course.get("clear", []), *course.get("film", [])}
    for p in clear:
        if p in course.get("film", []):
            plain_glass(pictures[p])
            pictures[p].palette[:, 3] = 0x50
        else:
            pictures[p].palette[:, 3] = np.maximum(pictures[p].palette[:, 3], CLEAR)

    # every glass triangle of the course, so that a building cut by two blocks or two pictures keeps one point
    where, corners = [], []
    for b, block in enumerate(blocks):
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            if picture in glass and not flags & UNUSABLE and count:
                corners.append(block.vertices[block.indices[first:first + count]][:, :3].reshape(-1, 3, 3))
                where.append((b, r))
    walls = np.concatenate(corners).astype(float) if corners else np.zeros((0, 3, 3))
    plain = {}   # (block, range) of see-through glass: the triangles that a reflection stands behind, which stay as they are
    for b, block in enumerate(blocks):
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            if picture in clear and flags & UNUSABLE == BLENDED and count:
                t = block.vertices[block.indices[first:first + count]][:, :3].reshape(-1, 3, 3)
                plain[(b, r)] = backed(t.astype(float), walls)
                corners.append(t)
                where.append((b, r))
    if not where:
        return []
    building = buildings(np.concatenate(corners))
    everything = np.concatenate(corners)
    points = {}
    for i in np.unique(building):
        p = everything[building == i].reshape(-1, 3)
        low, high = p.min(0), p.max(0)
        points[i] = ((low[0] + high[0]) / 2, high[1] - POINT_ABOVE_BASE, (low[2] + high[2]) / 2)
    of_range, at = {}, 0
    for key, c in zip(where, corners):
        of_range[key] = building[at:at + len(c)]
        at += len(c)

    lines = []
    for b, block in enumerate(blocks):
        ranges = []
        for r, (first, count, picture, flags) in enumerate(block.ranges):
            if (b, r) not in of_range:
                ranges.append((first, count, picture, flags & ~GLASS))
                continue
            corner_of = block.indices[first:first + count].reshape(-1, 3)
            numbers = of_range[(b, r)]
            if (b, r) in plain:
                numbers = np.where(plain[(b, r)], -1, numbers)
            order = np.argsort(numbers, kind="stable")
            # the corners are this range's alone (mkscene.py shares none), so the vertices are put in the buildings' order and the indices stay in sequence: a redraw's coordinates cover a run of them
            if not np.array_equal(corner_of.reshape(-1), np.arange(corner_of[0, 0], corner_of[0, 0] + count)):
                raise ValueError("a glass range shares its vertices")
            block.vertices[corner_of[0, 0]:corner_of[0, 0] + count] = block.vertices[corner_of[order].reshape(-1)]
            for i in np.unique(numbers):
                n = int((numbers == i).sum()) * 3
                if i < 0:
                    ranges.append((first, n, picture, flags & ~GLASS))
                    first += n
                    continue
                lines.append("glass %d %d %.3f %.3f %.3f" % (b, len(ranges), *points[i]))
                ranges.append((first, n, picture, flags | GLASS))
                first += n
        block.ranges = ranges
    return lines


def sheet(path, pictures, course):
    import cv2
    tiles = []
    for p in [*course.get("layer", []), *course.get("full", []), *course.get("panes", {}), *course.get("clear", []), *course.get("film", [])]:
        rgba = pictures[p].palette[pictures[p].indices]
        shown = rgba[..., 2::-1].copy()
        shown[rgba[..., 3] < 128] = shown[rgba[..., 3] < 128] // 2 + np.array([0, 0, 127], np.uint8)
        pair = np.hstack([rgba[..., 2::-1], shown])
        pair = cv2.resize(pair, None, fx=min(300 / pair.shape[1], 130 / pair.shape[0]), fy=min(300 / pair.shape[1], 130 / pair.shape[0]), interpolation=cv2.INTER_NEAREST)
        tile = np.zeros((150, 304, 3), np.uint8)
        tile[18:18 + pair.shape[0], :pair.shape[1]] = pair
        cv2.putText(tile, str(p), (2, 13), 0, 0.45, (255, 255, 255))
        tiles.append(tile)
    while len(tiles) % 5:
        tiles.append(np.zeros((150, 304, 3), np.uint8))
    cv2.imwrite(path, np.vstack([np.hstack(tiles[i:i + 5]) for i in range(0, len(tiles), 5)]))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("scene")
    a.add_argument("out")
    a.add_argument("--course", required=True, choices=sorted([*COURSES, *(c + "_r" for c in COURSES)]))
    a.add_argument("--sheet")
    a = a.parse_args()
    course = course_of(a.course)
    pictures, blocks = kcs.read(a.scene)
    if os.path.abspath(os.path.dirname(a.scene)) == os.path.abspath(a.out):
        raise SystemExit("the marked scene must not replace the one it is made from")
    lines = mark(pictures, blocks, course)
    os.makedirs(a.out, exist_ok=True)
    kcs.write(os.path.join(a.out, "scene.kcs"), pictures, blocks)
    with open(os.path.join(a.out, "glass.txt"), "w", newline="\n") as f:
        f.write("; tools/rr2_tracks/glass.py: each glass range's building point: block, range, x, y, z\n" + "\n".join(lines) + "\n")
    if a.sheet:
        sheet(a.sheet, pictures, course)
    print(f"{a.course}: {len(lines)} glass ranges, {sum(r[1] // 3 for b in blocks for r in b.ranges if r[3] & GLASS)} triangles")


if __name__ == "__main__":
    main()
