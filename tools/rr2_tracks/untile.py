"""Lists the pictures of a mod course whose repeats are broken up (untile.txt, src/assets/mod_course.h): grass, earth, rock, walls and tunnel walls.

Usage: python untile.py <course folder>...

Reads scene.kcs, and writes only untile.txt. The pictures are named by their number: run it again when the scene is made anew from the disc. A reversed course needs no file of its own (the game
takes the base course's).
"""
import os
import sys

import numpy as np

import kcs

# How each picture may be moved, by course: "uv" any way (grass, rock with no top or bottom), "u" along the wall alone (what has a foot, a top or rows), "v" the other way alone (what has a side),
# "u2", "u4", "u8" along by whole panels (that many in a picture), "shade" not at all: slow light and shade over it only (joints, bricks and tiles that a move would break).
COURSES = {
    "advanced": {"uv": [15, 76, 103], "u": [5, 9, 14, 19, 89, 102, 107, 108], "shade": [33, 74, 87, 184, 185]},
    "brightestnite": {"uv": [5, 33], "u": [16, 51, 53, 55, 273], "shade": [1, 6, 34, 49, 58, 109, 193]},
    "city": {"uv": [80, 87, 91, 221], "u": [58, 78], "u4": [81], "shade": [4, 92]},
    "edgeoftheearth": {"uv": [3, 171], "u": [104, 129, 178, 179, 244], "shade": [2, 57, 185, 190, 245]},
    "expert": {"uv": [20, 29, 148, 158, 160], "u": [24, 55, 63, 78, 147, 153, 156, 165], "shade": [37, 39, 120, 152, 167, 175]},
    "heavenandhell": {"uv": [12, 26], "u": [3, 11, 17, 18, 22, 38, 61, 88], "shade": [8, 64, 96, 122]},
    "helterskelter": {"uv": [7, 12, 25], "u": [27, 44], "u2": [19], "u8": [15], "shade": [16, 17, 39, 103, 110]},
    "lakesidegate": {"uv": [7, 10, 13, 25, 35], "u": [5, 19, 29, 132, 133], "v": [12], "shade": [6, 18, 130, 152]},
    "mountain": {"uv": [31, 48, 119, 154, 159], "u": [22, 117, 118, 131, 132, 150, 151, 153, 155, 158], "shade": [160, 162]},
    "mythicalcoast": {"uv": [5, 6, 12, 16, 18], "u": [7, 20, 101, 148, 149, 150], "v": [40], "shade": [9, 11, 154, 157, 163]},
    "novice": {"uv": [15, 129, 134], "u": [5, 9, 14, 19, 60, 63, 127, 132], "shade": [58, 87]},
    "outofblue": {"uv": [38], "u": [8, 11, 112, 140, 141], "u2": [26], "u8": [23], "shade": [6, 22, 24, 142, 188, 189, 190]},
    "overpasscity": {"uv": [10, 13, 18], "u": [8, 11, 19, 20, 25, 28, 142, 145, 152], "v": [4, 143], "shade": [6, 7, 140, 146, 170]},
    "phantomile": {"uv": [95, 134, 174], "u": [6, 96, 122, 180, 186, 187], "v": [53], "u8": [158], "shade": [28, 89, 115, 157, 159, 185]},
    "plateau": {"uv": [32, 35, 47, 48, 49, 70, 132], "u": [23, 33, 34, 36, 37, 38, 39, 40, 41, 42, 159, 160], "shade": [43, 45, 50, 155]},
    "shootinghoops": {"uv": [2], "u": [67, 105, 125], "shade": [84]},
    "theextremeoval": {"uv": [9, 12, 13], "u": [21, 24, 25, 31], "shade": [22, 26, 27, 30]},
    "town": {"uv": [4, 82], "u": [9, 50, 112, 130], "u4": [81], "shade": [7, 11, 125]},
    "wonderhill": {"uv": [13, 18], "u": [8, 10, 11, 14, 17, 20, 21, 24, 25, 28, 30, 38, 83, 115, 126], "shade": [52, 82]},
}
REPEATS = 3           # the size of the noise that parts the patches, in repeats of the picture
FREE_REPEATS = 2      # and of a picture moved both ways: grass and rock show their rows sooner than a wall
LEAST, MOST = 6, 400  # and in metres
SHADE = {"shade": 16}  # the light and shade in percent; for the others:
MOVED_SHADE = 12
NOT_GROUND = 1 | 2 | 16 | 64   # KCS: blended, cut out, glass, additive


def repeats_of(blocks):
    """The mean side in metres of one repeat of each picture."""
    area, repeats = {}, {}
    for block in blocks:
        for first, count, picture, flags in block.ranges:
            if picture < 0 or flags & NOT_GROUND:
                continue
            corners = block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9).astype(float)
            a, b = (corners[:, k] - corners[:, 0] for k in (1, 2))
            area[picture] = area.get(picture, 0) + np.linalg.norm(np.cross(a[:, :3], b[:, :3]), axis=1).sum() / 256
            repeats[picture] = repeats.get(picture, 0) + np.abs(a[:, 7] * b[:, 8] - a[:, 8] * b[:, 7]).sum()
    return {p: (area[p] / repeats[p]) ** 0.5 for p in area if repeats[p] > 0}


def untile(folder):
    name = os.path.basename(os.path.normpath(folder)).removesuffix("_r")
    kinds = {p: kind for kind, some in COURSES.get(name, {}).items() for p in some}
    _, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    sides, lines = repeats_of(blocks), []
    for picture, kind in sorted(kinds.items()):
        if picture not in sides:
            print(f"{folder}: picture {picture} is on nothing solid")
            continue
        axes = "-" if kind == "shade" else kind.rstrip("0123456789")
        steps = kind[len(axes):] if axes != "-" else ""
        metres = min(max((FREE_REPEATS if kind == "uv" else REPEATS) * sides[picture], LEAST), MOST)
        lines.append(f"untile {picture} {axes} {steps or 0} 0 {metres:.1f} {SHADE.get(kind, MOVED_SHADE)}\n")
    with open(os.path.join(folder, "untile.txt"), "w", newline="\n") as f:
        f.write("; the pictures whose repeats are broken up: untile, picture, the axes it is moved along, its panels on u and on v (0: any place), the patches' size in metres, light and shade in percent (tools/rr2_tracks/untile.py)\n" + "".join(lines))
    print(f"{folder}: {len(lines)} pictures")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for course in sys.argv[1:]:
        untile(course)
