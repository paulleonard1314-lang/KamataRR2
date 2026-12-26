"""The small marks of the team career (mods/stickers/*.klg), cut from the prints of the RR2 cars that are installed: no picture of the game is kept here, only where each print lies.

    python3 tools/team_career/game_marks.py <mods/cars> <mods/stickers> [sheet.png]

The plates and their colours are those the marks have on the cars, all of one size to stand in rows."""
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rr2_cars'))
import kmc  # noqa: E402

WIDTH, HEIGHT, FINE = 232, 64, 4
BLACK, WHITE, RED, NAVY, BLUE = (16, 16, 18), (246, 246, 244), (206, 20, 26), (44, 48, 112), (38, 58, 158)

# name: the car, its picture, the print's box in 1/1024 of the picture, the quarter turns that set it upright, how it is drawn, the plate and the ink
MARKS = {
    'TOYPOP': ('prophetie_0_s', 3, (129, 242, 187, 461), 1, 'dark', WHITE, BLACK),
    'DIG_DUG': ('prophetie_1_z', 1, (98, 288, 147, 412), 1, 'whole', (0, 128, 166), None),
    'GAPLUS': ('eo_0_z', 1, (24, 238, 98, 409), 1, 'whole', (37, 37, 39), None),
    'SHOOTAWAY': ('fiera_0_s', 1, (194, 196, 276, 489), 1, 'light', BLACK, WHITE),
    'GROBDA': ('prophetie_0_z', 3, (124, 241, 174, 453), 1, 'dark', WHITE, BLACK),
    'PHELIOS': ('prophetie_0_r', 3, (112, 243, 172, 465), 1, 'pale', RED, WHITE),
    'NEBULASRAY': ('esperanza_0_s', 1, (184, 233, 233, 402), 1, 'light', WHITE, BLACK),
    'BACURA': ('fatalita_0_s', 3, (91, 231, 163, 421), 1, 'light', BLACK, WHITE),
    'ANDORGENESIS_WHEELS': ('bisonte_0_z', 1, (248, 259, 291, 436), 1, 'whole', BLACK, None),
    'SHEONITE': ('bayonet_1_s', 3, (312, 535, 588, 588), 0, 'light', RED, WHITE),
    'HYPERKNIGHT': ('raggio_1_r', 3, (417, 227, 441, 443), 1, 'red', WHITE, RED),
    'TOROID': ('bisonte_1_s', 1, (434, 574, 610, 624), 0, 'whole', BLACK, None),
    'WARPMAN': ('fiera_1_r', 2, (232, 213, 275, 468), 1, 'pale', NAVY, WHITE),
    'QUOXS': ('abeille_1_z', 1, (420, 275, 519, 295), 2, 'dark', WHITE, BLACK),
    'GELDRA': ('abeille_1_s', 0, (100, 463, 220, 504), 0, 'light', BLUE, WHITE),
    'BAKUTOTSU': ('abeille_0_r', 2, (124, 235, 169, 491), 1, 'light', BLACK, (44, 190, 62)),
}
EDGES = {'DIG_DUG': 'line', 'PHELIOS': 'bands'}


def print_of(cars, car, picture, box, turns):
    pixels = kmc.read(os.path.join(cars, car, 'car.kmc'))['pics'][picture][0][..., :3]
    scale = pixels.shape[1] / 1024
    left, top, right, bottom = (round(v * scale) for v in box)
    return np.rot90(pixels[top:bottom, left:right], turns).astype(np.uint8)


def ink_of(image, how):
    """The letters' cover, 0 to 1, cut to their bounds. `image` is already enlarged."""
    a = np.asarray(image).astype(float)
    if how == 'light':
        v = a.max(-1)
    elif how == 'pale':
        v = a.min(-1)      # white letters on a colour
    elif how == 'red':
        v = a[..., 0] - a[..., 1]
    else:
        v = 255 - a.max(-1)
    low, high = np.percentile(v, 5), np.percentile(v, 97)
    v = np.clip(((v - low) / (high - low) - 0.5) * 3 + 0.5, 0, 1)
    rows, columns = np.where((v > 0.5).any(1))[0], np.where((v > 0.5).any(0))[0]
    return v[rows[0]:rows[-1] + 1, columns[0]:columns[-1] + 1]


def drawn(name, cars, car, picture, box, turns, how, plate, ink):
    w, h = WIDTH * FINE, HEIGHT * FINE
    out = Image.new('RGBA', (w, h), plate + (255,))
    source = Image.fromarray(print_of(cars, car, picture, box, turns))
    source = source.resize((source.width * 6, source.height * 6), Image.BICUBIC).filter(ImageFilter.GaussianBlur(3))
    margin = 5 * FINE if how == 'whole' else 9 * FINE
    if how == 'whole':
        a = np.asarray(source).astype(float)
        a = np.clip((a / np.percentile(a.max(-1), 98) - 0.08) / 0.92 * 246, 0, 255)
        source = Image.fromarray(a.astype(np.uint8))
        cover = None
    else:
        cover = Image.fromarray((ink_of(source, how) * 255).astype(np.uint8))
        source = cover
    # as large as fits, a little stretched where that fills the plate
    scale = min((w - 2 * margin) / source.width, (h - 2 * margin) / source.height)
    size = [source.width * scale, source.height * scale]
    size = [round(min(w - 2 * margin, size[0] * 1.3)), round(min(h - 2 * margin, size[1] * 1.3))]
    at = ((w - size[0]) // 2, (h - size[1]) // 2)
    if cover is None:
        out.paste(source.resize(size, Image.LANCZOS), at)
    else:
        out.paste(Image.new('RGBA', size, ink + (255,)), at, cover.resize(size, Image.LANCZOS))
    edge = EDGES.get(name)
    if edge:   # the white line round the plate, or its bands
        pen = ImageDraw.Draw(out)
        if edge == 'line':
            pen.rounded_rectangle([0, 0, w - 1, h - 1], 7 * FINE, outline=WHITE, width=4 * FINE)
        else:
            for y in (0, h - 5 * FINE):
                pen.rectangle([0, y, w, y + 5 * FINE], fill=WHITE)
    corners = Image.new('L', (w, h), 0)
    ImageDraw.Draw(corners).rounded_rectangle([0, 0, w - 1, h - 1], 7 * FINE, fill=255)
    out.putalpha(corners)
    return out.resize((WIDTH, HEIGHT), Image.LANCZOS)


def make(cars, folder):
    """Writes the marks and gives them back, (name, picture)."""
    os.makedirs(folder, exist_ok=True)
    out = []
    for name, mark in MARKS.items():
        picture = drawn(name, cars, *mark)
        with open(os.path.join(folder, name + '.klg'), 'wb') as f:
            f.write(b'KLG1' + struct.pack('<4i', picture.width, picture.height, 0, 0) + picture.tobytes())
        out.append((name, picture))
    return out


if __name__ == '__main__':
    made = make(*sys.argv[1:3])
    if len(sys.argv) > 3:
        sheet = Image.new('RGBA', (4 * (WIDTH + 12), 4 * (HEIGHT + 12)), (90, 110, 130, 255))
        for k, (_, picture) in enumerate(made):
            sheet.alpha_composite(picture, (6 + k % 4 * (WIDTH + 12), 6 + k // 4 * (HEIGHT + 12)))
        sheet.save(sys.argv[3])
