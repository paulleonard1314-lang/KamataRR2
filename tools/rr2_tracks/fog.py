"""Gives the fog of a mod course the colour of its own sky: python fog.py <course folder> ...

RR2's fog has a colour of its own by stretches of the road (a red brown over half of its Midtown Expressway, under a sky near black), and night_sky.py changes skies. Here what is far away goes
towards the colour that the sky (sky.kcs) has low over the horizon, no lighter than the sky and as light as RR2's fog was where the sky is lighter. Run after light.py and night_sky.py."""
import sys

import numpy as np

import kcs

LOW, HIGH = 1.0, 22.0                        # degrees over the horizon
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


def main(folders):
    for folder in folders:
        sky = horizon(folder)
        with open(f"{folder}/light.txt", encoding="utf-8") as f:
            lines = f.read().split("\n")
        was, now = set(), set()
        for k, line in enumerate(lines):
            word = line.split()
            if not word or word[0] != "fog":
                continue
            colour = np.array(word[4:7], float)
            made = np.round(sky * min(1.0, colour @ LIGHTNESS / (sky @ LIGHTNESS)))
            was.add(tuple(colour.astype(int).tolist()))
            now.add(tuple(made.astype(int).tolist()))
            lines[k] = " ".join(word[:4] + ["%d" % c for c in made])
        with open(f"{folder}/light.txt", "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines))
        print(folder, "sky", tuple(sky.round().astype(int).tolist()), "fog", sorted(was), "->", sorted(now))


if __name__ == "__main__":
    main(sys.argv[1:])
