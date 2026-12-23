"""The gauges of Ridge Racer 2's eight secret cars, drawn again as those of gauges.py: the places are RR2's (rows 18 to 25 of its table)."""
from draw import Picture, Text, at, brush, curve, disc, line, rect, ring
from gauges import Bars, Dial, Pieces, frame, raggio


def oval(centre, a, b):
    return [(centre[0] + (x - centre[0]) * a, centre[1] + (y - centre[1]) * b) for x, y in disc(centre, 1)]


def angel(x, y, s):
    """A figure with its wings spread, a unit of it s wide, its middle at x, y."""
    def stroke(points, widths):
        return brush([(x + s * u, y + s * v) for u, v in points], [w * s for w in widths])
    wings = [stroke([(m * 1.2, -1), (m * 5, -5 + k), (m * (15 - 2.1 * k), -9 + 2.6 * k)], (1.6, 2.2, 0.5)) for m in (-1, 1) for k in range(5)]
    return [wings, stroke([(0, -4), (0, 2), (0, 12)], (3.4, 3.6, 0.6)), stroke([(0, 1), (-1.6, 6), (-3.4, 9)], (2, 1.6, 0.4)), stroke([(0, 1), (1.6, 6), (3.4, 9)], (2, 1.6, 0.4)),
            disc((x, y - 7.4 * s), 1.9 * s), ring((x, y - 11.2 * s), 1.7 * s, 2.3 * s)]


def devil(x, y, s):
    """A horned face with a pointed beard."""
    def path(points):
        return [(x + s * u, y + s * v) for u, v in curve(points, 8)]
    horns = [path([(m * 2.5, -4), (m * 7, -5.5), (m * 9, -12), (m * 10.5, -5), (m * 6.6, -0.5), (m * 2.5, -4)]) for m in (-1, 1)]
    face = path([(0, -4.6), (5.4, -3.4), (6.4, 1.5), (3.6, 6.4), (0, 12.5), (-3.6, 6.4), (-6.4, 1.5), (-5.4, -3.4), (0, -4.6)])
    eyes = [[(x + s * m * 1.1, y + s * 1.6), (x + s * m * 4.8, y - s * 0.6), (x + s * m * 3.6, y + s * 2.4)] for m in (-1, 1)]
    mouth = path([(-3, 4.6), (0, 6), (3, 4.6), (0, 7.6), (-3, 4.6)])
    return [horns, face], [eyes, mouth]


def emblem_lamp(s, colour, what, without=()):
    """The lamp as a figure: around the middle of its 16 x 16."""
    for k in range(8):
        s.p.fill(colour + (16,), disc((40, 56), 3.4 + k * 0.5))
    s.p.fill(colour, what, without=without)


def hijack():
    c = 64, 72
    d = Dial(c, 10, 180, 8.5, slow=True)

    def face(night):
        p, ink = Picture(128, 128), (255, 226, 200) if night else (14, 14, 15)
        steel = [(13, (246, 246, 246)), (40, (150, 150, 152)), (72, (96, 97, 100)), (104, (176, 177, 180)), (127, (120, 121, 124))]
        foot = rect(18, 106, 109, 126.4, 1.2)
        p.fill(steel, [disc(c, 59), foot])
        p.fill((36, 36, 38), disc(c, 55.4), without=[rect(0, 100, 128, 128)])
        p.fill([(17, (34, 34, 38, 235)), (90, (60, 60, 66, 235))] if night else [(17, (168, 172, 178, 235)), (90, (140, 144, 150, 235))], disc(c, 53.8), without=[rect(0, 88, 128, 128)], erase=True)
        panel = [(23.5, 88), (104.5, 88), (108.4, 92.6), (99, 108), (99, 117), (72.6, 117), (72.6, 126.4), (55.4, 126.4), (55.4, 117), (29, 117), (29, 108), (19.6, 92.6)]
        p.fill([(88, (255, 128, 62)), (117, (236, 82, 26))], panel, erase=True)
        p.fill((236, 62, 12), d.arc(47.4, 50.6, 7.1, d.top))
        p.fill(ink, [d.ticks(47.4, 52, 0.6, 0.5, but=2), d.ticks(46.4, 52, 1.1, 1)])
        p.fill(ink, [t for _, t in d.numbers(39.6, 5.6, "saira-600", 0, 8, times=10, slant=0.16)])
        dots = [disc((x + (y % 2), y), 0.42) for y in range(48, 74) for x in range(72, 102, 2)]
        p.fill((236, 62, 12, 150), dots, within=d.arc(12, 32, 7.1, d.top))
        p.fill(ink, [Text.boxed("DANVER", (49, 49.6, 79, 54), "michroma-400", bold=0.2), Text.boxed("x100r/min", (77, 74, 108, 78), "saira-600")])
        p.fill((30, 28, 28), disc((64, 45), 2))
        return p

    s = Pieces((14, 12, 12), ghost=20, slant=0.08)
    s.gears(ghost=20)
    for k, words in enumerate(("MT", "AT")):
        s.p.fill((16, 14, 14), rect(k * 16 + 0.6, 48.4, k * 16 + 15.4, 55.6, 1.6), without=[Text(words, k * 16 + 8, 52, 4.6, "michroma-400", fill=10.4, bold=0.12)])
    s.lamp((248, 40, 24), 1.7)
    s.needle((255, 60, 14), 4, (52, 4), 9.4, w=(1.3, 2.0), edge=(70, 20, 10, 150), cap=((150, 152, 156), 3.9, (92, 94, 98)))
    s.p.fill((250, 250, 250), line((44, 68), (47.6, 68), 1.9, 2.0))
    s.unit((14, 12, 12), (14, 12, 12), "michroma-400", (19, 4.6), bold=0.12)
    return face, s, dict(dial=d, needle=(*c, 52, 4), lamp=(60, 41), digits=(34, 90), shift=((33, 107.6),) * 2, gears=[(56, 109)] * 7, unit=(70, 95), red=7.1)


def wild_gang():
    c = 64.5, 158
    d = Dial(c, 65, 120, 12)
    middle = 64.2, 94.6
    gears = [(35.6, 104), (43.6, 99), (53.4, 96.4), (64, 95.6), (74.6, 96.4), (84.4, 99), (92.4, 104)]

    def face(night):
        p, ink = Picture(128, 128), (232, 240, 248) if night else (16, 16, 18)
        steel = [(62, (214, 216, 220)), (80, (120, 122, 126)), (98, (74, 76, 80)), (112, (56, 58, 62)), (127, (150, 152, 156))]
        shell, glass = oval(middle, 61, 32.4), oval(middle, 57, 28.8)
        dome = [ring(c, 0, 67.4)]
        p.fill(steel, shell)
        p.fill([(64, (30, 40, 58)), (98, (48, 60, 84))] if night else [(64, (176, 184, 200)), (98, (150, 160, 180))], [rect(0, 60, 128, 97)], within=[glass], without=dome, erase=True)
        p.fill((92, 14, 10), rect(0, 100, 34, 128), within=[glass], without=dome)
        p.fill([(100, (92, 192, 236)), (118, (40, 130, 190))], rect(94, 100, 128, 128), within=[glass], without=dome)
        p.fill((66, 68, 72), dome, within=[glass])
        p.fill((8, 8, 12), oval((64, 113), 37.4, 22.6), within=[glass])
        p.fill([(103, (70, 186, 236)), (124, (36, 140, 200))], oval((64, 118.6), 34.6, 17.4), within=[oval(middle, 57, 29.4)])
        p.fill((236, 84, 24), d.arc(87.6, 90, 9, 12))
        p.fill(ink, [d.ticks(70, 73.4, 0.4, 0.25, but=4), d.ticks(69, 74.4, 0.8, 1)])
        p.fill(ink, [t for _, t in d.numbers(80, 5.8, "barlow-semi-condensed-500", 0, 12, bold=0.12, wide=0.92)])
        p.fill((58, 150, 206), [Text(str(k + 1), x, y, 5, "barlow-500", bold=0.12) for k, (x, y) in enumerate(gears)])
        return p

    s = Pieces((8, 10, 16), ghost=18, slant=0.08)
    for k in range(7):
        s.p.fill([(35, (255, 176, 70)), (45, (244, 110, 10))], disc((k * 16 + 8, 40), 4.1))
        s.p.fill((10, 8, 8), Text(str(k + 1), k * 16 + 8, 40, 5, "barlow-500", bold=0.16))
    s.cell = 16
    s.shift((10, 12, 20), "saira-600")
    for k in range(8):
        s.p.fill((255, 96, 30, 26), disc((40, 56), 7.6 - k * 0.6))
    s.p.fill([(52, (255, 238, 120)), (60, (255, 110, 30))], [(34.6, 52.4), (45.4, 52.4), (42.4, 60)])
    s.p.fill((255, 100, 14), [(0.8, 65.4), (0.8, 70.6), (10.4, 68.6), (22, 68.4), (22, 67.6), (10.4, 67.4)])    # its pivot is far under the gauge
    s.boost((200, 30, 30), (30, 4))
    s.unit((8, 10, 16), (8, 10, 16), "saira-600", (15, 4.4), bold=0.08)
    return face, s, dict(dial=d, needle=(*c, 91.6, 4), lamp=(16, 101), digits=(44, 102.6), shift=((96.4, 101.6),) * 2, gears=[(x - 8, y - 8) for x, y in gears], unit=(52.6, 115.8), red=9)


def angelus():
    c = 65, 77
    d = Dial(c, -45, 167, 14)

    def face(night):
        p, ink = Picture(128, 128), (255, 216, 60) if night else (246, 247, 250)
        body = curve([(28, 126.6), (12, 110), (6.4, 88), (6.4, 66), (12, 44), (25, 24.6), (43, 13.4), (62, 9.8), (82, 13), (101, 23.6), (113.4, 40), (120.4, 58), (118.6, 74), (108, 86), (105, 94),
                      (112, 101), (121, 111), (122, 120), (117, 126.6)], 8)
        p.fill((8, 12, 24, 96), body)
        hot = (236, 40, 44)
        p.fill(ink, [line(at(c, 48, d(n)), at(c, 19, d(n)), 0.9, 0.35) for n in range(1, 13)])
        p.fill(hot, [line(at(c, 48, d(n)), at(c, 19, d(n)), 0.9, 0.35) for n in (13, 14)])
        p.fill(ink + (150,), d.ticks(44, 48, 0.4, 0.5, first=1.5, but=2))
        for n, t in d.numbers(54, 7, "saira-500", 1, 14, slant=0.2, bold=0.06, wide=0.92):
            p.fill(hot if n > 12 else ink, t)
        p.fill(ink + (70,), angel(64, 64, 0.95))
        p.fill(ink, Text.boxed("x1000rpm", (92, 80.4, 111, 83.4), "saira-500", slant=0.2, bold=0.06))
        return p

    s = Pieces((246, 247, 250), slant=0.14, thick=1.6)
    s.gears()
    s.shift((246, 247, 250), "saira-500", slant=0.2)
    emblem_lamp(s, (236, 30, 34), angel(40, 56, 0.5))
    s.needle((250, 224, 20), 2, (51, 4), 6, w=(0.7, 1.9), edge=(96, 78, 0, 140), cap=((250, 224, 20), 2.5, (120, 100, 10)))
    s.boost((200, 30, 30), (30, 4))
    s.unit((246, 247, 250), (255, 216, 60), "saira-500", (19, 6.2), slant=0.2, bold=0.06)
    return face, s, dict(dial=d, needle=(*c, 51, 4), lamp=(60, 60), digits=(54, 104), shift=((66, 93.4),) * 2, gears=[(84, 88)] * 7, unit=(82, 111), red=12.5)


def crinale():
    c = 64, 69
    d = Dial(c, -90 + 270 / 12, 180, 12)
    count, warm, inner, outer = 96, 80, 42.4, 54.6

    def bars(night):
        p = Picture(128, 128)
        for k in range(count):
            t = k / count
            cold = (round(20 + 190 * t), round(18 + 196 * t), round(120 + 134 * t))
            hot = (240, round(20 + 150 * max(0, (t - warm / count) / (1 - warm / count)) ** 1.5), 20)
            p.fill(cold if k < warm else hot, ring(c, inner, outer, -90 + 270 * t, -90 + 270 * (k + 1) / count + 0.15))
        return p

    def face(night):
        p, green = Picture(128, 128), (60, 255, 150) if night else (16, 206, 98)
        p.fill((6, 8, 14, 100), disc(c, 57))
        p.fill((200, 34, 8), ring(c, 55.4, 58))
        p.fill((200, 202, 206), ring(c, 40.2, 41.6))
        p.fill((10, 10, 30, 120), ring(c, inner, outer, -90, 180))
        p.fill((236, 238, 242), d.ticks(51.4, 55, 0.7, 1))
        for n, t in d.numbers(36, 4.8, "saira-600", 0, 12, slant=0.2, bold=0.06):
            p.fill((240, 60, 30) if n > 9 else (222, 226, 232), t)
        p.fill((200, 34, 8), line((41, 73.6), (87, 73.6), 0.9))
        p.fill(green, Text.boxed("x1000rpm", (68, 108, 91, 111.6), "saira-600", slant=0.25))
        return p

    green = 24, 222, 110
    s = Pieces(green, slant=0.16, thick=1.7)
    s.gears((244, 84, 44), thick=1.7)
    s.shift((244, 84, 44), slant=0.25)
    solid, holes = devil(40, 55, 0.62)
    emblem_lamp(s, (244, 20, 20), solid, holes)
    s.needle((214, 28, 32), 6, (60, 4))
    s.boost((200, 30, 30), (30, 4))
    s.unit(green, (60, 255, 150), "saira-600", (17, 5), slant=0.25)
    edges = [(at(c, outer + 0.6, a), at(c, inner - 0.6, a)) for a in (-90 + 270 * k / count for k in range(count + 1))]
    return face, s, dict(bars=Bars(edges, 8, 8, 12, warm, False), art=bars, lamp=(60, 45), digits=(45, 76.6), shift=((44, 62),) * 2, gears=[(69, 57)] * 7, unit=(46.6, 92), red=10)


def kid(good):
    """The angel's and the devil's: the same clock turned half around."""
    c = 64, 71
    d = Dial(c, -17, 126, 8.5) if good else Dial(c, 163, 306, 8.5)
    red = 7.2 if good else 7.0

    def turned(points):
        return points if good else [(128 - x, 142 - y) for x, y in points]

    def face(night):
        p = Picture(128, 128)
        if good:
            ink, plate, rim, box = (90, 210, 255) if night else (22, 32, 74), [(15, (40, 48, 66)), (127, (24, 30, 46))] if night else [(15, (196, 208, 216)), (127, (156, 170, 180))], (150, 156, 164), (74, 78, 84)
        else:
            ink, plate, rim, box = (255, 240, 170) if night else (236, 234, 240), [(15, (62, 34, 92)), (127, (38, 18, 62))] if night else [(15, (84, 52, 122)), (127, (58, 34, 92))], (196, 176, 36), (200, 182, 40)
        p.fill(rim, disc(c, 56))
        p.fill(plate, disc(c, 53.2))
        p.fill(ink if good else rim, [line(*turned([(26, 109), (102, 33)]), 1.0 if good else 3.2)], within=[disc(c, 54)])
        p.fill((214, 16, 34), d.arc(47, 51, red, d.top))
        p.fill(ink, [d.arc(51, 51.8, 0, d.top + 0.2), d.arc(36.4, 37, 0, d.top), d.ticks(48.4, 51.4, 0.55, 0.5, but=2), d.ticks(46.6, 51.4, 1.0, 1)])
        p.fill(ink, [t for _, t in d.numbers(42, 6, "barlow-500", 0, 8, bold=0.14)])
        if good:
            p.fill((96, 112, 236) if night else (54, 62, 170), angel(64, 48.6, 1.02))
        else:
            solid, holes = devil(64.6, 95, 0.95)
            p.fill((222, 200, 92), solid, without=holes)
        p.fill(ink, Text.boxed("x1000rpm", (31, 74.6, 53, 78.2) if good else (75, 63.8, 97, 67.4), "barlow-500", bold=0.1))
        window = turned([(43, 90.6), (84, 90.6), (97, 109)] + [at(c, 49.6, -48 - 84 * k / 16) for k in range(17)][::-1] + [(31, 109)])
        shade = [(20, box), (127, tuple(max(0, v - 16) for v in box))]
        for grow, colour in ((1.0, (14, 12, 18)), (0, shade)):
            mid = sum(x for x, _ in window) / len(window), sum(y for _, y in window) / len(window)
            p.fill(colour, [(mid[0] + (x - mid[0]) * (1 + grow / 26), mid[1] + (y - mid[1]) * (1 + grow / 15)) for x, y in window])
        for x0, y0, x1, y1 in ((88, 60.6, 108, 77), (86.4, 80, 107, 89)):
            (x0, y0), (x1, y1) = sorted(turned([(x0, y0), (x1, y1)]))
            frame(p, (x0, y0, x1, y1), 1.6, shade, (14, 12, 18))
        p.fill((30, 28, 34), disc((64, 82.5) if good else (64, 59.5), 2.3))
        return p

    ink = (236, 240, 244) if good else (18, 12, 24)
    s = Pieces(ink, ghost=16, thick=1.7)
    s.gears(tall=12.6, top=1.7, wide=8, left=4, thick=1.7, ghost=16)
    s.shift(ink)
    s.lamp((255, 110, 40) if good else (255, 60, 120), 1.9)
    s.needle((206, 24, 40), 3, (52, 4), 0, w=(0.7, 2.2), edge=(50, 20, 24, 150), cap=((76, 78, 84), 4.2, (112, 114, 120)) if good else ((150, 150, 156), 4.2, (110, 110, 116)))
    s.boost((200, 30, 30), (30, 4))
    s.unit(ink, ink, "barlow-500", (15, 4.4), True, bold=0.14)
    places = dict(lamp=(60, 78.5), digits=(46, 93.6), shift=((89.2, 80.5),) * 2, gears=[(90, 60.8)] * 7, unit=(41.4, 110.6)) if good else \
        dict(lamp=(60, 55.5), digits=(46, 22.6), shift=((23.6, 53.5),) * 2, gears=[(22, 65.2)] * 7, unit=(41.4, 40.4))
    return face, s, dict(dial=d, needle=(*c, 52, 4), red=red, **places)


def pac_man():
    c = 71.6, 59
    d = Dial(c, -140 + 280 / 8.5, 140, 8.5)                          # his mouth stays open to the right
    count, warm, r = 85, 75, 33.6
    eye = disc((74.4, 41.6), 3.2)

    def bars(night):
        p = Picture(128, 128)
        p.fill([(25, (255, 240, 60)), (93, (250, 204, 0))], ring(c, 0, r, -140, d(warm / 10)), without=[eye])
        p.fill((248, 84, 22), ring(c, 0, r, d(warm / 10), 140), without=[eye])
        return p

    def face(night):
        p, yellow = Picture(128, 128), (255, 232, 40)
        plate = [(12, 11), (115, 11), (125.6, 126.9), (2, 126.9)]
        p.fill([(11, (92, 93, 96)), (127, (56, 57, 60))], plate)
        p.fill((190, 192, 196), rect(28, 12.6, 98, 14.2, 0.6))
        for x, y in ((15.6, 14.4), (111.6, 14.4), (13, 38), (114, 38), (10.6, 73), (117, 73), (7.8, 97), (119.6, 97), (6, 123.6), (121.8, 123.6)):
            p.fill((26, 26, 28), disc((x, y), 1.9))
            p.fill((156, 158, 162), disc((x - 0.2, y - 0.2), 1.2))
        lugs = [disc(at(c, 45, a), 4.6) for a in (45, 135, 225, 315)]
        p.fill([(14, (232, 234, 238)), (104, (150, 152, 158))], [disc(c, 43.6), lugs])
        p.fill((40, 40, 44), [disc(at(c, 45.4, a), 1.7) for a in (45, 135, 225, 315)])
        p.fill([(17, (6, 6, 10)), (101, (22, 22, 28))], disc(c, 41.6))
        p.fill((255, 226, 0, 44), ring(c, 0, r, -140, 140), without=[eye])
        p.fill(yellow, d.ticks(34.2, 35.8, 0.6, 0.5, but=2))
        for n, t in d.numbers(38, 4.2, "saira-600", 0, 8, bold=0.1):
            p.fill((255, 110, 40) if n >= warm / 10 else yellow, t)
        p.fill((255, 206, 168), [disc((x, 59), 1.5) for x in (88, 95.4, 102.8)])
        p.fill((16, 16, 18), [disc((20.5, 59), 6.6), disc((23.8, 91), 10.2)])
        p.fill((46, 66, 72), [disc((20.5, 59), 5.4), disc((23.8, 91), 9)])
        frame(p, (13, 103.4, 115, 125.6), 3, [(103, (18, 44, 40)), (126, (34, 74, 68))], (200, 202, 206), 1.3)
        return p

    s = Pieces((255, 230, 0), thick=2.6, blocks=True)
    s.gears(tall=12, top=2, wide=8, left=3.6, thick=2.4)
    s.shift((255, 230, 0), "oxanium-500")
    s.lamp((255, 176, 120), 3)
    s.needle((214, 28, 32), 6, (60, 4))
    s.boost((200, 30, 30), (30, 4))
    s.unit((255, 230, 0), (255, 230, 0), "oxanium-500", (20, 5.4), bold=0.12)
    edges = [(at(c, r + 1, a), at(c, 0, a)) for a in (-140 + 280 * k / count for k in range(count + 1))]
    return face, s, dict(bars=Bars(edges, 10, 10, 8.5, warm, False), art=bars, lamp=(16.5, 55), digits=(44, 106.6), shift=((21, 113.6),) * 2, gears=[(15.8, 83)] * 7, unit=(79.4, 115.6), red=warm / 10)


ALL = dict(hijack=hijack, wild_gang=wild_gang, angelus=angelus, crinale=crinale, angelus_kid=lambda: kid(True), crinale_kid=lambda: kid(False), pac_man=pac_man, yamasa_raggio=lambda: raggio(1))
