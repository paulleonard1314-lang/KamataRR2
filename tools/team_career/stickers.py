"""Draws the stickers of the team career (mods/stickers/<NAME>.klg, src/assets/car_livery.h): stand-ins for the large sponsors', whose real logos are on the game's own signs and cars.
Original drawings: plain shapes and lettering, no art of the game's. The small marks around them come from the installed cars: game_marks.py.

    python stickers.py <mods/stickers folder> [<a png of all of them>]
"""
import math
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

SCALE = 4   # drawn larger, then reduced
HEIGHT = 96
FREE = '/usr/share/fonts/truetype/freefont/'
INTER = '/usr/share/fonts/opentype/inter/'


def font(name, size):
    return ImageFont.truetype(name, size * SCALE)


class Sticker:
    """A sheet in units of the finished sticker."""

    def __init__(self, width, height=HEIGHT):
        self.width, self.height = width, height
        self.image = Image.new('RGBA', (width * SCALE, height * SCALE))
        self.draw = ImageDraw.Draw(self.image)

    def points(self, points):
        return [(x * SCALE, y * SCALE) for x, y in points]

    def polygon(self, points, colour):
        self.draw.polygon(self.points(points), fill=colour)

    def box(self, x0, y0, x1, y1, colour, radius=0):
        self.draw.rounded_rectangle([x0 * SCALE, y0 * SCALE, x1 * SCALE - 1, y1 * SCALE - 1], radius * SCALE, fill=colour)

    def disc(self, x, y, r, colour):
        self.draw.ellipse([(x - r) * SCALE, (y - r) * SCALE, (x + r) * SCALE, (y + r) * SCALE], fill=colour)

    def text(self, words, face, x0, x1, middle, height, colour, slant=0.0):
        """The words stretched to fill x0 to x1, their capitals `height` tall round `middle`."""
        left, top, right, bottom = face.getbbox(words)
        mask = Image.new('L', (right - left, bottom - top))
        ImageDraw.Draw(mask).text((-left, -top), words, font=face, fill=255)
        wide, tall = int((x1 - x0) * SCALE), int(height * SCALE)
        lean = int(tall * slant)
        mask = mask.resize((wide - lean, tall), Image.LANCZOS)
        if lean:
            mask = mask.transform((wide, tall), Image.AFFINE, (1, slant, -lean, 0, 1, 0), Image.BICUBIC)
        self.image.paste(Image.new('RGBA', mask.size, colour), (int(x0 * SCALE), int((middle - height / 2) * SCALE)), mask)

    def finished(self):
        # reduced with its colour weighed by its cover, so that no dark rim is left
        return self.image.convert('RGBa').resize((self.width, self.height), Image.LANCZOS).convert('RGBA')


WHITE, BLACK = (250, 250, 250, 255), (16, 16, 20, 255)


def ridge_city_fm():
    s = Sticker(330)
    s.box(0, 0, 330, 96, (246, 196, 0, 255), 14)
    s.box(5, 5, 325, 91, BLACK, 10)
    for k in range(4):   # a radio's bars
        s.box(18 + 13 * k, 70 - 14 * k, 27 + 13 * k, 78, (246, 196, 0, 255))
    s.text('RIDGE CITY', font(INTER + 'InterDisplay-ExtraBold.otf', 60), 82, 312, 31, 30, WHITE)
    s.text('FM 76.5', font(INTER + 'InterDisplay-ExtraBoldItalic.otf', 60), 82, 312, 67, 26, (246, 196, 0, 255))
    return s.finished()


def naviway():
    s = Sticker(360)
    s.box(0, 0, 360, 96, WHITE, 20)
    s.box(5, 5, 355, 91, (0, 72, 176, 255), 16)
    s.polygon([(20, 76), (52, 18), (84, 76), (52, 60)], WHITE)   # a compass's needle
    s.polygon([(52, 18), (84, 76), (52, 60)], (120, 196, 255, 255))
    s.text('NAVIWAY', font(FREE + 'FreeSansBoldOblique.ttf', 80), 98, 340, 48, 44, WHITE)
    return s.finished()


def mappy_parts():
    s = Sticker(330)
    s.box(0, 0, 330, 96, (208, 24, 32, 255), 48)
    s.box(6, 6, 324, 90, WHITE, 42)
    teeth = []
    for k in range(20):   # a gear
        a = k * math.pi / 10
        r = 33 if k % 2 == 0 else 26
        for d in (-0.11, 0.11):
            teeth.append((50 + r * math.cos(a + d), 48 + r * math.sin(a + d)))
    s.polygon(teeth, (208, 24, 32, 255))
    s.disc(50, 48, 11, WHITE)
    s.text('MAPPY', font(INTER + 'InterDisplay-ExtraBold.otf', 80), 94, 296, 38, 38, (208, 24, 32, 255))
    s.text('PARTS & SERVICE', font(INTER + 'InterDisplay-Bold.otf', 40), 96, 286, 72, 14, BLACK)
    return s.finished()


def galaxian():
    s = Sticker(380)
    s.box(0, 0, 380, 96, BLACK)
    s.box(0, 8, 380, 14, (0, 190, 220, 255))
    s.box(0, 82, 380, 88, (232, 40, 120, 255))
    s.text('GALAXIAN', font(FREE + 'FreeSansBoldOblique.ttf', 80), 16, 366, 48, 46, WHITE, 0.15)
    return s.finished()


def druaga():
    s = Sticker(300)
    s.polygon([(20, 0), (300, 0), (280, 96), (0, 96)], (236, 180, 60, 255))
    s.polygon([(27, 6), (292, 6), (274, 90), (8, 90)], (96, 16, 28, 255))
    s.text('DRUAGA', font(FREE + 'FreeSerifBold.ttf', 80), 34, 268, 42, 46, (246, 208, 110, 255))
    s.text('ENERGY DRINK', font(INTER + 'InterDisplay-ExtraBold.otf', 40), 60, 236, 76, 12, WHITE)
    return s.finished()


def kamata_motors():
    s = Sticker(390)
    s.box(0, 0, 390, 96, (200, 20, 26, 255))
    s.box(0, 0, 96, 96, WHITE)
    s.polygon([(16, 14), (34, 14), (34, 82), (16, 82)], (200, 20, 26, 255))
    s.polygon([(38, 48), (64, 14), (86, 14), (58, 48), (86, 82), (64, 82)], (200, 20, 26, 255))
    s.text('KAMATA', font(INTER + 'InterDisplay-ExtraBoldItalic.otf', 80), 110, 376, 38, 42, WHITE)
    s.text('MOTORS', font(INTER + 'InterDisplay-Bold.otf', 40), 112, 366, 76, 16, WHITE)
    return s.finished()


def bosconian():
    s = Sticker(400)
    s.box(0, 0, 400, 96, (24, 120, 72, 255), 10)
    s.box(6, 6, 394, 90, (240, 236, 214, 255), 6)
    hexagon = [(48 + 34 * math.cos(math.pi / 3 * k), 48 + 34 * math.sin(math.pi / 3 * k)) for k in range(6)]
    s.polygon(hexagon, (24, 120, 72, 255))
    for x, y in hexagon:
        s.disc(x, y, 8, (232, 96, 24, 255))
    s.disc(48, 48, 10, (240, 236, 214, 255))
    s.text('BOSCONIAN', font(FREE + 'FreeSansBold.ttf', 80), 98, 384, 40, 38, (16, 60, 40, 255))
    s.text('LUBRICANTS', font(INTER + 'InterDisplay-ExtraBold.otf', 40), 100, 330, 74, 14, (232, 96, 24, 255))
    return s.finished()


def xevious():
    s = Sticker(340)
    s.polygon([(30, 0), (340, 0), (310, 96), (0, 96)], WHITE)
    s.polygon([(37, 6), (332, 6), (306, 90), (8, 90)], (40, 44, 56, 255))
    s.polygon([(22, 66), (326, 66), (322, 78), (18, 78)], (220, 30, 40, 255))
    s.text('XEVIOUS', font(INTER + 'InterDisplay-ExtraBoldItalic.otf', 80), 40, 316, 38, 40, WHITE)
    return s.finished()


STICKERS = (ridge_city_fm, naviway, mappy_parts, galaxian, druaga, kamata_motors, bosconian, xevious)

if __name__ == '__main__':
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    made = [(draw.__name__.upper(), draw()) for draw in STICKERS]
    for name, picture in made:
        with open(os.path.join(folder, name + '.klg'), 'wb') as out:
            out.write(b'KLG1' + struct.pack('<4i', picture.width, picture.height, 0, 0) + picture.tobytes())
    if len(sys.argv) > 2:
        sheet = Image.new('RGBA', (1020, 440), (90, 110, 130, 255))
        for k, (name, picture) in enumerate(made):
            sheet.alpha_composite(picture, (15 + k % 2 * 415, 10 + k // 2 * 106))
        sheet.save(sys.argv[2])
