"""KCS1, the scenery of a mod course (src/assets/mod_course.h): indexed pictures, then blocks of world-space triangles in ranges of one picture each."""
import struct

import numpy as np


PLAIN_COLOURS = 0x8000   # in a picture's width: RGBA texels follow, no palette


class Picture:
    def __init__(self, palette, indices):
        self.palette = palette  # 256 x 4 bytes, RGBA, 255 opaque; None: a picture of plain colours
        self.indices = indices  # height x width bytes; the plain colours: height x width x 4 bytes


class Block:
    def __init__(self, centre, vertices, indices, ranges):
        self.centre = centre
        self.vertices = vertices  # n x 9 floats: position, colour, texture coordinates
        self.indices = indices
        self.ranges = ranges      # (first index, count, picture, flags)


def read(path):
    data = open(path, "rb").read()
    if data[:4] != b"KCS1":
        raise ValueError(f"{path}: not a KCS1 scene")
    picture_count, block_count = struct.unpack_from("<II", data, 4)
    at, pictures, blocks = 12, [], []
    for _ in range(picture_count):
        w, h = struct.unpack_from("<HH", data, at)
        if w & PLAIN_COLOURS:
            w &= ~PLAIN_COLOURS
            pictures.append(Picture(None, np.frombuffer(data, np.uint8, w * h * 4, at + 4).reshape(h, w, 4).copy()))
            at += 4 + w * h * 4
            continue
        palette = np.frombuffer(data, np.uint8, 1024, at + 4).reshape(256, 4).copy()
        indices = np.frombuffer(data, np.uint8, w * h, at + 1028).reshape(h, w).copy()
        at = (at + 1028 + w * h + 3) & ~3
        pictures.append(Picture(palette, indices))
    for _ in range(block_count):
        centre = struct.unpack_from("<3f", data, at)
        nv, ni, nr = struct.unpack_from("<III", data, at + 12)
        at += 24
        vertices = np.frombuffer(data, np.float32, nv * 9, at).reshape(nv, 9).copy()
        at += nv * 36
        indices = np.frombuffer(data, np.uint32, ni, at).copy()
        at += ni * 4
        ranges = [struct.unpack_from("<IIiI", data, at + 16 * k) for k in range(nr)]
        at += 16 * nr
        blocks.append(Block(centre, vertices, indices, ranges))
    if at != len(data):
        raise ValueError(f"{path}: {len(data) - at} bytes left over")
    return pictures, blocks


def write(path, pictures, blocks):
    out = bytearray(b"KCS1" + struct.pack("<II", len(pictures), len(blocks)))
    for p in pictures:
        h, w = p.indices.shape[:2]
        if p.palette is None:
            out += struct.pack("<HH", w | PLAIN_COLOURS, h) + p.indices.astype(np.uint8).tobytes()
            continue
        out += struct.pack("<HH", w, h) + p.palette.astype(np.uint8).tobytes() + p.indices.astype(np.uint8).tobytes()
        out += b"\0" * (-len(out) % 4)
    for b in blocks:
        out += struct.pack("<3fIII", *b.centre, len(b.vertices), len(b.indices), len(b.ranges))
        out += b.vertices.astype("<f4").tobytes() + b.indices.astype("<u4").tobytes()
        for r in b.ranges:
            out += struct.pack("<IIiI", *r)
    with open(path, "wb") as f:
        f.write(out)
