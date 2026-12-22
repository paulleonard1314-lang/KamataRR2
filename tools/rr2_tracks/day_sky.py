"""Repaints a day course's sky.kcs as a clear Mediterranean day (and what of light.txt goes with it): blue above, a warm haze over the horizon, the sun where light.txt has it, and RR2's own clouds, white with soft grey below.

    python day_sky.py <course folder> ...

Run it last, after light.py, sharpen.py and fog.py: the fog takes the haze's colour, and the scenery's colours come up to the sky's day. RR2's Overpass City has burnt white clouds on a slate near black, with two suns, under a light of midday. The dome is made anew, one turn of the
picture to one turn of the sky, and what RR2 blends over its own dome is left out. The painted sky is known by its picture's size: it is not painted twice.
"""
import os
import sys

import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates

import kcs

WIDTH, HEIGHT = 4096, 1024
TOP_ROWS = 0.2                     # of the picture, for what is over BEND: few look there
BEND, LOWEST = 36.0, -14.0         # degrees
RADIUS = 30000.0
FOG = (176, 190, 198)              # the haze, a little below the horizon's own colour
BRIGHTER = 1.5                     # the scenery's pictures and its painted light, together
# the colours of a clear sky by degrees over the horizon
DEGREES = np.array([-14, 0, 3, 8, 16, 30, 55, 90], float)
COLOURS = np.array([[186, 194, 193], [210, 212, 204], [201, 210, 210], [177, 199, 210], [141, 178, 204], [104, 151, 190], [76, 124, 171], [62, 108, 158]], float)
SUN = np.array([255, 243, 214], float)
LIT, SHADED = np.array([250, 246, 236], float), np.array([150, 163, 178], float)   # a cloud's faces
# where RR2's own dome has the rows of its cloud picture
ROWS = np.array([0, 0.1, 0.2, 0.4, 0.6, 0.8, 1.0])
ROW_DEGREES = np.array([48, 30, 21.5, 14, 8.5, 3, -2.0])


def heights(rows):
    """The degrees over the horizon of the places 0 (top) to 1 of the picture's height."""
    return np.interp(rows, [0, TOP_ROWS, 1], [90, BEND, LOWEST])


def sun_of(folder):
    with open(os.path.join(folder, "light.txt"), encoding="utf-8") as f:
        lamp = next(line.split() for line in f if line.startswith("lamp "))
    way = np.array(lamp[1:4], float)
    return way / np.linalg.norm(way)


def clouds_of(texels):
    """RR2's picture twice round, the second time mirrored: how much cloud each place has, and how lit it is (both 0 to 1)."""
    level = texels.astype(np.float32).mean(2)
    clear = np.percentile(level, 25, axis=1)[:, None]                 # the open sky of the row
    clear = np.minimum(gaussian_filter(clear, (30, 0)), 75)
    cover = np.clip((level - clear - 14) / 105, 0, 1)
    cover = cover * cover * (3 - 2 * cover)
    shade = np.clip((gaussian_filter(level, 1.0) - 95) / 135, 0, 1) ** 0.8
    # the haze round RR2's own sun is no cloud: smooth all over, so it has no detail
    detail = gaussian_filter(np.abs(level - gaussian_filter(level, 6)), 22)
    cover *= np.clip((detail - 1.2) / 2.5, 0, 1)
    return cover, shade


def painted(texels, sun):
    height = heights((np.arange(HEIGHT) + 0.5) / HEIGHT)
    turn = (np.arange(WIDTH) + 0.5) / WIDTH * 2 * np.pi - np.pi
    clear = np.stack([np.interp(height, DEGREES, COLOURS[:, k]) for k in range(3)], 1)[:, None, :]
    up, flat = -np.sin(np.radians(height)), np.cos(np.radians(height))
    near = (np.sin(turn)[None] * sun[0] + np.cos(turn)[None] * sun[2]) * flat[:, None] + up[:, None] * sun[1]
    away = np.degrees(np.arccos(np.clip(near, -1, 1)))[:, :, None].astype(np.float32)
    glow = 0.30 * np.exp(-away / 26) + 0.55 * np.exp(-(away / 7) ** 1.3) + 1.2 * np.exp(-(away / 1.6) ** 4)
    sky = clear + (SUN - clear) * np.clip(glow, 0, 1)

    cover, shade = clouds_of(texels)
    rows = np.interp(-height, -ROW_DEGREES, ROWS) * texels.shape[0]
    columns = (np.arange(WIDTH) + 0.5) / WIDTH * 2
    columns = np.where(columns < 1, columns, 2 - columns) * texels.shape[1]
    at = np.stack(np.meshgrid(rows, columns, indexing="ij"))
    cover, shade = (map_coordinates(p, at, order=1, mode="nearest") for p in (cover, shade))
    # a fair day: whole banks of the clouds are left out, and the high ones are thin
    some = 0.62 + 0.25 * np.sin(turn * 2 + 0.7) + 0.2 * np.sin(turn * 3 + 2.1)
    thin = np.interp(height, [-2, 1, 6, 16, 26, 32], [0.0, 0.45, 0.8, 0.75, 0.45, 0.0])
    cover = (cover * np.clip(some, 0.12, 1)[None] * thin[:, None])[:, :, None]
    cloud = SHADED + (LIT - SHADED) * shade[:, :, None]
    haze = np.interp(height, [0, 12], [0.55, 0.0])[:, None, None]     # the far ones take the haze's colour
    cloud = cloud + (sky - cloud) * haze
    sky = sky + (cloud - sky) * cover
    noise = np.random.default_rng(5).random(sky.shape[:2] + (1,))     # no bands
    out = np.full((HEIGHT, WIDTH, 4), 255, np.uint8)
    out[:, :, :3] = np.clip(np.floor(sky + noise), 0, 255)
    return out


def dome(picture):
    rows = np.concatenate([np.linspace(0, TOP_ROWS, 9)[:-1], np.linspace(TOP_ROWS, 1, 13)])
    columns = np.linspace(0, 1, 49)
    v, u = np.meshgrid(rows, columns, indexing="ij")
    up, turn = np.radians(heights(v)), u * 2 * np.pi - np.pi
    vertices = np.ones((v.size, 9), np.float32)
    vertices[:, :3] = RADIUS * np.stack([np.sin(turn) * np.cos(up), -np.sin(up), np.cos(turn) * np.cos(up)], -1).reshape(-1, 3)
    vertices[:, 7], vertices[:, 8] = u.reshape(-1), v.reshape(-1)
    a = (np.arange(len(rows) - 1)[:, None] * len(columns) + np.arange(len(columns) - 1)).reshape(-1)
    b, c, d = a + 1, a + len(columns), a + len(columns) + 1
    corners = np.stack([a, c, b, b, c, d], 1).reshape(-1)
    return kcs.Block((0.0, 0.0, 0.0), vertices[corners], np.arange(len(corners), dtype=np.uint32), [(0, len(corners), picture, 8)])


def relight(folder):
    path = os.path.join(folder, "light.txt")
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    for k, line in enumerate(lines):
        word = line.split()
        if word and word[0] == "fog":
            lines[k] = " ".join(word[:4] + ["%d" % c for c in FOG])
        if word and word[0] == "colours":
            lines[k] = "colours " + " ".join("%.3f" % (float(w) * BRIGHTER ** 0.5) for w in word[1:3])
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


def repaint(folder):
    path = os.path.join(folder, "sky.kcs")
    pictures, blocks = kcs.read(path)
    p = pictures[blocks[0].ranges[0][2]]
    texels = (p.palette[p.indices] if p.palette is not None else p.indices)[:, :, :3]
    if texels.shape[1] == WIDTH:
        raise SystemExit(f"{path} is repainted already")
    kcs.write(path, [kcs.Picture(None, painted(texels, sun_of(folder)))], [dome(0)])
    relight(folder)


if __name__ == "__main__":
    for name in sys.argv[1:]:
        repaint(name)
