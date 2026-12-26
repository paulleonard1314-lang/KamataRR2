"""The mod courses' pictures at four times RR2's size, so that they stand beside the RR5's: RR2 drew them on a 480 x 272 screen.

A super-resolution network (Real-ESRGAN's RealESRGAN_x4plus for the colours, realesr-general-x4v3 for the alphas, each as an ONNX file with the input `in` and the output `out`, 1 x 3 x height x width, 0 to 1) makes the detail; the picture's own colours are kept, and a repeating one still meets
itself at its edges. scene.kcs is left as it is: its pictures go to textures.kcs beside it, which the game takes in their place. props.kcs and sky.kcs are rewritten (so run moving.py and light.py first).

Usage: python sharpen.py <network.onnx> <a quicker one for the alphas.onnx> <cache folder> <mod course folder>...
Needs onnxruntime, imagequant and opencv.
"""
import argparse
import collections
import hashlib
import os

import cv2
import imagequant
import numpy as np
import onnxruntime
from PIL import Image

import kcs
from scene import BLENDED, CLAMP_U, CLAMP_V, CUT

GLASS = 16      # of a range's flags (glass.py)
SCALE = 4
LARGEST = 512   # a scenery picture's side; the sky's has no bound
PLAIN = 16      # pictures no larger hold a colour or a ramp, not a drawing: the linear filter does them justice
MARGIN = 8      # texels around the picture, for the network to see past its edges


def resize(image, width, height, how=Image.Resampling.BICUBIC):
    return np.stack([np.asarray(Image.fromarray(plane.astype(np.float32), "F").resize((width, height), how)) for plane in np.moveaxis(image, 2, 0)], 2)


def spread(rgb, alpha):
    """The colours of the seen texels carried into the unseen ones, which hold anything."""
    seen = (alpha > 8).astype(np.float32)
    if seen.min() == 1 or seen.max() == 0:
        return rgb
    out, weight, total = rgb * seen[..., None], seen.copy(), seen
    for _ in range(max(rgb.shape[:2])):
        if total.min() > 0:
            break
        near = sum(np.roll(weight, s, a) for s in (1, -1) for a in (0, 1))
        mean = sum(np.roll(out * weight[..., None], s, a) for s in (1, -1) for a in (0, 1)) / np.maximum(near, 1e-6)[..., None]
        fill = (weight == 0) & (near > 0)
        out[fill] = mean[fill]
        weight = np.where(fill, 1, weight)
        total = weight
    return out


class Sharpener:
    def __init__(self, network, quick, cache, threads=0, session=None):
        """`network` and `quick`: files, which `session` opens."""
        options = onnxruntime.SessionOptions()
        options.intra_op_num_threads = threads
        self.session, self.quick = ((session or (lambda f: onnxruntime.InferenceSession(f, options)))(n) for n in (network, quick))
        self.cache, self.grain = cache, 0.05
        os.makedirs(cache, exist_ok=True)

    def run(self, session, rgb, modes):
        """`rgb` (0 to 255) at four times its size. `modes`: how each axis goes on past its edges ("wrap" or "edge")."""
        padded = np.pad(np.pad(rgb, ((MARGIN, MARGIN), (0, 0), (0, 0)), modes[1]), ((0, 0), (MARGIN, MARGIN), (0, 0)), modes[0])
        full = max(1.0, float(padded.max())) / 255   # RR2 keeps its pictures dark, for the GE to double: the network knows whole ranges
        # the grain of RR2's dithering, which the network would take for detail: near colours are mixed, edges are not
        smooth = cv2.bilateralFilter(np.ascontiguousarray(padded / 255 / full, np.float32), 7, self.grain, 1.5)
        made = np.moveaxis(session.run(None, {"in": np.moveaxis(smooth, 2, 0)[None]})[0][0], 0, 2) * 255 * full
        # the picture's own colours: what the network changed of them, detail apart, is taken back
        h, w = padded.shape[:2]
        change = cv2.GaussianBlur(padded.astype(np.float32) - resize(made, w, h, Image.Resampling.BOX), (0, 0), 2.5)
        made += resize(change, w * SCALE, h * SCALE)
        m = MARGIN * SCALE
        return np.clip(made[m:-m, m:-m], 0, 255)

    def picture(self, rgba, modes, cut_out=False):
        """`cut_out`: the texels of no alpha are never seen (a wall's glass is one of no alpha, and its colour is)."""
        key = hashlib.md5(repr((rgba.shape, modes, cut_out)).encode() + rgba.tobytes()).hexdigest()
        path = os.path.join(self.cache, key + ".png")
        if not os.path.exists(path):
            alpha = rgba[..., 3].astype(np.float32)
            out = np.empty((rgba.shape[0] * SCALE, rgba.shape[1] * SCALE, 4), np.float32)
            out[..., :3] = self.run(self.session, spread(rgba[..., :3].astype(np.float32), alpha) if cut_out else rgba[..., :3].astype(np.float32), modes)
            if alpha.min() == alpha.max():
                out[..., 3] = alpha.min()
            else:
                out[..., 3] = self.run(self.quick, np.repeat(alpha[..., None], 3, 2), modes).mean(2)
                out[..., 3][out[..., 3] < 6] = 0
                out[..., 3][out[..., 3] > 249] = 255
            Image.fromarray(np.rint(out).astype(np.uint8), "RGBA").save(part := f"{path}.{os.getpid()}", "PNG", compress_level=1)
            os.replace(part, path)
        return np.asarray(Image.open(path))


def grained(made, rgba):
    """The grain of the picture's surface (asphalt, plaster, grass), which the network takes for noise and wipes: what it left out is put back, half as RR2 has it and half as fine as the new texels."""
    h, w = rgba.shape[:2]
    left = (rgba[..., :3].astype(np.float32) - resize(made[..., :3], w, h, Image.Resampling.BOX)) @ np.array([0.299, 0.587, 0.114], np.float32)
    left[rgba[..., 3] < 8] = 0
    wrapped = np.pad(left, MARGIN, "wrap")
    left = (wrapped - cv2.GaussianBlur(wrapped, (0, 0), 1.5))
    # not where a drawing's edges are: there it is the network's sharper line that is left over
    most = np.median(np.abs(left)) * 3 + 1
    left = np.clip(left, -most, most)
    size = np.sqrt(cv2.GaussianBlur(left * left, (0, 0), 3))
    up = lambda x: cv2.resize(x, None, fx=SCALE, fy=SCALE, interpolation=cv2.INTER_CUBIC)[MARGIN * SCALE:-MARGIN * SCALE, MARGIN * SCALE:-MARGIN * SCALE]
    fine = np.random.default_rng(1).normal(size=(h * SCALE, w * SCALE)).astype(np.float32)
    fine = (fine + np.roll(fine, 1, 0) + np.roll(fine, 1, 1) + np.roll(fine, (1, 1), (0, 1))) / 2
    out = made.copy()
    out[..., :3] = np.rint(np.clip(made[..., :3] + (up(left) * 0.5 + fine * up(size) * 0.8)[..., None], 0, 255)).astype(np.uint8)
    return out


def indexed(rgba, cut_out):
    """A picture of 256 colours, dithered. `cut_out`: the colours of the texels of no alpha are never seen; else they are (a wall's glass)."""
    colours, inverse = np.unique(rgba.reshape(-1, 4), axis=0, return_inverse=True)
    if len(colours) <= 256:
        palette = np.zeros((256, 4), np.uint8)
        palette[:len(colours)] = colours
        return kcs.Picture(palette, inverse.reshape(rgba.shape[:2]).astype(np.uint8))
    h, w = rgba.shape[:2]
    if not cut_out:   # the quantizer drops the colours of no alpha: the alphas are given it in their upper half
        rgba = np.concatenate([rgba[..., :3], 128 + rgba[..., 3:] // 2], 2)
    indices, palette = imagequant.quantize_raw_rgba_bytes(rgba.tobytes(), w, h, dithering_level=0.7, max_colors=256)
    palette = np.frombuffer(bytes(palette).ljust(1024, b"\0")[:1024], np.uint8).reshape(256, 4).copy()
    if not cut_out:
        palette[:, 3] = np.clip((palette[:, 3].astype(int) - 128) * 255 / 127, 0, 255)
    return kcs.Picture(palette, np.frombuffer(bytes(indices), np.uint8).reshape(h, w))


def sharpened(sharpener, pictures, blocks, sky=False):
    held = collections.defaultdict(lambda: [True, True])   # whether each axis is held at the edge wherever the picture is drawn
    cut_out = collections.defaultdict(lambda: True)
    for block in blocks:
        for _, _, number, flags in block.ranges:
            held[number][0] &= bool(flags & CLAMP_U)
            held[number][1] &= bool(flags & CLAMP_V)
            cut_out[number] &= bool(flags & (BLENDED | CUT)) and not flags & GLASS
    out = []
    for number, p in enumerate(pictures):
        h, w = p.indices.shape
        if max(h, w) <= PLAIN or number not in held:
            out.append(p)
            continue
        rgba = p.palette[p.indices]
        made = sharpener.picture(rgba, tuple("edge" if e else "wrap" for e in held[number]), cut_out[number])
        if sky:
            out.append(kcs.Picture(None, made))
            continue
        made = grained(made, rgba)
        while max(made.shape[:2]) > LARGEST and max(made.shape[:2]) > max(h, w):
            weight = np.maximum(made[..., 3:].astype(np.float32), 1 / 256)
            half = lambda x: (x[::2, ::2] + x[1::2, ::2] + x[::2, 1::2] + x[1::2, 1::2]) / 4
            alpha = half(made[..., 3:].astype(np.float32))
            made = np.rint(np.concatenate([half(made[..., :3] * weight) / half(weight), alpha], 2)).astype(np.uint8)
        out.append(indexed(made, cut_out[number]))
    return out


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("network")
    a.add_argument("quick")
    a.add_argument("cache")
    a.add_argument("folders", nargs="+")
    a.add_argument("--threads", type=int, default=0, help="of the network; 1 to run several of these at once over one cache")
    a = a.parse_args()
    sharpener = Sharpener(a.network, a.quick, a.cache, a.threads)
    for folder in a.folders:
        for name in ("scene", "props", "sky"):
            path = os.path.join(folder, name + ".kcs")
            if not os.path.exists(path):
                continue
            pictures, blocks = kcs.read(path)
            if name != "scene" and any(p.palette is None or max(p.indices.shape[:2]) > 512 for p in pictures):
                raise SystemExit(f"{path} is sharpened already: make it again first")
            made = sharpened(sharpener, pictures, blocks, name == "sky")
            kcs.write(os.path.join(folder, "textures.kcs") if name == "scene" else path, made, [] if name == "scene" else blocks)
        print(os.path.basename(os.path.normpath(folder)), flush=True)


if __name__ == "__main__":
    main()
