"""The picture behind a mod course in the menus: mods/courses/<name>/photo.bin (src/assets/menu/rr2_course_art.h), a view from its road as the RR5's own courses have.

Usage: python photo.py view <course folder>             prints the race-start shot of the course's view: an intro.txt to take the picture with (a race with `test_course = <name>`)
       python photo.py pack <picture> <course folder>   writes photo.bin out of that picture

VIEWS says where each course's view is: the share of the lap, and how many metres to the right of the road's middle. The pictures are of the disc's art: none is kept in the repository."""
import os
import struct
import sys

import numpy as np

import card

SIZE = (666, 450)                                          # one and a half times the RR5's cell
HEIGHT, LIFT, AHEAD, FOCAL = 2.4, 4.5, 22, 430.0           # metres over the road, metres the target is higher, path points to it, and the lens
FADE_IN, HOLD = 60, 300                                    # ticks
VIEWS = {   # which of a number of places evenly round the lap; the odd ones are on the road's left
    "mountain": (4, 12), "advanced": (10, 12), "overpasscity": (0, 12), "heavenandhell": (11, 12), "city": (7, 12), "plateau": (5, 12), "novice": (6, 12), "lakesidegate": (11, 12),
    "wonderhill": (5, 12), "town": (10, 12), "expert": (7, 12), "mythicalcoast": (10, 12), "theextremeoval": (0, 12), "helterskelter": (8, 12), "outofblue": (8, 12),
    "edgeoftheearth": (4, 12), "brightestnite": (7, 12), "phantomile": (6, 12), "shootinghoops": (1, 12),
    "mountain_r": (2, 10), "advanced_r": (1, 10), "overpasscity_r": (3, 10), "heavenandhell_r": (0, 10), "city_r": (3, 10), "plateau_r": (4, 10), "novice_r": (5, 10), "lakesidegate_r": (1, 10),
    "wonderhill_r": (0, 10), "town_r": (5, 10), "expert_r": (1, 10), "mythicalcoast_r": (1, 10), "theextremeoval_r": (1, 10), "helterskelter_r": (8, 10), "outofblue_r": (7, 10),
    "edgeoftheearth_r": (6, 10), "brightestnite_r": (4, 10), "phantomile_r": (5, 10), "shootinghoops_r": (0, 10),
}
ASIDE = 3.5   # metres


def view(folder):
    place, places = VIEWS[os.path.basename(os.path.normpath(folder))]
    with open(os.path.join(folder, "course.pack"), "rb") as f:
        path = card.path_of(card.sections(f.read())[0])
    node, side = int(len(path) * (place + 0.35) / places), -ASIDE if place % 2 else ASIDE
    way = card.heading(path, node)
    eye = path[node] + np.array([-way[2], 0, way[0]]) * side - [0, HEIGHT, 0]
    target = path[(node - AHEAD) % len(path)] - [0, HEIGHT + LIFT, 0]
    end = "%.3f %.3f %.3f %.1f  %.3f %.3f %.3f 0" % (*eye * card.UNIT, FOCAL, *target * card.UNIT)
    return "shot %d 2 2 %d  %s  %s\n" % (FADE_IN + HOLD, node, end, end)


def pack(picture, folder):
    from PIL import Image

    image = np.asarray(Image.open(picture).convert("RGB").resize(SIZE, Image.LANCZOS)).astype(float)
    # The RR5's pictures use the whole range: the darkest and the lightest hundredth to its ends, but no more than doubled.
    luma = image @ [0.299, 0.587, 0.114]
    low, high = np.percentile(luma, [1, 99])
    gain = min(2.0, 245 / max(high - low, 1))
    small = Image.fromarray(np.clip((image - low) * gain, 0, 255).astype(np.uint8)).quantize(256, Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
    palette = bytes(small.getpalette()).ljust(768, b"\0")[:768]
    with open(os.path.join(folder, "photo.bin"), "wb") as f:
        f.write(b"KPH1" + struct.pack("<HH", *SIZE) + palette + small.tobytes())


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "view":
        sys.stdout.write(view(sys.argv[2]))
    elif len(sys.argv) == 4 and sys.argv[1] == "pack":
        pack(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
