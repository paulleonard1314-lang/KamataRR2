"""Reads Ridge Racers 2 (PSP): the packages of RRP.DAT (their table is in BOOT.BIN), a course's display lists, and its pictures."""
import struct

import numpy as np

HEADER = 0xC0                       # BOOT.BIN: the ELF header before the first segment
PACKAGES, PACKAGE_COUNT, FILES = 0x1C748C, 1651, 0x1D5CB8   # addresses of the two tables


class Archive:
    def __init__(self, boot, dat):
        self.boot = open(boot, "rb").read()
        self.dat = open(dat, "rb")
        self.packages = {}
        for i in range(PACKAGE_COUNT):
            name, sector, sectors, first, last, packed, packed_size, size = struct.unpack_from("<IIhhhhII", self.boot, PACKAGES + 36 * i + HEADER)
            self.packages[self._string(name)] = (sector, sectors, first, last, packed, packed_size, size)

    def _string(self, address):
        at = address + HEADER
        return self.boot[at:self.boot.index(b"\0", at)].decode("latin1")

    def files(self, package):
        """The files of a compressed package, by name."""
        sector, sectors, first, last, packed, packed_size, size = self.packages[package]
        self.dat.seek(sector * 2048)
        raw = self.dat.read(sectors * 2048)
        if not packed:
            raise ValueError(f"{package}: not compressed, which no course is")
        data = unpack(raw[len(raw) - packed_size:], size)
        out = {}
        for j in range(first, last):
            name, _, _, _, length, at = struct.unpack_from("<IIhhII", self.boot, FILES + 24 * j + HEADER)
            out[self._string(name)] = data[at:at + length]
        return out


def unpack(src, size):
    out, s = bytearray(), 0
    while s < len(src) and len(out) < size:
        code = src[s] | src[s + 1] << 8
        s += 2
        if code > 0xFEFF:
            n = (code & 0xFF) + 1
            out += src[s:s + n]
            s += n
        else:
            for _ in range((code & 0x1F) + 3):
                out.append(out[-((code >> 5) + 1)])
    return bytes(out)


def words(data, at, n=1):
    return struct.unpack_from("<%dI" % n, data, at)


# ---- the parts of a course's Model, as MapClip describes them

class Part:
    """name; flags: 0x80 drawn in the main view; kind: 0 scenery that stands, 2 sky, 3 the road's sky, 4 moving; sub: 8 the start grid's lines."""

    def __init__(self, name, flags, kind, sub):
        self.name, self.flags, self.kind, self.sub = name, flags, kind, sub

    @property
    def stands(self):
        return bool(self.flags & 0x80) and self.kind == 0 and self.sub != 8


def parts(map_clip):
    count = words(map_clip, 4)[0]
    first, last = words(map_clip, 0x34, 2)
    names = [n.decode("latin1") for n in map_clip[first:last].split(b"\0") if n]
    if len(names) != count:
        raise ValueError(f"MapClip: {count} parts, {len(names)} names")
    return [Part(names[i], *words(map_clip, 0x74 + 64 * i, 3)) for i in range(count)]


VERTEX = np.dtype([("t", "<f4", 2), ("c", "u1", 4), ("p", "<f4", 3)])
VERTICES = {   # by the GE's vertex type
    0x19F: VERTEX,
    0x1DF: np.dtype([("t", "<f4", 2), ("c", "u1", 4), ("n", "<i2", 4), ("p", "<f4", 3)]),
    0x1FC: np.dtype([("c", "u1", 4), ("n", "<f4", 3), ("p", "<f4", 3)]),              # no coordinates: the picture is mapped by the view
    0x11E: np.dtype([("t", "<u2", 2), ("c", "u1", 4), ("p", "<i2", 4)]),              # the moving parts' flags and rotors
    0x15E: np.dtype([("t", "<u2", 2), ("c", "u1", 4), ("n", "<i2", 3), ("p", "<i2", 3)]),
}


class Mesh:
    """part (index), node (of the part), slide, picture (id), state (the GE's commands by number), form (the vertex type), vertices, triangles"""


def meshes(model):
    out = []
    for part in range(words(model, 0)[0]):
        base = words(model, 16 + 8 * part)[0]
        for k in range(struct.unpack_from("<H", model, base + 6)[0]):
            node = base + words(model, base + 8 + 4 * k)[0]
            for sub in range(words(model, node)[0]):
                body = node + words(model, node + 4 + 4 * sub)[0]
                at, slide, _, count = words(model, body, 4)
                slide = slide and struct.unpack_from("<I4f", model, body + slide)
                state = {}
                at += body
                while model[at + 3] != 0x0B:
                    state[model[at + 3]] = words(model, at)[0] & 0xFFFFFF
                    at += 4
                for offset in words(model, body + 16, count):
                    mesh = Mesh()
                    start = body + offset
                    mesh.node = k
                    # how far its picture slides (u, v) at each step (RR2 keeps it for a second), and the ticks a step takes
                    mesh.slide = (slide[1] / 60, slide[2] / 60, slide[3], slide[4]) if slide and slide[0] == 1 else None
                    mesh.part, mesh.picture, mesh.state = part, words(model, start)[0] & 0xFFFF, dict(state)
                    at = start + 16
                    while not (model[at + 3] == 0xC6 and model[at + 7] == 0xC7):   # past the bounds, to the filter and wrap that open the list
                        at += 4
                    runs, triangles, n, address = [], [], 0, 0
                    while model[at + 3] != 0x0B:
                        command, value = model[at + 3], words(model, at)[0] & 0xFFFFFF
                        if command == 0x12:
                            mesh.form = value
                        elif command == 0x01:
                            address = words(model, at + 4)[0]
                            at += 4
                        elif command == 0x04:
                            length = value & 0xFFFF
                            if value >> 16 != 4:
                                raise ValueError(f"primitive {value >> 16}: only strips are known")
                            raw = np.frombuffer(model, VERTICES[mesh.form], length, start + address)
                            run = np.zeros(length, VERTEX)
                            for field in ("t", "c"):
                                if field in raw.dtype.names:
                                    run[field] = raw[field]
                            run["p"] = raw["p"][:, :3]
                            runs.append(run)
                            i = np.arange(length - 2)
                            t = np.stack([i, i + 1, i + 2], 1)
                            t[1::2] = t[1::2][:, [1, 0, 2]]
                            triangles.append(t + n)
                            n += length
                        else:
                            mesh.state[command] = value
                        at += 4
                    mesh.vertices, mesh.triangles = np.concatenate(runs), np.concatenate(triangles)
                    out.append(mesh)
    return out


# ---- pictures

def pictures(package):
    """Every picture of a TexVram or TexMem, by id: its palette (256 x 4, alpha as stored) and indices."""
    out = {}
    for i in range(words(package, 0)[0]):
        at, size = words(package, 16 + 8 * i, 2)
        rts = package[at:at + size]
        if rts[:4] != b".RTS":
            continue
        for k in range(struct.unpack_from("<H", rts, 6)[0]):
            e = 0x10 + 32 * k
            number = struct.unpack_from("<H", rts, e)[0]
            colours, (w, h), depth = rts[e + 4] or 256, struct.unpack_from("<HH", rts, e + 8), rts[e + 13]
            palette_at, start = e + words(rts, e + 16)[0], e + words(rts, e + 24)[0]
            row = max(16, ((w // 2 if depth == 4 else w) + 15) & ~15)
            rows = (h + 7) & ~7
            raw = np.frombuffer(rts[start:start + row * rows].ljust(row * rows, b"\0"), np.uint8)
            b = raw.reshape(rows // 8, row // 16, 8, 16).transpose(0, 2, 1, 3).reshape(rows, row)[:h]   # the GE's swizzle
            indices = np.stack([b & 15, b >> 4], -1).reshape(h, -1)[:, :w] if depth == 4 else b[:, :w]
            palette = np.zeros((256, 4), np.uint8)
            palette[:colours] = np.frombuffer(rts, np.uint8, 4 * colours, palette_at).reshape(-1, 4)
            out[number] = (palette, indices.copy())
    return out
