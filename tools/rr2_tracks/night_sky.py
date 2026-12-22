"""Repaints a night course's sky.kcs after Ridge Racer Type 4's: near black above, a deep green glow over the horizon, and of RR2's own clouds only a trace.

    python night_sky.py <course folder>

It is the last step, after light.py and sharpen.py. RR2's Edge of the Earth has a purple sky; R4's race on the same course has this one.
"""
import os
import sys

import numpy as np

import kcs

GLOW = np.array([14, 58, 29])     # on the screen, at the horizon
CLOUDS = np.array([8, 10, 11])     # the brightest cloud
FALL = 9.0                         # degrees over which the glow falls to a third
LIGHT = 0.25                       # the dome's vertex colour: the picture holds four times the colours on the screen, so that the dark steps are fine


def repaint(folder):
    path = os.path.join(folder, "sky.kcs")
    pictures, blocks = kcs.read(path)[:2]
    dome = blocks[0]
    number = dome.ranges[0][2]
    picture = pictures[number]
    texels = (picture.palette[picture.indices] if picture.palette is not None else picture.indices)[:, :, :3].astype(float)
    v = dome.vertices.copy()
    above = v[:, 1] < 0
    if v[above, 3].max() < 1:
        raise SystemExit(f"{path} is repainted already")

    # the height over the horizon of each row, by the dome's own mapping
    height = np.degrees(np.arctan2(-v[above, 1], np.hypot(v[above, 0], v[above, 2])))
    order = np.argsort(v[above, 8])
    rows = (np.arange(texels.shape[0]) + 0.5) / texels.shape[0]
    height = np.maximum(np.interp(rows, v[above, 8][order], height[order]), 0)[:, None, None]
    level = texels.mean(2, keepdims=True)
    level = np.maximum(level - np.median(level), 0)
    screen = GLOW * np.exp(-height / FALL) + CLOUDS * (level / (level + 40))
    noise = np.random.default_rng(4).random(screen.shape[:2] + (1,))   # no bands
    out = np.full(texels.shape[:2] + (4,), 255, np.uint8)
    out[:, :, :3] = np.clip(np.floor(screen / LIGHT + noise), 0, 255)
    pictures[number] = kcs.Picture(None, out)
    v[:, 3:6] *= LIGHT / v[above, 3].max()
    dome.vertices = v
    kcs.write(path, pictures, blocks)


if __name__ == "__main__":
    repaint(sys.argv[1])
