"""The last step: a car's pictures brought to the sharpness of Ridge Racer V's own.

RRV's bodies carry about 0.8 texels a centimetre, so an edge painted on them is 1.6 to 1.9 cm wide on the screen; its lamps carry 1.05 and theirs are 1.1 to 1.5 cm wide. Ours are drawn at
twice that and more, their edges came out at 1.2 to 1.5 cm (the lamps' at 0.8 to 1.2) and their finest detail two to three times as strong: beside the game's cars they looked cut out.
The pictures are blurred by a length on the car, not by a number of texels, so that no piece stands out from the next. The wheels go by their own measure: RRV's carry 1.45 texels a centimetre, ours 3.3.

The pictures keep their size (the number plates name texels) and their alphas (cut-outs, exhausts, glass) to the bit; the colour of a texel only takes from texels as opaque as itself,
so nothing leaks in from behind a cut-out."""
import sys
import cv2
import numpy as np
import kmc

BODY, LAMPS, WHEELS = .5, .35, .25   # centimetres
LAMPS_FROM = 3.       # texels a centimetre: only the lamps, the lenses and the glass' edges are drawn this fine
STRETCHED = .9         # and below this a triangle only borrows a plain colour from the picture
CENTIMETRES = 6.25   # a unit of the pack is 1/16 m
NEAR = (0, 1)        # the body's parts seen from close: the shell and the cabin


def density(pack, number, wheels=False):
    """texels a centimetre of picture `number` where the body's near parts (or the wheels) wear it, the median by area, or None"""
    shape = pack['pics'][number][0].shape
    rates, areas = [], []
    for part in pack['parts']:
        if part['ws'] != 1 if wheels else part['ws'] != 0 or part['index'] not in NEAR:
            continue
        for first, count, picture, _ in part['r']:
            if picture != number:
                continue
            corner = part['v'][part['i'][first:first + count]]
            p = corner['p'].reshape(-1, 3, 3).astype(float)
            t = corner['uv'].reshape(-1, 3, 2).astype(float) * (shape[1], shape[0])
            area = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) / 2
            a, b = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
            texels = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]) / 2
            rate = np.sqrt(texels / np.maximum(area, 1e-9)) / CENTIMETRES
            fine = (area > 1e-4) & (rate > STRETCHED)
            rates.append(rate[fine])
            areas.append(area[fine])
    if not rates or not sum(map(len, rates)):
        return None
    rates, areas = np.concatenate(rates), np.concatenate(areas)
    order = np.argsort(rates)
    total = np.cumsum(areas[order])
    return float(rates[order][np.searchsorted(total, total[-1] / 2)])


def blurred(x, weight, sigma):
    """`x` (h x w x n) blurred, each texel counting by `weight`"""
    x = x.astype(np.float32)
    how = dict(ksize=(0, 0), sigmaX=sigma, borderType=cv2.BORDER_REPLICATE)
    under = cv2.GaussianBlur(weight, **how)
    over = cv2.GaussianBlur(x * weight[..., None], **how).reshape(x.shape)
    return over / np.maximum(under, 1e-6)[..., None]


def picture(rgba, mask, sigma):
    colour = rgba[..., :3] if mask is None else np.dstack([rgba[..., :3], mask])
    opaque = rgba[..., 3] >= 250
    out = colour.astype(np.float32)
    for kind in (opaque, ~opaque):
        if kind.any():
            out[kind] = blurred(colour, kind.astype(np.float32), sigma)[kind]
    out = np.clip(np.rint(out), 0, 255).astype(np.uint8)
    made = rgba.copy()
    made[..., :3] = out[..., :3]
    return made, None if mask is None else np.ascontiguousarray(out[..., 3])


def soften(pack):
    pictures = []
    for number, (rgba, mask, flags) in enumerate(pack['pics']):
        rate = density(pack, number)
        length = BODY if rate is None or rate < LAMPS_FROM else LAMPS
        if rate is None:
            rate, length = density(pack, number, wheels=True), WHEELS
        if rate is not None and min(rgba.shape[:2]) > 16:
            rgba, mask = picture(rgba, mask, rate * length)
        pictures.append([rgba, mask, flags])
    return dict(pack, pics=pictures)


if __name__ == '__main__':
    kmc.write(soften(kmc.read(sys.argv[1])), sys.argv[2])
