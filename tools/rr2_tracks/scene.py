"""A RR2 course's standing scenery as a KCS1 scene: pictures, and blocks of world-space triangles (16 units to the metre, y down)."""
import collections

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import kcs
import rr2

BLENDED, CUT, CLAMP_U, CLAMP_V, LAMP, ADDITIVE = 1, 2, 4, 8, 32, 64
TO_WORLD = np.array([0.016, -0.016, -0.016], np.float32)   # RR2's millimetres
COLOUR = np.array([2, 2, 2, 1], np.float32) / 255       # RR2 has the GE double the colour of what it draws, not the alpha
CULL = 0x1D         # the GE's command that turns the drawing of back faces off
BESIDE = 25 * 16.0  # how far from the road a wall's far side can show through its near side
APART = 0.3 * 16
SAME = 0.05 * 16     # two corners in one place
MOST_BLOCKS = 250   # the engine draws the 255 blocks nearest to the camera's part of the road


def flags_of(mesh, alpha, vertex_alpha):
    state = mesh.state
    flags = 0
    if state.get(0x21):
        if state.get(0xDF) == 0xA2:
            flags = BLENDED | LAMP | ADDITIVE
        elif alpha.min() < 255 or vertex_alpha.min() < 255:
            flags = BLENDED
    elif state.get(0xDB, 0) & 0xFF == 6:   # drawn where the alpha is greater
        flags = CUT
    wrap = state.get(0xC7, 0)
    return flags | (CLAMP_U if wrap & 1 else 0) | (CLAMP_V if wrap & 0x100 else 0)


def far_sides(corners, points):
    """RR5 draws both sides of a face and RR2 most often one: a wall's far side, centimetres behind its near one or crossing it, showed through it in triangles.
    `corners`: n x 3 x 3 of the one-sided faces, `points` the road's nodes, both in RR5's units. How far to move each: the ones that show their back to the road
    beside them, away from it. (The race-start and replay cameras stand on that other side: none can go.)"""
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])   # a front face's points into it
    size = np.linalg.norm(normal, axis=1)
    normal = -normal / np.maximum(size, 1e-6)[:, None]
    middle = corners.mean(1)
    back = np.zeros(len(corners), bool)
    eyes = points - [0, 1.5 * 16, 0]
    ahead = np.roll(points, -1, 0) - points
    ahead /= np.maximum(np.linalg.norm(ahead, axis=1), 1e-6)[:, None]
    for first in range(0, len(corners), 1024):
        some = slice(first, first + 1024)
        way = eyes[None] - middle[some][:, None]
        far = (way ** 2).sum(2)
        out = (way * normal[some][:, None]).sum(2)
        nearest = far.argmin(1)
        row = np.arange(len(nearest))
        across = np.abs((normal[some] * ahead[nearest]).sum(1)) < 0.5
        low = np.abs(way[row, nearest][:, 1]) < 4 * 16
        back[some] = (far[row, nearest] < BESIDE ** 2) & (out[row, nearest] < -16) & across & low & (np.abs(normal[some][:, 1]) < 0.7)
    # only walls that run along the road: a post or a sign would come apart
    long = np.ptp(corners[:, :, [0, 2]], axis=1).max(1) > 1.5 * 16
    beside = back & long & (size > 0)
    return np.where(beside[:, None], normal * APART, 0).astype(np.float32)


def together(corners, away):
    """The way each corner goes (n x 3 x 3) for its wall to go `away` (n x 3) in one piece. One upright line of a wall moves as one; where a kerb's or a parapet's top lies on it, it stays:
    the top is what parts the two sides, and a side that left it opened a slit, triangles of the sea and the sky along the road."""
    out = np.zeros(corners.shape, np.float32)
    faces = np.abs(away).max(1) > 0
    if not faces.any():
        return out
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    flat = np.abs(normal[:, 1]) > 0.7 * np.maximum(np.linalg.norm(normal, axis=1), 1e-6)
    wall, other = corners[faces].reshape(-1, 3), corners[flat].reshape(-1, 3)
    pairs = cKDTree(wall[:, [0, 2]]).query_pairs(SAME, output_type="ndarray")
    line = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (len(wall), len(wall))), directed=False)[1]
    top = np.full(line.max() + 1, np.inf)
    np.minimum.at(top, line, wall[:, 1])
    count = np.bincount(line)
    way = np.stack([np.bincount(line, np.repeat(away[faces], 3, 0)[:, k]) for k in range(3)], 1) / count[:, None]
    # y down: the top is the least
    capped = np.zeros(len(count), bool)
    for row, near in enumerate(cKDTree(other).query_ball_point(np.concatenate([wall[:, [0]], top[line][:, None], wall[:, [2]]], 1), SAME)):
        capped[line[row]] |= len(near) > 0
    way[capped] = 0
    out[faces] = way[line].reshape(-1, 3, 3)
    return out


def make(parts, meshes, pictures, points=None):
    """`points`: the road's nodes (road.Road.points), to take the walls' far sides out of sight. The scene and, for each of its pictures, (RR2's id, the parts that draw it, whether it is mapped by the view)."""
    out, numbers, about = [], {}, []

    def picture(number, opaque):
        key = (number, opaque)
        if key not in numbers:
            palette, indices = pictures[number]
            palette = palette.copy()
            if opaque:
                palette[:, 3] = 255   # RR2's opaque pictures keep other things there (the road, how much it shines)
            elif palette[indices][..., 3].max() <= 0x80:
                palette[:, 3] = np.minimum(255, palette[:, 3].astype(int) * 2)
            numbers[key] = len(out)
            out.append(kcs.Picture(palette, indices))
            about.append([number, set(), False])
        return numbers[key]

    triangles, moved = [], []   # (corners n x 3 x 9, picture, flags), how far each is to go
    missing = collections.Counter()
    for mesh in meshes:
        if not parts[mesh.part].stands:
            continue
        if mesh.picture not in pictures:
            missing[parts[mesh.part].name] += len(mesh.triangles)
            continue
        palette, indices = pictures[mesh.picture]
        alpha = palette[indices][..., 3].astype(int)
        flags = flags_of(mesh, alpha * 2 if alpha.max() <= 0x80 else alpha, mesh.vertices["c"][:, 3])
        number = picture(mesh.picture, not flags & (BLENDED | CUT))
        about[number][1].add(parts[mesh.part].name)
        about[number][2] |= mesh.form == 0x1FC
        v = np.concatenate([mesh.vertices["p"] * TO_WORLD, mesh.vertices["c"] * COLOUR, mesh.vertices["t"]], 1).astype(np.float32)[mesh.triangles]
        p = v[:, :, :3]
        whole = (p[:, 0] != p[:, 1]).any(1) & (p[:, 1] != p[:, 2]).any(1) & (p[:, 0] != p[:, 2]).any(1)
        v = v[whole]
        if points is not None and mesh.state.get(CULL) and not flags & LAMP and len(v):
            away = far_sides(v[:, :, :3], points * 16)
        else:
            away = np.zeros((len(v), 3), np.float32)
        triangles.append((v, number, flags))
        moved.append(away)
    if missing:
        print("  no picture for", dict(missing))

    # blocks: the cells of a grid, as small as leaves few enough of them
    corners = np.concatenate([t[0] for t in triangles])
    corners[:, :, :3] += together(corners[:, :, :3], np.concatenate(moved))
    number = np.concatenate([np.full(len(t[0]), t[1]) for t in triangles])
    flags = np.concatenate([np.full(len(t[0]), t[2]) for t in triangles])
    centres = corners[:, :, [0, 2]].mean(1)
    size = 640.0
    while len(np.unique(np.floor(centres / size), axis=0)) > MOST_BLOCKS:
        size += 64
    _, cell = np.unique(np.floor(centres / size), axis=0, return_inverse=True)
    cell = cell.reshape(-1)
    order = np.lexsort((np.arange(len(cell)), number, flags, cell))
    corners, number, flags, cell = corners[order], number[order], flags[order], cell[order]
    blocks = []
    for c in range(cell.max() + 1):
        here = np.where(cell == c)[0]
        first, last = here[0], here[-1] + 1
        vertices = corners[first:last].reshape(-1, 9)
        cuts = [0, *(np.where((np.diff(number[first:last]) != 0) | (np.diff(flags[first:last]) != 0))[0] + 1).tolist(), last - first]
        ranges = [(a * 3, (b - a) * 3, int(number[first + a]), int(flags[first + a])) for a, b in zip(cuts, cuts[1:])]
        blocks.append(kcs.Block(tuple((vertices[:, :3].mean(0) / 16).tolist()), vertices, np.arange(len(vertices), dtype=np.uint32), ranges))
    return out, blocks, about
