"""Keeps RR5's window reflection to the window panes of a mod course's buildings (docs: README.md here).

glass.py marks which pictures hold glass; many of them whole, the night facades among them. This last step, after sharpen.py, says where in each picture the panes are, in the sharp pictures
(textures.kcs) and in the small ones (scene.kcs): alpha 0 on a pane, 255 on the walls, the frames and the pillars. It can be run again.

Usage: python panes.py <mod course folder>...
"""
import os
import re
import sys

import numpy as np

import kcs

GLASS = 16      # of a range's flags (glass.py)
BLENDED = 1

# The pictures (course:number; a reversed course has the same) and where their panes are: a look and its boxes, `x0 y0 x1 y1` in hundredths of the picture. The looks:
#   B all of the box;  U<n>, O<n> what is under, over that light;  D what is half as bright as the picture's middle light, or bluer than it;  C the cool and the dark;  A the amber;
#   G a night facade's windows: the box's rows and columns that have a lit window, so that its dark windows count too;
#   L the same by hand: the columns, the middles of the rows / how tall they are.
PANES = [
    ("brightestnite:230",
     "B(3 25 93 97)"),
    ("advanced:16 expert:21 novice:16",
     "D(30 3 72 90)"),
    ("advanced:17 expert:22 novice:17",
     "D(29 6 71 62)"),
    ("advanced:110 expert:91 novice:65",
     "D(0 0 100 94)"),
    ("advanced:115 expert:112 novice:66",
     "U90(0 0 100 52)"),
    ("advanced:116 novice:67",
     "D(0 0 100 94)"),
    ("advanced:117 novice:68",
     "U105(9 23 94 75)"),
    ("advanced:118 expert:93 novice:69",
     "D(24 25 75 79)"),
    ("advanced:125 expert:99 lakesidegate:96 mythicalcoast:109 novice:78 overpasscity:115 theextremeoval:78",
     "D(24 27 38 39,60 27 74 39,23 51 38 65,59 51 74 65) U165(18 8 42 20,60 8 83 20)"),
    ("advanced:126 lakesidegate:62 mythicalcoast:62 novice:79 overpasscity:67 theextremeoval:75",
     "D(8 13 18 31,34 13 44 31,59 13 70 31,84 13 94 31,4 50 21 93,30 50 46 93,56 50 72 93,81 50 96 93)"),
    ("advanced:149 novice:104",
     "D(0 0 100 94)"),
    ("advanced:132 novice:85",
     "D(0 0 100 94)"),
    ("advanced:137 novice:91",
     "U190(22 0 80 39)"),
    ("advanced:139 expert:126 novice:93",
     "D(0 0 100 94)"),
    ("advanced:146 expert:110 novice:101",
     "U100(0 0 100 48)"),
    ("advanced:147 novice:102",
     "D(0 0 100 94)"),
    ("advanced:150 expert:92 novice:105",
     "U130(0 0 100 92)"),
    ("advanced:164 expert:130 novice:122",
     "D(0 0 100 94)"),
    ("brightestnite:9",
     "B(3 12 33 88,36 12 67 88,70 12 98 88)"),
    ("brightestnite:10",
     "B(6 14 30 98,37 14 62 98,68 14 94 98)"),
    ("brightestnite:11",
     "B(8 31 98 66,5 10 96 19)"),
    ("brightestnite:12",
     "B(23 62 77 98,2 0 97 22)"),
    ("brightestnite:67 edgeoftheearth:69",
     "G(5 15 92 85)"),
    ("brightestnite:70 edgeoftheearth:71",
     "G(12 8 50 98,60 8 100 98)"),
    ("brightestnite:71 brightestnite:75 city:163 city:181 edgeoftheearth:7 edgeoftheearth:73 shootinghoops:3",
     "G(0 0 100 100)"),
    ("brightestnite:73 edgeoftheearth:70",
     "G(0 0 100 100)"),
    ("brightestnite:74 brightestnite:76 edgeoftheearth:8 edgeoftheearth:74 shootinghoops:13",
     "G(0 0 100 100)"),
    ("brightestnite:77 edgeoftheearth:9",
     "B(3 12 33 88,36 12 67 88)"),
    ("brightestnite:92 edgeoftheearth:24 shootinghoops:19",
     "B(3 16 29 56,31 16 55 56,57 16 79 56,81 16 99 56,3 63 29 94,31 63 55 94,57 63 79 94,81 63 99 94)"),
    ("brightestnite:93 edgeoftheearth:29 town:76",
     "B(9 34 38 76,56 30 83 76,84 30 99 76)"),
    ("brightestnite:94 edgeoftheearth:32 shootinghoops:18",
     "B(0 3 14 76,16 3 43 76,45 6 53 92,56 6 63 92,66 3 92 76,94 3 100 76)"),
    ("brightestnite:95 edgeoftheearth:30",
     "B(1 4 99 96)"),
    ("brightestnite:96 edgeoftheearth:31",
     "B(13 4 100 96)"),
    ("brightestnite:98 edgeoftheearth:45",
     "L(8.7 90/6 14 21.5 29 36.5 44 52 60 67.5 75 82.5 90.5 98.5/3.8)"),
    ("brightestnite:99 edgeoftheearth:38",
     "G(5 13 45 98,55 13 96 98)"),
    ("brightestnite:100 brightestnite:101 edgeoftheearth:41",
     "G(3 1 98 9,3 32 98 97)"),
    ("brightestnite:103 edgeoftheearth:42",
     "G(0 1 8 99,31 1 44 99,47 1 98 99)"),
    ("brightestnite:104 brightestnite:112 edgeoftheearth:43",
     "G(0 1 9 99,31 1 45 99,46 1 98 99)"),
    ("city:48",
     "G(0 0 100 100)"),
    ("city:114 city:169",
     "G(0 0 100 100)"),
    ("city:162 city:180",
     "G(0 0 100 100)"),
    ("city:166",
     "G(0 0 100 100)"),
    ("city:167",
     "G(0 0 100 100)"),
    ("city:168",
     "G(0 0 100 100)"),
    ("city:170 town:55",
     "B(0 0 100 100)"),
    ("city:171 town:51",
     "B(8 8 50 97,53 8 92 97)"),
    ("city:173 edgeoftheearth:28",
     "B(0 2 24 96,34 2 62 96,74 2 100 96)"),
    ("city:177",
     "G(0 0 100 100)"),
    ("city:184 city:186",
     "G(0 0 100 100)"),
    ("city:194",
     "B(0 6 45 96,47 6 76 96,79 6 97 96)"),
    ("city:218",
     "G(0 0 100 100)"),
    ("city:219 town:29",
     "G(0 0 100 100)"),
    ("city:222 shootinghoops:4 shootinghoops:6 shootinghoops:9 town:23",
     "G(0 0 100 100)"),
    ("edgeoftheearth:26",
     "O170(0 0 84 100)"),
    ("edgeoftheearth:27 shootinghoops:12 town:65",
     "G(0 0 100 100)"),
    ("edgeoftheearth:40",
     "L(6.3 10.2,17.6 21.7,30.6 35,42 46.5,55.2 59.6,66.7 70.7,80 84,91.3 95.2/12.5 24.5 36.3 48.3 61 73 85 97/5.4)"),
    ("edgeoftheearth:141",
     "B(0 13 15 73,17 13 31 73,40 13 63 73,74 18 82 73,84 13 100 73)"),
    ("edgeoftheearth:142",
     "B(0 4 100 92)"),
    ("edgeoftheearth:143",
     "B(3 35 97 86)"),
    ("expert:88",
     "D(0 0 100 94)"),
    ("expert:100",
     "D(16 13 36 31,68 13 88 31,8 50 42 93,60 50 92 93)"),
    ("expert:106",
     "D(0 0 100 94)"),
    ("expert:185",
     "U90(0 0 100 94)"),
    ("lakesidegate:77 mythicalcoast:52 overpasscity:82 theextremeoval:51",
     "B(2 4 98 82)"),
    ("lakesidegate:92 mythicalcoast:105 overpasscity:96 theextremeoval:88",
     "D(56 11 66 30) O200(6 64 17 79,58 63 68 87,83 63 93 79)"),
    ("lakesidegate:99 mythicalcoast:112 overpasscity:132 theextremeoval:106",
     "U175(9 8 16 35,28 9 35 35,47 9 53 35,66 9 73 35,84 9 90 35,10 60 16 86,29 60 35 86,47 60 53 86,66 60 72 86,84 60 90 86)"),
    ("lakesidegate:100 mythicalcoast:113 overpasscity:133 theextremeoval:107",
     "U185(7 18 20 85,25 14 40 85,44 14 58 66,62 14 77 85,81 14 95 85)"),
    ("lakesidegate:101 mythicalcoast:114 overpasscity:134 theextremeoval:108",
     "D(6 20 21 82,25 20 39 82,62 20 77 82,80 20 95 82)"),
    ("lakesidegate:102 mythicalcoast:116 overpasscity:128 theextremeoval:87",
     "D(38 22 61 43)"),
    ("lakesidegate:104 mythicalcoast:119 overpasscity:102 theextremeoval:83",
     "D(12 22 22 45,68 23 78 45,34 20 60 42,12 64 24 87,36 64 62 85,69 64 81 87)"),
    ("lakesidegate:107 mythicalcoast:125 overpasscity:127 theextremeoval:91",
     "U175(11 11 36 25,59 11 85 25,11 33 36 47,59 33 85 47,11 55 36 68,59 55 85 68)"),
    ("lakesidegate:108 mythicalcoast:60 overpasscity:100 theextremeoval:99",
     "D(13 15 18 27,33 15 38 27,50 54 58 86,66 54 74 86,83 54 92 86,13 62 18 83,33 62 38 83)"),
    ("lakesidegate:109 mythicalcoast:61 overpasscity:117 theextremeoval:102",
     "D(14 6 19 21,34 6 39 21,14 39 19 66,34 39 39 66,52 19 59 67,86 19 93 67)"),
    ("lakesidegate:110 mythicalcoast:123 overpasscity:122",
     "D(10 5 15 28,31 5 37 28,45 5 51 28,60 5 65 28,87 5 92 20,10 34 15 55,31 34 36 55,45 34 51 55,60 34 65 55,10 60 15 92,31 60 37 92,46 60 50 92,61 60 65 92,86 60 92 92)"),
    ("lakesidegate:111 mythicalcoast:124 overpasscity:123",
     "D(10 31 14 52,30 31 35 52,38 31 43 52,45 31 50 52,53 31 58 52,60 31 65 52,82 31 87 52,87 31 91 52,92 31 96 52,10 72 15 99,30 72 35 99,45 72 50 99,60 72 65 99,86 72 92 99)"),
    ("lakesidegate:112 mythicalcoast:115 overpasscity:105 theextremeoval:92",
     "D(14 8 25 32,44 8 55 32,72 8 84 32,15 42 25 63,45 42 55 63,73 42 84 63,14 75 25 96,44 75 55 96,73 75 84 96)"),
    ("lakesidegate:116 mythicalcoast:126 overpasscity:120 theextremeoval:97",
     "D(9 42 14 73,24 42 29 73,70 42 76 73,84 42 90 73)"),
    ("lakesidegate:117 mythicalcoast:127 overpasscity:121 theextremeoval:98",
     "D(8 42 13 74,23 42 28 74,37 55 41 72,47 55 53 72,60 55 64 72,72 42 78 74,87 42 93 74)"),
    ("lakesidegate:118 mythicalcoast:129 overpasscity:113 theextremeoval:59",
     "B(37 20 66 33,36 45 65 62,53 81 65 97)"),
    ("lakesidegate:122 mythicalcoast:132 overpasscity:116 theextremeoval:103",
     "D(9 23 32 50,67 23 92 50,8 72 93 93)"),
    ("mountain:32",
     "U80(15 7 84 100)"),
    ("mountain:33",
     "U130(35 26 62 36,35 49 65 84)"),
    ("mountain:101 plateau:107",
     "D(30 30 65 65)"),
    ("mythicalcoast:78",
     "D(28 18 72 82)"),
    ("novice:103",
     "A(0 0 100 100)"),
    ("overpasscity:124",
     "C(6 22 18 34,25 22 37 34,44 22 56 34,62 22 75 34,81 22 93 34,6 42 19 54,24 42 38 54,43 42 57 54,62 42 75 54,80 42 94 54,6 62 19 74,24 62 38 74,43 62 57 74,62 62 75 74,80 62 94 74,6 82 18 95,24 82 38 95,43 82 57 95,62 82 75 95,80 82 94 95)"),
    ("phantomile:20",
     "U175(7 0 100 100)"),
    ("phantomile:86",
     "U95(13 26 88 98)"),
    ("phantomile:188",
     "B(3 14 67 70)"),
    ("phantomile:189",
     "B(12 14 90 97)"),
    ("plateau:44",
     "U95(0 0 100 50,5 51 96 59,5 67 76 75,9 76 97 84)"),
    ("plateau:54",
     "U80(15 7 83 100)"),
    ("plateau:55",
     "D(30 26 60 38,27 47 76 83)"),
    ("shootinghoops:5 town:31 town:72",
     "G(0 0 100 100)"),
    ("shootinghoops:8",
     "G(0 0 100 100)"),
    ("shootinghoops:10",
     "L(5 95/5 11 17.5 23.5 30 36 42 48.5 54.5 60.5 67 73.5 80 86 92.5 98.5/3)"),
    ("town:21",
     "G(0 0 100 100)"),
    ("town:22",
     "G(0 0 100 100)"),
    ("town:24 town:30",
     "G(0 0 100 100)"),
    ("town:35",
     "B(3 16 54 93,57 16 97 93)"),
    ("town:38",
     "D(9 51 28 73,11 25 24 32)"),
    ("town:62",
     "B(0 30 31 97,33 30 45 97,47 30 60 97,63 42 100 97)"),
    ("town:64",
     "G(0 0 100 100)"),
    ("town:66",
     "B(0 14 100 88)"),
    ("town:166",
     "B(1 8 25 45,27 8 50 45,52 8 75 45,77 8 99 45,1 59 25 94,27 59 50 94,52 59 75 94,77 59 99 94)"),
]


def lit(line, share=0.45):
    line = np.convolve(np.pad(line, 1, mode="edge"), [0.25, 0.5, 0.25], "valid")
    return line > line.max() * share


def mask(rgb, rule):
    """Where the panes of a picture are."""
    h, w = rgb.shape[:2]
    rgb = rgb.astype(float)
    light, tint = rgb.mean(-1), rgb[..., 2] - rgb[..., 0]
    out = np.zeros((h, w), bool)
    for look, level, inside in re.findall(r"([A-Z])(\d*)\(([^)]*)\)", rule):
        if look == "L":
            across, middles, tall = inside.split("/")
            boxes = [(a, y - float(tall) / 2, b, y + float(tall) / 2) for a, b in (map(float, x.split()) for x in across.split(",")) for y in map(float, middles.split())]
        else:
            boxes = [tuple(map(float, box.split())) for box in inside.split(",")]
        if look == "U":
            shown = light < float(level)
        elif look == "O":
            shown = light > float(level)
        elif look == "D":
            shown = (light < np.median(light) / 2) | ((tint > max(np.median(tint), 0) + 25) & (light < 190))
        elif look == "C":
            shown = (tint > 3) | (light < 95)
        elif look == "A":
            shown = tint < -30
        else:
            shown = np.ones((h, w), bool)
        for x0, y0, x1, y1 in boxes:
            box = np.s_[max(0, round(y0 * h / 100)):min(h, round(y1 * h / 100)), max(0, round(x0 * w / 100)):min(w, round(x1 * w / 100))]
            if look == "G":
                out[box] |= np.outer(lit(np.percentile(light[box], 98, 1)), lit(np.percentile(light[box], 98, 0)))
            else:
                out[box] |= shown[box]
    return out


def marked(picture, panes):
    """The picture with alpha 0 on the panes and 255 elsewhere. Where a colour is both a pane's and a wall's it takes two of the palette's 256: the nearest colours of a kind are joined to make room."""
    if picture.palette is None:
        texels = picture.indices.copy()
        texels[..., 3] = np.where(panes, 0, 255)
        return kcs.Picture(None, texels)
    look = picture.palette[picture.indices]
    look[..., 3] = np.where(panes, 0, 255)
    colours, inverse, count = np.unique(look.reshape(-1, 4), axis=0, return_inverse=True, return_counts=True)
    inverse = inverse.reshape(-1)
    mean, weight, to = colours.astype(float), count.astype(float), np.arange(len(colours))
    if len(colours) > 256:
        away = ((mean[:, None, :3] - mean[None, :, :3]) ** 2).sum(-1)
        cost = away * (weight[:, None] * weight[None] / (weight[:, None] + weight[None]))
        cost[mean[:, None, 3] != mean[None, :, 3]] = np.inf
        np.fill_diagonal(cost, np.inf)
        for _ in range(len(colours) - 256):
            a, b = np.unravel_index(cost.argmin(), cost.shape)
            mean[a, :3] = (mean[a, :3] * weight[a] + mean[b, :3] * weight[b]) / (weight[a] + weight[b])
            weight[a] += weight[b]
            weight[b] = 0
            to[to == b] = a
            cost[b], cost[:, b] = np.inf, np.inf
            open_ = (weight > 0) & (mean[:, 3] == mean[a, 3])
            open_[a] = False
            new = np.where(open_, ((mean[:, :3] - mean[a, :3]) ** 2).sum(-1) * weight * weight[a] / np.maximum(weight + weight[a], 1), np.inf)
            cost[a], cost[:, a] = new, new
    kept, place = np.unique(to, return_inverse=True)
    palette = np.zeros((256, 4), np.uint8)
    palette[:len(kept)] = np.rint(mean[kept])
    return kcs.Picture(palette, place.reshape(-1)[inverse].reshape(picture.indices.shape).astype(np.uint8))


def colours_of(picture):
    return (picture.palette[picture.indices] if picture.palette is not None else picture.indices)[..., :3]


def smaller(panes, h, w):
    H, W = panes.shape
    return panes[:H // h * h, :W // w * w].reshape(h, H // h, w, W // w).mean((1, 3)) >= 0.5


def main():
    for folder in sys.argv[1:]:
        name = os.path.basename(os.path.normpath(folder))
        course = name.removesuffix("_r")
        rules = {int(p.split(":")[1]): rule for pictures, rule in PANES for p in pictures.split() if p.split(":")[0] == course}
        scene, sharp = os.path.join(folder, "scene.kcs"), os.path.join(folder, "textures.kcs")
        pictures, blocks = kcs.read(scene)
        # a reversed course with no sharp pictures of its own takes the other's (assets/mod_course.h)
        own = os.path.exists(sharp)
        fine = kcs.read(sharp if own else os.path.join(os.path.dirname(os.path.normpath(folder)), course, "textures.kcs"))
        drawn = {r[2] for b in blocks for r in b.ranges if r[3] & GLASS and not r[3] & BLENDED}
        done = 0
        for number, rule in rules.items():
            if number not in drawn:
                continue
            panes = mask(colours_of(fine[0][number]), rule)
            if not panes.any():
                raise SystemExit(f"{name}: picture {number} has no panes")
            fine[0][number] = marked(fine[0][number], panes)
            h, w = pictures[number].indices.shape[:2]
            pictures[number] = marked(pictures[number], smaller(panes, h, w))
            done += 1
        kcs.write(scene, pictures, blocks)
        if own:
            kcs.write(sharp, *fine)
        print(f"{name}: the panes of {done} pictures; left as glass.py has them: {sorted(drawn - set(rules))}", flush=True)


if __name__ == "__main__":
    main()
