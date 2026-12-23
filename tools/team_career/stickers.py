"""Draws the stickers of the team career (mods/stickers/<NAME>.klg, src/assets/car_livery.h): the sponsors', and the small marks around them, of the small contracts and of the technical
suppliers. Original drawings: plain shapes and lettering, no art of the game's.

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


# ---- The small marks: a few texels tall on a car, so one bold word and one plain shape each, all of one size to stand in rows ----
MARK = (232, 64)
HEAVY, HEAVY_LEAN, SANS_LEAN, SERIF = INTER + 'InterDisplay-ExtraBold.otf', INTER + 'InterDisplay-ExtraBoldItalic.otf', FREE + 'FreeSansBoldOblique.ttf', FREE + 'FreeSerifBold.ttf'


def mark(word, ground, ink, face=HEAVY, badge=None, left=None, edge=None, height=34, slant=0.0):
    """A plate with one word; `badge` draws the shape at its left."""
    s = Sticker(*MARK)
    s.box(0, 0, *MARK, edge or ground, 8)
    if edge:
        s.box(4, 4, MARK[0] - 4, MARK[1] - 4, ground, 5)
    if badge:
        badge(s)
    s.text(word, font(face, 70), left if left is not None else (68 if badge else 14), MARK[0] - 14, 32, height, ink, slant)
    return s.finished()


YELLOW, RED, BLUE, GREEN, ORANGE, NAVY = (250, 204, 0, 255), (214, 26, 34, 255), (0, 84, 190, 255), (0, 132, 74, 255), (244, 112, 16, 255), (14, 30, 78, 255)


def roadhold():   # tyres
    def tyre(s):
        s.disc(35, 32, 24, BLACK), s.disc(35, 32, 12, YELLOW)
    return mark('ROADHOLD', YELLOW, BLACK, HEAVY_LEAN, tyre)


def lumen_oil():
    def drop(s):
        s.disc(36, 40, 15, RED), s.polygon([(36, 6), (22.5, 34), (49.5, 34)], RED)
    return mark('LUMEN', WHITE, RED, HEAVY, drop, edge=RED)


def stopwell():   # brakes
    def disc(s):
        s.disc(35, 32, 23, WHITE), s.disc(35, 32, 9, RED), s.polygon([(35, 32), (64, 4), (64, 40)], RED)
    return mark('STOPWELL', RED, WHITE, HEAVY_LEAN, disc)


def zapper():   # plugs
    def bolt(s):
        s.polygon([(40, 6), (18, 36), (33, 36), (27, 58), (52, 27), (37, 27)], YELLOW)
    return mark('ZAPPER', NAVY, WHITE, HEAVY_LEAN, bolt)


def keelson():   # dampers
    def spring(s):
        for k in range(4):
            s.polygon([(18, 10 + 12 * k), (52, 16 + 12 * k), (52, 22 + 12 * k), (18, 16 + 12 * k)], NAVY)
    return mark('KEELSON', YELLOW, NAVY, HEAVY, spring)


def breezeway():   # filters
    return mark('BREEZEWAY', WHITE, BLUE, SANS_LEAN, edge=BLUE, height=32)


def coldline():   # radiators
    def flake(s):
        for k in range(3):
            a = math.pi / 3 * k
            c, d = math.cos(a), math.sin(a)
            s.polygon([(36 + 23 * c - 4 * d, 32 + 23 * d + 4 * c), (36 + 23 * c + 4 * d, 32 + 23 * d - 4 * c), (36 - 23 * c + 4 * d, 32 - 23 * d - 4 * c), (36 - 23 * c - 4 * d, 32 - 23 * d + 4 * c)], WHITE)
    return mark('COLDLINE', (0, 150, 200, 255), WHITE, HEAVY, flake)


def hexgear():   # gearboxes
    def hexagon(s):
        s.polygon([(36 + 24 * math.cos(math.pi / 3 * k), 32 + 24 * math.sin(math.pi / 3 * k)) for k in range(6)], ORANGE), s.disc(36, 32, 10, BLACK)
    return mark('HEXGEAR', BLACK, WHITE, HEAVY, hexagon)


def toki_ramen():
    def bowl(s):
        s.polygon([(12, 30), (60, 30), (50, 54), (22, 54)], WHITE), s.polygon([(30, 28), (52, 6), (56, 9), (38, 28)], WHITE)
    return mark('TOKI RAMEN', RED, WHITE, HEAVY, bowl)


def night_owl_taxi():
    def eyes(s):
        for x in (22, 50):
            s.disc(x, 32, 13, YELLOW), s.disc(x, 32, 6, BLACK)
    return mark('OWL TAXI', BLACK, YELLOW, HEAVY, eyes, left=74)


def sunrise_coffee():
    def sun(s):
        s.disc(36, 40, 16, ORANGE), s.box(12, 40, 60, 60, (92, 46, 20, 255))
        for k in range(5):
            a = math.pi * (k + 0.5) / 5
            s.disc(36 - 25 * math.cos(a), 40 - 25 * math.sin(a), 3.5, ORANGE)
    return mark('SUNRISE', (92, 46, 20, 255), (255, 232, 196, 255), SERIF, sun, height=36)


def harbor_towing():
    return mark('HARBOR TOW', ORANGE, BLACK, HEAVY, edge=BLACK, height=32)


def pixel_palace():
    def invader(s):
        rows = ('0100010', '0011100', '0110110', '1111111', '1011101', '0010100')
        for y, row in enumerate(rows):
            for x, on in enumerate(row):
                if on == '1':
                    s.box(12 + 7 * x, 11 + 7 * y, 19 + 7 * x, 18 + 7 * y, (130, 255, 120, 255))
    return mark('PIXEL PALACE', (72, 24, 120, 255), WHITE, HEAVY, invader)


def blue_whale_ice():
    def whale(s):
        s.disc(32, 34, 17, WHITE), s.polygon([(44, 34), (62, 12), (64, 30), (46, 48)], WHITE), s.disc(25, 31, 3.5, BLUE)
    return mark('WHALE ICE', BLUE, WHITE, HEAVY, whale, left=74)


def orbit_records():
    def record(s):
        s.disc(35, 32, 25, BLACK), s.disc(35, 32, 9, (240, 60, 130, 255)), s.disc(35, 32, 2.5, WHITE)
    return mark('ORBIT', WHITE, BLACK, HEAVY_LEAN, record, edge=(240, 60, 130, 255))


def clover_insurance():
    def clover(s):
        for x, y in ((26, 23), (45, 23), (26, 42), (45, 42)):
            s.disc(x, y, 11, WHITE)
    return mark('CLOVER', GREEN, WHITE, SERIF, clover, height=36)


STICKERS = (ridge_city_fm, naviway, mappy_parts, galaxian, druaga, kamata_motors, bosconian, xevious)
MARKS = (roadhold, lumen_oil, stopwell, zapper, keelson, breezeway, coldline, hexgear,
         toki_ramen, night_owl_taxi, sunrise_coffee, harbor_towing, pixel_palace, blue_whale_ice, orbit_records, clover_insurance)

if __name__ == '__main__':
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    made = [(draw.__name__.upper(), draw()) for draw in STICKERS + MARKS]
    for name, picture in made:
        with open(os.path.join(folder, name + '.klg'), 'wb') as out:
            out.write(b'KLG1' + struct.pack('<4i', picture.width, picture.height, 0, 0) + picture.tobytes())
    if len(sys.argv) > 2:
        sheet = Image.new('RGBA', (1020, 760), (90, 110, 130, 255))
        for k, (name, picture) in enumerate(made[:len(STICKERS)]):
            sheet.alpha_composite(picture, (15 + k % 2 * 415, 10 + k // 2 * 106))
        for k, (name, picture) in enumerate(made[len(STICKERS):]):
            sheet.alpha_composite(picture, (15 + k % 4 * 247, 450 + k // 4 * 74))
        sheet.save(sys.argv[2])
