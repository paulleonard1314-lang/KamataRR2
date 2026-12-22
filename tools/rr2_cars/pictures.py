"""A mod car's pictures at twice their size (car.kmc): Real-ESRGAN's x4plus draws the lines, the picture's own texels hold it to what it was.

Around every texel that is not opaque (lamps, exhaust tips, tow hooks, cut-outs) the picture is only doubled by the linear filter, which is what the screen showed already;
the alphas always are. The last picture (the drawn glass, lamps and wipers, 1024 already) is left alone."""
import hashlib
import os
import cv2
import numpy as np
import onnxruntime

SEEN_PAST = 8


def double(x, how=cv2.INTER_LINEAR):
    return cv2.resize(x, None, fx=2, fy=2, interpolation=how)


class Sharpener:
    def __init__(self, network, cache, session=onnxruntime.InferenceSession):
        self.session, self.cache = session(network), cache
        os.makedirs(cache, exist_ok=True)

    def drawn(self, x):
        """`x`: h x w x 3, 0 to 255"""
        path = os.path.join(self.cache, hashlib.md5(repr(x.shape).encode() + x.tobytes()).hexdigest() + '.npy')
        if os.path.exists(path):
            return np.load(path).astype(np.float32)
        x = x.astype(np.float32)
        full = max(32.0, float(x.max()))
        m = SEEN_PAST
        padded = np.pad(x / full, ((m, m), (m, m), (0, 0)), 'edge')
        y = np.moveaxis(self.session.run(None, {'in': np.moveaxis(padded, 2, 0)[None]})[0][0], 0, 2) * full
        y = cv2.resize(y, None, fx=.5, fy=.5, interpolation=cv2.INTER_AREA)[2 * m:-2 * m, 2 * m:-2 * m]
        for _ in range(4):   # what the network made of a texel must average back to that texel
            y = np.clip(y + double(x - cv2.resize(y, (x.shape[1], x.shape[0]), interpolation=cv2.INTER_AREA), cv2.INTER_CUBIC), 0, 255)
        np.save(path, np.rint(y).astype(np.uint8))
        return np.rint(y)

    def picture(self, rgba, mask):
        rgb = double(rgba[..., :3].astype(np.float32))
        kept = cv2.dilate((rgba[..., 3] < 250).astype(np.uint8), np.ones((7, 7)))
        keep = np.minimum(1, double(kept.astype(np.float32)))[..., None]
        out = np.empty((*rgb.shape[:2], 4), np.uint8)
        out[..., :3] = np.rint(rgb * keep + self.drawn(rgba[..., :3]) * (1 - keep))
        out[..., 3] = np.rint(double(rgba[..., 3].astype(np.float32)))
        made = None
        if mask is not None:
            made = np.rint(double(mask.astype(np.float32)) * keep[..., 0] + self.drawn(np.repeat(mask[..., None], 3, 2)).mean(2) * (1 - keep[..., 0])).astype(np.uint8)
        return out, made


def sharpen(pack, sharpener):
    pictures = []
    for number, (rgba, mask, flags) in enumerate(pack['pics']):
        if number + 1 < len(pack['pics']) and max(rgba.shape[:2]) <= 512 and np.ptp(rgba[..., :3].reshape(-1, 3), 0).max() > 8:
            rgba, mask = sharpener.picture(rgba, mask)
        pictures.append([rgba, mask, flags])
    return dict(pack, pics=pictures)
