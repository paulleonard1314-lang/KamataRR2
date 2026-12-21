"""What moves on a mod course, from Ridge Racers 2: the pictures that slide over the scenery (slide.txt: waterfalls, the sea, signs) and the objects that ride paths, turn, wave or change
(props.kcs, anim.txt: helicopters, trains, windmills, flags, screens, camera flashes).

RR2 says how fast a picture slides in the Model itself, beside the mesh that wears it; the objects are its Event file's, each on a stretch of the road, and their paths its Motion file's.

Usage: python moving.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. OverPassCity_N> <mod course folder, already through visible.py>
"""
import argparse
import collections
import os
import struct

import numpy as np

import kcs
import rr2
import visible
from road import ROAD_AREA
from scene import BLENDED, COLOUR, CUT, TO_WORLD, flags_of

FLIP = np.diag([1.0, -1.0, -1.0])   # RR2's axes to RR5's
TICKS = 60                          # a second
PATH, PATH_WITH_ROTOR, STILL, SCREEN, FLAG, FLASHES, TURNING = 0x06, 0x15, 0x00, 0x17, 0x18, 0x12, 0x10   # kinds of event
FINAL = 1000                        # RR2's lap number for "before the first"


# ---- the pictures that slide

def write_slides(folder, meshes, parts, pictures, prop_lines):
    """The scene's ranges that lie on a sliding mesh, found by the place of their triangles."""
    corners, rates = [], []
    for mesh in meshes:
        if mesh.slide is None or not parts[mesh.part].stands or mesh.picture not in pictures:
            continue
        corners.append(np.concatenate([(mesh.vertices["p"] * TO_WORLD)[mesh.triangles].mean(1), mesh.vertices["t"][mesh.triangles].mean(1)], 1))
        rates += [mesh.slide] * len(mesh.triangles)
    lines = []
    if corners:
        tree = visible.cKDTree(np.concatenate(corners))
        blocks = kcs.read(os.path.join(folder, "scene.kcs"))[1]
        for b, block in enumerate(blocks):
            for r, (first, count, _, _) in enumerate(block.ranges):
                t = block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9)
                away, near = tree.query(np.concatenate([t[:, :, :3].mean(1), t[:, :, 7:9].mean(1)], 1), workers=-1)
                if (away < 0.05).mean() > 0.5:
                    rate = collections.Counter(rates[k] for k in near[away < 0.05]).most_common(1)[0][0]
                    lines.append("scene %d %d %.6f %.6f %g %g" % (b, r, *rate))
    path = os.path.join(folder, "slide.txt")
    if lines or prop_lines:
        with open(path, "w", newline="\n") as f:
            f.write("; the pictures that slide: scene|prop, block, range, how far (u, v) at each step, the ticks a step takes (tools/rr2_tracks/moving.py)\n" + "\n".join(lines + prop_lines) + "\n")
    elif os.path.exists(path):
        os.remove(path)
    return len(lines)


# ---- places, turns and paths

def rotation(x, y, z):
    """RR2's turn about x, then y, then z, in RR5's axes."""
    (cx, cy, cz), (sx, sy, sz) = np.cos([x, y, z]), np.sin([x, y, z])
    about_x = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    about_y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    about_z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return FLIP @ about_z @ about_y @ about_x @ FLIP


def frame(place, turn):
    return " ".join("%.3f" % v for v in np.asarray(place) * TO_WORLD) + " " + " ".join("%.5f" % v for v in turn.reshape(-1))


def path(motion, number):
    """A path of the Motion file: the ticks between two frames, and the frames as anim.txt holds them."""
    at = struct.unpack_from("<I", motion, 4)[0] + struct.unpack_from("<I", motion, 16 + 4 * number)[0]
    _, count, stride, ticks = struct.unpack_from("<I2Hf", motion, at)
    first = at + struct.unpack_from("<I", motion, at + 40)[0]
    frames = []
    for k in range(count):
        x, y, z, a, b, c = struct.unpack_from("<3f3H", motion, first + stride * k)
        frames.append(frame((x, y, z), rotation(*(np.array([a, b, c]) * 2 * np.pi / 65536))))
    return ticks, frames


# ---- the parts that move

class Props:
    """props.kcs: the moving parts, each a block in its own frame."""

    def __init__(self, parts, meshes, pictures):
        self.parts, self.rr2_pictures = parts, pictures
        self.meshes = collections.defaultdict(list)
        for mesh in meshes:
            self.meshes[mesh.part].append(mesh)
        self.pictures, self.numbers, self.blocks, self.places, self.slides = [], {}, [], {}, []

    def picture(self, number, opaque):
        if (number, opaque) not in self.numbers:
            palette, indices = self.rr2_pictures[number]
            palette = palette.copy()
            if opaque:
                palette[:, 3] = 255
            elif palette[indices][..., 3].max() <= 0x80:
                palette[:, 3] = np.minimum(255, palette[:, 3].astype(int) * 2)
            self.numbers[number, opaque] = len(self.pictures)
            self.pictures.append(kcs.Picture(palette, indices))
        return self.numbers[number, opaque]

    def block(self, part, crossed=False):
        """The part's number in props.kcs, or None for one with nothing to draw. `crossed`: a flat part seen from every side."""
        if (part, crossed) in self.places:
            return self.places[part, crossed]
        vertices, ranges, count = [], [], 0
        for mesh in self.meshes.get(part, ()):
            if mesh.picture not in self.rr2_pictures or len(mesh.triangles) == 0:
                continue
            palette, indices = self.rr2_pictures[mesh.picture]
            alpha = palette[indices][..., 3].astype(int)
            flags = flags_of(mesh, alpha * 2 if alpha.max() <= 0x80 else alpha, mesh.vertices["c"][:, 3])
            if flags & CUT:
                flags = flags & ~CUT | BLENDED
            t = mesh.vertices["t"] / (32768.0 if mesh.form in (0x11E, 0x15E) else 1.0)
            v = np.concatenate([mesh.vertices["p"] * TO_WORLD, mesh.vertices["c"] * COLOUR, t], 1).astype(np.float32)[mesh.triangles].reshape(-1, 9)
            if crossed:
                turns = [np.eye(3), np.array([[0, 0, 1], [0, 1, 0], [-1, 0, 0]]), np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]])]
                v = np.concatenate([np.concatenate([v[:, :3] @ m, v[:, 3:]], 1) for m in turns]).astype(np.float32)
            if mesh.slide is not None:
                self.slides.append("prop %d %d %.6f %.6f %g %g" % (len(self.blocks), len(ranges), *mesh.slide))
            ranges.append((count, len(v), self.picture(mesh.picture, not flags & BLENDED), flags))
            vertices.append(v)
            count += len(v)
        if not vertices:
            self.places[part, crossed] = None
            return None
        self.places[part, crossed] = len(self.blocks)
        self.blocks.append(kcs.Block((0.0, 0.0, 0.0), np.concatenate(vertices), np.arange(count, dtype=np.uint32), ranges))
        return self.places[part, crossed]

    def rotor(self, block):
        """The axis a blade turns about (the way it is thin) and its middle."""
        p = self.blocks[block].vertices[:, :3]
        size = p.max(0) - p.min(0)
        axis = int(np.argmin(size))
        if axis == 1:   # a helicopter's: the big one on top, not the little one of the tail
            p = p[p[:, 1] <= np.median(p[:, 1])]
        return axis, (p.max(0) + p.min(0)) / 2


# ---- the events

def events(data):
    count = struct.unpack_from("<I", data, 4)[0]
    starts = [*struct.unpack_from(f"<{count}I", data, 16), len(data)]
    for a, b in zip(starts, starts[1:]):
        words = struct.unpack_from(f"<{(b - a) // 4}i", data, a)
        floats = struct.unpack_from(f"<{(b - a) // 4}f", data, a)
        yield words[0] & 0xFFFF, words, floats


def numbers_after(words, floats, at):
    """The event's turn and size (as its flags say it has them) and the numbers after."""
    turn = size = None
    if words[1] & 1:
        turn, at = rotation(*floats[at:at + 3]), at + 3
    if words[1] & 2:
        size, at = floats[at:at + 3], at + 3
    return turn if turn is not None else np.eye(3), size, words[at:]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "course", "folder"):
        a.add_argument(name)
    a = a.parse_args()
    archive = rr2.Archive(a.boot, a.dat)
    files = archive.files(f"Course{a.course}")
    pictures = rr2.pictures(archive.files(f"Course{a.course}_Free")["TexVram"])
    if len(files["TexMem"]) > 32:
        pictures = {**rr2.pictures(files["TexMem"]), **pictures}
    parts, meshes = rr2.parts(files["MapClip"]), rr2.meshes(files["Model"])
    props, lines, paths, done = Props(parts, meshes, pictures), [], {}, collections.Counter()

    with open(os.path.join(a.folder, "course.pack"), "rb") as f:
        nodes = len(visible.node_points(f.read()))
    records = np.frombuffer(files["RoadArea"], ROAD_AREA)["p"].astype(float)
    length = np.linalg.norm(np.diff(records, axis=0), axis=1).sum() / 1000

    def stretch(words):
        """RR2's stretch, in metres from the start, as nodes: they are numbered against the race's direction."""
        start, reach = words[2], words[3]
        if reach >= length - 1:
            return "0 0"
        first, last = nodes * (1 - (start + reach) / length), nodes * (1 - start / length)
        return "%d %d" % (int(np.floor(first)) % nodes, int(np.ceil(last)) % nodes)

    def lap_of(number):
        return 0 if number in (0, FINAL) else number

    chance = np.random.default_rng(1)
    for kind, words, floats in events(files["Event"]):
        place, part = floats[4:7], words[7]
        if not 0 <= part < len(parts):
            continue
        if kind in (PATH, PATH_WITH_ROTOR):
            rest = words[8:]
            lap, rest = (lap_of(rest[0]), rest[1:]) if words[1] & 4 else (0, rest)
            number, _, once, first = rest[:4]
            block = props.block(part)
            if block is None or not 0 <= number < struct.unpack_from("<I", files["Motion"], 0)[0]:
                continue
            paths.setdefault(number, path(files["Motion"], number))
            second, axis, pivot = -1, -1, np.zeros(3)
            if kind == PATH_WITH_ROTOR and 0 <= rest[5] < len(parts) and (rotor := props.block(rest[5])) is not None:
                second, (axis, pivot) = rotor, props.rotor(rotor)
            lines.append("mover %d %d %d %d %.3f %.3f %.3f %s %d %d %d" % (number, block, second, axis, *pivot, stretch(words), lap, once, first))
        elif kind == STILL:
            turn, size, rest = numbers_after(words, floats, 8)
            lap = rest[0] if words[1] & 4 and len(rest) else 0
            if lap == FINAL or (block := props.block(part)) is None:
                continue
            lines.append("still %s %d 60 0 0 -1 %s %d" % (stretch(words), lap, frame(place, turn * (size[0] if size else 1)), block))
        elif kind in (SCREEN, FLAG):   # a picture after another, the parts numbered in a row
            turn, size, rest = numbers_after(words, floats, 8)
            if kind == SCREEN:
                each, count, phase = rest[0], rest[3 if words[1] & 0x800 else 2], 0
            else:
                each, count, phase = rest[0], rest[1], rest[3]
            shown = [props.block(p) for p in range(part, min(part + count, len(parts)))]
            if None in shown or not shown:
                continue
            turn = turn @ np.diag([size[0], size[1], size[2]]) if size else turn
            lines.append("still %s 0 %d %d 0 -1 %s %s" % (stretch(words), max(1, round(each * TICKS / 1000)), phase, frame(place, turn), " ".join(map(str, shown))))
        elif kind == FLASHES:   # so many at a time over a wall of the stands; Kamata's come one by one, now and then
            turn, _, rest = numbers_after(words, floats, 8)
            block = props.block(part, crossed=True)
            if block is None:
                continue
            wide, high = rest[2], rest[3]
            for _ in range(12):
                local = np.array([chance.uniform(-0.5, 0.5) * wide, chance.uniform(-0.5, 0.5) * high, 0]) * TO_WORLD
                lines.append("flash %d %.3f %.3f %.3f %s" % (block, *(np.array(place) * TO_WORLD + turn @ local), stretch(words)))
        elif kind == TURNING:
            turn, _, rest = numbers_after(words, floats, 8)
            block = props.block(part)
            if block is None:
                continue
            axis, _ = props.rotor(block)
            lines.append("still %s 0 60 0 %d %d %s %d" % (stretch(words), max(1, round(rest[0] * TICKS / 1000)), axis, frame(place, turn), block))
        else:
            continue
        done[kind] += 1

    for name in ("props.kcs", "anim.txt"):
        if os.path.exists(os.path.join(a.folder, name)):
            os.remove(os.path.join(a.folder, name))
    if lines:
        kcs.write(os.path.join(a.folder, "props.kcs"), props.pictures, props.blocks)
        with open(os.path.join(a.folder, "anim.txt"), "w", newline="\n") as f:
            f.write(f"; RR2 {a.course}: the moving objects (tools/rr2_tracks/moving.py; src/assets/mod_course.cpp reads them)\n")
            for number, (ticks, frames) in sorted(paths.items()):
                f.write("motion %d %.3f %d\n" % (number, ticks, len(frames)) + "\n".join(frames) + "\n")
            f.write("\n".join(lines) + "\n")
    slid = write_slides(a.folder, meshes, parts, pictures, props.slides)
    print(f"{a.course}: {slid} sliding ranges; {len(props.blocks)} parts, {len(paths)} paths; " + ", ".join(f"kind {k:#x}: {n}" for k, n in sorted(done.items())))


if __name__ == "__main__":
    main()
