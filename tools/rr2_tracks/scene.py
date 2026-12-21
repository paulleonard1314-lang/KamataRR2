"""A RR2 course's standing scenery as a KCS1 scene: pictures, and blocks of world-space triangles (16 units to the metre, y down)."""
import collections

import numpy as np

import kcs
import rr2

BLENDED, CUT, CLAMP_U, CLAMP_V, LAMP, ADDITIVE = 1, 2, 4, 8, 32, 64
TO_WORLD = np.array([0.016, -0.016, -0.016], np.float32)   # RR2's millimetres
COLOUR = np.array([2, 2, 2, 1], np.float32) / 255       # RR2 has the GE double the colour of what it draws, not the alpha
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


def make(parts, meshes, pictures):
    """The scene and, for each of its pictures, (RR2's id, the parts that draw it, whether it is mapped by the view)."""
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

    triangles = []   # (corners n x 3 x 9, picture, flags)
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
        triangles.append((v[whole], number, flags))
    if missing:
        print("  no picture for", dict(missing))

    # blocks: the cells of a grid, as small as leaves few enough of them
    corners = np.concatenate([t[0] for t in triangles])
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
