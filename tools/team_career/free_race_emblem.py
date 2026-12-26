# The race mode list's emblem of the free race: the FREE RUN's disc of roads in the Grand Prix's red, with a chequered line across it. Flat colours on the band's white, as the game's own.
# python3 free_race_emblem.py out.klg [preview.png]   (mods/logos/FREE_RACE.klg)
import struct, sys
from PIL import Image, ImageDraw
K = 8
W, H = 232, 148
BAND, BLACK, RED, YELLOW, PALE = (228, 228, 228), (20, 20, 20), (228, 16, 0), (255, 178, 0), (240, 240, 240)
CX, CY, R = 116, 60, 55


def curve(t, side):
    # a road from the horizon, up on the left, down to the disc's foot; `side` 0 to 1 is the place across it
    far, bend, near = (66, 22), (128, 14 - 6 * side), (100 + 78 * side, 126)
    return tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * b + t * t * c for a, b, c in zip(far, bend, near))


def lane(d, a, b, colour, start=0.0, end=1.0):
    ts = [start + (end - start) * i / 60 for i in range(61)]
    d.polygon([(x * K, y * K) for x, y in [curve(t, a) for t in ts] + [curve(t, b) for t in reversed(ts)]], fill=colour)


im = Image.new('RGB', (W * K, H * K), BAND)
disc = Image.new('RGB', im.size, RED)
d = ImageDraw.Draw(disc)
lane(d, 0.00, 0.17, YELLOW)
lane(d, 0.30, 0.74, BLACK)
lane(d, 0.87, 1.04, YELLOW)
# the start line's three rows of squares over the middle road
ROWS, COLUMNS, FROM, STEP = 3, 6, 0.62, 0.052
for row in range(ROWS):
    for column in range(COLUMNS):
        if (row + column) % 2 == 0:
            a = 0.30 + 0.44 * column / COLUMNS
            lane(d, a, a + 0.44 / COLUMNS, PALE, FROM + row * STEP, FROM + (row + 1) * STEP)
mask = Image.new('L', im.size, 0)
ImageDraw.Draw(mask).ellipse([(CX - R) * K, (CY - R) * K, (CX + R) * K, (CY + R) * K], fill=255)
im.paste(disc, (0, 0), mask)

# The letters, in strokes with round corners, wide as the game's
LETTER, TALL, STROKE, GAP, SPACE = 13.0, 11.0, 3.4, 4.6, 7.0
STROKES = {
    'F': [[(1, 0), (0, 0), (0, 1)], [(0, .54), (.9, .54)]],
    'R': [[(0, 1), (0, 0), (.86, 0), (1, .14), (1, .42), (.86, .56), (0, .56)], [(.62, .56), (1, 1)]],
    'E': [[(1, 0), (0, 0), (0, 1), (1, 1)], [(0, .5), (.92, .5)]],
    'A': [[(0, 1), (0, .16), (.16, 0), (.84, 0), (1, .16), (1, 1)], [(0, .62), (1, .62)]],
    'C': [[(1, 0), (.16, 0), (0, .16), (0, .84), (.16, 1), (1, 1)]],
}
text = 'FREE RACE'
width = sum(SPACE if c == ' ' else LETTER + GAP for c in text) - GAP
d = ImageDraw.Draw(im)
x, y = (W - width) / 2, 128.0
for c in text:
    if c == ' ':
        x += SPACE
        continue
    for line in STROKES[c]:
        points = [((x + px * LETTER) * K, (y + py * TALL) * K) for px, py in line]
        d.line(points, fill=RED, width=int(STROKE * K), joint='curve')
        for px, py in points[1:-1]:
            r = STROKE * K / 2
            d.ellipse([px - r, py - r, px + r, py + r], fill=RED)
    x += LETTER + GAP
im = im.resize((W, H), Image.LANCZOS).convert('RGBA')
open(sys.argv[1], 'wb').write(b'KLG1' + struct.pack('<4i', W, H, 0, 0) + im.tobytes())
if len(sys.argv) > 2:
    im.convert('RGB').save(sys.argv[2])
