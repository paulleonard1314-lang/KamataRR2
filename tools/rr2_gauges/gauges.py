"""The nine cars' gauges of Ridge Racer 2, two generations of each, drawn again as shapes. A unit is a pixel of the PSP's 128x128 picture.

A gauge gives its face (by day and with the lights on), the bars of a digital one, its small pieces, and where the game puts them. The places of the
digits, the gears and the needles are RR2's own (its table at 0x1f527c); the needle's angles are those that the scale is drawn with, so they agree."""
from draw import Picture, Text, along, at, brush, curve, disc, line, rect, ring, tick

RED = (208, 21, 31)


class Dial:
    """A round scale. slow: below 1000 the needle moves half as much, as in the originals."""

    def __init__(self, centre, one, end, top, slow=False):
        self.centre, self.one, self.end, self.top, self.slow = centre, one, end, top, slow

    def __call__(self, thousands):
        step = (self.end - self.one) / (self.top - 1)
        return self.one + step * (thousands - 1) * (0.5 if self.slow and thousands < 1 else 1)

    def ticks(self, r0, r1, w, every, first=0.0, last=None, but=None):
        n, out = round(first / every), []
        while n * every <= (self.top if last is None else last) + 1e-6:
            if not but or n % but:
                out.append(tick(self.centre, r0, r1, self(n * every), w))
            n += 1
        return out

    def arc(self, r0, r1, a, b):
        return ring(self.centre, r0, r1, self(a), self(b))

    def numbers(self, r, h, font, first, last, turned=False, times=1, **more):
        for n in range(first, last + 1):
            a = self(n) + (2.5 if self.slow and not n and h > 6 else 0)
            x, y = at(self.centre, r, a)
            yield n, Text(str(n * times), x, y, h, font, a - 90 if turned else 0.0, **more)


def frame(p, box, r, inside, edge, w=0.7):
    x0, y0, x1, y1 = box
    p.fill(edge, rect(x0, y0, x1, y1, r))
    p.fill(inside, rect(x0 + w, y0 + w, x1 - w, y1 - w, max(0, r - w) if not isinstance(r, tuple) else tuple(max(0, q - w) for q in r)))


# ------------------------------------------------------------------------------------------------ small pieces

SEGMENTS = {0: "abcdef", 1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc", 5: "afgcd", 6: "afgedc", 7: "abc", 8: "abcdefg", 9: "abfgcd"}


def digit(n, x, y, w, h, t, slant=0.0, gap=0.22):
    """Seven bars with pointed ends, their middle lines on a box of w x h with its corner at x, y."""
    m, half = h / 2, t / 2
    ends = {"a": ((0, 0), (w, 0)), "g": ((0, m), (w, m)), "d": ((0, h), (w, h)), "f": ((0, 0), (0, m)), "b": ((w, 0), (w, m)), "e": ((0, m), (0, h)), "c": ((w, m), (w, h))}
    out = []
    for s in SEGMENTS[n]:
        (x0, y0), (x1, y1) = ends[s]
        if y0 == y1:
            bar = [(x0 + gap, y0), (x0 + gap + half, y0 - half), (x1 - gap - half, y0 - half), (x1 - gap, y0), (x1 - gap - half, y0 + half), (x0 + gap + half, y0 + half)]
        else:
            bar = [(x0, y0 + gap), (x0 + half, y0 + gap + half), (x0 + half, y1 - gap - half), (x0, y1 - gap), (x0 - half, y1 - gap - half), (x0 - half, y0 + gap + half)]
        out.append([(x + u + (h - v) * slant, y + v) for u, v in bar])
    return out


def block_digit(n, x, y, w, h, t):
    """Seven bars that touch, with square corners."""
    half = t / 2
    m = h / 2
    boxes = {"a": (0, 0, w, 0), "g": (0, m, w, m), "d": (0, h, w, h), "f": (0, 0, 0, m), "b": (w, 0, w, m), "e": (0, m, 0, h), "c": (w, m, w, h)}
    return [rect(x + a - half, y + b - half, x + c + half, y + d + half, 0.35) for a, b, c, d in (boxes[s] for s in SEGMENTS[n])]


class Pieces:
    """The sheet of small pieces: cells of 16x16 units, eight in a row.

    rows 0-1: digits 0-9; row 2: gears 1-7 (as large as their cell on the gauge, from its corner); row 3: MT, AT (16x8 each), the lamp (8x8 of light in
    the middle of 16x16); row 4: the needle (64x8), the boost needle (32x8); row 5: km/h by day, by night, mph by day, by night (32x8 each)."""

    def __init__(self, ink, ghost=0, slant=0.0, thick=1.9, blocks=False):
        self.p = Picture(128, 88)
        self.ink = ink
        self.shape = (lambda n, x, y, w, h, t: block_digit(n, x, y, w, h, t)) if blocks else (lambda n, x, y, w, h, t: digit(n, x, y, w, h, t, slant))
        self.lean = slant
        for n in range(10):
            x, y = n % 8 * 16, n // 8 * 16
            place = x + 3.9 + thick / 2 - 0.9, y + 1.2 + thick / 2, 8.4 - thick - slant * 12, 13.6 - thick, thick
            if ghost:
                self.p.fill(ink[:3] + (ghost,), self.shape(8, *place))
            self.p.fill(ink, self.shape(n, *place))

    def gears(self, ink=None, cell=16, tall=13.6, wide=8.4, thick=1.9, left=3.0, top=1.2, ghost=0):
        ink = ink or self.ink
        for n in range(1, 8):
            x, y = (n - 1) * 16, 32
            place = x + left + thick / 2, y + top + thick / 2, wide - thick - self.lean * tall, tall - thick, thick
            if ghost:
                self.p.fill(ink[:3] + (ghost,), self.shape(8, *place))
            self.p.fill(ink, self.shape(n, *place))
        self.cell = cell

    def shift(self, ink, font="saira-600", slant=0.0):
        for k, words in enumerate(("MT", "AT")):
            self.p.fill(ink, Text(words, k * 16 + 7.4, 52, 5.6, font, fill=11.6, slant=slant))

    def lamp(self, colour, r=2.4):
        c = 40, 56
        for k in range(10):
            self.p.fill(colour + (22,), disc(c, r + (10 - k) * 0.42), erase=False)
        self.p.fill([(c[1] - r, tuple(min(255, v + 90) for v in colour)), (c[1] + r, colour)], disc(c, r))

    def needle(self, colour, tip, hub, tail=None, w=(0.7, 1.7), cap=None, edge=None, glow=None):
        """hub: the pivot in the 64x8 piece; tail: how far behind it the needle goes on."""
        c = hub[0], 64 + hub[1]
        end = c[0] + (tail or 0), c[1]
        if edge:
            self.p.fill(edge, line((tip, c[1]), end, w[0] + 0.9, w[1] + 0.9))
        self.p.fill(colour, line((tip + 0.3, c[1]), end, *w))
        if cap:
            self.p.fill(cap[0], disc(c, cap[1]))
            self.p.fill(cap[2], disc(c, cap[1] * 0.55))

    def boost(self, colour, hub, tip=0.6, w=(0.5, 1.1), cap=1.7, dark=None):
        c = 64 + hub[0], 64 + hub[1]
        self.p.fill(colour, [line((64 + tip, c[1]), c, *w), disc(c, cap)])
        if dark:
            self.p.fill(dark, disc(c, cap * 0.45))

    def unit(self, day, night, font, box=(26, 6), capitals=False, slant=0.0, bold=0.0):
        """box: the letters' width (km/h) and their capitals' height, against the piece's right bottom corner, one unit in."""
        for k, words in enumerate(("km/h", "km/h", "mph", "mph")):
            wide = box[0] * (1 if k < 2 else 0.86)
            words = words.upper() if capitals else words
            foot = 1 if capitals else 2
            self.p.fill(day if k % 2 == 0 else night, Text(words, k * 32 + 31 - wide / 2, 88 - foot - box[1] / 2, box[1], font, fill=wide, slant=slant, bold=bold))


AGE = ([(61.4, 39.2), (64.5, 38.2), (68.7, 36.6), (68.2, 37.6), (67.5, 39.3)], (0.35, 1.0, 0.5)), \
      ([(39.0, 53.6), (44.0, 52.0), (47.5, 49.4), (49.8, 47.4), (53.5, 45.6)], (0.35, 1.1, 0.9)), \
      ([(48.4, 45.7), (52.0, 45.3), (58.0, 43.3), (65.7, 40.7)], (0.5, 1.2, 1.1)), \
      ([(65.6, 40.7), (64.4, 43.0), (62.7, 45.5), (62.3, 47.4), (63.6, 47.9), (66.0, 45.6)], (1.2, 1.0, 0.5)), \
      ([(71.8, 43.4), (69.6, 42.7), (67.4, 43.8), (66.6, 45.6), (68.0, 46.2), (70.6, 45.2), (71.8, 43.4)], (0.9, 1.1, 0.8)), \
      ([(71.8, 43.4), (70.4, 46.4), (68.9, 49.8), (66.2, 52.0), (63.0, 53.5), (61.6, 52.4), (62.4, 50.4), (66.0, 48.6), (70.0, 46.9), (75.6, 46.2)], (1.0, 1.0, 0.7, 0.8)), \
      ([(75.6, 46.0), (78.8, 45.4), (79.8, 44.0), (78.0, 43.2), (75.6, 44.6), (75.4, 46.6), (77.4, 47.6), (80.0, 46.9), (82.0, 45.4)], (0.6, 1.0, 0.7)), \
      ([(46.8, 51.4), (54.0, 50.2), (66.0, 49.2), (80.0, 49.3), (90.0, 50.6)], (0.6, 1.0, 1.0, 0.25))


def signature(dx=0.0, dy=0.0):
    return [brush([(x + dx, y + dy) for x, y in points], widths) for points, widths in AGE]


# ------------------------------------------------------------------------------------------------ the gauges

def fiera(g):
    c = 64, 69.5
    d = Dial(c, -51, 179, 9 + g, slow=True)
    red = (7.5, 8.5)[g]

    def body(grow):
        return [disc(c, 56 + grow), rect(64, 94 - grow, 119.6 + grow, 125.5 + grow, (0, 1 + grow, 1 + grow, 0))]

    def face(night):
        p, ink = Picture(128, 128), (255, 149, 0) if night else (240, 240, 240)
        p.fill((0, 0, 0, 77), body(1.7))
        p.fill((206, 44, 20), body(0), without=body(-1.0))
        p.fill(ink + (190,), d.arc(53.0, 53.6, 0, d.top))
        p.fill(ink, [d.arc(49.6, 51.0, 0, d.top), d.ticks(51.0, 53.0, 0.45, 0.25, but=4), d.ticks(47.0, 53.6, 1.0, 1)])
        numbers = [t for _, t in d.numbers(41.8, 5.6, "michroma-400", 0, d.top, wide=0.95, bold=0.22)]
        numbers[-1].x -= 1.8 * g                                    # 10 is wider: off its mark
        p.fill(ink, numbers)
        p.fill((200, 50, 22), d.arc(8.5, 35, red, d.top))
        p.fill(ink, [Text.boxed("x1000", (54.5, 82.2, 76.5, 86), "michroma-400", bold=0.12), Text.boxed("r/min", (56.5, 87.7, 72.8, 90.6), "michroma-400", bold=0.1)])
        for box in ((57.1, 40, 71.9, 60), (39.1, 51.0 if g else 50.2, 57.6, 60), (57.1, 100, 93.9, 120)):
            frame(p, box, 1.4, [(box[1], (62, 28, 24)), (box[3], (84, 41, 35))], (0, 0, 0))
        p.fill((0, 0, 0), disc((64, 36), 2.2))
        p.fill((79, 38, 33), disc((64, 36), 1.4))
        return p

    s = Pieces((232, 14, 8), ghost=22, slant=0.09)
    s.gears(ghost=22)
    s.shift((250, 52, 20))
    s.lamp((248, 62, 24), 1.4)
    s.needle((240, 200, 24), 1, (52, 4), 7, w=(0.8, 2.6), cap=((74, 74, 70), 3.5, (104, 104, 100)))
    s.boost((200, 30, 30), (30, 4))
    s.unit((240, 240, 240), (255, 149, 0), "michroma-400", (18, 4.8), True, bold=0.12)
    return face, s, dict(dial=d, needle=(*c, 52, 4), lamp=(60, 32), digits=(58, 102), shift=((40, 51.4),) * 2, gears=[(57, 42)] * 7, unit=(84.4, 112.4), red=red)


def prophetie(g):
    c = 64, 69
    d = Dial(c, 4 - 3 * g, 204, 8 + g)
    red = (6.25, 7.5)[g]
    hub, r = (64, 72), 29.5
    marks = (((1, -33), (0, -90), (-1, -146)), ((1.5, -33), (1, -61.5), (0.5, -90), (0, -118), (-1, -146)))[g]

    def face(night):
        p = Picture(128, 128)
        ink, glass, wood = ((255, 178, 0), (0, 0, 0, 89), (44, 44, 45)) if night else ((14, 14, 15), (237, 237, 238, 89), (60, 60, 61))
        inside = [(hub[0], hub[1])] + [at(hub, r, -147.5 + k * 115 / 40) for k in range(41)]
        hood = [(64, 68.4), (113, 97.8), (114.6, 101), (114.9, 126.9), (13.1, 126.9), (13.4, 101), (15, 97.8)]
        p.fill(glass, disc(c, 57.5), without=[hood])
        p.fill(wood, [hood], without=[inside])
        p.fill(glass, [inside])
        p.fill((196, 10, 6), d.arc(52, 56, red, d.top))
        p.fill(ink, [d.ticks(52.2, 56, 0.5, 0.1, but=5), d.ticks(50, 56, 0.7, 0.5, but=2), d.ticks(48, 56, 0.95, 1)])
        p.fill(ink, [t for _, t in d.numbers(42.8, 7.4 - 0.4 * g, "barlow-semi-condensed-500", 0, d.top)])
        p.fill(ink, signature())
        p.fill(ink, Text.boxed("x1000 RPM", (47, 58.2, 80, 63), "barlow-semi-condensed-500", bold=0.1))
        p.fill(ink, [ring(hub, 17.5, 18.1, -145, -35), Text.boxed("BOOST", (57, 77.6, 71.6, 81), "saira-600"), Text.boxed("x100kPa", (57.8, 82.6, 71, 84.6), "saira-500")])
        for value, a in marks:
            x, y = at(hub, 22.5, a)
            p.fill(ink, [tick(hub, r - 3.4, r - 0.2, a, 0.8), Text(f"{value:g}", x, y, 3.8, "barlow-semi-condensed-500", bold=0.1)])
        for box in ((20.4, 103.6, 35.8, 124.8), (38.4, 113.6, 55.6, 123.4), (59.2, 102.8, 108.6, 124.8)):
            frame(p, box, 1.4, [(box[1], (122, 143, 136)), (box[1] + 3, (138, 159, 152)), (box[3], (146, 167, 160))], (26, 25, 26))
        p.fill((30, 28, 29), disc((47, 108), 3.1))
        return p

    s = Pieces((12, 12, 12), ghost=20)
    s.gears(ghost=20)
    s.shift((30, 28, 29))
    s.lamp((250, 150, 50))
    s.needle((244, 112, 24), 1, (51, 3), 8, w=(0.8, 1.5), edge=(60, 36, 20, 150))
    s.p.fill((38, 38, 38), rect(43.5, 64.6, 61.5, 69.4, 2.3))
    s.p.fill((244, 112, 24), rect(43.5, 66.4, 58, 67.6, 0.6))
    s.boost((244, 112, 24), (30, 4), 3, cap=0.9)
    s.unit((24, 22, 23), (24, 22, 23), "barlow-500", (16.2, 5.4), bold=0.1)
    return face, s, dict(dial=d, needle=(*c, 51, 3), lamp=(43, 104), digits=(57, 106), shift=((39, 115),) * 2, gears=[(20, 106)] * 7, unit=(76, 115.4), red=red,
                         boost=(*hub, 30, 4, -146, -33))


def abeille(g):
    c = (75.5, 70)
    d = Dial(c, -5 - 4 * g, 219, (8, 9.5)[g])
    red = (6.8, 7.8)[g]
    hub = 20, 108
    marks = ((("-1.0", -90, (18.4, 118)), ("0", 0, (9.4, 108)), ("0.5", 90, (20.4, 97.9)), ("1.0", 180, (29.2, 108))),
             (("-1.0", -90, (18.4, 118)), ("0", 0, (9.4, 108)), ("1.0", 115, (23.4, 99.4)), ("2.0", 205, (28, 112.2))))[g]

    def face(night):
        p = Picture(128, 128)
        ink, glass, wood = ((63, 175, 254), (0, 0, 0, 89), (44, 44, 45)) if night else ((34, 34, 35), (237, 237, 237, 89), (60, 60, 61))
        hood = curve([(70.5, 74), (75.5, 71.6), (80.5, 74)], 8) + [(110, 102.6), (113, 107.5), (113, 126.9), (37, 126.9), (37, 107.5), (40.5, 102.6)]
        small = [disc(hub, 17), rect(20, 91, 40, 125)]
        p.fill(glass, [disc(c, 49), small], without=[hood])
        p.fill(wood, [hood])
        p.fill((238, 38, 0) if night else (208, 48, 22), d.arc(45, 47.4, red, d.top))
        p.fill(ink, [d.ticks(43.6, 48, 0.45, 0.1, but=5), d.ticks(42.4, 48, 0.65, 0.5, but=2), d.ticks(41, 48, 0.9, 1)])
        p.fill(ink, [t for _, t in d.numbers(36.8, 6, "barlow-500", 0, int(d.top), bold=0.06)])
        p.fill(ink, signature(10.4, 6))
        p.fill(ink, Text.boxed("x1000RPM", (59.5, 61.8, 89, 65.6), "barlow-500", bold=0.1))
        p.fill(ink, ring(hub, 15.0, 15.7, -90, marks[-1][1]), without=[hood])
        for words, a, (x, y) in marks:
            p.fill(ink, [tick(hub, 12.8, 15.7, a, 0.8), Text(words, x, y, 3.8, "barlow-500", bold=0.08)], without=[hood])
        p.fill(ink, [tick(hub, 13.8, 15.7, a, 0.6) for a in ((45, 135) if not g else (45, 160))])
        p.fill(ink, [Text.boxed("BOOST", (15, 102.4, 25.6, 104.9), "saira-600"), Text.boxed("x100kPa", (24, 122.4, 34.6, 124.1), "saira-500")])
        for box in ((67.2, 78.2, 82.8, 95.6), (67.2, 95.0, 82.8, 104.8), (44.3, 106.2, 106.7, 123.8)):
            frame(p, box, 0.5, [(box[1], (78, 122, 97)), (box[1] + 3, (92, 139, 111)), (box[3], (100, 148, 120))], (30, 28, 30))
        p.fill((24, 22, 23), disc((87, 88), 2.2))
        p.fill((52, 22, 18), disc((87, 88), 1.2))
        return p

    s = Pieces((8, 8, 8), ghost=20)
    s.gears(ghost=20)
    s.shift((30, 28, 29))
    s.lamp((40, 140, 245), 1.6)
    s.needle((246, 110, 32), 4, (50, 3), 6, w=(0.8, 1.4), edge=(60, 36, 20, 150))
    s.p.fill((38, 38, 38), rect(41, 64.6, 58.5, 69.4, 2.3))
    s.p.fill((246, 110, 32), rect(41, 66.4, 55, 67.6, 0.6))
    s.boost((246, 110, 32), (13, 3), 0.6, w=(0.5, 0.9), cap=1.5)
    s.unit((10, 10, 10), (10, 10, 10), "barlow-500", (17.4, 5.6), bold=0.1)
    return face, s, dict(dial=d, needle=(*c, 50, 3), lamp=(83, 84), digits=(53, 107), shift=((67, 96),) * 2, gears=[(67, 79)] * 7, unit=(74.6, 116), red=red,
                         boost=(*hub, 13, 3, -90, 180))


def raggio(g):
    c = 64, 69
    d = Dial(c, -65 - g, 159, (9.5, 11)[g])
    red = (8.3, 9.5)[g]

    def body(grow):
        return [disc(c, 57 + grow), rect(64, 69, 121 + grow, 126 + grow)]

    def face(night):
        p, ink = Picture(128, 128), (242, 115, 0) if night else (208, 40, 16)
        p.fill((6, 8, 3, 104), body(-2.6))
        p.fill([(12, (38, 40, 36)), (40, (66, 68, 58)), (69, (100, 100, 88)), (100, (122, 122, 108)), (118, (176, 176, 166)), (126, (222, 222, 214))], body(0), without=[body(-2.8)])
        p.fill((14, 14, 12, 150), body(-2.8), without=[body(-3.3)])
        p.fill(ink, [ring(c, 40.0, 40.7, -91, 213), ring(c, 37.0, 37.7, -91, 214.5), ring(c, 15.8, 16.5)])
        p.fill(ink, [d.ticks(37.4, 43.6, 0.75, 1), d.ticks(37.4, 40.4, 0.65, 0.5, but=2)])
        p.fill(ink, [t for _, t in d.numbers(48.6, 5.6, "oxanium-500", 0, int(d.top), turned=True, times=10, wide=1.22, bold=0.12)])
        p.fill((200, 38, 15), d.arc(37.2, 40.5, red, (9.5, 11)[g]))
        dots = [disc((x + (y % 2), y + 0.0), 0.48) for y in range(36, 66) for x in range(64, 104, 2)]
        p.fill((200, 38, 15), dots, within=d.arc(17.4, 36.6, red, (9.5, 11)[g]))
        p.fill(ink, Text.boxed("x100rpm", (49.4, 86.9, 82, 90.2), "oxanium-500", bold=0.12))
        dark = [(40, (40, 0, 12)), (120, (60, 0, 17))]
        frame(p, (56, 40, 72.6, 47), 0.6, dark, (36, 36, 31), 0.8)
        p.fill((36, 36, 31), disc((51, 44), 1.9))
        p.fill((52, 0, 15), disc((51, 44), 1.1))
        frame(p, (104.8, 70.2, 118.2, 90.4), 0.3, dark, ink)
        p.fill(ink, [rect(67, 91.1, 118.2, 113.5, 0.3), rect(97, 100, 118.2, 119.6, 0.3)])
        p.fill(dark, [rect(67.7, 91.8, 117.5, 112.8), rect(97.7, 100, 117.5, 118.9)])
        return p

    s = Pieces((214, 38, 14), ghost=46)
    s.gears(ghost=46)
    s.shift((214, 38, 14), "oxanium-500")
    s.lamp((243, 24, 24), 1.3)
    s.needle((255, 86, 4), 2.6, (51, 4), 9, w=(1.3, 1.6), edge=(104, 40, 10, 150))
    s.p.fill((70, 34, 20, 110), rect(40, 64.6, 61.5, 71.4, 1))
    s.p.fill((255, 86, 4), [rect(47.4, 67, 53.4, 69, 0.5), rect(55, 67, 60, 69, 0.5)])
    s.boost((200, 30, 30), (30, 4))
    s.unit((208, 40, 16), (242, 115, 0), "oxanium-500", (16.6, 4.4), bold=0.12)
    return face, s, dict(dial=d, needle=(*c, 51, 4), lamp=(47, 40), digits=(72, 94), shift=((57, 39.4),) * 2, gears=[(104, 72)] * 7, unit=(85, 112), red=red)


def bisonte(g):
    c = 54 + g * 0.5, 73
    d = Dial(c, -35 - g, 180, 10 + g, slow=True)
    red = (8.8, 9.6)[g]
    shell = disc((55 + g * 0.5, 73), 54)

    def face(night):
        p = Picture(128, 128)
        ink = (255, 238, 0) if night else (255, 255, 255)
        p.fill((1, 1, 1, 77), shell)
        p.fill(ink, d.arc(33.8, 34.8, 0, d.top))
        gaps = [(n + a, n + b) for n in range(d.top) for a, b in ((0, 0.3), (0.7, 1))]
        p.fill(ink, [d.arc(37.9, 38.7, a, b) for a, b in gaps])
        p.fill(ink, [disc(at(c, 38.3, d(n + 0.5)), 1.15) for n in range(d.top)])
        p.fill(ink, [d.ticks(34, 41, 1.0, 1)])
        p.fill(ink, [t for n, t in d.numbers(47, 6.2, "barlow-500", 0, d.top - (1 if not g else 2), bold=0.08) if n < 9 + g])
        for r in (8.4, 14.4, 20.8, 27.6, 41.6, 52):
            a, b = d(red) + (6 if r < 10 else 0), 179.5
            path = [at(c, r, a + (b - a) * k / 5) for k in range(6)]
            p.fill((204, 16, 18), brush(path, (0.5, 1.5, 1.3)))
        p.fill((224, 18, 20), [Text(str(n), *at(c, 46.6, a), 6, "barlow-500", bold=0.08) for n, a in ((9 + g, d(9 + g) - 1), (10 + g, 177))])
        p.fill(ink, Text.boxed("RPM x1000", (44.6, 53, 67.8, 55.9), "saira-500", bold=0.08))
        olive = [(75, (58, 56, 51)), (90, (48, 47, 43)), (127, (42, 41, 38))] if night else [(75, (84, 81, 72)), (90, (76, 73, 65)), (127, (66, 63, 56))]
        wing = [(54.8, 75), (127, 75)] + curve([(127, 75), (126.6, 84), (124.4, 94), (120.3, 102.4), (115.4, 109), (109, 113.6)]) + [(91, 113.6), (80, 127), (10, 127), (19.6, 113)]
        p.fill(olive, wing, within=[shell, [(84, 75), (128, 75), (128, 113.6), (84, 113.6)]], erase=True)
        black = [(80, (18, 15, 13)), (115, (30, 27, 24))]
        p.fill(black, [[(55.8, 80), (122, 80), (121.8, 86), (118.8, 91.8), (51.2, 91.8)], curve([(52.6, 95), (74, 95), (95.6, 95), (95, 101), (91, 109), (84, 114.8), (64, 114.8), (45.2, 114.8), (47, 104), (52.6, 95)], 1),
                       [(98, 96), (115.8, 96), (115.6, 99.6), (113.4, 103.8), (98, 103.8)], disc((44, 99), 3)])
        return p

    s = Pieces((166, 200, 146), ghost=22)
    s.shift((150, 186, 130))
    s.gears((166, 200, 146), 8, 6.4, 4.4, 1.15, 1.8, 0.8)
    s.lamp((243, 24, 24))
    s.needle((240, 240, 236), 16, (59, 4), 0, w=(0.8, 1.7), cap=((46, 45, 42), 3.7, (72, 70, 66)))
    s.boost((200, 30, 30), (30, 4))
    s.unit((255, 255, 255), (255, 255, 255), "saira-600", (17, 4.7), True)
    return face, s, dict(dial=d, needle=(*c, 59, 4), lamp=(40, 95), digits=(51, 97), shift=((99, 96),) * 2, gears=[(55 + 11 * k, 82) for k in range(6)] + [(110, 82)], unit=(77.6, 105.4), red=red)


def eo(g):
    c = 67.5, 94.5
    d = Dial(c, 20 - g, 180, (8.5, 9)[g])
    red = (6.6, 7.2)[g]
    hub = 49.6, 80
    marks = ((("0.5", 45, (42.6, 74)), ("1.0", 135, (57.4, 74)), ("0", -45, (43, 86.6)), ("-1.0", -135, (55.6, 85.8))),
             (("1.0", 62, (45.6, 72)), ("2.0", 156, (56.8, 77)), ("0", -45, (43, 86)), ("-1.0", -135, (55.6, 85.4))))[g]

    def face(night):
        p = Picture(128, 128)
        ink, glass = ((243, 243, 243), (0, 0, 0, 89)) if night else ((18, 18, 18), (183, 183, 185, 89))
        case = [(11, 94.5)] + [at(c, 56.6, k * 2) for k in range(91)] + curve([(124.1, 94.5), (123.6, 104), (121, 114), (117.6, 121), (113.4, 126.9)], 8) + [(11, 126.9)]
        box = rect(3, 98.1, 69, 126.9, (7, 0.8, 0.8, 10))
        p.fill(glass, case, without=[box])
        p.fill([(98, (66, 65, 66)), (104, (46, 45, 46)), (122, (50, 49, 50)), (127, (96, 95, 96))], box)
        p.fill([(99, (10, 9, 9)), (125, (26, 23, 23))], rect(5.4, 99.9, 67.2, 124.8, (6, 0.5, 0.5, 9)))
        hot = (200, 46, 6)
        whole = int(d.top)
        p.fill(ink, [d.ticks(52.6, 56, 0.8, 0.2, last=red - 0.1, but=5), d.ticks(50, 56, 1.0, 1, last=red - 0.1)])
        p.fill(hot, [d.ticks(52.6, 56, 0.8, 0.2, first=round(red, 1), but=5), d.ticks(50, 56, 1.0, 1, first=int(red) + 1), d.arc(49.4, 50.6, red, d.top)])
        numbers = list(d.numbers(44.6, 6, "saira-600", 0, whole, wide=1.05, slant=0.12))
        p.fill(ink, [t for n, t in numbers if n < 7 + g])
        p.fill(hot, [t for n, t in numbers if n >= 7 + g])
        p.fill([(62, (150, 150, 150)), (97, (96, 95, 96))], disc(hub, 16.7))
        p.fill([(64, (206, 206, 206)), (96, (232, 232, 232))], disc(hub, 15.8))
        p.fill((70, 69, 70), ring(hub, 14.4, 14.9, -135, marks[1][1]))
        p.fill((20, 20, 20), [[tick(hub, 11.8, 14.9, a, 0.8), Text(words, x, y, 3.6, "saira-600")] for words, a, (x, y) in marks])
        p.fill((70, 69, 70), [tick(hub, 13, 14.9, a, 0.6) for a in ((0, 90) if not g else (8, 109))])
        p.fill([(58, (12, 11, 11)), (125, (22, 19, 19))], rect(74, 58, 88.8, 125, 6.5))
        p.fill(ink, Text.boxed("RPM x1000", (90, 99.2, 121, 103.8), "saira-600"))
        p.fill((46, 45, 46), rect(93, 105.2, 111.6, 124.9, 0.6))
        p.fill((96, 95, 96), rect(93, 114.6, 111.6, 115.4))
        p.fill((14, 12, 12), [rect(93.8, 106, 110.8, 114, 0.3), rect(93.8, 116, 110.8, 124.1, 0.3)])
        p.fill((14, 12, 12), rect(98, 84.2, 104, 90.2, 1.2))
        p.fill((72, 36, 30), rect(99, 85.2, 103, 89.2, 0.7))
        return p

    s = Pieces((252, 138, 12), ghost=26, slant=0.1)
    s.gears((252, 170, 24), 16, 10.4, 8.6, 1.7, 3.2, 2.8)
    s.shift((250, 150, 14), slant=0.14)
    s.lamp((250, 160, 24))
    s.needle((214, 28, 32), 6, (60, 4), 0, w=(0.6, 2.2), cap=((84, 82, 82), 3.6, (112, 110, 110)))
    s.boost((206, 28, 32), (13, 3), 0.6, w=(0.5, 0.9), cap=1.8, dark=(90, 20, 22))
    s.unit((252, 138, 12), (252, 138, 12), "saira-600", (17.6, 5.6), slant=0.2)
    return face, s, dict(dial=d, needle=(*c, 60, 4), lamp=(97, 83), digits=(9, 104), shift=((95, 106), (95, 116)), gears=[(74, 111 - 11 * k) for k in range(6)] + [(74, 56)], unit=(35.4, 114.4), red=red,
                         boost=(*hub, 13, 3, -135, marks[1][1]))


# ------------------------------------------------------------------------------------------------ with bars in place of a needle

class Bars:
    """edges: the lines between the bars, each (outer, inner). first: the bars lit at 1000, each: more of them per thousand, top: where they end."""

    def __init__(self, edges, first, each, top, red, slow):
        self.edges, self.first, self.each, self.top, self.red, self.slow = edges, first, each, top, red, slow


def bayonet(g):
    n, pitch, left = ((25, 5, 2), (31, 4, 3))[g]
    warm = (18, 24)[g]
    ones = ((14, 20), (11.5, 16))[g]                                # where 1 stands, and how far it is from there to 2
    top = (6.5, 8)[g]

    def place(t):
        return ones[0] + (t - 1) * ones[1] if t >= 1 else 3.5 + (ones[0] - 3.5) * t

    rows = ((67, 69, 78.4, 79.6), (70, 74, 80.6, 82.4), (75, 84.9, 83.6, 87.6), (86, 90, 88.6, 90.8), (91, 93, 91.8, 93))
    flat = (9, 11)[g]

    def column(k):
        far = max(0.0, 1 - k / flat)
        x = left + k * pitch
        return [rect(x, a + (c - a) * far, x + pitch - 1, b + (e - b) * far, 0.25) for a, b, c, e in rows]

    def bars(night):
        p = Picture(128, 128)
        p.fill((189, 234, 245) if night else (68, 181, 220), [column(k) for k in range(warm)])
        p.fill((255, 36, 17) if night else (224, 8, 8), [column(k) for k in range(warm, n)])
        return p

    def face(night):
        p, ink = Picture(128, 128), (189, 234, 245) if night else (68, 181, 220)
        p.fill((0, 0, 0, 77), [[(1, 75.6), (45, 64), (126, 64), (127, 65), (127, 126), (126, 126.9), (2, 126.9), (1, 126)]])
        p.fill((0, 0, 40, 105), [column(k) for k in range(warm)])
        p.fill((64, 0, 8, 120), [column(k) for k in range(warm, n)])
        p.fill(ink, [rect(3, 104.9, 124, 105.8)] + [rect(place(t) - 0.45, 101.8, place(t) + 0.45, 105) for t in range(int(top) + 1)])
        p.fill(ink, [rect(place(t + 0.5) - 0.4, 103, place(t + 0.5) + 0.4, 105) for t in range(1, int(top + 0.5))])
        p.fill(ink, [Text(str(t), min(place(t), 123.6), 98, 6, "saira-500", wide=0.9, bold=0.06) for t in range(int(top) + 1)])
        p.fill(ink, Text.boxed("x1000rpm", (8, 120.4, 33, 123.9), "saira-500", bold=0.06))
        for box in ((40, 108.2, 77, 126), (97, 107.2, 111.8, 124.6)):
            frame(p, box, 1.2, [(box[1], (6, 2, 38)), (box[3], (14, 6, 66))], (12, 10, 18))
        p.fill((12, 10, 18), disc((118.4, 111.4), 3.5))
        p.fill((14, 6, 66), disc((118.4, 111.4), 2.5))
        return p

    s = Pieces((112, 212, 238), ghost=22, slant=0.07)
    s.gears(ghost=22)
    s.shift((112, 212, 238))
    s.lamp((56, 58, 245), 2.6)
    s.needle((214, 28, 32), 6, (60, 4))
    s.boost((200, 30, 30), (30, 4))
    s.unit((68, 181, 220), (189, 234, 245), "saira-500", (17, 6), bold=0.06)
    edges = [((left + k * pitch - 0.5, 63), (left + k * pitch - 0.5, 94)) for k in range(n + 1)]
    b = Bars(edges, (ones[0] - left) / pitch, ones[1] / pitch, top, warm, True)
    return face, s, dict(bars=b, art=bars, lamp=(114.4, 107.4), digits=(40, 109), shift=((111.4, 116),) * 2, gears=[(97, 109)] * 7, unit=(64.4, 117), red=1 + (warm - b.first) / b.each)


def esperanza(g):
    c = 64, 74
    d = Dial(c, -90 + 270 / (8 + g), 180, 8 + g)
    count, warm = ((80, 70), (90, 80))[g]
    inner, outer = 35, 44

    def bars(night):
        p = Picture(128, 128)
        p.fill((60, 212, 176) if night else (248, 136, 8), ring(c, inner, outer, -90, d(warm / 10)))
        p.fill((230, 10, 8) if night else (212, 14, 18), ring(c, inner, outer, d(warm / 10), 180))
        return p

    def face(night):
        p, ink = Picture(128, 128), (240, 240, 240)
        holes = [ring(c, 34.2, 45), disc(c, 20.2), disc((19, 115), 9.2), disc((110.6, 115.2), 7.6), disc((116.9, 80.9), 2.4)]
        plate = [rect(6.8, 74, 121.8, 126.9, 2.4), disc(c, 51)]
        p.fill((0, 0, 0, 77), [holes])
        p.fill([(23, (92, 94, 96)), (74, (85, 87, 89)), (127, (74, 76, 78))], plate, without=[holes])
        p.fill((0, 0, 0, 130), ring(c, inner, outer, -90, 180))
        p.fill((14, 14, 15), [ring(c, 44.9, 45.7), ring(c, 33.6, 34.3), ring(c, 20.2, 20.6), ring((19, 115), 9.1, 9.5), ring((110.6, 115.2), 7.5, 7.9)])
        p.fill((52, 53, 54), ring(c, 48.3, 48.8))
        p.fill((26, 26, 27), d.ticks(45.6, 49, 0.8, 1))
        for n, t in d.numbers(28.6, 5.6, "michroma-400", 0, d.top, wide=0.95, bold=0.16):
            p.fill((232, 16, 20) if n >= warm / 10 else ink, t)
        for k, (letter, a) in enumerate(zip("x1000r/min", (-101, -107.5, -114.5, -122.5, -130.5, -141, -148, -156, -164.5, -171.5))):
            x, y = at(c, 39.5, a)
            p.fill((205, 206, 208), Text(letter, x, y, 4, "saira-600", a + 90))
        return p

    s = Pieces((240, 240, 240), thick=2.1, blocks=True)
    s.gears(thick=2.1)
    s.shift((236, 236, 236))
    s.lamp((243, 24, 24), 2.2)
    s.needle((214, 28, 32), 6, (60, 4))
    s.boost((200, 30, 30), (30, 4))
    s.unit((205, 206, 208), (205, 206, 208), "michroma-400", (20, 4), bold=0.1)
    edges = [(at(c, outer + 0.6, a), at(c, inner - 0.6, a)) for a in (-90 + 270 * k / count for k in range(count + 1))]
    b = Bars(edges, 10, 10, d.top, warm, False)
    return face, s, dict(bars=b, art=bars, lamp=(113, 77), digits=(46, 63), shift=((103.2, 111.2),) * 2, gears=[(11, 107)] * 7, unit=(43, 79), red=warm / 10)


def fatalita(g):
    outside = ([(14, 119.5), (15, 113.5), (24, 102.2), (36, 94), (48.5, 88.2), (62.4, 83.2), (75.5, 79.8), (89.4, 77.3), (103.6, 75.4), (117.4, 74), (130, 73.2)],
               [(14, 119.5), (15, 113.5), (23.2, 103), (34.4, 95.2), (45.8, 89.3), (58.7, 84.4), (71.3, 81), (84, 78), (96.6, 75.9), (109.4, 74.5), (122.3, 73.6)])[g]
    within = ([(30, 119.5), (31, 113.4), (36.2, 106.6), (44, 101.7), (54.7, 98), (66.5, 94.6), (79.2, 91.4), (92, 89), (105.6, 87.8), (117.4, 87.6), (128, 87.6)],
              [(30, 119.5), (31, 113.4), (35.6, 107), (42.6, 102.4), (52.6, 98.6), (63.5, 95.2), (75.4, 92.2), (87, 89.9), (98.2, 88.4), (109.4, 87.7), (122.3, 87.6)])[g]
    names = ([(10.3, 118.4), (12, 111.4), (20, 99.2), (33, 90.2), (45.4, 83.2), (60, 78), (73.9, 74), (88, 71.7), (102.8, 69.7), (117, 68.6)],
             [(10.3, 118.4), (12, 111.6), (20, 100.8), (31, 92), (42.6, 84.9), (56, 79.8), (69.8, 75.7), (83, 73.2), (96, 71.3), (108.8, 69.6), (120.6, 68.9)])[g]
    top, warm = ((9.5, 17), (10, 18))[g]

    def edge(t, inset=0.0):
        a, b = along(outside, t), along(within, t)
        return (a[0] + (b[0] - a[0]) * inset, a[1] + (b[1] - a[1]) * inset), b

    def block(t0, t1):
        ts = [t0 + (t1 - t0) * k / 4 for k in range(5)]
        pairs = [edge(t, 0.13) for t in ts]
        return [a for a, _ in pairs] + [b for _, b in reversed(pairs)]

    def blocks(k):
        t = k / 2
        near, far = (0.1, 0.035) if k % 2 == 0 else (0.035, 0.1)            # more room beside a thousand's line
        return [block(t + near, t + 0.5 - far)]

    def bars(night):
        p = Picture(128, 128)
        p.fill((255, 238, 0) if night else (255, 255, 255), [blocks(k) for k in range(warm)])
        p.fill((224, 24, 34), [blocks(k) for k in range(warm, round(top * 2))])
        return p

    def face(night):
        p, ink = Picture(128, 128), (255, 238, 0) if night else (255, 255, 255)
        shell = curve([(3, 116), (7.4, 106.6), (15.8, 95.6), (27, 86), (42.6, 77.2), (64.5, 70), (90.3, 65.6), (110, 64.2), (124, 64)], 10) + rect(120, 64, 126, 120.8, (0, 1.5, 1.5, 0))[1:-1] + \
            curve([(46, 120.8), (39, 122.6), (32, 126.2)], 6) + [(3, 126.2)]
        p.fill((0, 0, 0, 77), shell)
        dark = [(30, 121)] + curve([(31.4, 119.8), (32.4, 114.4), (37.6, 108.4), (48.6, 101.8), (63, 96), (80, 92), (98, 89.9), (112, 89), (124, 88.8)], 10) + [(124, 120), (31.4, 120)]
        olive = [(89, (56, 55, 51)), (120, (42, 41, 38))] if night else [(89, (74, 73, 64)), (120, (60, 59, 52))]
        p.fill(olive, dark[1:], erase=True)
        strip = curve([(33, 119), (34, 114.8), (39, 109.4), (49, 103.2), (63.2, 97.4), (80, 93.4), (98, 91.2), (112, 90.3), (122, 90)], 10) + \
            curve([(122, 97), (103, 97.6), (85, 99.6), (67, 103.7), (54.2, 108.9), (45.8, 114), (41.4, 119)], 10)
        black = [(90, (16, 14, 14)), (119, (28, 25, 25))]
        p.fill(black, [strip, rect(71.4, 103.4, 103.4, 118.2, 0.8), rect(104.8, 103.4, 122, 111, 0.8), disc((66.4, 112.4), 2.9)])
        p.fill((96, 96, 96, 90), [blocks(k) for k in range(warm)])
        p.fill((120, 20, 26, 130), [blocks(k) for k in range(warm, round(top * 2))])
        hot = (224, 24, 34)
        whole = int(top)
        cold = 9
        p.fill(ink, [line(*edge(n), 0.55) for n in range(whole + 1) if n < cold] + [disc(edge(n + 0.5, 0.05)[0], 0.55) for n in range(whole) if n + 0.5 < warm / 2])
        p.fill(hot, [line(*edge(n), 0.55) for n in range(cold, whole + 1)] + [disc(edge(n + 0.5, 0.05)[0], 0.55) for n in range(cold - 1, whole) if n + 0.5 >= warm / 2])
        letters = [(n, Text(str(n), x, y, 5.6, "saira-600", wide=0.95)) for n, (x, y) in enumerate(names)]
        p.fill(ink, [t for n, t in letters if n < cold])
        p.fill(hot, [t for n, t in letters if n >= cold])
        p.fill(ink, Text.boxed("RPM x1000", (4.9, 122, 31, 125), "saira-600"))
        return p

    s = Pieces((166, 200, 146), ghost=22)
    s.shift((150, 186, 130))
    s.gears((166, 200, 146), 8, 6.4, 4.4, 1.15, 1.8, 0.8)
    s.lamp((243, 24, 24), 2.2)
    s.needle((214, 28, 32), 6, (60, 4))
    s.boost((200, 30, 30), (30, 4))
    s.unit((255, 255, 255), (255, 255, 255), "saira-600", (16.6, 4.5), True)
    n = round(top * 2)
    edges = [edge(k / 2, 0) for k in range(n + 1)]
    places = ([(36, 110), (50, 101), (66, 95), (82, 92), (98, 90), (113, 90), (113, 90)], [(36, 110), (54, 99), (73, 94), (94, 91), (114, 89.6), (114, 89.6), (114, 89.6)])[g]
    return face, s, dict(bars=Bars(edges, 2, 2, top, warm, False), art=bars, lamp=(62.4, 108.4), digits=(69, 103), shift=((106, 103),) * 2, gears=places, unit=(90.4, 111.4), red=warm / 2)


ALL = dict(fiera=fiera, prophetie=prophetie, bayonet=bayonet, abeille=abeille, esperanza=esperanza, bisonte=bisonte, fatalita=fatalita, eo=eo, raggio=raggio)
