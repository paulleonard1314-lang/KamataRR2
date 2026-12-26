# The race mode list's animated pictures of our own rows, in the manner of the game's: flat colours on the band's pale grey, parts that come in large and settle, the outlines and the name last.
# python3 mode_icons.py <mods/logos folder> [preview folder]   writes FREE_RACE.kma and TEAM_CAREER.kma (needs numpy, Pillow and shapely)
# The file: 'KMA1', 60 offsets from the file's start (32 bits), then a frame each as the game keeps its own (src/assets/menu/menu_mode_picture.h): pairs of a value and a count less one, first the 640 by 160 indices, then the palette's 256 words.
import math, struct, sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from shapely import affinity
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union

W, H, FRAMES, K, COLOURS = 640, 160, 60, 4, 32
BAND, BLACK, PALE, GREEN, GOLD = (229, 229, 229), (0, 0, 0), (229, 229, 229), (0, 176, 72), (255, 184, 0)
CENTRE = 320


# ---- Shapes ----
def rounded(points, r):
    # the path with its corners rounded by r
    out = [points[0]]
    for a, b, c in zip(points, points[1:], points[2:]):
        la, lc = math.dist(a, b), math.dist(b, c)
        cut = min(r, la / 2, lc / 2)
        p = [b[i] + (a[i] - b[i]) * cut / la for i in (0, 1)]
        q = [b[i] + (c[i] - b[i]) * cut / lc for i in (0, 1)]
        out += [tuple((1 - t) ** 2 * p[i] + 2 * t * (1 - t) * b[i] + t * t * q[i] for i in (0, 1)) for t in np.linspace(0, 1, 9)]
    return out + [points[-1]]


def stroke(points, width, r=0.0):
    return LineString(rounded(points, r) if len(points) > 2 and r > 0 else points).buffer(width / 2, cap_style='flat', join_style='mitre', mitre_limit=8)


def letter(c, w, h, s):
    # a wide capital of w by h with strokes of s, its corners squared off round, as the game's names are written
    l, r, t, b, m, k = s / 2, w - s / 2, s / 2, h - s / 2, h * 0.52, h * 0.36
    if c == 'F': parts = [stroke([(w, t), (l, t), (l, h)], s), stroke([(l, m), (w * .92, m)], s)]
    elif c == 'E': parts = [stroke([(w, t), (l, t), (l, b), (w, b)], s), stroke([(l, m - s * .1), (w * .95, m - s * .1)], s * .9)]
    elif c == 'C': parts = [stroke([(w, t), (l, t), (l, b), (w, b)], s, k)]
    elif c == 'T': parts = [box(0, 0, w, s), box(w / 2 - s / 2, 0, w / 2 + s / 2, h)]
    elif c == 'R': parts = [box(0, 0, s, h), stroke([(0, t), (r, t), (r, h * .62), (0, h * .62)], s, k * .8), Polygon([(w * .48, h * .6), (w * .82, h * .6), (w * 1.02, h), (w * .68, h)])]
    elif c == 'A': parts = [Polygon([(-w * .04, h), (w * .36, 0), (w * .64, 0), (w * 1.04, h), (w * .75, h), (w * .5, s * .8), (w * .25, h)]), box(w * .22, h * .62, w * .78, h * .62 + s * .8)]
    elif c == 'M': parts = [box(0, 0, s, h), box(w * 1.12 - s, 0, w * 1.12, h), Polygon([(0, 0), (s * 1.25, 0), (w * .56, h * .66), (w * 1.12 - s * 1.25, 0), (w * 1.12, 0), (w * .56 + s * .55, h), (w * .56 - s * .55, h)])]
    return unary_union(parts)


def name(text, y, w, h, s, gap, slant=0.0):
    x, shapes = 0.0, []
    for c in text:
        if c == ' ':
            x += w * .55
            continue
        shape = affinity.translate(letter(c, w, h, s), x, 0)
        shapes.append(shape)
        x = shape.bounds[2] + gap
    shapes = [affinity.affine_transform(shape, [1, -slant, 0, 1, slant * h, 0]) for shape in shapes]
    whole = unary_union(shapes).bounds
    return [affinity.translate(shape, CENTRE - (whole[0] + whole[2]) / 2, y) for shape in shapes]


# ---- Motion ----
def part(frame, first, last):
    return min(max((frame - first) / (last - first), 0.0), 1.0)


def settle(t):
    return 1 - (1 - t) ** 3


class Frame:
    def __init__(self):
        self.image = Image.new('RGB', (W * K, H * K), BAND)

    def paint(self, shape, colour, strength=1.0):
        if strength <= 0 or shape.is_empty:
            return
        mask = Image.new('L', self.image.size, 0)
        draw = ImageDraw.Draw(mask)
        for polygon in getattr(shape, 'geoms', [shape]):
            if not isinstance(polygon, Polygon):
                continue
            draw.polygon([(x * K, y * K) for x, y in polygon.exterior.coords], fill=round(255 * strength))
            for hole in polygon.interiors:
                draw.polygon([(x * K, y * K) for x, y in hole.coords], fill=0)
        self.image.paste(colour, (0, 0), mask)

    def small(self):
        return self.image.resize((W, H), Image.BOX)


def larger(shape, scale, about, dx=0.0, dy=0.0):
    return affinity.translate(affinity.scale(shape, scale, scale, origin=about), dx, dy)


# ---- FREE RACE: a disc with a chequered flag waving across it ----
DISC, RADIUS, RIM = (CENTRE, 68), 61.0, 5.0
COLUMNS, ROWS = 7, 3


def flag(u, v):
    # the flag's place: u along it from the left (0 to 1 is the disc's width), v across it from the top; it widens to the right as it nears
    x = DISC[0] + RADIUS * (2 * u - 1) * 1.08
    middle = DISC[1] + 4 - 15 * math.sin((u * 1.12 - .04) * 2 * math.pi) - 20 * (u - .5)
    return x + (v - .5) * 14, middle + (v - .5) * (34 + 44 * max(u, 0) ** 1.3)


def cell(column, row, until):
    a, b = column / COLUMNS, min((column + 1) / COLUMNS, until)
    if b <= a:
        return Polygon()
    us = np.linspace(a, b, 8)
    return Polygon([flag(u, row / ROWS) for u in us] + [flag(u, (row + 1) / ROWS) for u in us[::-1]])


def freeRace(frame):
    f = Frame()
    scale = 1 + 3.2 * (1 - settle(part(frame, 4, 48)))
    about = (DISC[0] - 34, DISC[1] - 6)
    place = lambda shape: larger(shape, scale, about)
    disc, inside = place(Point(*DISC).buffer(RADIUS, 64)), place(Point(*DISC).buffer(RADIUS - RIM, 64))
    shown = part(frame, 26, 42)                        # the disc's strength; what is outside it goes as it comes
    until = -0.35 + 2.3 * part(frame, 2, 34)
    f.paint(disc, GREEN, shown)
    edge = lambda k: until - .05 * abs(k - .8)        # the rows run in one after the other
    last = 2 * COLUMNS
    for black, colour in ((False, PALE), (True, BLACK)):
        for row in range(ROWS):
            for column in range(-3, last):
                if ((row + column) % 2 == 0) != black:
                    continue
                shape = place(cell(column, row, edge(row)))
                if shape.is_empty:
                    continue
                shape = shape.buffer(0)
                strength = min(1.0, .25 + part(frame, 4, 20))
                f.paint(shape.intersection(inside), colour, strength if black else shown)
                if black:
                    f.paint(shape.difference(inside), colour, strength * (1 - shown))
    for k, shape in enumerate(FREE_NAME):
        t = part(frame, 46 + k * .7, 51 + k * .7)
        f.paint(affinity.translate(shape, 0, 5 * (1 - settle(t))), BLACK, t)
    return f.small()


# ---- TEAM CAREER: the team's letters over its shield ----
SLANT = 0.32


def lean(shape):
    return affinity.affine_transform(shape, [1, -SLANT, 0, 1, SLANT * 68, 0])


def shield():
    # a crest: a flat top with cut corners, straight sides, then two arcs to its point
    cx, top, w, low, bottom = CENTRE, 9, 54, 62, 128
    right = [(cx, top), (cx + w - 9, top), (cx + w, top + 9), (cx + w, low)] + [(cx + w * math.cos(a) ** 1.25, low + (bottom - low) * math.sin(a) ** 1.1) for a in np.linspace(.05, math.pi / 2 - 1e-6, 30)]
    return Polygon(right + [(2 * cx - x, y) for x, y in reversed(right)])


FREE_NAME = name('FREE RACE', 137, 13.8, 15.5, 3.3, 2.7)
TEAM_NAME = name('TEAM CAREER', 133, 12.6, 15.5, 3.3, 2.5, .32)
SHIELD = lean(shield()).buffer(0)
T = lean(unary_union([stroke([(CENTRE - 66, 37), (CENTRE + 6, 37)], 17), stroke([(CENTRE - 30, 30), (CENTRE - 30, 96)], 18)]))
C = lean(stroke([(CENTRE + 62, 53.5), (CENTRE - 2, 53.5), (CENTRE - 2, 101.5), (CENTRE + 62, 101.5)], 17, 17))


def teamCareer(frame):
    f = Frame()
    shieldIn = part(frame, 24, 42)
    grown = 1 + .9 * (1 - settle(part(frame, 24, 46)))
    base = larger(SHIELD, grown, (CENTRE, 66))
    f.paint(base, BLACK, shieldIn)
    lines = part(frame, 42, 52)                        # the letters' outlines, last, as the Grand Prix's
    for shape, colour, first, side in ((T, GOLD, 2, -1), (C, (140, 134, 126), 12, 1)):
        t = part(frame, first, first + 30)
        scale = 1 + 2.6 * (1 - settle(t))
        move = 230 * side * (1 - settle(t))
        big = larger(shape, scale, (CENTRE, 68), move, 0)
        if lines > 0:
            f.paint(shape.buffer(4.6, join_style='mitre'), PALE, lines)
            f.paint(shape.buffer(3.4, join_style='mitre'), BLACK, lines)
            f.paint(shape.buffer(1.1, join_style='mitre'), PALE, lines)
        f.paint(big, colour, part(frame, first, first + 12))
    for k, shape in enumerate(TEAM_NAME):
        t = part(frame, 46 + k * .6, 51 + k * .6)
        f.paint(affinity.translate(shape, 0, 5 * (1 - settle(t))), BLACK, t)
    return f.small()


# ---- The file ----
def runs(values):
    out, at = bytearray(), 0
    values = bytes(values)
    while at < len(values):
        end = at + 1
        while end < len(values) and end - at < 256 and values[end] == values[at]:
            end += 1
        out += bytes((values[at], end - at - 1))
        at = end
    return bytes(out)


def slot(i):
    return (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1   # where the chip reads entry i of a palette


def streamOf(image):
    flat = image.quantize(COLOURS, Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    colours = (flat.getpalette() + [0] * 768)[:768]
    backdrop = flat.getpixel((0, 0))
    colours[3 * backdrop:3 * backdrop + 3] = BAND       # the band runs on past the picture's sides: its own grey, to the letter
    words = bytearray(1024)
    for i in range(256):
        words[4 * slot(i):4 * slot(i) + 4] = bytes(colours[3 * i:3 * i + 3]) + b'\x80'
    return runs(flat.tobytes()) + runs(words)


def write(path, frames):
    streams = [streamOf(image) for image in frames]
    at, offsets = 4 + 4 * FRAMES, []
    for stream in streams:
        offsets.append(at)
        at += len(stream)
    path.write_bytes(b'KMA1' + struct.pack(f'<{FRAMES}I', *offsets) + b''.join(streams))


if __name__ == '__main__':
    for title, draw in (('FREE_RACE', freeRace), ('TEAM_CAREER', teamCareer)):
        frames = [draw(frame) for frame in range(FRAMES)]
        write(Path(sys.argv[1]) / f'{title}.kma', frames)
        if len(sys.argv) > 2:
            for i, image in enumerate(frames):
                image.save(Path(sys.argv[2]) / f'{title}_{i:02d}.png')
