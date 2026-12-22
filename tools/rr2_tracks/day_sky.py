"""Repaints the sky.kcs of a course that came from Rage Racer as a Mediterranean sky (and what of light.txt goes with it): blue above, a warm haze over the horizon, the sun where light.txt has it, and the clouds of RR2's Overpass City, white with soft grey below.

    python day_sky.py <RR2's own sky.kcs of Overpass City> <course folder> ...

Each course keeps RR2's hour (HOURS, by the folder's name): midday in Overpass City, late afternoon in Lakeside Gate, sunset in Mythical Coast.
The Extreme Oval keeps RR2's own sky, the overcast one of Rage Racer's end: only its green goes, and the seam where its picture closes.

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
DEGREES = np.array([-14, 0, 3, 8, 16, 30, 55, 90], float)     # over the horizon: where an hour's skies have their colours


class Hour:
    """near, far: a clear sky's colours on the sun's side and on the other; lit, shaded: a cloud's faces; fog: the haze, a little below the horizon's own colour;
    brighter: for the scenery's pictures and its painted light, together; turned: how far round the clouds are, in turns; fair: how much of them there is."""

    def __init__(self, near, far, sun, lit, shaded, fog, brighter, turned=0.0, fair=1.0):
        self.near, self.far = np.array(near, float), np.array(far, float)
        self.sun, self.lit, self.shaded = (np.array(c, float) for c in (sun, lit, shaded))
        self.fog, self.brighter, self.turned, self.fair = fog, brighter, turned, fair


MIDDAY = [[186, 194, 193], [210, 212, 204], [201, 210, 210], [177, 199, 210], [141, 178, 204], [104, 151, 190], [76, 124, 171], [62, 108, 158]]
HOURS = {
    "overpasscity": Hour(MIDDAY, MIDDAY, (255, 243, 214), (250, 246, 236), (150, 163, 178), (176, 190, 198), 1.5),
    "lakesidegate": Hour(
        [[206, 198, 178], [238, 224, 192], [230, 221, 197], [205, 211, 204], [164, 190, 203], [114, 156, 190], [78, 123, 168], [60, 104, 152]],
        [[172, 180, 184], [196, 203, 206], [188, 200, 207], [165, 189, 205], [132, 168, 196], [98, 143, 182], [72, 118, 164], [60, 104, 152]],
        (255, 234, 192), (253, 242, 220), (146, 156, 172), (170, 180, 184), 1.35, 0.31, 0.9),
    "mythicalcoast": Hour(
        [[218, 174, 126], [254, 213, 146], [251, 205, 142], [238, 193, 147], [208, 180, 158], [150, 157, 174], [90, 118, 156], [66, 92, 130]],
        [[160, 146, 144], [204, 180, 168], [196, 176, 172], [174, 168, 176], [140, 152, 174], [106, 129, 162], [80, 106, 143], [66, 92, 130]],
        (255, 238, 196), (255, 226, 184), (160, 138, 144), (172, 153, 136), 1.25, 0.62, 0.9),
}
# The Extreme Oval: what grey a cloud of each lightness has, how much of RR2's own green stays, the haze, and the scenery
GREYS = np.array([0, 60, 110, 160, 210, 255], float)
OVERCAST = np.array([[14, 18, 22], [58, 68, 77], [108, 118, 125], [163, 169, 171], [218, 215, 203], [255, 250, 232]], float)
OWN_COLOUR, SEAM, OVERCAST_FOG, OVERCAST_BRIGHTER = 0.25, 160, (112, 118, 119), 1.2
OVERCAST_SUN = 0.80      # how closed the weather is for ray tracing: a weaker sun, more light from the sky
REPAINTED = "; sky.kcs is repainted (day_sky.py)"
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


def painted(texels, sun, hour):
    height = heights((np.arange(HEIGHT) + 0.5) / HEIGHT)
    turn = (np.arange(WIDTH) + 0.5) / WIDTH * 2 * np.pi - np.pi
    side = 0.5 + 0.5 * np.cos(turn - np.arctan2(sun[0], sun[2]))      # 1 where the sun is, 0 across from it
    side = (side * side * (3 - 2 * side))[None, :, None]
    near, far = (np.stack([np.interp(height, DEGREES, c[:, k]) for k in range(3)], 1)[:, None, :] for c in (hour.near, hour.far))
    clear = far + (near - far) * side
    up, flat = -np.sin(np.radians(height)), np.cos(np.radians(height))
    facing = (np.sin(turn)[None] * sun[0] + np.cos(turn)[None] * sun[2]) * flat[:, None] + up[:, None] * sun[1]
    away = np.degrees(np.arccos(np.clip(facing, -1, 1)))[:, :, None].astype(np.float32)
    glow = 0.30 * np.exp(-away / 26) + 0.55 * np.exp(-(away / 7) ** 1.3) + 1.2 * np.exp(-(away / 1.6) ** 4)
    sky = clear + (hour.sun - clear) * np.clip(glow, 0, 1)

    cover, shade = clouds_of(texels)
    rows = np.interp(-height, -ROW_DEGREES, ROWS) * texels.shape[0]
    columns = ((np.arange(WIDTH) + 0.5) / WIDTH + hour.turned) % 1 * 2
    columns = np.where(columns < 1, columns, 2 - columns) * texels.shape[1]
    at = np.stack(np.meshgrid(rows, columns, indexing="ij"))
    cover, shade = (map_coordinates(p, at, order=1, mode="nearest") for p in (cover, shade))
    # a fair day: whole banks of the clouds are left out, and the high ones are thin
    some = 0.62 + 0.25 * np.sin(turn * 2 + 0.7) + 0.2 * np.sin(turn * 3 + 2.1)
    some *= hour.fair
    thin = np.interp(height, [-2, 1, 6, 16, 26, 32], [0.0, 0.45, 0.8, 0.75, 0.45, 0.0])
    cover = (cover * np.clip(some, 0.12, 1)[None] * thin[:, None])[:, :, None]
    cloud = hour.shaded + (hour.lit - hour.shaded) * shade[:, :, None]
    haze = np.interp(height, [0, 12], [0.55, 0.0])[:, None, None]     # the far ones take the haze's colour
    cloud = cloud + (sky - cloud) * haze
    sky = sky + (cloud - sky) * cover
    noise = np.random.default_rng(5).random(sky.shape[:2] + (1,))     # no bands
    out = np.full((HEIGHT, WIDTH, 4), 255, np.uint8)
    out[:, :, :3] = np.clip(np.floor(sky + noise), 0, 255)
    return out


def overcast(texels):
    """RR2's own overcast picture without its green, and closed where its last column meets its first."""
    sky = texels.astype(np.float32)
    step = gaussian_filter(sky[:, 0] - sky[:, -1], (3, 0))[:, None, :] / 2
    fade = np.clip(1 - np.arange(sky.shape[1]) / SEAM, 0, 1)
    fade = (fade * fade * (3 - 2 * fade))[None, :, None]
    sky += step * fade[:, ::-1] - step * fade
    level = sky @ np.array([0.299, 0.587, 0.114], np.float32)
    level += 0.35 * (level - gaussian_filter(level, 40, mode=("nearest", "wrap")))     # more shape in the clouds
    grey = np.stack([np.interp(level, GREYS, OVERCAST[:, k]) for k in range(3)], -1)
    sky = grey + (sky - grey) * OWN_COLOUR
    noise = np.random.default_rng(6).random(level.shape + (1,))
    out = np.full(level.shape + (4,), 255, np.uint8)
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


def relight(folder, fog, brighter):
    path = os.path.join(folder, "light.txt")
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    for k, line in enumerate(lines):
        word = line.split()
        if word and word[0] == "fog":
            lines[k] = " ".join(word[:4] + ["%d" % c for c in fog])
        if word and word[0] == "colours":
            lines[k] = "colours " + " ".join("%.3f" % (float(w) * brighter ** 0.5) for w in word[1:3])
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


def texels_of(pictures, blocks):
    p = pictures[blocks[0].ranges[0][2]]
    return (p.palette[p.indices] if p.palette is not None else p.indices)[:, :, :3]


def repaint(folder, clouds):
    path, light = os.path.join(folder, "sky.kcs"), os.path.join(folder, "light.txt")
    course = os.path.basename(os.path.normpath(folder)).removesuffix("_r")
    pictures, blocks = kcs.read(path)[:2]
    with open(light, encoding="utf-8") as f:
        done = REPAINTED in f.read()
    if done or texels_of(pictures, blocks).shape[1] == WIDTH:
        raise SystemExit(f"{path} is repainted already")
    if course == "theextremeoval":
        pictures[blocks[0].ranges[0][2]] = kcs.Picture(None, overcast(texels_of(pictures, blocks)))
        kcs.write(path, pictures, blocks)
        relight(folder, OVERCAST_FOG, OVERCAST_BRIGHTER)
        with open(light, "a", encoding="utf-8", newline="\n") as f:
            f.write(f"overcast {OVERCAST_SUN:.2f}\n{REPAINTED}\n")
        return
    hour = HOURS[course]
    kcs.write(path, [kcs.Picture(None, painted(clouds, sun_of(folder), hour))], [dome(0)])
    relight(folder, hour.fog, hour.brighter)


if __name__ == "__main__":
    clouds = texels_of(*kcs.read(sys.argv[1])[:2])
    for name in sys.argv[2:]:
        repaint(name, clouds)
