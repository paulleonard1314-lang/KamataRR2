"""Settles what a mod course's sections draw (seen.txt) so that no far scenery comes or goes in plain sight, nor hangs in the sky.

RR2 changes what it draws at the edges of its squares; seen.txt has a list for each 20 nodes of the road, which holds what RR2 draws from any of them. Here each section is looked at from the road (pops.cpp):
what the list has and RR2 does not draw from that place, and hangs there, is taken out; what would come up at a section's start against the sky, or well before what is behind it, is drawn from as far back as
it can be seen from, and what would go is drawn on, unless nothing holds it up from there. It looks along the road and to both sides, as a car in a drift does.

Usage: python pops.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. OverPassCity_N> <mod course folder>
Run it after visible.py, on its lists, and before replay.py. It needs a C++20 compiler (CXX, else c++).
"""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

import kcs
import rr2
from scene import BLENDED, CUT
from visible import Seen, node_points, pieces_of

HERE = os.path.dirname(os.path.abspath(__file__))


def lists_of(folder):
    with open(os.path.join(folder, "seen.txt"), encoding="utf-8") as f:
        return [np.array(line.split()[2:], "<i4") for line in f if line.startswith("seen ")]


def fog_of(folder):
    with open(os.path.join(folder, "light.txt"), encoding="utf-8") as f:
        return np.array([line.split()[1:4] for line in f if line.startswith("fog ")], "<f4")


def shares(boot, dat, course, blocks, points):
    """Nodes x blocks: how much of each block RR2 draws from the node."""
    archive = rr2.Archive(boot, dat)
    files = archive.files(f"Course{course}")
    pictures = rr2.pictures(archive.files(f"Course{course}_Free")["TexVram"])
    if len(files["TexMem"]) > 32:
        pictures = {**rr2.pictures(files["TexMem"]), **pictures}
    corners, kinds, block_of = [], [], []
    for b, block in enumerate(blocks):
        for first, count, _, flags in block.ranges:
            corners.append(block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9))
            kinds.append(np.full(count // 3, flags & (BLENDED | CUT)))
            block_of.append(np.full(count // 3, b))
    owner, pieces, _ = pieces_of(np.concatenate(corners), np.concatenate(kinds), rr2.meshes(files["Model"]), rr2.parts(files["MapClip"]), pictures)
    share = np.zeros((len(pieces), len(blocks)))
    np.add.at(share, (owner, np.concatenate(block_of)), 1)
    share /= np.maximum(share.sum(0), 1)
    number, lists = {piece: k for k, piece in enumerate(pieces)}, Seen(files)
    return np.stack([share[[number[p] for p in lists.at(point) if p in number]].sum(0) for point in points]).astype("<f4")


def write_scene(f, folder, boot, dat, course):
    pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    with open(os.path.join(folder, "course.pack"), "rb") as pack:
        points = node_points(pack.read())
    triangles = []
    for b, block in enumerate(blocks):
        for first, count, picture, flags in block.ranges:
            v = block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9)
            more = np.tile(np.array([b, picture, flags], np.float32), (len(v), 1))
            triangles.append(np.concatenate([v[:, :, :3].reshape(-1, 9), v[:, :, 7:9].reshape(-1, 6), more], 1))
    triangles, lists, fog = np.concatenate(triangles).astype("<f4"), lists_of(folder), fog_of(folder)
    f.write(struct.pack("<6i", len(points), len(triangles), len(pictures), len(lists), len(blocks), len(fog)))
    f.write((points * 16).astype("<f4").tobytes() + triangles.tobytes())
    for p in pictures:
        alpha = (p.palette[p.indices] if p.palette is not None else p.indices)[..., 3]
        step = max(1, alpha.shape[1] // 128, alpha.shape[0] // 128)
        alpha = alpha[::step, ::step].astype(np.uint8)
        f.write(struct.pack("<2i", alpha.shape[1], alpha.shape[0]) + alpha.tobytes())
    for blocks_seen in lists:
        f.write(struct.pack("<i", len(blocks_seen)) + blocks_seen.tobytes())
    f.write(fog.tobytes() + shares(boot, dat, course, blocks, points).tobytes())


def main():
    boot, dat, course, folder = sys.argv[1:5]
    path = os.path.join(folder, "seen.txt")
    with tempfile.TemporaryDirectory() as work:
        program, scene = os.path.join(work, "pops"), os.path.join(work, "scene.bin")
        subprocess.run([os.environ.get("CXX", "c++"), "-O3", "-std=c++20", "-pthread", os.path.join(HERE, "pops.cpp"), "-o", program], check=True)
        with open(scene, "wb") as f:
            write_scene(f, folder, boot, dat, course)
        done = subprocess.run([program, scene], check=True, capture_output=True, text=True)
    with open(path, encoding="utf-8") as f:
        head = f.readline()
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(head + done.stdout)
    print(course, done.stderr.strip())


if __name__ == "__main__":
    main()
