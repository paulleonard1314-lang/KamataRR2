"""The engines' pieces: block, heads, covers, headers, turbos, intakes and the drives at the front."""
import math, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import numpy as np
import bpy
from mathutils import Matrix, Vector
from kit import Kit, MIRROR, rot, move
V = Vector
ART = os.environ.get('RR2_ENGINE_ART') or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art')   # the fonts and the logos: README.md
CR = -13.0   # the crank's height


def bank(t, side=1):
    """A cylinder bank's frame, x out to the exhaust, z up the cylinder: `t` degrees off upright, side 1 (+X) or -1."""
    M = move(0, 0, CR) @ rot('Y', t)
    return M if side > 0 else MIRROR @ M


# ---- pictures
def picture(img, name):
    a = np.asarray(img.convert('RGBA'), np.float32)[::-1] / 255
    im = bpy.data.images.new(name, img.width, img.height, alpha=True); im.colorspace_settings.name = 'Non-Color'; im.alpha_mode = 'CHANNEL_PACKED'
    im.pixels.foreach_set(a.ravel()); return im


FONTS = {'kamata': 'Michroma', 'script': 'Yellowtail', 'race': 'RacingSansOne', 'roman': 'Cinzel', 'tech': 'Orbitron', 'wide': 'Audiowide', 'exo': 'Exo2'}


def text(lines, colour=(225, 225, 228), font='exo', shadow=(12, 12, 14), italic=0.0, bg=None, gap=8, bar=None):
    """Lines (text, relative size) drawn one under the other; the size of the picture follows the text. Returns (picture, width over height)."""
    if isinstance(lines, str): lines = [(lines, 1)]
    rows = []
    for tx, sz, *c in lines:
        f = ImageFont.truetype(f'{ART}/fonts/{FONTS[font]}.ttf', int(110 * sz)); b = f.getbbox(tx)
        im = Image.new('RGBA', (b[2] - b[0] + 24, b[3] - b[1] + 24)); d = ImageDraw.Draw(im); col = c[0] if c else colour
        if shadow: d.text((15 - b[0], 15 - b[1]), tx, font=f, fill=(*shadow, 200))
        d.text((10 - b[0], 10 - b[1]), tx, font=f, fill=(*col, 255)); rows.append(im)
    w = max(i.width for i in rows); h = sum(i.height for i in rows) + gap * (len(rows) - 1)
    W = Image.new('RGBA', (w + 16, h + 16), (*bg, 255) if bg else (0, 0, 0, 0)); y = 8
    for i in rows: W.alpha_composite(i, ((W.width - i.width) // 2, y)); y += i.height + gap
    if italic: W = W.transform((int(W.width + italic * W.height), W.height), Image.AFFINE, (1, italic, -italic * W.height, 0, 1, 0), Image.BICUBIC)
    if bar: ImageDraw.Draw(W).rectangle((0, W.height - 7, W.width, W.height), fill=(*bar, 255))
    return picture(W, 'text'), W.width / W.height


def badge(maker):
    im = Image.open(f'{ART}/logo_{maker}.png'); im = im.crop(im.getbbox()); im = im.resize((im.width * 3, im.height * 3), Image.LANCZOS)
    return picture(im, maker), im.width / im.height


GAME = {   # lettering of RRV's own engines, cut from the player's disc (dumped by dump.cpp, used.py): engine, rectangle
    'kamata': (0, (51, 254, 162, 278)), 'kamata_k': (0, (0, 385, 63, 448)), 'dohc24': (0, (36, 459, 198, 492)), 'kamata_orange': (3, (43, 88, 174, 115)),
    'danver': (1, (236, 85, 394, 123)), 'danver_word': (1, (236, 85, 338, 123)), 'danver_globe': (1, (70, 28, 145, 102)), 'himmel_x': (5, (34, 4, 93, 83)), 'himmel_wide': (5, (175, 96, 333, 112)), 'himmel': (5, (352, 131, 447, 156))}


def game(name, key=True, colour=None):
    """A logo of the game's; `key`: its ground made clear."""
    e, r = GAME[name]; im = Image.open(f'{ART}/rr5/used{e}.png').convert('RGB').crop(r)
    im = im.resize((im.width * 4, im.height * 4), Image.LANCZOS)
    a = np.asarray(im, np.float32); out = np.dstack([a, np.full(a.shape[:2], 255, np.float32)])
    if key:
        ground = np.median(np.concatenate([a[:6].reshape(-1, 3), a[-6:].reshape(-1, 3)]), 0)
        d = np.abs(a - ground).max(2); out[..., 3] = np.clip((d - 14) / 46, 0, 1) * 255
        if colour: out[..., :3] = colour
    return picture(Image.fromarray(out.astype(np.uint8), 'RGBA'), name), im.width / im.height


def age(colour=None):
    im = np.asarray(Image.open(f'{ART}/logo_AGE.png').convert('RGBA'), np.float32)[:98]
    d = np.abs(im[..., :3] - np.median(im[:4, :, :3].reshape(-1, 3), 0)).max(2) * (im[..., 3] / 255); im = im.copy(); im[..., 3] = np.clip((d - 25) / 60, 0, 1) * 255
    if colour: im[..., :3] = colour
    o = Image.fromarray(im.astype(np.uint8), 'RGBA'); o = o.crop(o.getbbox()); return picture(o.resize((o.width * 4, o.height * 4), Image.LANCZOS), 'age'), o.width / o.height


def wheel():
    """The flywheel and clutch as RRV draws them: ring gear, dished steel, gold plate with a slotted spring."""
    S = 768; im = Image.new('RGBA', (S, S)); d = ImageDraw.Draw(im); c = S / 2
    def disc(r, col): d.ellipse((c - r, c - r, c + r, c + r), fill=(*col, 255))
    def ring(n, r, s, col, off=0):
        for j in range(n):
            a = 2 * math.pi * (j + off) / n; x, y = c + r * math.cos(a), c + r * math.sin(a); d.ellipse((x - s, y - s, x + s, y + s), fill=(*col, 255))
    disc(380, (24, 24, 24)); 
    for j in range(90):
        a = 2 * math.pi * j / 90; b = a + .035; d.polygon([(c + r * math.cos(t), c + r * math.sin(t)) for r, t in ((345, a), (378, a), (378, b), (345, b))], fill=(150, 150, 150, 255))
    disc(348, (168, 168, 168)); disc(332, (60, 60, 60)); disc(326, (176, 176, 176)); ring(12, 292, 14, (40, 40, 40)); ring(12, 292, 9, (190, 190, 190), 0)
    disc(258, (30, 30, 30)); disc(250, (150, 134, 84)); ring(6, 228, 9, (60, 54, 34)); disc(206, (28, 28, 28))
    for j in range(16):
        a = 2 * math.pi * j / 16; b = a + .27; d.polygon([(c + r * math.cos(t), c + r * math.sin(t)) for r, t in ((70, a), (198, a), (198, b), (70, b + .1))], fill=(118, 118, 116, 255))
    disc(84, (26, 26, 26)); disc(66, (140, 140, 140)); disc(38, (20, 20, 20))
    return picture(im.resize((512, 512), Image.LANCZOS), 'wheel'), 1.0


def fit(art, w, h):
    im, r = art
    return im, ((w, w / r) if w / r <= h else (h * r, h))


def on(k, base, art, centre, u, v, w, h):
    im, sz = fit(art, w, h); return k.decal(base, im, centre, u, v, sz)


def also(k, name, art, centre, u, v, w, h):
    im, sz = fit(art, w, h); k.more(name, im, centre, u, v, sz)


# ---- the bottom end
def case(k, y0, y1, half, mat='cast', top=None, sump='castdark', filt='blue', deep=-50, ribs=True, fside=1):
    """The crankcase round the crank, its ribs, the oil pan and the filter."""
    top = CR + 12 if top is None else top
    k.prism([(-half, CR - 10), (half, CR - 10), (half + 1, CR), (half, top), (-half, top), (-half - 1, CR)], y0, y1, mat, 1.2)
    if ribs:
        i = k.mark(); n = max(3, int((y1 - y0) / 24)); step = (y1 - y0 - 12) / (n - 1)
        k.box((half - .5, half + 2.2), (y0 + 5, y0 + 7), (CR - 9, top - 1), mat, .4)
        k.copies(i, [move(0, step * j, 0) for j in range(1, n)]); k.mirror(i)
    # the pan: a flange, a shallow front and a deep rear
    k.box((-half - 2, half + 2), (y0 - .5, y1 + .5), (CR - 13, CR - 10), sump, .6)
    ym = y0 + (y1 - y0) * .55
    w = half - 2
    k.prism([(-w * .7, deep), (w * .7, deep), (w, deep + 7), (w, CR - 13), (-w, CR - 13), (-w, deep + 7)], y0 + 3, ym, sump, 1.5)
    k.prism([(-w * .8, deep + 13), (w * .8, deep + 13), (w, deep + 17), (w, CR - 13), (-w, CR - 13), (-w, deep + 17)], ym - 1, y1 - 3, sump, 1.5)
    i = k.mark(); n = max(4, int((y1 - y0) / 17))
    k.bolts([(half + .4, y0 + 5 + (y1 - y0 - 10) * j / (n - 1), CR - 10) for j in range(n)], (0, 0, 1), r=1.1); k.mirror(i)
    k.cyl((w * .35, y0 + 2.5, deep + 6), (w * .35, y0 + 1, deep + 6), 2.2, 'bolt', 6)
    if filt:
        s = fside; y = y1 - (y1 - y0) * .3
        k.lathe((s * (half), y, CR - 3), (s * 1, 0, -.35), [(4.6, 0), (4.6, 2), (6.3, 3), (6.4, 15), (5.4, 17), (3, 17.4), (0, 17.2)], filt, 12)


def bell(k, y0, r=30, mat='cast', fly=True):
    """The flywheel's side: the block's rear flange, the ring gear, the clutch."""
    k.lathe((0, y0 + 2, CR + 3), (0, -1, 0), [(r, 0), (r, 5), (r - 3, 5.4), (r - 3.5, 3), (0, 3)], mat, 20, scale=(1, 1))
    if fly:
        im, _ = wheel(); m = k.decal('dark', im, (0, y0 - 5, CR + 3), (1, 0, 0), (0, 0, 1), (2 * r - 9, 2 * r - 9))
        k.lathe((0, y0 - 1, CR + 3), (0, -1, 0), [(r - 4.6, 0), (r - 4.6, 3), (r * .62, 3.6), (r * .58, 6), (r * .3, 7), (r * .2, 4.6), (0, 4.6)], m, 22, weight=1.5)


def front(k, y1, profile, mat='cast', depth=5):
    """The timing cover: a plate of `profile` (x, z) with bolts round it."""
    k.prism(profile, y1 - .5, y1 + depth, mat, 0, caps=(False, True), c1=1.3)
    n = len(profile); cx = sum(p[0] for p in profile) / n; cz = sum(p[1] for p in profile) / n
    pts = []
    for i in range(n):
        p, q = profile[i], profile[(i + 1) % n]
        L = math.hypot(q[0] - p[0], q[1] - p[1]); m = max(1, int(L / 16))
        for j in range(m):
            t = (j + .5) / m; x, z = p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t
            d = math.hypot(x - cx, z - cz); pts.append((x + (cx - x) / d * 3, y1 + depth - .2, z + (cz - z) / d * 3))
    k.bolts(pts, (0, 1, 0), r=1.2)


def drive(k, y, crank=11, alt=(26, 14), pump=(0, 16), idle=None, fan=None, altmat='machined', steer=None):
    """The belt drive before the timing cover at y: the damper, the water pump, the alternator (and the pump of the steering)."""
    k.pulley(0, CR, y + 4, crank, 6, 'dark', 18)
    k.cyl((0, y - 4, CR), (0, y + 2, CR), 6, 'castdark', 10, caps=(False, False))
    circles = [(0, CR, crank)]
    if pump:
        k.pulley(pump[0], pump[1], y + 4, 9.5, 6, 'machined', 16); circles.append((*pump, 9.5))
        k.lathe((pump[0], y - 3, pump[1]), (0, 1, 0), [(11, 0), (10, 3), (6, 4), (5, 5)], 'cast', 12)
    for at in [alt, steer]:
        if not at: continue
        x, z = at
        k.pulley(x, z, y + 4, 6, 6, 'machined', 12); circles.append((x, z, 6))
        k.lathe((x, y - 16, z), (0, 1, 0), [(0, 0), (7, 0), (9, 2), (9, 7), (9.6, 7.4), (9.6, 9.6), (9, 10), (9, 14), (6, 16), (3, 17)], altmat if at is alt else 'castdark', 12)
        k.box((x - 2, x + 2), (y - 12, y - 6), (min(z, z - 12), z - 6), 'castdark', .5)
    if idle: k.pulley(*idle, y + 4, 4.5, 6, 'dark', 10); circles.append((*idle, 4.5))
    k.belt(circles, y + 4, 5)
    if fan:
        x, z = fan
        k.lathe((x, y + 7, z), (0, 1, 0), [(7, 0), (7, 3), (3, 4.5), (0, 4.5)], 'machined', 12)
        i = k.mark()
        with k.at(move(x, y + 9, z) @ rot('Y', 0)):
            with k.at(rot('Z', 24)): k.box((-4.5, 4.5), (-.4, .4), (5, 27), 'black', .3, 0)
        c = move(x, 0, z); k.copies(i, [c @ rot('Y', 60 * j) @ c.inverted() for j in range(1, 6)])


# ---- the banks
def block(k, B, y0, y1, half, deck, mat='cast', w0=4, core=True):
    with k.at(B):
        k.box((-half, half), (y0, y1), (w0, deck), mat, 1.2)
        if core:   # the core plugs and ribs on the outside
            i = k.mark(); n = max(2, int((y1 - y0) / 28)); step = (y1 - y0) / n
            k.lathe((half - .2, y0 + step / 2, (w0 + deck) / 2 + 2), (1, 0, 0), [(4.2, 0), (4.2, 1), (3.2, 1), (2.8, .3), (0, .3)], 'machined', 10)
            k.copies(i, [B @ move(0, step * j, 0) @ B.inverted() for j in range(1, n)])
            j0 = k.mark()
            k.box((half - .5, half + 1.6), (y0 + step - 1, y0 + step + 1), (w0 + 2, deck - 1), mat, .4)
            if n > 2: k.copies(j0, [B @ move(0, step * j, 0) @ B.inverted() for j in range(1, n - 1)])


def head(k, B, y0, y1, half, w0, w1, mat='cast', bolts=True):
    with k.at(B):
        k.box((-half - .4, half + .4), (y0 - .4, y1 + .4), (w0 - .5, w0 + .7), 'dark', .2)   # the gasket
        k.prism([(-half, w0 + .7), (half, w0 + .7), (half, w0 + (w1 - w0) * .45), (half - 2, w1), (-half + 2, w1), (-half, w0 + (w1 - w0) * .45)], y0, y1, mat, 1)


def cover(k, B, y0, y1, half, w0, h, mat='black', shape='twin', art=None, side=1, artmat=None, bolts='bolt', cap=True, plugs=None, coil='black', flat=None, extra=None, artw=.72):
    """A cam cover: `shape` twin (two cams and a valley), round, single (narrow) or finned. The lettering is read from outside. `plugs`: the cylinders' y for the coils in the valley."""
    top = w0 + h
    P = {'twin': [(-half, w0), (half, w0), (half, w0 + h * .5), (half - 3, top), (half * .36, top), (half * .24, top - 2.6), (-half * .24, top - 2.6), (-half * .36, top), (-half + 3, top), (-half, w0 + h * .5)],
         'round': [(-half, w0), (half, w0), (half, w0 + h * .35), (half * .82, w0 + h * .75), (half * .45, top), (-half * .45, top), (-half * .82, w0 + h * .75), (-half, w0 + h * .35)],
         'flat': [(-half, w0), (half, w0), (half, w0 + h * .55), (half - 2.5, top), (-half + 2.5, top), (-half, w0 + h * .55)],
         'single': [(-half * .8, w0), (half * .8, w0), (half * .8, w0 + h * .4), (half * .55, top), (-half * .55, top), (-half * .8, w0 + h * .4)]}[shape]
    with k.at(B):
        m = mat
        ym = (y0 + y1) / 2; u = (0, side, 0)
        if art:
            if shape == 'twin': c, wd = (half * .62, ym, top), half * .52
            else: c, wd = (0, ym - (6 if cap else 0), top), half * (1.5 if shape == 'flat' else .85)
            m = on(k, mat, art, c, u, (-1, 0, 0), (y1 - y0 - (14 if cap and shape == 'flat' else 0)) * artw, wd)
        if extra: also(k, m, *extra)
        k.box((-half - 1, half + 1), (y0 - .6, y1 + .6), (w0 - .8, w0 + 1), mat, .4)
        k.prism(P, y0, y1, m, 1.6, weight=1.5)
        n = max(3, int((y1 - y0) / 24)); i = k.mark()
        k.bolts([(s * (half + .1), y0 + 4 + (y1 - y0 - 8) * j / (n - 1), w0 + 1) for j in range(n) for s in (1, -1)], (0, 0, 1), bolts, 1.2, 1.6)
        if shape == 'twin' and plugs:
            i = k.mark()
            k.box((-half * .2, half * .2), (plugs[0] - 4, plugs[0] + 4), (top - 2.8, top + .8), coil, .6)
            k.cyl((0, plugs[0] - 2, top + .4), (0, plugs[0] - 2, top + 1.6), 1.1, 'bolt', 6)
            k.copies(i, [B @ move(0, p - plugs[0], 0) @ B.inverted() for p in plugs[1:]])
        if cap:
            cy = y1 - 9; cx = half * .62 if shape == 'twin' else 0
            if shape == 'twin': cx = -cx
            k.lathe((cx, cy, top - .5), (0, 0, 1), [(4.4, 0), (4.4, 2), (3.8, 4), (1.2, 4.2), (0, 4.2)], 'machined' if mat != 'machined' else 'black', 10)


def fins(k, B, ys, r, w0, w1, mat='cast', n=5):
    """Air-cooled barrels."""
    with k.at(B):
        i = k.mark(); prof = []; d = (w1 - w0) / n
        for j in range(n): h = w0 + d * j; prof += [(r - 2.6, h), (r, h + d * .3), (r, h + d * .62), (r - 2.6, h + d * .9)]
        k.lathe((0, ys[0], 0), (0, 0, 1), prof, mat, 10, angle=20)
        k.copies(i, [B @ move(0, y - ys[0], 0) @ B.inverted() for y in ys[1:]])


def leads(k, B, ys, half, w, start, mat='wire', r=.75):
    """Plug leads from `start` (world) to the head's outside."""
    for j, y in enumerate(ys):
        a = B @ V((half + 5, y, w)); b = B @ V((half - 1, y, w - 1)); s = V(start) + V((0, (j - len(ys) / 2) * 1.8, 0))
        mid = B @ V((half * .4, y * .7 + s.y * .3, w + 22))
        k.tube([s, mid, a, b], r, mat, 4, 3, weight=.5)


def headers(k, B, ys, half, w, x, z, ye, r=3.5, mat='steel', groups=None, tail=22, tip=True, down=6, ports=True, seg=7):
    """Equal pipes from the ports to one collector a group, which leaves to the rear at (x, ye, z)."""
    A = (B.to_3x3() @ V((1, 0, 0)))
    s = 1 if x >= 0 else -1; r = r * 1.2
    groups = groups or [ys]
    for g, gy in enumerate(groups):
        n = len(gy); zc = z - g * 0; xc = x + s * g * (r * 4.4); yc = ye + g * 4
        for j, y in enumerate(sorted(gy)):
            p = B @ V((half - .5, y, w)); ang = math.pi / 4 + 2 * math.pi * j / max(n, 3); R = r * (1.35 if n > 3 else 1.1) if n > 1 else 0
            ox, oz = R * math.cos(ang), R * math.sin(ang)
            knee = p + A * (down + 2.2 * j)
            low = V((xc + ox + s * .6 * j, y * .55 + yc * .45, zc + oz + 6 * (n - 1 - j) / n))
            a = p + A * down * .5; far = V((xc + ox, yc + 12, zc + oz))
            k.tube([p, a, knee, knee.lerp(low, .55) + V((s * 2.5, 0, 0)), low, far, V((xc + ox, yc - 1, zc + oz))], r, mat, seg, 2, weight=.8)
        R = r * 2.35 if n > 2 else r * 2
        k.lathe((xc, yc + 1.5, zc), (0, -1, 0), [(R, 0), (R, 3), (r * 1.45, 12), (r * 1.45, tail), (r * 1.7, tail + .3), (r * 1.7, tail + 2), (r * 1.2, tail + 2), (r * 1.15, tail - 4), (0, tail - 4)], mat, 10)
    if ports:
        with k.at(B):
            i = k.mark(); y = ys[0]
            k.box((half - .6, half + 1.3), (y - r - 3, y + r + 3), (w - r - 1.4, w + r + 1.4), 'castdark', .5)
            k.bolts([(half + 1.2, y - r - 1.6, w - r * .4), (half + 1.2, y + r + 1.6, w + r * .4)], (1, 0, 0), 'bolt', 1.1)
            k.copies(i, [B @ move(0, q - y, 0) @ B.inverted() for q in ys[1:]])


def log(k, B, ys, half, w, r=4, mat='rust', out=9):
    """A cast manifold: short stubs into a log along the head. Returns the log's middle (world)."""
    with k.at(B):
        i = k.mark(); y = ys[0]
        k.tube([(half - .5, y, w), (half + out * .55, y, w - .5), (half + out, y + (2 if y < 0 else -2), w - 2.5)], r * .92, mat, 7, 2)
        k.box((half - .6, half + 1.6), (y - r - 3, y + r + 3), (w - r - 1.2, w + r + 1.2), mat, .5)
        k.bolts([(half + 1.4, y - r - 1.6, w), (half + 1.4, y + r + 1.6, w)], (1, 0, 0), 'boltdark', 1.2)
        k.copies(i, [B @ move(0, q - y, 0) @ B.inverted() for q in ys[1:]])
        k.cyl((half + out, min(ys) - r - 1, w - 2.5), (half + out, max(ys) + r + 1, w - 2.5), r * 1.12, mat, 9, c=1.5)
    return B @ V((half + out, 0, w - 2.5))


def turbo(k, M, s=1.0, comp='machined', turb='rust', gate=True, inlet='hole'):
    """A turbocharger, its shaft along the frame's y: the compressor at +y with its inlet forward, the turbine at -y; the compressor's outlet goes to +x, the turbine's inlet comes from +z."""
    with k.at(M @ Matrix.Scale(s, 4)):
        def snail(y, R, r0, r1, mat, a0, turn, out):
            n = 9; pts, rad = [], []
            for j in range(n):
                a = math.radians(a0 + turn * j * 300 / (n - 1)); pts.append((R * math.cos(a), y, R * math.sin(a))); rad.append(r0 + (r1 - r0) * j / (n - 1))
            a = math.radians(a0 + turn * 300); d = V((-math.sin(a), 0, math.cos(a))) * turn
            pts.append(tuple(V(pts[-1]) + d * out)); rad.append(r1)
            k.tube(pts, r1, mat, 8, 1, (True, False), rad)
            e = V(pts[-1]); k.lathe(e - d * 1.5, d, [(r1 + 1.4, 0), (r1 + 1.4, 2), (r1 - .8, 2), (r1 - 1, 0), (0, 0)], mat, 8)
        snail(7, 9, 2.2, 4.8, comp, -120, 1, 11)
        k.lathe((0, 2.5, 0), (0, 1, 0), [(9, 0), (9.6, 3), (9.6, 7.5), (7.2, 9.5), (6.4, 12), (6.4, 17), (7, 17), (7, 18.6), (5.7, 18.6), (5, 13)], comp, 14)
        k.lathe((0, 15.5, 0), (0, 1, 0), [(5.1, 0), (2, .5), (1.4, 3.5), (0, 4)], 'dark', 10)
        i = k.mark()
        with k.at(move(0, 16.6, 0) @ rot('Z', 28)): k.box((-.3, .3), (-1, 1), (1.3, 4.9), 'machined', 0)
        P = M @ Matrix.Scale(s, 4); k.copies(i, [P @ rot('Y', 60 * j) @ P.inverted() for j in range(1, 6)])
        k.cyl((0, -4, 0), (0, 3, 0), 5.2, 'castdark', 10, caps=(False, False))
        k.lathe((0, -4.5, 0), (0, 1, 0), [(8.4, 0), (8.4, 1.3), (5.2, 1.6)], 'castdark', 12)
        k.cyl((0, -1, 4.5), (0, -1, 9), 1.5, 'brass', 6)
        snail(-9, 7.8, 2, 4.4, turb, 210, -1, 8)
        k.lathe((0, -4, 0), (0, -1, 0), [(8, 0), (8.6, 3), (8.2, 8), (6.4, 9.6), (5.8, 15), (7.6, 15.2), (7.6, 17), (5, 17), (4.8, 13), (0, 13)], turb, 12)
        if gate:
            k.lathe((9, 4, -12), (0, 1, 0), [(0, 0), (4, 0), (4.4, 1), (4.4, 4), (3.6, 5.5), (0, 6)], 'gold', 10)
            k.cyl((9, 4, -12), (7, -12, -8), .7, 'bolt', 4)


def trumpets(k, points, axis, s=1.0, mat='chrome', h=17, base='cast', screen=False):
    """Velocity stacks at the points (world), all alike."""
    i = k.mark(); p = V(points[0]); r = 4.3 * s
    k.lathe(p, axis, [(r + 1.3, -1), (r + 1.3, 1.4), (r, 2)], base, 10)
    k.lathe(p, axis, [(r * .95, 1), (r * .88, h * .5), (r * .95, h * .75), (r * 1.2, h * .92), (r * 1.52, h), (r * 1.42, h + .5), (r * 1.05, h * .9), (r * .72, h * .6)], mat, 11, angle=50)
    k.lathe(p, axis, [(r * .73, h * .6), (0, h * .6)], 'mesh' if screen else 'hole', 11, weight=.6)
    k.copies(i, [Matrix.Translation(V(q) - p) for q in points[1:]])


def cable(k, pts, r=.8, mat='wireblack', sub=3): k.tube(pts, r, mat, 5, sub, weight=.5)
def hose(k, pts, r=3, mat='rubber', clamps=True, seg=8, sub=3):
    k.tube(pts, r, mat, seg, sub, weight=.7)
    if clamps:
        for a, b in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            d = (V(b) - V(a)).normalized(); k.lathe(V(a) + d * 1.2, d, [(r, 0), (r + .5, 0), (r + .5, 1.4), (r, 1.4)], 'bolt', seg)


def cylinders(n, pitch): return [pitch * (j - (n - 1) / 2) for j in range(n)]
