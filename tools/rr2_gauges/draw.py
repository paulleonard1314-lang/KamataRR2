"""Vector shapes drawn large and reduced, so that an edge is always smooth. Pillow only, whole numbers only: the same files come out on every computer."""
import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
PIXELS = 8            # of a finished picture, in one of the gauge's units (its original pixel)
FINER = 4             # how many times larger a shape is drawn
S = PIXELS * FINER


def at(centre, radius, degrees):
    """0 points left, 90 up, 180 right, as the needles count."""
    a = math.radians(degrees)
    return centre[0] - radius * math.cos(a), centre[1] - radius * math.sin(a)


def rect(x0, y0, x1, y1, r=0):
    """r is one radius, or four: top left, top right, bottom right, bottom left."""
    corners = (r,) * 4 if not isinstance(r, tuple) else r
    out = []
    for (x, y, first), q in zip(((x0, y0, 0), (x1, y0, 90), (x1, y1, 180), (x0, y1, 270)), corners):
        if not q:
            out.append((x, y))
            continue
        c = x + (q if first in (0, 270) else -q), y + (q if first in (0, 90) else -q)
        out += [at(c, q, first + 90 * k / 12) for k in range(13)]
    return out


def disc(centre, r):
    return [at(centre, r, k * 3) for k in range(120)]


def ring(centre, r0, r1, a0=0.0, a1=360.0):
    n = max(2, int(abs(a1 - a0) / 1.5) + 1)
    turn = [a0 + (a1 - a0) * k / n for k in range(n + 1)]
    return [at(centre, r1, a) for a in turn] + [at(centre, r0, a) for a in reversed(turn)]


def line(p, q, w, w2=None):
    w2 = w if w2 is None else w2
    x, y = q[0] - p[0], q[1] - p[1]
    n = math.hypot(x, y) or 1
    x, y = x / n / 2, y / n / 2
    return [(p[0] - y * w, p[1] + x * w), (p[0] + y * w, p[1] - x * w), (q[0] + y * w2, q[1] - x * w2), (q[0] - y * w2, q[1] + x * w2)]


def tick(centre, r0, r1, a, w):
    return line(at(centre, r0, a), at(centre, r1, a), w)


def curve(points, steps=12):
    """A smooth line through the points."""
    p = [points[0], *points, points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for k in range(steps):
            out.append(between(p, i, k / steps))
    return out + [points[-1]]


def between(p, i, t):
    a, b, c, d = p[i - 1:i + 3]
    return tuple(0.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1))


def along(points, t):
    """The place t (in points) along the smooth line."""
    i = min(int(t), len(points) - 2)
    return between([points[0], *points, points[-1]], i + 1, t - i)


def brush(points, widths):
    """A pen's stroke through the points, wider or thinner on its way: its shapes."""
    path = curve(points, 16)
    n = len(path) - 1
    size = [widths[min(int(k / n * (len(widths) - 1)), len(widths) - 2)] for k in range(n + 1)]
    for k in range(n + 1):
        f = k / n * (len(widths) - 1)
        i = min(int(f), len(widths) - 2)
        size[k] = widths[i] + (widths[i + 1] - widths[i]) * (f - i)
    out = []
    for k in range(n):
        out += [line(path[k], path[k + 1], size[k], size[k + 1]), disc(path[k], size[k] / 2)]
    return out


class Text:
    """Letters: their capitals' height, the middle of them, their turn, and how much wider than the font's they are (or the width that they fill)."""

    def __init__(self, words, x, y, h, font, turn=0.0, wide=1.0, fill=None, bold=0.0, slant=0.0):
        self.__dict__.update(words=words, x=x, y=y, h=h, font=font, turn=turn, wide=wide, fill=fill, bold=bold, slant=slant)

    @staticmethod
    def boxed(words, box, font, **more):
        x0, y0, x1, y1 = box
        return Text(words, (x0 + x1) / 2, (y0 + y1) / 2, y1 - y0, font, fill=x1 - x0, **more)

    def picture(self):
        path = os.path.join(HERE, "fonts", self.font + ".ttf")
        probe = ImageFont.truetype(path, 1000, layout_engine=ImageFont.Layout.BASIC)
        tall = -probe.getbbox("H", anchor="ls")[1]
        font = ImageFont.truetype(path, max(1, round(self.h * S * 1000 / tall)), layout_engine=ImageFont.Layout.BASIC)
        pen = round(self.bold * S)
        x0, _, x1, _ = font.getbbox(self.words, anchor="ls", stroke_width=pen)
        cap = round(self.h * S)
        edge = 2 * cap
        im = Image.new("L", (x1 - x0, cap + 2 * edge))
        ImageDraw.Draw(im).text((-x0, edge + cap), self.words, 255, font, anchor="ls", stroke_width=pen)
        wide = round(self.fill * S) if self.fill else round(im.width * self.wide)
        im = im.resize((max(1, wide), im.height), Image.BICUBIC)
        if self.slant:
            lean = round(im.height * self.slant)
            im = im.transform((im.width + lean, im.height), Image.AFFINE, (1, self.slant, -lean, 0, 1, 0), Image.BICUBIC)
        return im.rotate(-self.turn, Image.BICUBIC, expand=True) if self.turn else im


def shapes(x):
    """One shape, a list of them or lists of lists, as a flat list."""
    if isinstance(x, Text) or (x and isinstance(x[0], tuple)):
        return [x]
    return [s for part in x for s in shapes(part)]


class Picture:
    def __init__(self, w, h):
        self.w, self.h = w, h                                       # units
        self.image = Image.new("RGBA", (w * PIXELS, h * PIXELS))

    def mask(self, what, without, within):
        """The shapes' cover, and the pixel of the picture that it begins at."""
        ready = [(s, s.picture()) if isinstance(s, Text) else (s, None) for s in shapes(what)]
        edges = []
        for s, im in ready:
            if im:
                x, y = round(s.x * S - im.width / 2), round(s.y * S - im.height / 2)
                edges += [(x, y), (x + im.width, y + im.height)]
            else:
                edges += [(round(x * S), round(y * S)) for x, y in s]
        x0, y0 = (max(0, min(e[k] for e in edges) // FINER - 1) for k in (0, 1))
        x1, y1 = (min(n * PIXELS, max(e[k] for e in edges) // FINER + 2) for k, n in ((0, self.w), (1, self.h)))
        if x0 >= x1 or y0 >= y1:
            return None, (0, 0)
        size, first = ((x1 - x0) * FINER, (y1 - y0) * FINER), (x0 * FINER, y0 * FINER)
        big = cover(size, first, ready, 255)
        if without:
            big = ImageChops.subtract(big, cover(size, first, [(s, s.picture()) if isinstance(s, Text) else (s, None) for s in shapes(without)], 255))
        if within is not None:
            big = ImageChops.multiply(big, cover(size, first, [(s, None) for s in shapes(within)], 255))
        return big.reduce(FINER), (x0, y0)

    def fill(self, colour, what, without=(), within=None, erase=False):
        """colour: r, g, b[, a], or [(y, colour), ...] down the picture."""
        mask, (left, top) = self.mask(what, without, within)
        if not mask:
            return
        size = mask.size
        box = left, top, left + size[0], top + size[1]
        if isinstance(colour, list):
            ink = Image.new("RGBA", size)
            pen = ImageDraw.Draw(ink)
            for y in range(size[1]):
                pen.line((0, y, size[0], y), fill=shade(colour, (box[1] + y) / PIXELS))
        else:
            ink = Image.new("RGBA", size, tuple(colour) + (255,) * (4 - len(colour)))
        ink.putalpha(ImageChops.multiply(ink.getchannel("A"), mask))
        under = self.image.crop(box)
        if erase:                                                   # what was here gives way: the colour's own transparency stays
            under.putalpha(ImageChops.multiply(under.getchannel("A"), ImageChops.invert(mask)))
        self.image.paste(Image.alpha_composite(under, ink), box[:2])


def cover(size, first, ready, full):
    big = Image.new("L", size)
    pen = ImageDraw.Draw(big)
    for s, im in ready:
        if im:
            big.paste(full, (round(s.x * S - im.width / 2) - first[0], round(s.y * S - im.height / 2) - first[1]), im)
        else:
            pen.polygon([(round(x * S) - first[0], round(y * S) - first[1]) for x, y in s], fill=full)
    return big


def shade(stops, y):
    for (y0, a), (y1, b) in zip(stops, stops[1:]):
        if y <= y1:
            t = max(0.0, (y - y0) / (y1 - y0))
            return tuple(round(p + (q - p) * t) for p, q in zip(a + (255,) * (4 - len(a)), b + (255,) * (4 - len(b))))
    last = stops[-1][1]
    return last + (255,) * (4 - len(last))
