import os, sys, math, bpy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blocks import *
from bake import export
ENG = {}
def engine(f): ENG[f.__name__] = f; return f
WHITE, RED, BLK, SILV, YEL, BLU, GOLD = (232, 232, 234), (205, 28, 26), (14, 14, 16), (200, 202, 206), (240, 190, 20), (40, 90, 215), (214, 176, 84)


@engine
def fiera_0(k):
    """Kamata V6 2.5: 60 degrees, narrow single-cam covers, a cast intake across the valley."""
    ys = cylinders(3, 27); y0, y1 = -47, 47; R = bank(30)
    case(k, y0, y1, 20, 'iron', filt='red', sump='magnesium'); bell(k, y0, 31)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (22, CR + 4), (44, 27), (30, 39), (0, 22), (-30, 39), (-44, 27), (-22, CR + 4)], 'cast')
    drive(k, y1 + 5, 11, alt=(33, 0), pump=(0, 14), steer=(-33, 2))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 33, 'iron'); head(k, R, y0 + 2, y1, 15, 33, 46)
    headers(k, R, ys, 15, 39, 40, -38, y0 - 2, 3.6, 'steel', tail=26)
    k.mirror(i)
    for s in (1, -1):
        art = game('kamata')
        cover(k, bank(30, s), y0 + 4, y1 - 1, 15, 46, 11, 'machined', 'flat', art, s, cap=s > 0, artw=.8)
    # the intake: a plenum over the valley, six short runners, the throttle at the back
    top = on(k, 'black', game('kamata_k', False), (0, 24, 58), (0, 1, 0), (-1, 0, 0), 18, 18); also(k, top, text([('V6 2.5', 1)], (222, 222, 224), 'exo', None, .2), (0, -10, 58), (0, 1, 0), (-1, 0, 0), 36, 11)
    k.prism([(-15, 43), (15, 43), (18, 47), (17, 54), (13, 58), (-13, 58), (-17, 54), (-18, 47)], y0 + 8, y1 - 8, top, 2.5, weight=1.4)
    i = k.mark()
    for y in ys: k.tube([(14, y, 47), (18, y, 42), (14, y + 1, 33), (10, y + 1, 27)], 4.6, 'cast', 8, 2)
    k.mirror(i)
    k.box((-13, 13), (y0 + 6, y1 - 6), (22, 28), 'cast', 1)
    k.lathe((0, y0 + 9, 50), (0, -1, 0), [(6, 0), (6, 7), (8, 7.3), (8, 9.5), (6.6, 9.5), (6, 6), (0, 6)], 'machined', 12)
    k.box((8, 13), (y0 - .5, y0 + 5), (46, 53), 'black', .6)
    k.bolts([(s * 14.6, y, 56.4) for s in (1, -1) for y in (-34, -11, 11, 34)], (0, 0, 1), 'bolt', 1.4)
    hose(k, [(0, y1 + 3, 22), (6, y1 + 10, 33), (20, y1 + 14, 38), (33, y1 + 12, 36)], 3.4)
    cable(k, [(-12, 38, 40), (-19, 30, 46), (-21, 0, 47), (-19, -30, 46), (-8, -44, 40)])
    i = k.mark()
    k.lathe((8.5, 0, 26), (.35, 0, 1), [(2, 0), (2, 5), (1.3, 7), (0, 7)], 'wireblue', 7); k.copies(i, [move(0, y, 0) for y in ys]+[MIRROR @ move(0, y, 0) for y in ys], keep=False)
    k.cyl((-24, -20, -6), (-24, 6, -6), 6, 'dark', 10, c=1); k.cyl((-28, -14, 2), (-28, 4, 2), 3, 'castdark', 8, c=.8)


@engine
def raggio_0(k):
    """Soldat V12 6.0: 60 degrees, black crinkle covers, twelve crossed silver runners and two plenums."""
    ys = cylinders(6, 21); y0, y1 = -66, 66; R = bank(30)
    case(k, y0, y1, 20, 'cast', filt='red', deep=-46); bell(k, y0, 30)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (22, CR + 4), (45, 28), (31, 41), (0, 24), (-31, 41), (-45, 28), (-22, CR + 4)], 'cast')
    drive(k, y1 + 5, 11, alt=(32, -1), pump=(0, 13), steer=(-32, 0))
    i = k.mark()
    block(k, R, y0 + 2, y1, 14.5, 33); head(k, R, y0 + 2, y1, 14.5, 33, 45)
    headers(k, R, ys, 14.5, 39, 42, -36, y0 - 2, 3.3, 'steel', groups=[ys[:3], ys[3:]], tail=20, seg=6)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(30, s), y0 + 4, y1 - 1, 15, 45, 11, 'crinkle', 'twin', text('SOLDAT', (214, 214, 218), 'roman', None), s, plugs=ys, coil='machined', cap=s > 0, artw=.6)
    tops = []
    for s in (1, -1):
        m = on(k, 'crinkle', text([('V12', 1)], RED, 'roman'), (s * 13, 0, 56.5), (0, 1, 0), (-1, 0, 0), 60, 9)
        k.prism([(s * 13 + a, b) for a, b in [(-8, 43), (8, 43), (9.5, 46), (9.5, 52), (6, 56.5), (-6, 56.5), (-9.5, 52), (-9.5, 46)]], y0 + 6, y1 - 6, m, 2.5, weight=1.3)
        k.lathe((s * 13, y1 - 7, 50), (0, 1, 0), [(5.4, 0), (5.4, 8), (7, 8.2), (7, 10), (5.6, 10), (5, 5), (0, 5)], 'machined', 12)
    i = k.mark()
    k.tube([(9, ys[0], 44), (6, ys[0] + 3, 38), (-5, ys[0] + 6, 32), (-10, ys[0] + 6, 26)], 3.7, 'machined', 7, 2)
    k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [rot('Z', 180) @ move(0, y - ys[0], 0) for y in ys])
    k.box((-13, 13), (y0 + 6, y1 - 6), (21, 27), 'cast', 1)
    hose(k, [(0, y1 + 3, 22), (-5, y1 + 11, 33), (-20, y1 + 14, 40), (-34, y1 + 11, 36)], 3.2)
    cable(k, [(0, 60, 42), (0, 30, 48), (0, -30, 48), (0, -60, 42)], 1.1)
    k.cyl((-24, -20, -6), (-24, 6, -6), 6, 'dark', 10, c=1)


@engine
def fiera_1(k):
    """Kamata V6 3.5 twin turbo: the class 4 car's; red covers, a turbo a side, the intake fed from the front."""
    ys = cylinders(3, 27); y0, y1 = -47, 47; R = bank(30)
    case(k, y0, y1, 20, 'castdark', filt='red'); bell(k, y0, 31)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (22, CR + 4), (44, 27), (30, 39), (0, 22), (-30, 39), (-44, 27), (-22, CR + 4)], 'castdark')
    drive(k, y1 + 5, 12, alt=(0, 37), pump=(0, 13), idle=(-13, 6))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 33, 'castdark'); head(k, R, y0 + 2, y1, 15, 33, 46)
    m = log(k, R, ys, 15, 38, 4.2, 'rust', 8)
    k.tube([m + V((0, 6, 0)), m + V((5, 2, -6)), V((47, -3, -12))], 4.4, 'rust', 8, 2)
    turbo(k, move(47, 6, -21) @ rot('Z', 0), 1.0, 'machined', 'rust')
    k.tube([(47, -13, -21), (47, -26, -24), (42, -42, -34), (40, -72, -36)], 5.4, 'titan', 9, 2, radii=[5.6, 5.4, 5, 5])
    k.lathe((40, -70, -36), (0, -1, 0), [(5.8, 0), (5.8, 5), (4.4, 5), (4.2, 1), (0, 1)], 'titan', 10)
    hose(k, [(34, 14, -14), (30, 34, -4), (31, 58, 12), (24, 60, 34), (15, 54, 47)], 4.2, 'hosered', seg=8, sub=2)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(30, s), y0 + 4, y1 - 1, 15, 46, 11, 'red', 'flat', game('kamata', colour=(236, 236, 238)), s, cap=s > 0, artw=.8)
    top = on(k, 'machined', game('kamata_orange'), (3, 0, 58), (0, 1, 0), (-1, 0, 0), 62, 14); also(k, top, text('V6 TWIN TURBO', BLK, 'exo', None, .2), (-8, 0, 58), (0, 1, 0), (-1, 0, 0), 52, 6)
    k.prism([(-14, 44), (14, 44), (19, 48), (18, 54), (13, 58), (-13, 58), (-18, 54), (-19, 48)], y0 + 4, y1 - 4, top, 2.5, weight=1.4)
    i = k.mark()
    for y in ys: k.tube([(14, y, 47), (18, y, 42), (14, y + 1, 33), (10, y + 1, 27)], 4.8, 'machined', 8, 2)
    k.lathe((14, y1 - 6, 50), (0, 1, 0), [(5.4, 0), (5.4, 9)], 'machined', 10)
    k.mirror(i)
    k.box((-13, 13), (y0 + 6, y1 - 6), (22, 28), 'castdark', 1)
    k.bolts([(s * 14.6, y, 56.4) for s in (1, -1) for y in (-36, -12, 12, 36)], (0, 0, 1), 'boltdark', 1.4)
    i = k.mark()
    k.lathe((8.5, 0, 26), (.35, 0, 1), [(2, 0), (2, 5), (1.3, 7), (0, 7)], 'wireblue', 7); k.copies(i, [move(0, y, 0) for y in ys] + [MIRROR @ move(0, y, 0) for y in ys], keep=False)
    cable(k, [(17, 40, 45), (21, 20, 46), (21, -20, 46), (12, -44, 38)])


@engine
def raggio_1(k):
    """Soldat V12 6.3 R: red covers, twelve velocity stacks down the valley, silver headers in threes."""
    ys = cylinders(6, 21); y0, y1 = -66, 66; R = bank(30)
    case(k, y0, y1, 20, 'cast', filt='blue', deep=-42, sump='magnesium'); bell(k, y0, 27)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (22, CR + 4), (45, 28), (31, 41), (0, 24), (-31, 41), (-45, 28), (-22, CR + 4)], 'magnesium')
    drive(k, y1 + 5, 10, alt=(31, -2), pump=(0, 12))
    i = k.mark()
    block(k, R, y0 + 2, y1, 14.5, 33); head(k, R, y0 + 2, y1, 14.5, 33, 45, 'magnesium')
    headers(k, R, ys, 14.5, 39, 43, -34, y0 - 2, 3.5, 'titan', groups=[ys[:3], ys[3:]], tail=22, seg=6)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(30, s), y0 + 4, y1 - 1, 15, 45, 11, 'red', 'twin', text('SOLDAT', (228, 228, 230), 'roman', None), s, plugs=ys, coil='carbon', cap=s > 0, artw=.6)
    k.box((-13, 13), (y0 + 5, y1 - 5), (21, 29), 'magnesium', 1)
    trumpets(k, [(6.8, y, 38) for y in ys], (.20, 0, 1), 1.05, 'machined', 22, 'dark')
    trumpets(k, [(-6.8, y, 38) for y in ys], (-.20, 0, 1), 1.05, 'machined', 22, 'dark')
    i = k.mark(); k.tube([(6, ys[0], 28), (6.8, ys[0], 38)], 5, 'dark', 9, 1); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    i = k.mark(); k.cyl((13.6, y0 + 8, 40), (13.6, y1 - 8, 40), 1.6, 'gold', 6)
    k.lathe((13, ys[0], 40), (-.6, 0, -1), [(1.6, 0), (1.6, 5), (1, 7), (0, 7)], 'wireblue', 6); k.copies(k.mark() - 1, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.mirror(i)
    hose(k, [(0, y1 + 3, 22), (-5, y1 + 11, 33), (-20, y1 + 14, 40), (-34, y1 + 11, 36)], 3.2, 'hose')
    k.cyl((0, 40, 33), (0, -44, 33), 1.2, 'wireblack', 5)


def v10(k, race, bm='cast'):
    ys = cylinders(5, 22); y0, y1 = -59, 59; R = bank(45 if not race else 45)
    cm = 'magnesium' if race else 'cast'
    case(k, y0, y1, 20, cm if bm == 'cast' else bm, filt='red', deep=-46 if not race else -40); bell(k, y0, 30)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (24, CR + 2), (55, 13), (43, 28), (0, 16), (-43, 28), (-55, 13), (-24, CR + 2)], cm)
    drive(k, y1 + 5, 11, alt=(30, -8), pump=(0, 9), steer=None if race else (-30, -8))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 32, bm); head(k, R, y0 + 2, y1, 15, 32, 44)
    headers(k, R, ys, 15, 38, 48, -36, y0 - 2, 3.6, 'titan' if race else 'steel', tail=24)
    k.mirror(i)
    return ys, y0, y1


@engine
def fatalita_0(k):
    """Assoluto V10 5.0: 90 degrees, black twin-cam covers, two cast plenums bridged over the valley."""
    ys, y0, y1 = v10(k, False)
    for s in (1, -1):
        cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 44, 11, 'crinkle', 'twin', text('ASSOLUTO', (222, 222, 226), 'race', None, .15), s, plugs=ys, coil='red', cap=s > 0, artw=.62)
    for s in (1, -1):
        m = on(k, 'cast', text('V10', RED, 'race', None, .15), (s * 15, 0, 49.5), (0, 1, 0), (-1, 0, 0), 40, 11)
        k.prism([(s * 15 + a, b) for a, b in [(-9, 34), (9, 34), (11, 38), (11, 45), (7, 49.5), (-7, 49.5), (-11, 45), (-11, 38)]], y0 + 5, y1 - 5, m, 2.5, weight=1.4)
        k.lathe((s * 15, y1 - 6, 42), (0, 1, 0), [(6, 0), (6, 8), (7.6, 8.2), (7.6, 10), (6.2, 10), (5.6, 5), (0, 5)], 'machined', 12)
    i = k.mark(); k.tube([(10, ys[0], 38), (6, ys[0] + 2, 34), (-4, ys[0] + 5, 27), (-12, ys[0] + 5, 18)], 4.6, 'machined', 8, 2)
    k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [rot('Z', 180) @ move(0, y - ys[0], 0) for y in ys])
    k.box((-6, 6), (-16, 16), (42, 48.6), 'black', 1); k.box((-16, 16), (y0 + 6, y1 - 6), (12, 17), 'cast', 1)
    im, r = badge('ASSOLUTO'); m = k.decal('black', im, (0, 0, 49.8), (0, 1, 0), (-1, 0, 0), (11 * r, 11)); k.box((-7, 7), (-9, 9), (48, 49.8), m, .5, weight=2.5)
    hose(k, [(0, y1 + 3, 17), (6, y1 + 11, 26), (24, y1 + 13, 30), (38, y1 + 9, 27)], 3.4)
    cable(k, [(24, 50, 36), (28, 20, 38), (28, -30, 38), (10, -56, 30)]); cable(k, [(-24, 50, 36), (-28, 20, 38), (-28, -30, 38), (-10, -56, 30)])


@engine
def fatalita_1(k):
    """Assoluto V10 6.2 R: gold covers, ten stacks under a carbon airbox open at the front, titanium headers."""
    ys, y0, y1 = v10(k, True)
    for s in (1, -1):
        cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 44, 11, 'gold', 'twin', text('ASSOLUTO', BLK, 'race', None, .15), s, plugs=ys, coil='carbon', bolts='boltdark', cap=s > 0, artw=.62)
    i = k.mark(); k.tube([(13, ys[0], 16), (9, ys[0], 27), (8, ys[0], 38)], 5, 'machined', 9, 2)
    k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    k.box((-17, 17), (y0 + 3, y1 - 3), (36, 38.5), 'carbon', .6)
    im, r = badge('ASSOLUTO'); m = k.decal('carbon', im, (0, -30, 60), (0, 1, 0), (-1, 0, 0), (17 * r, 17)); also(k, m, text([('V10', 1), ('6.2 R', .6, RED)], (228, 228, 232), 'race', BLK, .15), (0, 8, 60), (0, 1, 0), (-1, 0, 0), 40, 19)
    k.prism([(-16, 38.5), (16, 38.5), (18, 42), (17, 52), (11, 60), (-11, 60), (-17, 52), (-18, 42)], y0 + 4, y1 - 2, m, 3, weight=1.5, c1=0, caps=(True, False))
    k.prism([(-14, 40), (14, 40), (16, 43), (15, 51), (10, 58), (-10, 58), (-15, 51), (-16, 43)], y1 - 5, y1 - 4, 'hole', 0)
    k.prism([(-14.6, 39.6), (14.6, 39.6), (16.6, 42.6), (15.8, 51.6), (10.5, 58.8), (-10.5, 58.8), (-15.8, 51.6), (-16.6, 42.6)], y1 - 4.5, y1 - 3.4, 'mesh', 0)
    k.bolts([(s * 15.6, y, 37.6) for s in (1, -1) for y in ys], (0, 0, 1), 'gold', 1.4, 2)
    hose(k, [(0, y1 + 3, 16), (6, y1 + 11, 24), (24, y1 + 13, 30), (38, y1 + 9, 27)], 3.2, 'hosered')
    k.box((-15, 15), (y0 + 5, y1 - 5), (12, 16), 'magnesium', 1)


def v8(k, cm='cast', filt='blue', hd='steel', bore=25, block_mat=None, fan=None, half=15.5, r=4, pan='castdark', hx=48, cover_w=44, drv=True):
    ys = cylinders(4, bore); y0, y1 = -(2 * bore + 4), 2 * bore + 4; R = bank(45)
    case(k, y0, y1, 21, block_mat or cm, filt=filt, sump=pan); bell(k, y0, 30)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (24, CR + 2), (52, 12), (41, 25), (0, 14), (-41, 25), (-52, 12), (-24, CR + 2)] if hd != 'ohv' else [(-14, CR - 9), (14, CR - 9), (19, CR + 3), (13, 14), (-13, 14), (-19, CR + 3)], cm if hd != 'ohv' else 'chrome')
    return ys, y0, y1, R


@engine
def bisonte_0(k):
    """Assoluto V8 3.0: 90 degrees, red crinkle covers, a flat cast plenum with the runners in the open."""
    ys, y0, y1, R = v8(k, 'cast', 'blue', bore=23)
    drive(k, y1 + 5, 11, alt=(31, -8), pump=(0, 8), steer=(-31, -8))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 31); head(k, R, y0 + 2, y1, 15, 31, 43)
    headers(k, R, ys, 15, 37, 47, -37, y0 - 2, 3.6, 'steel', tail=26)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 43, 11, 'red', 'twin', text('ASSOLUTO', (232, 232, 234), 'race', None, .15), s, plugs=ys, coil='black', cap=s > 0, artw=.68)
    m = on(k, 'cast', text([('ASSOLUTO', 1), ('V8 32 VALVOLE', .55)], RED, 'race', None, .15), (0, 0, 50), (0, 1, 0), (-1, 0, 0), 66, 17)
    k.prism([(-13, 36), (13, 36), (16, 40), (15, 46), (11, 50), (-11, 50), (-15, 46), (-16, 40)], y0 + 4, y1 - 6, m, 2.5, weight=1.5)
    i = k.mark(); k.tube([(13, ys[0], 41), (22, ys[0], 38), (22, ys[0] + 1, 28), (13, ys[0] + 1, 17)], 4.8, 'machined', 9, 2)
    k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    k.box((-17, 17), (y0 + 6, y1 - 6), (11, 17), 'cast', 1)
    k.lathe((0, y1 - 8, 43), (0, 1, 0), [(6.6, 0), (6.6, 9), (8.6, 9.2), (8.6, 11.5), (7, 11.5), (6.2, 6), (0, 6)], 'machined', 14)
    k.box((8, 13), (y1 - 1, y1 + 4), (39, 47), 'black', .6)
    k.bolts([(s * 12.6, y, 48.3) for s in (1, -1) for y in (-34, -11, 11, 34)], (0, 0, 1), 'bolt', 1.4)
    hose(k, [(0, y1 + 3, 15), (-8, y1 + 11, 23), (-24, y1 + 12, 27), (-36, y1 + 8, 24)], 3.3)
    cable(k, [(27, 44, 33), (30, 10, 34), (30, -30, 34), (12, -50, 26)])


@engine
def bisonte_1(k):
    """Assoluto V8 3.0 R: carbon covers, eight open stacks on slides, bundled titanium headers."""
    ys, y0, y1, R = v8(k, 'magnesium', 'red', bore=23, pan='magnesium')
    drive(k, y1 + 5, 10, alt=(30, -9), pump=(0, 7))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 31); head(k, R, y0 + 2, y1, 15, 31, 43, 'magnesium')
    headers(k, R, ys, 15, 37, 47, -34, y0 - 2, 4, 'titan', tail=30)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 43, 11, 'carbon', 'twin', text('ASSOLUTO', (236, 236, 238), 'race', None, .15), s, plugs=ys, coil='red', cap=s > 0, artw=.68)
    k.box((-17, 17), (y0 + 5, y1 - 5), (10, 18), 'magnesium', 1)
    i = k.mark()
    k.tube([(11, ys[0], 16), (10.4, ys[0], 27), (10.8, ys[0], 34)], 5.4, 'dark', 9, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    for s in (1, -1): trumpets(k, [(s * 10.8, y, 34) for y in ys], (s * .14, 0, 1), 1.25, 'gold', 24, 'machined')
    i = k.mark(); k.cyl((19.5, y0 + 8, 29), (19.5, y1 - 8, 29), 1.7, 'red', 6); j = k.mark()
    k.lathe((18.6, ys[0], 28), (-.7, 0, -1), [(1.8, 0), (1.8, 6), (1.1, 8), (0, 8)], 'wireblack', 6); k.copies(j, [move(0, y - ys[0], 0) for y in ys[1:]]); k.mirror(i)
    im, r = badge('ASSOLUTO'); m = k.decal('black', im, (0, y1 + 3.4, 25), (-1, 0, 0), (0, 0, 1), (15 * r, 15)); k.lathe((0, y1 - 5, 25), (0, 1, 0), [(9, 0), (9, 7), (8, 8.4), (0, 8.4)], m, 16, weight=2)
    k.cyl((0, y0 + 10, 29), (0, y1 - 8, 29), 1.5, 'machined', 6)
    hose(k, [(0, y1 + 3, 13), (-9, y1 + 10, 17), (-26, y1 + 10, 21), (-37, y1 + 7, 22)], 3.1, 'hosered')


def pushrod(k, B, ys, y0, y1, side, art, mat='chrome', shape='finned'):
    """An American head's low cover with fins cast along it."""
    m = 'chrome' if mat == 'chrome' else mat
    cover(k, B, y0 + 5, y1 - 5, 13, 40, 11, m, 'flat', art, side, cap=side > 0, artw=.7)
    with k.at(B):
        i = k.mark(); k.box((-9.5, -8.6), (y0 + 11, y1 - 11), (50, 52.2), m, .3, 0); k.copies(i, [B @ move(18.1, 0, 0) @ B.inverted()])


def american(k, top):
    ys, y0, y1, R = v8(k, 'iron', 'orange' if top else 'blue', 'ohv', bore=26, block_mat='orange' if not top else 'blockblue', pan='chrome')
    bm = 'orange' if not top else 'blockblue'
    i = k.mark()
    block(k, R, y0 + 2, y1, 15.5, 29, bm); head(k, R, y0 + 3, y1 - 1, 13, 29, 40, bm)
    k.mirror(i)
    return ys, y0, y1, R


@engine
def bayonet_0(k):
    """Danver V8 5.7: pushrods, an orange iron block, finned chrome covers, a four-barrel carburettor and the round air cleaner."""
    ys, y0, y1, R = american(k, False)
    drive(k, y1 + 5, 12, alt=(35, 12), pump=(0, 9), steer=(-34, 4), fan=(0, 9), altmat='castdark')
    i = k.mark(); headers(k, R, ys, 13, 34, 47, -38, y0 + 2, 3.9, 'steel', tail=26); k.mirror(i)
    for s in (1, -1): pushrod(k, bank(45, s), ys, y0, y1, s, game('danver'))
    k.prism([(-22, 11), (22, 11), (19, 21), (9, 27), (-9, 27), (-19, 21)], y0 + 5, y1 - 5, 'machined', 1.5)
    i = k.mark(); k.tube([(4, ys[0], 25), (13, ys[0] - 1, 23.5), (21, ys[0] - 2, 13)], 5, 'machined', 8, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]]); k.mirror(i)
    k.box((-9, 9), (-10, 14), (26, 30), 'machined', .8); k.box((-7.5, 7.5), (-9, 13), (30, 40), 'gold', 1.2)
    for s in (1, -1): k.box((s * 8 - 2.5, s * 8 + 2.5), (12, 20), (30, 37), 'gold', .8)
    k.lathe((0, 2, 39), (0, 0, 1), [(12, 0), (27, 1), (28, 2), (28, 3)], 'chrome', 24)
    k.lathe((0, 2, 41.4), (0, 0, 1), [(25, 0), (25, 9)], 'filter', 24)
    m = on(k, 'chrome', game('danver_globe'), (0, 2, 54.4), (0, 1, 0), (-1, 0, 0), 32, 32)
    k.lathe((0, 2, 50), (0, 0, 1), [(28, 0), (28, 1.4), (26, 3.4), (22, 4.4), (0, 4.4)], m, 24, weight=1.5)
    k.lathe((0, 2, 54), (0, 0, 1), [(2, 0), (2.4, 2.4), (0, 3)], 'chrome', 8)
    k.lathe((0, y0 + 11, 24), (0, 0, 1), [(4, 0), (4, 6), (6.4, 7), (6.4, 13), (4.6, 16), (0, 16)], 'black', 12)   # the distributor
    for s in (1, -1): leads(k, bank(45, s), ys, 13, 35, (s * 3, y0 + 11, 40), 'wire', .8)
    hose(k, [(0, y1 + 1, 18), (4, y1 - 2, 27), (12, y1 + 8, 33), (24, y1 + 16, 31)], 3.6)


@engine
def bayonet_1(k):
    """Danver V8 6.2 supercharged: a Roots blower on its belt, the injector's scoop on top, open headers."""
    ys, y0, y1, R = american(k, True)
    drive(k, y1 + 5, 11, alt=(35, 4), pump=(0, 8), altmat='chrome')
    i = k.mark(); headers(k, R, ys, 13, 34, 48, -36, y0 + 2, 4.3, 'chrome', tail=20); k.mirror(i)
    for s in (1, -1): pushrod(k, bank(45, s), ys, y0, y1, s, game('danver'), 'chrome')
    k.prism([(-22, 11), (22, 11), (17, 22), (-17, 22)], y0 + 5, y1 - 5, 'machined', 1.5)
    k.box((-15, 15), (y0 + 8, y1 - 10), (21.5, 24.5), 'dark', .4)
    # the case: two rotors' lobes, ribbed
    prof = [(-14, 24), (14, 24), (17.5, 29), (17.5, 35), (14, 40), (8, 42), (-8, 42), (-14, 40), (-17.5, 35), (-17.5, 29)]
    art = game('danver')
    m = on(k, 'machined', art, (17.5, -2, 32), (0, 1, 0), (0, 0, 1), 34, 9); also(k, m, art, (-17.5, -2, 32), (0, -1, 0), (0, 0, 1), 34, 9)
    k.prism(prof, y0 + 9, y1 - 12, m, 1.5, weight=1.4)
    i = k.mark(); k.prism([(x * 1.05, 33 + (z - 33) * 1.07) for x, z in prof], y0 + 12, y0 + 14, 'machined', .4); k.copies(i, [move(0, 9 * j, 0) for j in (1, 7, 8)])
    k.prism([(x * .96, 33 + (z - 33) * .96) for x, z in prof], y1 - 13, y1 - 4, 'castdark', 1.5)
    k.lathe((0, y1 - 5, 33), (0, 1, 0), [(7, 0), (6, 8), (6, 20)], 'machined', 12)
    k.pulley(0, 33, y1 + 21, 12.5, 11, 'chrome', 20); k.pulley(0, CR, y1 + 20, 12.5, 11, 'chrome', 20); k.cyl((0, y1 + 9, CR), (0, y1 + 16, CR), 6, 'dark', 10)
    k.belt([(0, 33, 12.5), (0, CR, 12.5)], y1 + 21, 9); k.pulley(-13, 8, y1 + 21, 4.5, 10, 'machined', 10)
    # the scoop
    k.box((-11, 11), (-24, 20), (41.6, 46), 'machined', .8)
    with k.at(Matrix(((0, 1, 0, 0), (1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))):   # drawn from the side: the profile's x is the engine's y
        m = on(k, 'black', text([('6.2', 1), ('SUPERCHARGED', .42)], (230, 230, 232), 'race', None, .15), (-2, 13, 53), (1, 0, 0), (0, 0, 1), 32, 12)
        also(k, m, text([('6.2', 1), ('SUPERCHARGED', .42)], (230, 230, 232), 'race', None, .15), (-2, -13, 53), (-1, 0, 0), (0, 0, 1), 32, 12)
        k.prism([(-25, 46), (20, 46), (25, 50), (25, 60), (21, 63), (-6, 63), (-20, 57), (-26, 50)], -13, 13, m, 1.6, weight=1.4)
        i = k.mark(); k.prism([(25, 51), (25.8, 51), (25.8, 59.6), (25, 59.6)], -11, -4.2, 'hole', 0); k.copies(i, [Matrix.Translation((x, 0, 0)) for x in (7.6, 15.2)])
        k.lathe((22, -14, 55), (0, 1, 0), [(0, 0), (1.6, 0), (1.6, 28), (0, 28)], 'chrome', 6)
    k.lathe((0, y0 + 9, 24), (0, 0, 1), [(4, 0), (4, 6), (6.4, 7), (6.4, 13), (4.6, 16), (0, 16)], 'red', 12)
    for s in (1, -1): leads(k, bank(45, s), ys, 13, 35, (s * 3, y0 + 9, 40), 'wireblue', .8)


def inline(k, n, pitch, y0, y1, cm='cast', filt='blue', head_mat='cast', alt=(27, 10), steer=None, damper=11, pan='castdark', fm=None, fil=-1):
    ys = cylinders(n, pitch); B = bank(0)
    case(k, y0, y1, 19, cm, filt=filt, sump=pan, fside=fil); bell(k, y0, 30)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (20, CR + 2), (18, 22), (17, 44), (-17, 44), (-18, 22), (-20, CR + 2)], fm or head_mat)
    drive(k, y1 + 5, damper, alt=alt, pump=(-3, 14), steer=steer)
    block(k, B, y0 + 2, y1, 17, 29, cm); head(k, B, y0 + 2, y1, 17, 29, 45, head_mat)
    return ys, B


def turbo4(k, big, cover_mat, art, cm, plen, pipe, coil, art2, filt):
    y0, y1 = -51, 51
    ys, B = inline(k, 4, 23, y0, y1, cm, filt, alt=(-29, 0))
    cover(k, B, y0 + 4, y1 - 1, 17, 45, 12, cover_mat, 'twin', art, 1, plugs=ys, coil=coil, artw=.6, extra=art2)
    if big:   # a tubular manifold, all to the turbo's flange
        for y in ys:
            p = B @ V((16.5, y, 37)); k.tube([p, p + V((9, 0, 0)), V((37, y * .55 + 4, 22)), V((41 + (1.5 if abs(y) > 20 else -1.5), -1 + y * .07, 14))], 3.7, 'titan', 8, 2, weight=.8)
            k.box((16.4, 18.4), (y - 8, y + 8), (CR + 32, CR + 42), 'castdark', .5)
        k.box((35, 47), (-7, 5), (11, 14), 'steel', .6)
    else:
        m = log(k, B, ys, 17, 37, 4.6, 'rust', 10); k.tube([m, m + V((6, -1, -4)), V((41, -1, 11))], 5, 'rust', 8, 2)
    s = 1.35 if big else 1.05
    turbo(k, move(40, 9 if big else 7, -2 if big else 0), s, 'machined', 'rust' if not big else 'castdark')
    e = 9 - 17 * s if big else 7 - 17 * s
    k.tube([(40, e, -1), (40, e - 9, -6), (37, -42, -26), (36, -80, -34)], 5.6 * (1.1 if big else 1), 'titan' if big else 'steel', 10, 3)
    k.lathe((36, -78, -34), (0, -1, 0), [(6.6, 0), (6.6, 4), (5, 4), (4.8, 0), (0, 0)], 'steel', 10)
    # the compressor's outlet forward, over the front and into the plenum
    k.tube([(36, 15 * s, 13 * s - 6), (32, 40, 22), (18, 60, 33), (-14, 63, 33), (-38, 56, 31), (-43, 44, 28)], 4.6 if big else 4, pipe, 9, 3)
    for p, d in (((31, 42, 23), (-.4, 1, .35)), ((-39, 55, 31), (-.6, -.8, -.2))): k.lathe(p, d, [(5.4, 0), (5.8, .4), (5.8, 5), (5.4, 5.4)], 'rubber' if pipe != 'hose' else 'machined', 10)
    # the intake
    m = on(k, plen, art, (-51.5, -3, 28), (0, -1, 0), (0, 0, 1), 52, 11)
    k.prism([(-51.5, 22), (-48, 18), (-39, 18), (-35, 22), (-35, 32), (-39, 37), (-48, 37), (-51.5, 33)], y0 + 6, y1 - 10, m, 2.5, weight=1.4)
    i = k.mark(); k.tube([(-37, ys[0], 27), (-29, ys[0], 28), (-22, ys[0], 25), (-16, ys[0], 24)], 4.8, 'machined', 9, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.box((-18.6, -16.5), (y0 + 5, y1 - 5), (17, 31), 'cast', .5)
    i = k.mark(); k.lathe((-24, ys[0], 34), (.75, 0, -1), [(1.8, 0), (1.8, 6), (1.2, 9), (0, 9)], 'wireblue', 6); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.cyl((-24, y0 + 8, 35), (-24, y1 - 8, 35), 1.8, 'gold' if big else 'machined', 7)
    k.cyl((-24, -34, -10), (-24, -8, -10), 6, 'dark', 10, c=1); k.cyl((-27, -28, -1), (-27, -10, -1), 3, 'castdark', 8, c=.8)
    cable(k, [(0, 44, 47), (-6, 47, 46), (-14, 38, 43), (-15, 0, 42), (-15, -40, 42)], 1)
    hose(k, [(10, y1 + 4, 26), (12, y1 + 12, 31), (20, y1 + 13, 27), (30, y1 + 10, 12), (33, y1 + 6, -6)], 3)
    k.tube([(-14, 24, 15), (-23, 26, 40), (-24, 26, 47)], .7, 'yellow', 5, 2); k.lathe((-24, 26, 47), (0, 0, 1), [(1.6, 0), (1.6, 2), (0, 2)], 'yellow', 6)


@engine
def prophetie_0(k):
    """Age I4 2.0 turbo: a black crinkle cover, a cast manifold and one turbo; the Kamata-built four of the wiki."""
    im, r = age()
    turbo4(k, False, 'crinkle', text('TURBO 16V', (222, 222, 226), 'exo', None), 'cast', 'cast', 'machined', 'black', ((im, r), (-11.6, -14, 57), (0, 1, 0), (-1, 0, 0), 30, 11), 'blue')


@engine
def prophetie_1(k):
    """Age I4 2.0 turbo Evo: a blue cover, tubular manifold and a big turbo."""
    im, r = age()
    turbo4(k, True, 'blue', text('EVOLUTION', (232, 232, 236), 'exo', None), 'cast', 'machined', 'machined', 'carbon', ((im, r), (-11.6, -14, 57), (0, 1, 0), (-1, 0, 0), 30, 11), 'red')


@engine
def abeille_0(k):
    """Age I4 1.8 turbo: the same four in the Abeille's silver and yellow, laid across the car."""
    im, r = age((16, 16, 18))
    turbo4(k, False, 'cast', text('ABEILLE', BLK, 'wide', None), 'castdark', 'black', 'hose', 'yellow', ((im, r), (-11.6, -14, 57), (0, 1, 0), (-1, 0, 0), 30, 11), 'yellow')


@engine
def abeille_1(k):
    """Age I4 2.0 turbo R: a yellow cover over carbon, the big turbo."""
    im, r = age((16, 16, 18))
    turbo4(k, True, 'yellow', text('ABEILLE', BLK, 'wide', None), 'iron', 'carbon', 'machined', 'carbon', ((im, r), (-11.6, -14, 57), (0, 1, 0), (-1, 0, 0), 30, 11), 'red')


@engine
def esperanza_0(k):
    """Gnade I6 3.2: a straight six with six throttles under a cast plenum and long steel headers."""
    y0, y1 = -68, 68
    ys, B = inline(k, 6, 21, y0, y1, 'iron', 'blue', alt=(29, 2), steer=(-29, -8), fil=-1)
    im, r = badge('GNADE')
    cover(k, B, y0 + 4, y1 - 1, 17, 45, 12, 'crinkle', 'twin', text([('GNADE', 1)], (224, 224, 228), 'roman', None), 1, plugs=ys, coil='black', artw=.55, extra=(text('24 VALVE  3.2', (190, 190, 196), 'roman', None), (-11.6, -8, 57), (0, 1, 0), (-1, 0, 0), 62, 7))
    headers(k, B, ys, 17, 37, 37, -36, y0 + 2, 3.7, 'steel', groups=[ys[:3], ys[3:]], tail=26)
    m = on(k, 'cast', text('GNADE', BLK, 'roman', None), (-53.5, 0, 29), (0, -1, 0), (0, 0, 1), 74, 11)
    k.prism([(-53.5, 23), (-50, 19), (-41, 19), (-37, 23), (-37, 34), (-41, 39), (-50, 39), (-53.5, 35)], y0 + 6, y1 - 8, m, 2.5, weight=1.3)
    i = k.mark(); k.tube([(-38, ys[0], 28), (-31, ys[0], 28), (-24, ys[0], 25), (-16, ys[0], 23)], 4.6, 'machined', 9, 2)
    k.lathe((-29, ys[0], 27.4), (-1, 0, .2), [(5.4, -2), (5.4, 2)], 'dark', 9); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.box((-18.6, -16.5), (y0 + 5, y1 - 5), (16, 30), 'cast', .5)
    k.cyl((-25, y0 + 8, 36), (-25, y1 - 8, 36), 1.7, 'machined', 7)
    i = k.mark(); k.lathe((-24.6, ys[0], 35), (.75, 0, -1), [(1.8, 0), (1.8, 6), (1.2, 9), (0, 9)], 'wireblack', 6); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.tube([(-45, y1 - 12, 29), (-45, y1 + 4, 30), (-34, y1 + 13, 34), (-14, y1 + 15, 36)], 6, 'black', 10, 3); k.lathe((-15, y1 + 15, 36), (1, 0, .1), [(6.8, 0), (6.8, 5), (5.4, 5), (5, 1), (0, 1)], 'rubber', 10)
    k.cyl((-24, -46, -10), (-24, -20, -10), 6, 'dark', 10, c=1); k.cyl((-27, -40, -1), (-27, -22, -1), 3, 'castdark', 8, c=.8)
    m = k.decal('black', im, (0, y1 + 5.3, 31), (-1, 0, 0), (0, 0, 1), (17 * r, 17)); k.box((-8, 8), (y1 + 4, y1 + 5.3), (21, 41), m, .5, weight=2)
    cable(k, [(0, 60, 46), (-7, 62, 45), (-15, 50, 42), (-15.5, 0, 41), (-15, -58, 42)], 1)


@engine
def esperanza_1(k):
    """Gnade I6 4.0: six open stacks, a silver cover with a carbon spine, titanium in two threes."""
    y0, y1 = -68, 68
    ys, B = inline(k, 6, 21, y0, y1, 'cast', 'red', 'magnesium', alt=(28, 0), pan='magnesium')
    im, r = badge('GNADE')
    cover(k, B, y0 + 4, y1 - 1, 17, 45, 12, 'blue', 'twin', text([('GNADE', 1)], (236, 236, 240), 'roman', None), 1, plugs=ys, coil='carbon', artw=.55, extra=(text('4.0 DOHC 24 VALVE', (214, 176, 84), 'roman', None), (-11.6, -8, 57), (0, 1, 0), (-1, 0, 0), 70, 7))
    headers(k, B, ys, 17, 37, 39, -34, y0 + 2, 4.1, 'titan', groups=[ys[:3], ys[3:]], tail=28)
    i = k.mark(); k.tube([(-16, ys[0], 23), (-24, ys[0], 25), (-33, ys[0], 29)], 5.4, 'machined', 10, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    trumpets(k, [(-33, y, 29) for y in ys], (-1, 0, .42), 1.3, 'chrome', 23, 'dark')
    k.box((-18.6, -16.5), (y0 + 5, y1 - 5), (15, 31), 'magnesium', .5)
    k.cyl((-26, y0 + 8, 35), (-26, y1 - 8, 35), 1.8, 'gold', 7)
    i = k.mark(); k.lathe((-25.6, ys[0], 34.6), (.6, 0, -1), [(1.8, 0), (1.8, 6), (1.2, 9), (0, 9)], 'wireblue', 6); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    k.cyl((-29, y0 + 8, 20), (-29, y1 - 8, 20), 1.1, 'bolt', 6)
    k.cyl((-24, -46, -10), (-24, -20, -10), 6, 'dark', 10, c=1); k.cyl((-27, -40, -1), (-27, -22, -1), 3, 'castdark', 8, c=.8)
    m = k.decal('black', im, (0, y1 + 5.3, 31), (-1, 0, 0), (0, 0, 1), (17 * r, 17)); k.box((-8, 8), (y1 + 4, y1 + 5.3), (21, 41), m, .5, weight=2)
    hose(k, [(10, y1 + 4, 20), (14, y1 + 12, 23), (24, y1 + 13, 17), (32, y1 + 9, 14)], 3.2, 'hose')
    cable(k, [(0, 60, 46), (7, 62, 45), (15, 50, 44), (15.5, 0, 43), (15, -58, 43)], 1)


def flat6(k, water):
    ys = cylinders(3, 30); y0, y1 = -48, 48; B = bank(90)
    cm = 'cast' if water else 'magnesium'
    case(k, y0, y1, 21, cm, top=CR + 19, filt='blue' if water else None, deep=-37, sump='castdark')
    bell(k, y0, 30, cm)
    front(k, y1, [(-17, CR - 9), (17, CR - 9), (21, CR), (17, CR + 17), (-17, CR + 17), (-21, CR)], cm)
    return ys, y0, y1, B


def twin(k, B, ys, half, s, comp, pipe, up):
    """A turbo a side under the heads, the exhaust to the rear, the boost up to the intake."""
    i = k.mark()
    m = log(k, B, ys, half, 41, 4.2, 'rust', 8)
    k.tube([m + V((0, -6, 0)), m + V((3, -14, -1)), V((47, -31, -31 + 10 * s))], 4.4, 'rust', 8, 2)
    turbo(k, move(47, -34, -36) , s, comp, 'rust')
    k.tube([(47, -34 - 17 * s, -36), (46, -62, -37), (43, -76, -37)], 5.6, 'steel', 10, 2)
    k.lathe((43, -75, -37), (0, -1, 0), [(6.6, 0), (6.6, 6), (5, 6), (4.8, 1), (0, 1)], 'steel', 10)
    k.tube(up, 4.2, pipe, 9, 3)
    k.mirror(i)


@engine
def eo_0(k):
    """Himmel flat six 3.6 turbo, air-cooled: finned barrels, the tall fan and its shroud, a turbo a side."""
    ys, y0, y1, B = flat6(k, False)
    i = k.mark()
    fins(k, B, ys, 14.4, 17, 38, 'cast', 5)
    with k.at(B):
        for j in range(1): 
            q = k.mark(); k.box((-12, 12), (ys[0] - 13.4, ys[0] + 13.4), (38, 51), 'cast', 1.4); k.copies(q, [B @ move(0, y - ys[0], 0) @ B.inverted() for y in ys[1:]])
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(90, s), y0 + 3, y1 - 3, 13, 51, 8, 'black', 'flat', game('himmel', False), s, cap=False, artw=.8)
    # the fan in its housing, belt driven
    zf = 28
    k.lathe((0, y1 - 16, zf), (0, 1, 0), [(19, 0), (22.5, 6), (22.5, 17), (23.6, 17.4), (23.6, 19), (21, 19), (20.6, 8), (0, 8)], 'magnesium', 22)
    q = k.mark()
    with k.at(move(0, y1 - 3, zf)):
        with k.at(rot('Y', 0) @ move(0, 0, 13.6) @ rot('Z', 34)): k.box((-3.4, 3.4), (-.4, .4), (-6, 6.6), 'redgloss', .3, 0)
    c = move(0, 0, zf); k.copies(q, [c @ rot('Y', 360 / 11 * j) @ c.inverted() for j in range(1, 11)])
    k.lathe((0, y1 - 8, zf), (0, 1, 0), [(8, 0), (8, 8), (7, 9.4), (0, 9.4)], 'machined', 14)
    k.pulley(0, zf, y1 + 6, 8, 5, 'machined', 14); k.pulley(0, CR, y1 + 6, 11, 6, 'dark', 16); k.belt([(0, zf, 8), (0, CR, 11)], y1 + 6, 4)
    # the shroud over the barrels
    im = game('himmel_wide')
    m = on(k, 'black', im, (0, -12, 21), (0, 1, 0), (-1, 0, 0), 48, 11)
    k.prism([(-44, 1.5), (44, 1.5), (42, 6), (20, 14), (14, 21), (-14, 21), (-20, 14), (-42, 6)], y0 + 4, y1 - 17, m, 1.5, weight=1.2)
    # the intake: a central box, three runners a side
    m = on(k, 'cast', text([('3.6', 1), ('TURBO', .7, RED)], BLK, 'exo', None, .2), (0, -14, 45), (0, 1, 0), (-1, 0, 0), 40, 16)
    k.prism([(-11, 31), (11, 31), (13, 34), (13, 41), (9, 45), (-9, 45), (-13, 41), (-13, 34)], y0 + 2, y1 - 26, m, 2, weight=1.5)
    i = k.mark(); k.tube([(11, ys[0] - 4, 38), (23, ys[0] - 3, 38), (33, ys[0], 28), (37, ys[0], 2)], 4.2, 'machined', 9, 3); k.copies(i, [move(0, 21, 0), move(0, 42, 0)]); k.mirror(i)
    twin(k, B, ys, 12, .9, 'machined', 'machined', [(38, -20, -24), (49, -4, -38), (47, 30, -39), (40, 56, -28), (37, 58, 0), (29, 50, 26), (12, 14, 39)])
    i = k.mark(); cable(k, [(16, 10, 23), (40, 8, 16), (57, 4, 0), (52, 0, -20)], .9, 'wire'); k.copies(i, [move(0, -26, 0)]); k.mirror(i)


@engine
def eo_1(k):
    """Himmel flat six 3.6 turbo, water-cooled: closed blocks, a broad carbon airbox and larger turbos."""
    ys, y0, y1, B = flat6(k, True)
    i = k.mark(); block(k, B, y0 + 2, y1, 14, 36, 'cast', 16); head(k, B, y0 + 2, y1, 14, 36, 49); k.mirror(i)
    for s in (1, -1):
        cover(k, bank(90, s), y0 + 3, y1 - 2, 14, 49, 10, 'red', 'flat', game('himmel', False), s, cap=False, artw=.72)
    drive(k, y1 + 5, 11, alt=(27, 13), pump=(-14, 9), steer=None, idle=(6, 18))
    # the runners and the airbox
    i = k.mark(); k.tube([(18, ys[0], 27), (32, ys[0], 27), (42, ys[0], 18), (43, ys[0], 0)], 5, 'machined', 9, 3); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]]); k.mirror(i)
    k.box((-30, 30), (y0 + 6, y1 - 8), (4, 9), 'castdark', 1)
    k.cyl((0, y0 + 14, 12), (0, y1 - 16, 12), 6, 'castdark', 10)
    m = on(k, 'carbon', game('himmel_x'), (0, 24, 40), (0, 1, 0), (-1, 0, 0), 30, 28); also(k, m, text([('3.6', 1), ('TURBO', .6, RED)], (232, 232, 236), 'exo', BLK, .2), (0, -16, 40), (0, 1, 0), (-1, 0, 0), 32, 24)
    k.prism([(-20, 20), (20, 20), (24, 24), (24, 32), (17, 40), (-17, 40), (-24, 32), (-24, 24)], y0 + 5, y1 - 5, m, 3, weight=1.5)
    k.bolts([(s * 18.4, y, 38) for s in (1, -1) for y in (-34, 0, 34)], (0, 0, 1), 'bolt', 1.5, 1.6)
    k.lathe((0, y1 - 7, 30), (0, 1, 0), [(7, 0), (7, 9), (8.8, 9.3), (8.8, 11.5), (7.2, 11.5), (6.4, 6), (0, 6)], 'machined', 14)
    twin(k, B, ys, 14, 1.12, 'machined', 'machined', [(38, -19, -22), (50, -2, -40), (50, 32, -41), (45, 58, -28), (40, 62, 2), (27, 56, 25), (15, 40, 31)])
    hose(k, [(-14, y1 + 4, 17), (-20, y1 + 10, 22), (-34, y1 + 8, 14), (-42, y1 + 3, 0)], 3.3, 'hosered')
    i = k.mark()
    with k.at(B):
        k.lathe((-9, ys[0], 58), (0, 0, 1), [(3, -.6), (3, 1.4), (2, 2.2), (0, 2.2)], 'black', 10); k.copies(k.mark() - 1, [B @ move(0, y - ys[0], 0) @ B.inverted() for y in ys[1:]])


# ---- the secret cars
@engine
def hijack(k):
    """Danver V10 6.0: the truck's; an orange iron block at 90 degrees, tall black covers, a cast tunnel ram under one great scoop."""
    ys, y0, y1 = v10(k, False, 'orange')
    for s in (1, -1):
        cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 44, 12, 'crinkle', 'flat', game('danver_word'), s, cap=s > 0, artw=.6)
    i = k.mark(); k.tube([(13, ys[0], 16), (10, ys[0], 28), (6, ys[0], 40)], 5.4, 'machined', 9, 2)
    k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    k.box((-16, 16), (y0 + 5, y1 - 5), (12, 17), 'cast', 1)
    m = on(k, 'machined', text('V10  6.0', RED, 'race', None, .15), (14.4, 0, 43.5), (0, 1, 0), (0, 0, 1), 46, 6); also(k, m, text('V10  6.0', RED, 'race', None, .15), (-14.4, 0, 43.5), (0, -1, 0), (0, 0, 1), 46, 6)
    k.box((-14.4, 14.4), (y0 + 6, y1 - 6), (38, 49), m, 1.4, weight=1.4)
    k.bolts([(s * 12.4, y, 49) for s in (1, -1) for y in (-46, -23, 0, 23, 46)], (0, 0, 1), 'bolt', 1.4)
    with k.at(Matrix(((0, 1, 0, 0), (1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))):   # the scoop, from the side as bayonet_1's
        art = text([('HIJACK', 1)], YEL, 'race', None, .15)
        m = on(k, 'black', art, (4, 13.4, 58), (1, 0, 0), (0, 0, 1), 44, 10); also(k, m, art, (4, -13.4, 58), (-1, 0, 0), (0, 0, 1), 44, 10)
        k.prism([(-34, 49), (30, 49), (36, 53), (36, 65), (31, 68), (0, 68), (-26, 61), (-35, 53)], -13.4, 13.4, m, 1.8, weight=1.4)
        i = k.mark(); k.prism([(36, 54), (36.9, 54), (36.9, 64.6), (36, 64.6)], -11.4, -4.2, 'hole', 0); k.copies(i, [Matrix.Translation((x, 0, 0)) for x in (7.8, 15.6)])
    hose(k, [(0, y1 + 3, 17), (6, y1 + 11, 26), (24, y1 + 13, 30), (38, y1 + 9, 27)], 3.6)
    cable(k, [(24, 50, 36), (28, 20, 38), (28, -30, 38), (10, -56, 30)]); cable(k, [(-24, 50, 36), (-28, 20, 38), (-28, -30, 38), (-10, -56, 30)])


@engine
def wild_gang(k):
    """Terrazi I4 1.0: a motorcycle's four for a micro car; short, a red cover, four stacks at the back and a bundle of titanium at the front."""
    y0, y1 = -39, 39
    ys, B = inline(k, 4, 17, y0, y1, 'castdark', 'yellow', 'magnesium', alt=(26, 4), damper=9, pan='magnesium')
    cover(k, B, y0 + 4, y1 - 1, 17, 45, 11, 'red', 'twin', text('TERRAZI', WHITE, 'wide', None, .15), 1, plugs=ys, coil='carbon', bolts='gold', artw=.7, extra=(text('16V 12000rpm', GOLD, 'exo', None, .15), (-10.6, -4, 56), (0, 1, 0), (-1, 0, 0), 40, 6))
    headers(k, B, ys, 17, 37, 38, -30, y0 - 2, 3.4, 'titan', tail=30)
    i = k.mark(); k.tube([(-16, ys[0], 24), (-24, ys[0], 27), (-31, ys[0], 32)], 5, 'machined', 10, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    trumpets(k, [(-31, y, 32) for y in ys], (-1, 0, .7), 1.2, 'gold', 21, 'dark')
    k.box((-18.6, -16.5), (y0 + 5, y1 - 5), (16, 32), 'magnesium', .5)
    k.cyl((-24, y0 + 6, 37), (-24, y1 - 6, 37), 1.7, 'red', 7)
    i = k.mark(); k.lathe((-23.6, ys[0], 36.4), (.6, 0, -1), [(1.8, 0), (1.8, 6), (1.2, 9), (0, 9)], 'wireblack', 6); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]])
    # the gearbox is part of the case, its clutch at the side
    k.prism([(-46, -34), (-18, -40), (-18, -4), (-34, 0), (-47, -8)], y0 + 6, y1 - 10, 'castdark', 2)
    m = on(k, 'gold', text('7', BLK, 'race', None, .15), (-30, y1 - 5, -18), (-1, 0, 0), (0, 0, 1), 12, 12); k.lathe((-32, y1 - 11, -19), (0, 1, 0), [(15, 0), (15, 3), (13, 5.6), (0, 6)], m, 20, weight=1.4)
    hose(k, [(10, y1 + 4, 20), (14, y1 + 12, 23), (24, y1 + 13, 17), (30, y1 + 9, 14)], 3, 'hosered')
    cable(k, [(0, 34, 46), (7, 35, 45), (15, 26, 44), (15.5, 0, 43), (12, -34, 44)], .9)


def saint(k, cm, cov, art, filt, pipes, stacks, base, rail, coil):
    """The Angelus's and the Crinale's: a light V12 with stacks at 14000 revs, the two each other's negative."""
    ys = cylinders(6, 20); y0, y1 = -63, 63; R = bank(35)
    case(k, y0, y1, 19, cm, filt=filt, deep=-38, sump=cm); bell(k, y0, 26)
    front(k, y1, [(-15, CR - 9), (15, CR - 9), (22, CR + 3), (49, 23), (36, 37), (0, 20), (-36, 37), (-49, 23), (-22, CR + 3)], cm)
    drive(k, y1 + 5, 9.5, alt=(31, -5), pump=(0, 11))
    i = k.mark()
    block(k, R, y0 + 2, y1, 14, 32, cm); head(k, R, y0 + 2, y1, 14, 32, 44, cm)
    headers(k, R, ys, 14, 38, 45, -32, y0 - 2, 3.3, pipes, groups=[ys[:3], ys[3:]], tail=24, seg=6)
    k.mirror(i)
    for s in (1, -1):
        cover(k, bank(35, s), y0 + 4, y1 - 1, 15, 44, 11, cov, 'twin', art, s, plugs=ys, coil=coil, bolts='gold', cap=s > 0, artw=.62)
    k.box((-14, 14), (y0 + 5, y1 - 5), (17, 25), cm, 1)
    i = k.mark(); k.tube([(7, ys[0], 24), (8, ys[0], 37)], 4.8, 'dark', 9, 1); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]] + [MIRROR @ move(0, y - ys[0], 0) for y in ys])
    for s in (1, -1): trumpets(k, [(s * 8, y, 37) for y in ys], (s * .16, 0, 1), 1.05, stacks, 24, base)
    i = k.mark(); k.cyl((15.4, y0 + 8, 40), (15.4, y1 - 8, 40), 1.6, rail, 6); k.mirror(i)
    hose(k, [(0, y1 + 3, 20), (-5, y1 + 11, 30), (-20, y1 + 14, 37), (-36, y1 + 10, 32)], 3.1, 'hose' if cov == 'white' else 'hosered')
    return ys, y0, y1


@engine
def angelus(k):
    """Kamata V12 3.0: white covers and golden stacks."""
    saint(k, 'cast', 'white', game('kamata', colour=(196, 150, 50)), 'blue', 'chrome', 'gold', 'machined', 'blue', 'gold')


@engine
def crinale(k):
    """Soldat V12 3.0: black covers, red stacks and rusted pipes."""
    saint(k, 'castdark', 'crinkle', text('SOLDAT', (214, 24, 22), 'roman', None), 'red', 'titan', 'red', 'dark', 'gold', 'red')


@engine
def ecureuil(k):
    """Age flat two: the angel's and the devil's; two finned barrels, a fan at the front and one tall carburettor in the middle."""
    ys = [6, -6]; y0, y1 = -24, 24
    case(k, y0, y1, 17, 'cast', filt=None, deep=-36, sump='cast'); bell(k, y0, 25)
    k.lathe((0, y1 - 2, CR + 2), (0, 1, 0), [(18, 0), (18, 5), (14, 8), (0, 8)], 'cast', 18)
    for s, y in ((1, ys[0]), (-1, ys[1])):
        B = bank(90, s)
        fins(k, B, [y], 15, 17, 41, 'cast', 7)
        with k.at(B): k.box((-13, 13), (y - 14, y + 14), (41, 53), 'cast', 1.6)
        cover(k, B, y - 13, y + 13, 12.5, 53, 7, 'red', 'flat', text('AGE', WHITE, 'wide', None), s, cap=False, artw=.8)
        # its own exhaust, round to the back
        k.tube([(s * 47, y - 12, CR - 4), (s * 48, y - 20, CR - 10), (s * 42, y - 34, -32), (s * 20, -46, -36), (s * 12, -62, -36)], 3.8, 'steel', 9, 3)
        k.tube([(s * 6, 0, 24), (s * 20, 2 * s, 25), (s * 38, y + 4 * s, 16), (s * 46, y + 3 * s, 0)], 4.2, 'machined', 9, 3)
        cable(k, [(s * 10, 18, 4), (s * 26, 20, 8), (s * 50, y + 10, 2), (s * 56, y + 6, CR)], 1.1, 'wire')
        k.box((s * 6 - 3, s * 6 + 3), (15, 21), (-2, 6), 'black', .6)
    k.lathe((0, -58, -36), (0, -1, 0), [(5, -3), (17, 0), (17, 14), (12, 16), (4.4, 16), (4.4, 26), (3.6, 26), (3.4, 20), (0, 20)], 'rust', 14, scale=(1, 1))
    # the fan and its cowl
    k.lathe((0, y1 + 6, CR + 2), (0, 1, 0), [(27, -6), (29, 0), (29, 11), (30, 11.4), (30, 13), (27.4, 13), (27, 2), (0, 2)], 'black', 24)
    q = k.mark()
    c = move(0, 0, CR + 2)
    with k.at(move(0, y1 + 12, CR + 2)):
        with k.at(move(0, 0, 16.5) @ rot('Z', 34)): k.box((-4, 4), (-.5, .5), (-9, 9.4), 'machined', .3, 0)
    k.copies(q, [c @ rot('Y', 40 * j) @ c.inverted() for j in range(1, 9)])
    k.lathe((0, y1 + 9, CR + 2), (0, 1, 0), [(8, 0), (8, 6), (6, 8), (0, 8.4)], 'machined', 14)
    # the manifold, the carburettor and its air cleaner
    k.box((-9, 9), (-8, 8), (-1, 20), 'cast', 1.2); k.box((-7, 7), (-7, 9), (20, 33), 'gold', 1.2); k.box((7, 11), (-4, 4), (22, 30), 'gold', .8)
    k.lathe((0, 1, 33), (0, 0, 1), [(6, 0), (6, 3), (19, 4), (20, 5), (20, 7)], 'black', 22)
    k.lathe((0, 1, 40), (0, 0, 1), [(17.6, 0), (17.6, 9)], 'filter', 22)
    im, r = age(WHITE); m = on(k, 'black', (im, r), (0, 1, 53.4), (0, 1, 0), (-1, 0, 0), 26, 12)
    k.lathe((0, 1, 49), (0, 0, 1), [(20, 0), (20, 1.4), (18, 3.4), (15, 4.4), (0, 4.4)], m, 22, weight=1.5)
    k.lathe((-15, -19, 1), (0, 0, 1), [(6, 0), (6, 12), (4, 14), (2, 14.4), (2, 17), (0, 17)], 'castdark', 12)
    k.tube([(14, -14, 0), (17, -16, 16), (17, -16, 24)], .7, 'yellow', 5, 2); k.lathe((17, -16, 24), (0, 0, 1), [(1.8, 0), (1.8, 2.2), (0, 2.2)], 'yellow', 6)


def pac(size=512):
    """Himself, from above."""
    im = Image.new('RGBA', (size, size), (12, 12, 16, 0)); d = ImageDraw.Draw(im); e = size * .02
    d.ellipse((0, 0, size - 1, size - 1), fill=(12, 12, 16, 255))
    d.pieslice((e, e, size - e, size - e), 38, 322, fill=(250, 208, 0, 255)); s = size / 512
    d.ellipse((262 * s, 92 * s, 314 * s, 144 * s), fill=(12, 12, 16, 255))
    for x in (330, 410, 480): d.ellipse(((x - 17) * s, 239 * s, (x + 17) * s, 273 * s), fill=(255, 196, 160, 255))
    return picture(im, 'pac'), 1.0


@engine
def pac_man(k):
    """Namco V8, fuelled by fruit: yellow covers, himself as the air cleaner, two cherries where the fuel goes in and the four ghosts on the pipes."""
    ys, y0, y1, R = v8(k, 'cast', 'red', bore=23, pan='chrome')
    drive(k, y1 + 5, 11, alt=(31, -8), pump=(0, 8), steer=(-31, -8))
    i = k.mark()
    block(k, R, y0 + 2, y1, 15, 31, 'castdark'); head(k, R, y0 + 2, y1, 15, 31, 43)
    headers(k, R, ys, 15, 37, 47, -37, y0 - 2, 3.8, 'chrome', tail=26)
    k.mirror(i)
    for s in (1, -1): cover(k, bank(45, s), y0 + 4, y1 - 1, 16, 43, 11, 'yellow', 'flat', text('NAMCO', (214, 24, 22), 'wide', None), s, cap=False, artw=.74)
    k.prism([(-20, 11), (20, 11), (17, 21), (9, 27), (-9, 27), (-17, 21)], y0 + 5, y1 - 5, 'machined', 1.5)
    i = k.mark(); k.tube([(4, ys[0], 25), (13, ys[0], 25), (21, ys[0], 14)], 4.8, 'machined', 8, 2); k.copies(i, [move(0, y - ys[0], 0) for y in ys[1:]]); k.mirror(i)
    k.box((-8, 8), (-9, 13), (26, 41), 'black', 1.2)
    k.lathe((0, 2, 40), (0, 0, 1), [(12, 0), (28, 1), (29, 2), (29, 3)], 'chrome', 28)
    k.lathe((0, 2, 42.4), (0, 0, 1), [(26, 0), (26, 9)], 'filter', 28)
    m = on(k, 'yellow', pac(), (0, 2, 55.4), (0, 1, 0), (-1, 0, 0), 49, 49)
    k.lathe((0, 2, 51), (0, 0, 1), [(29, 0), (29, 1.6), (27.6, 3.6), (25, 4.4), (0, 4.4)], m, 32, weight=1.8)
    for x, y, z in ((-6, y0 + 9, 34), (7, y0 + 7, 31)):   # the cherries
        k.lathe((x, y, z - 6.4), (0, 0, 1), [(0, 0), (4, .9), (6.2, 3.2), (6.8, 6.4), (6, 9.6), (3.4, 11.6), (1, 11), (0, 11)], 'redgloss', 14)
        k.tube([(x, y, z + 4.4), (x * .8, y + 2, z + 14), (1, y0 + 14, 56), (5, y0 + 18, 60)], .9, 'green', 5, 3)
    i = k.mark()
    for y, c in zip(ys, ('red', 'pink', 'cyan', 'orange')):   # and the ghosts, before the ports
        k.lathe((R @ V((21, y, 47))), (0, 0, 1), [(4.4, 0), (4.6, 5), (3.9, 8), (2.2, 9.8), (0, 10.4)], c, 12)
        for q in (-1.5, 1.5):
            e = (R @ V((21, y, 47))) + V((3.4, q, 6)); k.lathe(e, (1, 0, .1), [(1.35, 0), (1.2, .8), (0, 1.1)], 'white', 8); k.lathe(e + V((1.0, 0, .1)), (1, 0, .1), [(.6, 0), (.5, .4), (0, .5)], 'blue', 6)
    k.mirror(i)
    hose(k, [(0, y1 + 3, 15), (-8, y1 + 11, 23), (-24, y1 + 12, 27), (-36, y1 + 8, 24)], 3.3, 'hosered')


def build(names, out='out', size=1024):
    os.makedirs(out, exist_ok=True)
    for n in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        k = Kit(); ENG[n](k); print(n, k.triangles(), 'tris'); export(k, f'{out}/{n}.kem', size)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(f'{out}/{n}.blend'), compress=True)
if __name__ == '__main__': build(sys.argv[1:] or list(ENG))
