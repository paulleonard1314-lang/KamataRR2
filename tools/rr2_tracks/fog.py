"""Gives a mod course RR5's fog in the colour of its own sky: python fog.py <course folder> ...

RR5's far scenery goes into a haze that ends 625 to 940 m away: blue by day (110 150 170), a warm grey in the afternoon (110 100 85), near black at night (17 23 19). RR2's ended at 1,300 m or more on most
courses, as dark as (64 75 84) by day, and was barely seen. Here the haze starts near the car and ends where RR5's nearest does (a stretch where RR2's is thicker keeps its own distances), and its colour is
the one the sky (sky.kcs) has low over the horizon, held to RR5's purity and no lighter than the sky: blue under a blue sky, orange at dusk. A day course's tunnels have less of it. It may be run again on its own result. Run after light.py, day_sky.py
and night_sky.py."""
import os
import sys

import numpy as np

import kcs

LOW, HIGH = 1.0, 22.0                        # degrees over the horizon
DAY, NIGHT = (30.0, 620.0), (250.0, 900.0)   # metres: where the haze starts, and where nothing is seen through it
TUNNEL = (200.0, 900.0)                      # inside a day course's tunnels (tunnels.txt): the day's haze would glow in their dark
RAMP, LONGEST_PASSAGE = 40, 100              # nodes: how far in the haze goes from one to the other, and what is too short to have its own
DAY_LIGHT, WARM_LIGHT, NIGHT_LIGHT = 155.0, 118.0, 30.0   # of the haze, 0 to 255, where the sky is lighter: warm under an orange sky
PUREST = 0.35                                # RR5's blue haze: 1 - least / most of its three colours
LIGHTNESS = np.array([0.299, 0.587, 0.114])


def horizon(folder):
    """The mean colour of the sky's dome between LOW and HIGH."""
    pictures, blocks = kcs.read(f"{folder}/sky.kcs")
    dome, spots = blocks[0], np.random.RandomState(1).dirichlet([1, 1, 1], 60)
    total, weight = np.zeros(3), 0.0
    for first, count, number, flags in dome.ranges:
        p = pictures[number]
        texels = (p.palette[p.indices] if p.palette is not None else p.indices)[..., :3].astype(float)
        h, w = texels.shape[:2]
        for t in dome.indices[first:first + count].reshape(-1, 3):
            v = dome.vertices[t]
            at = spots @ v
            up = np.degrees(np.arctan2(-at[:, 1], np.hypot(at[:, 0], at[:, 2])))
            at = at[(up > LOW) & (up < HIGH)]
            if not len(at):
                continue
            uv = np.where([flags & 4, flags & 8], np.clip(at[:, 7:9], 0, 1), at[:, 7:9] % 1)
            colours = texels[np.minimum((uv[:, 1] * h).astype(int), h - 1), np.minimum((uv[:, 0] * w).astype(int), w - 1)] * at[:, 3:6]
            corners = v[:, :3] / np.linalg.norm(v[:, :3], axis=1, keepdims=True)
            size = np.linalg.norm(np.cross(corners[1] - corners[0], corners[2] - corners[0])) / len(spots)
            total += np.clip(colours, 0, 255).sum(0) * size
            weight += len(at) * size
    return total / weight


def cleared_tunnels(folder, keys):
    """The keys (node, start, end, and the colour), falling, with those of the tunnels among them."""
    path = f"{folder}/tunnels.txt"
    if not os.path.exists(path):
        return keys
    with open(path, encoding="utf-8") as f:
        tunnels = [tuple(map(int, line.split()[:2])) for line in f if line.strip() and line[0] != ";"]
    rising = np.array(keys[::-1])
    for first, last in tunnels:
        if last - first < LONGEST_PASSAGE:
            continue
        ends = [np.array([node, *(np.interp(node, rising[:, 0], rising[:, k]) for k in range(1, 6))]) for node in (first, last)]
        inside = [np.array([node, *TUNNEL, *end[3:]]) for node, end in zip((first + RAMP, last - RAMP), ends)]
        outside = rising[(rising[:, 0] < first) | (rising[:, 0] > last)]
        rising = np.array(sorted([*outside, *ends, *inside], key=lambda key: key[0]))
    return [tuple(key) for key in rising[::-1]]


def main(folders):
    for folder in folders:
        sky = horizon(folder)
        purity = 1 - sky.min() / sky.max()
        if purity > PUREST:
            sky = sky.max() - (sky.max() - sky) * PUREST / purity
        with open(f"{folder}/light.txt", encoding="utf-8") as f:
            lines = f.read().split("\n")
        night = any(line.split()[:1] == ["painted"] and float(line.split()[1]) == 1 for line in lines)
        start, end = NIGHT if night else DAY
        keys, first = [], next(k for k, line in enumerate(lines) if line.split()[:1] == ["fog"])
        for line in lines:
            word = line.split()
            if not word or word[0] != "fog":
                continue
            node, near, far, *was = map(float, word[1:])
            light = NIGHT_LIGHT if night else max(WARM_LIGHT if sky[0] > 1.1 * sky[2] else DAY_LIGHT, np.array(was) @ LIGHTNESS)
            keys.append((node, min(near, start), min(far, end), *np.round(sky * min(1.0, light / (sky @ LIGHTNESS)))))
        if not night:
            keys = cleared_tunnels(folder, keys)
        lines = [line for line in lines if line.split()[:1] != ["fog"]]
        lines[first:first] = ["fog %d %.1f %.1f %d %d %d" % key for key in keys]
        with open(f"{folder}/light.txt", "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines))
        print(folder, "night" if night else "day", sorted({tuple(map(int, key[1:])) for key in keys}))


if __name__ == "__main__":
    main(sys.argv[1:])
