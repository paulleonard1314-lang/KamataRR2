"""The Prophetie's, the Himmel's and the Fiera's tail lamps, drawn anew.

The Prophetie's: RR2 has it in a handful of colours, scattered as dots, which up close look like dirt on the lens.

The layout is RR2's: a tall red lamp and a clear strip with five small reflectors along its lower edge. The look is RRV's: smooth, brightest in the middle, darker towards the edge."""
import cv2
import numpy as np

BOX = (0, 0, .126, .171)        # the lamp's place in the car's picture
SIZE = (224, 304)
FINE = 3
# in 560 by 760, the place's own measure: the edge between the red and the clear part, and the reflectors' middles
EDGE = np.array([(60, 634), (120, 628), (210, 603), (330, 580), (450, 570), (560, 566)], float)
BULBS = np.array([(196, 630), (258, 619), (322, 611), (388, 607), (452, 608)], float)


def soft(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (np.asarray(b, float) - a) * t[..., None]


def hump(x, y, at, wide, turn=0.):
    c, s = np.cos(turn), np.sin(turn)
    u, v = ((x - at[0]) * c + (y - at[1]) * s) / wide[0], ((y - at[1]) * c - (x - at[0]) * s) / wide[1]
    return np.exp(-(u * u + v * v))


def drawn():
    w, h = SIZE[0] * FINE, SIZE[1] * FINE
    y, x = np.mgrid[0:h, 0:w].astype(float)
    x, y = (x + .5) / w * 560, (y + .5) / h * 760
    edge = np.interp(x, EDGE[:, 0], EDGE[:, 1])
    # the red part: two chambers, the upper one shallower, each with its light in the middle
    lean = .26                                      # the lamp leans as it goes down
    across = x - (205 + lean * (y - 200))
    red = np.zeros((h, w, 3)) + (104., 8., 9.)
    red = mix(red, (206, 26, 21), .95 * hump(x, y, (236, 392), (120, 150), -.2))
    red = mix(red, (168, 24, 21), .75 * hump(x, y, (212, 168), (74, 105), -.12))
    ribs = .5 + .5 * np.cos(across / 15 * 2 * np.pi)
    red *= (1 - .11 * ribs * soft(270, 300, y))[..., None]
    step = 272 + .10 * (x - 200)
    red *= (1 - .6 * np.exp(-((y - step) / 6) ** 2))[..., None]
    red = mix(red, (214, 74, 62), .5 * np.exp(-((y - step - 13) / 5) ** 2) * hump(x, y, (225, 285), (85, 60)))
    red *= (1 - .45 * soft(edge - 60, edge, y))[..., None]
    # the clear part
    clear = np.zeros((h, w, 3)) + (188., 190., 194.)
    clear = mix(clear, (128, 130, 136), soft(edge + 8, edge + 95, y))
    for at in BULBS:
        d = np.hypot((x - at[0]) / 25, (y - at[1]) / 23)
        clear = mix(clear, (74, 75, 80), .8 * np.exp(-((d - 1.08) / .16) ** 2))
        clear = mix(clear, (244, 245, 246), .9 * np.exp(-(d / .75) ** 2))
        clear = mix(clear, (196, 92, 82), .5 * np.exp(-(np.hypot((x - at[0]) / 25, (y - at[1] - 4) / 23) / .3) ** 2))
    below = soft(edge - 1.5, edge + 1.5, y)[..., None]
    whole = clear * below + red * (1 - below)
    whole *= (1 - .85 * np.exp(-((y - edge) / 5.5) ** 2))[..., None]
    small = cv2.resize(np.float32(whole), SIZE, interpolation=cv2.INTER_AREA)
    picture = np.full((SIZE[1], SIZE[0], 4), 255, np.uint8)
    picture[..., :3] = np.clip(small, 0, 255)
    return [picture, None, 0]


def place(uv):
    """from the car's picture to this one"""
    return (np.asarray(uv, float) - BOX[:2]) / (np.array(BOX[2:]) - BOX[:2])


GLOW = (0, 568, 608, 672)       # where the lit lamp is in the drawn picture, 1024 wide


def lit(picture):
    """RR2's light without its blotches: (picture, place in the drawn one -> place in this one)"""
    left, top, right, bottom = GLOW
    part = picture[0][top:bottom, left:right].astype(np.float32)
    part[..., :3] *= part[..., 3:] / 255
    part = cv2.GaussianBlur(part, (0, 0), 4.5)
    part[..., :3] *= 255 / np.maximum(part[..., 3:], 1)
    corner, size = np.array([left, top]) / 1024, np.array([right - left, bottom - top]) / 1024
    return [np.uint8(np.clip(part, 0, 255)), None, 0], lambda uv: (np.asarray(uv, float) - corner) / size


# --- the Himmel's: a fan of light diodes over an amber corner. RR2 draws each as a smear; here they are round, and the lit ones have a hot middle

FAN = (524, 666, 690, 726)      # the lamp's place in the car's picture, 1024 wide; what follows is in the same measure
OUTLINE = np.array([(549.2, 670.5), (647.8, 685.4), (665.7, 693.7), (677.5, 708.3), (686.3, 723.4), (528.5, 723.4), (531, 704.3)])
AMBER = np.array([(520, 706.6), (560, 707), (572, 708), (579, 710.5), (585, 715), (589, 720), (591, 730)], float)
SHARP = 3                       # texels to one of the car's picture
STRINGS, PITCH = 13, 8.2


def along(path, steps):
    path = np.asarray(path, float)
    far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    at = np.asarray(steps) * far[-1]
    return np.stack([np.interp(at, far, path[:, i]) for i in (0, 1)], 1)


def diodes():
    """[(x, y, radius)]"""
    starts = along([(537.5, 701.5), (571, 702.5), (583, 706), (592, 712), (596, 718.7)], np.linspace(0, 1, STRINGS))
    turns = np.radians(np.interp(np.linspace(0, 1, STRINGS), (0, .5, 1), (-64, -41, 0)))
    edges = [(OUTLINE[i], OUTLINE[(i + 1) % len(OUTLINE)]) for i in range(len(OUTLINE))]
    made = []
    for start, turn in zip(starts, turns):
        way = np.array([np.cos(turn), np.sin(turn)])
        reach = []
        for a, b in edges:
            m = np.stack([way, a - b], 1)
            if abs(np.linalg.det(m)) > 1e-9:
                t, s = np.linalg.solve(m, a - start)
                if t > 0 and 0 <= s <= 1:
                    reach.append(t)
        long = min(reach) - 4.6
        count = max(1, int(round(long / PITCH)))
        for t in np.linspace(0, long, count + 1):
            p, r = start + way * t, np.interp(t, (0, 70), (2.5, 3.5))
            if min(abs((b - a)[0] * (p - a)[1] - (b - a)[1] * (p - a)[0]) / np.linalg.norm(b - a) for a, b in edges) > r + .6:
                made.append((*p, r))
    kept = []                   # none may touch another
    for x, y, r in sorted(made, key=lambda d: -np.hypot(d[0] - 575, d[1] - 712)):
        if all(np.hypot(x - a, y - b) > (r + c) * 1.04 for a, b, c in kept):
            kept.append((x, y, r))
    return kept


def fan(fine=3):
    """(the lamp, its light), both to be laid on the whole place"""
    size = ((FAN[2] - FAN[0]) * SHARP, (FAN[3] - FAN[1]) * SHARP)
    w, h = size[0] * fine, size[1] * fine
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x, y = FAN[0] + (x + .5) / (SHARP * fine), FAN[1] + (y + .5) / (SHARP * fine)
    lamp = np.zeros((h, w, 3), np.float32) + np.float32((44, 7, 8))
    light = np.zeros((h, w, 3), np.float32)
    alpha = np.zeros((h, w), np.float32)
    for px, py, r in diodes():
        box = np.s_[max(0, int((py - FAN[1] - 4 * r) * SHARP * fine)):int((py - FAN[1] + 4 * r) * SHARP * fine) + 1, max(0, int((px - FAN[0] - 4 * r) * SHARP * fine)):int((px - FAN[0] + 4 * r) * SHARP * fine) + 1]
        u, v = (x[box] - px) / r, (y[box] - py) / r
        d = np.hypot(u, v)
        part = lamp[box]
        part = mix(part, (12, 3, 4), .85 * np.exp(-((d - 1.05) / .2) ** 2))                # the seat
        part = mix(part, (172, 16, 16), 1 - soft(.86, 1., d))                              # the dome
        part = mix(part, (92, 6, 8), (1 - soft(.86, 1., d)) * soft(-.1, 1., v) * .7)
        part = mix(part, (236, 60, 52), .8 * np.exp(-(d / .42) ** 2))
        part = mix(part, (255, 176, 166), .6 * np.exp(-(np.hypot(u + .28, v + .38) / .24) ** 2))
        lamp[box] = part
        near = np.exp(-(d / 1.75) ** 2)
        alpha[box] = 1 - (1 - alpha[box]) * (1 - np.maximum(.42 * near, 1 - soft(.72, 1.08, d)))
        light[box] = np.maximum(light[box], mix(np.zeros_like(part) + np.float32((255, 22, 30)), (255, 214, 206), np.exp(-(d / .62) ** 2)))
    edge = np.interp(x, AMBER[:, 0], AMBER[:, 1])
    ribs = .5 + .5 * np.cos((x - 520) / 4.2 * 2 * np.pi)
    amber = mix(np.zeros_like(lamp) + np.float32((206, 112, 14)), (120, 58, 8), soft(708, 725, y))
    amber = mix(amber, (244, 170, 62), .55 * np.exp(-((y - edge - 4) / 2.2) ** 2))
    amber = amber * (1 - .22 * ribs)[..., None]
    below = soft(-.3, .3, y - edge)
    lamp = lamp * (1 - below)[..., None] + amber * below[..., None]
    lamp *= (1 - .9 * np.exp(-((y - edge + .4) / 1.1) ** 2) * (x < 592))[..., None]
    alpha *= 1 - below
    light[alpha < .004] = (255, 22, 30)
    shrink = lambda a: cv2.resize(np.float32(a), size, interpolation=cv2.INTER_AREA)
    pictures = []
    for colour, clear in ((lamp, np.ones_like(alpha)), (light, alpha)):
        picture = np.zeros((size[1], size[0], 4), np.uint8)
        picture[..., :3] = np.clip(shrink(colour), 0, 255)
        picture[..., 3] = np.clip(shrink(clear) * 255, 0, 255)
        pictures.append([picture, None, 0])
    return pictures


def in_fan(uv):
    return (np.asarray(uv, float) * 1024 - FAN[:2]) / (np.array(FAN[2:]) - FAN[:2])


# --- the Fiera's: RR2 has two rows of thin red bars on the black band. The bars stay where they are, for RR2's light lies on them; the housing between them and the ribs in them are new

BAND = (8, 698, 136, 728)       # the left lamp's place in the car's picture, 1024 wide
MIRROR = 468                    # the right one is drawn from right to left: the two places add up to this
ROWS, HALF = (711.9, 719.9), 3.1
CELLS = ((18, 71.5), (75, 127))
DENSE = 8                       # texels to one of the car's picture


def bars(fine=3):
    """The left lamp"""
    size = ((BAND[2] - BAND[0]) * DENSE, (BAND[3] - BAND[1]) * DENSE)
    y, x = np.mgrid[0:size[1] * fine, 0:size[0] * fine].astype(np.float32)
    x, y = BAND[0] + (x + .5) / (DENSE * fine), BAND[1] + (y + .5) / (DENSE * fine)
    lamp = mix(np.zeros((*x.shape, 3), np.float32) + np.float32((26, 24, 27)), (12, 11, 13), soft(700, 726, y))
    for left, right in CELLS:
        for row in ROWS:
            radius = 1.3                                        # of the bar's corners
            u = np.maximum(np.abs(x - (left + right) / 2) - (right - left) / 2 + radius, 0)
            v = np.maximum(np.abs(y - row) - HALF + radius, 0)
            out = np.hypot(u, v) - radius                       # how far outside the bar
            lamp = mix(lamp, (3, 2, 3), .9 * np.exp(-(np.maximum(out, 0) / .55) ** 2))      # the seat
            t = (y - row) / HALF
            bar = mix(np.zeros_like(lamp) + np.float32((150, 10, 12)), (78, 4, 6), soft(-.1, 1., t))
            bar = mix(bar, (255, 66, 54), .75 * np.exp(-((t + .15) / .34) ** 2) * (.55 + .45 * np.exp(-((x - (left + right) / 2) / 17) ** 2)))
            bar *= (1 - .2 * (.5 + .5 * np.cos((x - left) / 2.4 * 2 * np.pi)))[..., None]
            bar = mix(bar, (246, 150, 140), .5 * np.exp(-((t + .68) / .13) ** 2))
            lamp = mix(lamp, 0, soft(.12, -.12, out)) + bar * soft(.12, -.12, out)[..., None]
    picture = np.full((size[1], size[0], 4), 255, np.uint8)
    picture[..., :3] = np.clip(cv2.resize(np.float32(lamp), size, interpolation=cv2.INTER_AREA), 0, 255)
    return [picture, None, 0]


def in_bars(uv):
    """from the car's picture to this one, for either side"""
    at = np.asarray(uv, float) * 1024
    if at[..., 0].mean() > MIRROR / 2:
        at = np.stack([MIRROR - at[..., 0], at[..., 1]], -1)
    return (at - BAND[:2]) / (np.array(BAND[2:]) - BAND[:2])
