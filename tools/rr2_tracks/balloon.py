"""Lights the hot air balloon of the night courses from inside: python balloon.py <course folder> ...

RR2 paints its balloon for the PSP's flat light, and the port lit the envelope by the race's own light, which at night is next to none, round a flame of plain white. Here the envelope,
the skirt and the basket carry the light of the flame in their colours and take none of the race's (KCS flag 32), and the flame gets a picture of its own. Run last, once or more."""
import sys

import numpy as np

import kcs

TOP, HEAD, FEET = -558.177, -118.0, -26.0   # the envelope's top and the flame's two ends (y runs down)
OWN_LIGHT, FLAME = 32, 1 | 4 | 8 | 32 | 64
WARM = np.array([1.0, 0.86, 0.66])          # the light of the flame on what is near it


def flame_picture(w=64, h=128):
    """The flame on black (it is added to the picture behind it): a pale core, yellow then orange round it, blue where the gas leaves the burner."""
    y, x = np.mgrid[0:h, 0:w]
    up = 1 - (y + 0.5) / h                                   # 0 at the burner, 1 at the tip
    side = np.abs((x + 0.5) / w * 2 - 1 - 0.10 * np.sin(up * 7) * up)
    wide = 0.80 * np.power(np.clip(up / 0.30, 0, 1), 0.6) * np.power(np.clip((1 - up) / 0.70, 0, 1), 0.75) + 0.05
    body = np.clip(1 - side / wide, 0, 1) * np.clip((1 - up) * 8, 0, 1)
    core = np.clip(body * 1.7 - 0.55 - up * 0.45, 0, 1)
    rgb = body[..., None] ** 0.8 * np.array([255, 104, 14.0]) + (core ** 0.9)[..., None] * np.array([0, 112, 96.0])
    blue = np.clip(1 - up / 0.16, 0, 1)[..., None] * body[..., None]
    return picture(rgb * (1 - 0.75 * blue) + blue * np.array([40, 90, 235.0]))


def halo_picture(n=64):
    y, x = np.mgrid[0:n, 0:n]
    far = np.hypot(x + 0.5 - n / 2, y + 0.5 - n / 2) / (n / 2)
    return picture((np.clip(1 - far, 0, 1) ** 2.2)[..., None] * np.array([150, 74, 22.0]))


def picture(rgb):
    return kcs.Picture(None, np.dstack([np.clip(rgb, 0, 255), np.full(rgb.shape[:2], 255)]).round().astype(np.uint8))


def planes(count, half, top, bottom, colour):
    """Upright planes through the balloon's axis, seen from both sides (the props' triangles are not culled)."""
    out = []
    for k in range(count):
        x, z = half * np.cos(np.pi * k / count + 0.3), half * np.sin(np.pi * k / count + 0.3)
        a, b, c, d = ([s * x, y, s * z, colour, colour, colour, 1, (s + 1) / 2, v] for y, v in ((top, 0), (bottom, 1)) for s in (-1, 1))
        out += [a, b, c, b, d, c]
    return np.array(out, np.float32)


def glow(y, badge):
    """The flame's light on the envelope at height `y`: strongest at the mouth, and never out."""
    up = np.clip((y - HEAD) / (TOP - HEAD), 0, 1)
    level = 0.26 + 0.80 * np.exp(-up * 1.05)
    tint = 1 - (1 - WARM) * np.exp(-up * 3.0)[:, None]
    return level[:, None] * tint * (0.8 if badge else 1.0)


def whole_badge(block):
    """The badge in one range again: moving.py puts its few solid triangles in one of their own, before the flame. The skin keeps five ranges: basket, envelope, flame, skirt, badge."""
    if len(block.ranges) != 6:
        return
    basket, envelope, solid, flame, skirt, badge = block.ranges
    corners = [block.indices[r[0]:r[0] + r[1]] for r in (basket, envelope, flame, skirt, solid, badge)]
    starts = np.cumsum([0] + [len(c) for c in corners])
    block.indices = np.concatenate(corners)
    block.ranges = [(int(at), r[1], r[2], r[3]) for at, r in zip(starts, (basket, envelope, flame, skirt))] + [(int(starts[4]), solid[1] + badge[1], badge[2], badge[3])]


def light(block, pictures):
    ranges, vertices, indices = [], [block.vertices], [block.indices]
    first_vertex, first_index = len(block.vertices), len(block.indices)
    basket, envelope, flame, skirt, badge = block.ranges
    for first, count, pic, flags in (basket, envelope, skirt, badge):
        at = np.unique(block.indices[first:first + count])
        y = block.vertices[at, 1]
        if (first, count, pic, flags) == basket:
            block.vertices[at, 3:6] = (0.45 + 0.9 * np.clip(-y / 21, 0, 1))[:, None] * WARM
        elif (first, count, pic, flags) == skirt:
            block.vertices[at, 3:6] = 0.95 * WARM
        else:
            block.vertices[at, 3:6] = glow(y, (first, count, pic, flags) == badge)
        ranges.append((first, count, pic, flags | OWN_LIGHT))
    for shape, pic in ((planes(3, 15.0, HEAD, FEET, 0.6), flame_picture()), (planes(3, 74.0, -146.0, 2.0, 0.42), halo_picture())):
        ranges.append((first_index, len(shape), len(pictures), FLAME))
        pictures.append(pic)
        vertices.append(shape)
        indices.append(np.arange(first_vertex, first_vertex + len(shape), dtype=np.uint32))
        first_vertex, first_index = first_vertex + len(shape), first_index + len(shape)
    block.vertices, block.indices, block.ranges = np.concatenate(vertices), np.concatenate(indices), ranges


def main(folders):
    for folder in folders:
        pictures, blocks = kcs.read(f"{folder}/props.kcs")
        lit = 0
        for block in blocks:
            if len(block.vertices) and abs(block.vertices[:, 1].min() - TOP) < 0.1 and not any(r[3] & OWN_LIGHT for r in block.ranges):
                whole_badge(block)
                light(block, pictures)
                lit += 1
        if lit:
            kcs.write(f"{folder}/props.kcs", pictures, blocks)
        print(f"{folder}: {lit} balloons lit")


if __name__ == "__main__":
    main(sys.argv[1:])
