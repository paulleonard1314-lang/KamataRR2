"""What shines in a mod course's scenery by itself: the signs, the screens, the shop windows, the arrows of the bends and the tunnels' lamps. lamps.py gives each a light of its own (a `panel` of lamps.txt).

RR2 only paints them bright; nothing about them says that they are lights, so their pictures are listed here, by their numbers in the course's scene.kcs (the same in the course run the other way).
Only a picture's bright texels shine. By day the tunnels' alone count.
"""
import collections
import os

import numpy as np
from scipy.spatial import cKDTree

import kcs
import visible

METRE = 16.0
PICTURES = {   # course: the lamps, the signs and the rest
    "town": ((13, 14, 34, 60, 208), (20, 36, 52, 53, 58, 61, 62, 68, 69, 71, 74, 75, 99, 104, 106, 110, 115, 118, 119, 121, 124, 167, 180, 183, 184, 187, 188, 191, 193, 194, 195, 196, 205)),
    "city": ((98, 113, 159, 164), (26, 33, 35, 47, 50, 67, 69, 70, 71, 112, 152, 165, 174, 175, 178, 182, 183, 187, 191, 192, 193, 195, 197, 209)),
    "brightestnite": ((15, 18, 22, 59, 60, 163, 187, 188, 214), (11, 13, 14, 19, 88, 89, 90, 97, 128, 140, 162, 184, 186, 190, 194, 207, 224, 228, 229, 231, 285, 286, 287, 288, 290, 291, 292, 295)),
    "edgeoftheearth": ((127, 140, 191, 196, 197, 204), (23, 24, 25, 28, 29, 32, 33, 34, 35, 37, 61, 62, 81, 105, 106, 136, 138, 139, 141, 198, 200, 206, 210, 232, 233, 237)),
    "shootinghoops": ((28, 62, 107, 128), (18, 19, 32, 47)),
    "advanced": ((72, 75, 88, 90), ()),
    "expert": ((193,), ()),
    "novice": ((172, 177), ()),
    "helterskelter": ((50, 94, 121), ()),
    "heavenandhell": ((65,), ()),
    "lakesidegate": ((16, 176), ()),
    "mountain": ((127, 128), ()),
    "mythicalcoast": ((139,), ()),
    "outofblue": ((186, 201), ()),
    "overpasscity": ((17,), ()),
    "phantomile": ((42, 124), ()),
    "plateau": ((157,), ()),
    "theextremeoval": ((23,), ()),
    "wonderhill": ((23,), ()),
}
BRIGHT = 0.7           # of the picture's brightest: a texel that shines
STEP = 0.1             # square metres to a sample of a surface
TOGETHER = 8.0         # metres: what is this near the brightest spot left makes one light with it
OFF = 2.5              # metres: a light stands this far off its surface, on the road's side
STRENGTH, LEAST = 0.60, 0.15   # of a street lamp's, for one square metre at full brightness, and the weakest light worth having
REACH, NEAREST, FARTHEST = 30.0, 28.0, 60.0   # metres: for the same, and the least and the most
ON_ROAD = {True: 0.60, False: 0.35}   # by night and by day: what the lights together give the road under a tunnel's lamps (1: a street lamp's, straight above it and near)
WEAKER, STRONGER = 0.15, 1.6   # how far a light is turned down, or a tunnel's lamp up, for it


def rgba(picture):
    return picture.indices if picture.palette is None else picture.palette[picture.indices]


def in_tunnel(folder, nodes):
    inside = np.zeros(nodes, bool)
    with open(os.path.join(folder, "tunnels.txt")) as f:
        for line in f:
            if line[0].isdigit():
                a, b = map(int, line.split())
                inside[np.arange(a, b if a < b else b + nodes) % nodes] = True
    return inside


def samples(folder, wanted, night):
    """Points of the shining surfaces: place, colour (0 to 1), square metres, and the way off the surface, towards the road."""
    pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        road = visible.node_points(f.read()) * METRE
    tree, inside, chance = cKDTree(road), in_tunnel(folder, len(road)), np.random.default_rng(1)
    triangles = collections.defaultdict(list)
    for block in blocks:
        for first, count, picture, _ in block.ranges:
            if picture in wanted:
                triangles[picture].append(block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9))
    places, colours, areas, ways = [], [], [], []
    for picture, found in sorted(triangles.items()):
        v = np.concatenate(found).astype(float)
        out = np.cross(v[:, 1, :3] - v[:, 0, :3], v[:, 2, :3] - v[:, 0, :3])
        twice = np.linalg.norm(out, axis=1)
        v, out, area = v[twice > 0], (out / np.maximum(twice, 1e-9)[:, None])[twice > 0], twice[twice > 0] / 2 / METRE ** 2
        count = np.clip(np.ceil(area / STEP), 1, 4000).astype(int)
        of = np.repeat(np.arange(len(v)), count)
        a = chance.random((len(of), 2))
        root = np.sqrt(a[:, 0])
        point = np.einsum("ij,ijk->ik", np.stack([1 - root, root * (1 - a[:, 1]), root * a[:, 1]], 1), v[of])
        texels = rgba(pictures[picture]).astype(float) / 255
        texels = texels[..., :3] * texels[..., 3:]
        high, wide = texels.shape[:2]
        texel = texels[np.floor(point[:, 8] * high).astype(int) % high, np.floor(point[:, 7] * wide).astype(int) % wide]
        away, node = tree.query(point[:, :3])
        keep = (texel.max(1) > BRIGHT * texels.max()) & (away < (45 if night else 25) * METRE) & (night | inside[node])
        towards = road[node] - [0, 3 * METRE, 0] - point[:, :3]   # (y is down)
        out = out[of] * np.where((out[of] * towards).sum(1) < 0, -1, 1)[:, None]
        places.append(point[keep, :3])
        colours.append(np.minimum(texel * np.maximum(point[:, 3:6], 0), 1)[keep])
        areas.append((area / count)[of][keep])
        ways.append(out[keep])
    return [np.concatenate(x) if x else np.zeros((0, 3)) for x in (places, colours, areas, ways)]


def balanced(lights, lamps, road, night):
    """The lights turned down where many stand together (a tunnel with a line of lamps along each side), the first `lamps` of them up as well where the road under them is dark."""
    if not lights:
        return lights
    place, colour, reach = (np.array(x) for x in zip(*lights))
    share, near = np.ones(len(lights)), []
    for node in road:
        d = np.maximum(np.linalg.norm(place - node, axis=1), 1)
        at = np.flatnonzero(d < reach)
        near.append((at, (1 - d[at] / reach[at]) ** 2 * np.clip((node[1] - place[at, 1]) / d[at], 0, 1)))
    for _ in range(8):
        most, weight = np.zeros(len(lights)), np.zeros(len(lights))
        for at, falls in near:
            total = (falls * share[at] * colour[at].max(1) / 255).sum()
            most[at] += falls * total
            weight[at] += falls
        share *= np.where(weight > 0, np.sqrt(ON_ROAD[night] / np.maximum(most / np.maximum(weight, 1e-9), 1e-3)), 1)
        share = np.clip(share, WEAKER, np.where(np.arange(len(lights)) < lamps, STRONGER, 1))
    return [(p, np.minimum(c * s, 255), r) for (p, c, r), s in zip(lights, share)]


def lights(folder, course, night):
    """(place, colour 0 to 255, reach), in the RR5's units, of the lights of the scenery; `course`: the RR2 course's name."""
    out, lamps = [], 0
    for kind, wanted in enumerate(PICTURES.get(course.rsplit("_", 1)[0].lower(), ((), ()))):
        place, colour, area, way = samples(folder, set(wanted), night)
        if len(place) == 0:
            continue
        flux = colour * area[:, None]
        left, tree = np.ones(len(place), bool), cKDTree(place)
        for k in np.argsort(-colour.max(1), kind="stable"):
            if not left[k]:
                continue
            near = np.array(tree.query_ball_point(place[k], TOGETHER * METRE))
            near = near[left[near]]
            left[near] = False
            total = flux[near].sum(0)
            full = total.max()
            strength = min(0.9, STRENGTH * full ** 0.3)
            if strength < LEAST:
                continue
            weight = flux[near].max(1)[:, None] / flux[near].max(1).sum()
            off = (way[near] * weight).sum(0)
            off /= max(np.linalg.norm(off), 1e-6)
            reach = np.clip(REACH * full ** 0.3, NEAREST, FARTHEST)
            out.append(((place[near] * weight).sum(0) + off * OFF * METRE, total / full * strength * 255, reach * METRE))
        lamps = lamps if kind else len(out)
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        return balanced(out, lamps, visible.node_points(f.read()) * METRE, night)
