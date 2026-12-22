"""Parts the faces of a mod course's scenery that lie back to back in one plane (scene.kcs): python apart.py <course folder> ...

RR2 draws a face from its front only, so the deck of a footbridge and its underside can share a plane. RR5 draws both sides, and the two flicker through each other. Each goes centimetres towards its own
front, with what goes on in its plane; whichever is in front hides the other. Run after visible.py; what is parted already is left as it is."""
import os
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import kcs

NEAR = 0.6          # (eye units, 16 a metre) faces nearer than this to one plane flicker
STEP = 0.4          # how far each goes
LEAST = 200.0       # the smallest face looked at
NEIGHBOURS = 12


def back_to_back(corners, normal, area):
    """Which of the triangles have another over them, facing the other way."""
    each = np.clip((area / 900).astype(int), 3, 300)
    owner = np.repeat(np.arange(len(corners)), each)
    places = np.einsum("ij,ijk->ik", np.random.RandomState(0).dirichlet([1, 1, 1], len(owner)), corners[owner])
    near = cKDTree(places).query(places, k=NEIGHBOURS, distance_upper_bound=60, workers=-1)[1]
    place, other = np.repeat(np.arange(len(places)), NEIGHBOURS), near.reshape(-1)
    place, other = place[other < len(places)], other[other < len(places)]
    i, j = owner[place], owner[other]
    facing = (normal[i] * normal[j]).sum(1) < -0.995
    place, i, j = place[facing], i[facing], j[facing]
    a, b, p = corners[j, 1] - corners[j, 0], corners[j, 2] - corners[j, 0], places[place] - corners[j, 0]
    aa, ab, bb, pa, pb = ((x * y).sum(1) for x, y in ((a, a), (a, b), (b, b), (p, a), (p, b)))
    size = aa * bb - ab * ab
    u, v = (bb * pa - ab * pb) / size, (aa * pb - ab * pa) / size
    over = (np.abs((p * normal[j]).sum(1)) < NEAR) & (u > 0.02) & (v > 0.02) & (u + v < 0.98)
    found = np.zeros(len(corners), bool)
    found[i[over]] = found[j[over]] = True
    return found


def part(folder):
    path = os.path.join(folder, "scene.kcs")
    pictures, blocks = kcs.read(path)
    rows = []   # the block, the range and the vertices of every triangle of what is not blended
    for b, block in enumerate(blocks):
        for r, (first, count, _, flags) in enumerate(block.ranges):
            if not flags & 1:
                rows.append(np.c_[np.full(count // 3, b), np.full(count // 3, r), block.indices[first:first + count].reshape(-1, 3)])
    rows = np.concatenate(rows).astype(int)
    starts = np.cumsum([0, *(len(block.vertices) for block in blocks)])
    where = rows[:, 2:] + starts[rows[:, 0]][:, None]
    points = np.concatenate([block.vertices[:, :3] for block in blocks]).astype(float)
    corners = points[where]
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])   # points into a front face
    size = np.linalg.norm(normal, axis=1)
    normal /= np.maximum(size, 1e-6)[:, None]
    large = np.where(size / 2 > LEAST)[0]
    found = np.zeros(len(corners), bool)
    found[large] = back_to_back(corners[large], normal[large], size[large] / 2)
    if not found.any():
        return print(folder, "nothing to part")
    # what goes on from them in the same plane, range by range
    n = len(corners)
    plane = np.round(normal * 20)
    key = np.c_[np.repeat(rows[:, :2], 3, 0), np.round(corners.reshape(-1, 3) * 4), np.repeat(plane, 3, 0)]
    vertex = np.unique(key, axis=0, return_inverse=True)[1].reshape(-1)
    links = coo_matrix((np.ones(3 * n), (np.repeat(np.arange(n), 3), vertex + n)), shape=(n + vertex.max() + 1,) * 2)
    group = connected_components(links, directed=False)[1][:n]
    moved = np.isin(group, group[found])
    shift = np.zeros_like(points)
    shift[where[moved].reshape(-1)] = np.repeat(-normal[moved] * STEP, 3, 0)
    for b, block in enumerate(blocks):
        block.vertices[:, :3] += shift[starts[b]:starts[b + 1]].astype(np.float32)
    kcs.write(path, pictures, blocks)
    print(folder, f"{found.sum()} faces back to back, {moved.sum()} moved of {n}")


if __name__ == "__main__":
    for name in sys.argv[1:]:
        part(name)
