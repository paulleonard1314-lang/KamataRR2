"""Reads a Ridge Racers 2 car: the strips of its Mdl and the pictures of its Tex and Clut. Only plain arithmetic, so that every computer gets the same bytes."""
import struct

import numpy as np

SIZES = {0: 0, 1: 1, 2: 2, 3: 4}
READ = {1: "<i1", 2: "<i2", 4: "<f4"}


def layout(form):
    """The fields of the GE's vertex type: name -> (offset, count, size), and the stride."""
    fields, at, align = {}, 0, 1
    for name, count, size in (("t", 2, SIZES[form & 3]), ("c", 1, {4: 2, 5: 2, 6: 2, 7: 4}.get(form >> 2 & 7, 0)), ("n", 3, SIZES[form >> 5 & 3]), ("p", 3, SIZES[form >> 7 & 3])):
        if size:
            at = (at + size - 1) // size * size
            fields[name] = (at, count, size)
            at += count * size
            align = max(align, size)
    return fields, (at + align - 1) // align * align


def display_lists(model):
    """(start, end, [(vertex type, offset, count)]) of each display list of strips."""
    word = np.frombuffer(model, "<u4", len(model) // 4)
    out, i = [], 0x40
    while i < len(word):
        w = int(word[i])
        if w >> 24 != 0x12 or w & 0xFFFFFF >= 0x4000 or not w >> 7 & 3:
            i += 1
            continue
        form, strips, j, good = w & 0xFFFFFF, [], i + 1, True
        while j + 2 < len(word):
            command = int(word[j]) >> 24
            if command == 0x0B:
                break
            if command == 0x12:
                form = int(word[j]) & 0xFFFFFF
            elif command == 0x01:
                primitive = int(word[j + 2])
                if primitive >> 24 != 4 or primitive >> 16 & 7 != 4:
                    good = False
                    break
                strips.append((form, int(word[j + 1]), primitive & 0xFFFF))
                j += 2
            elif command == 0x04:
                good = False
                break
            j += 1
        if good and strips:
            out.append((i * 4, j * 4, strips))
            i = j
        i += 1
    return out


def textures(tex, clut):
    """{id: (rgba, paint mask or None)}, each side made up to a power of two."""
    paint = {}
    for k in range(struct.unpack_from("<H", clut, 6)[0]):
        at = 0x10 + 2064 * k
        paint[struct.unpack_from("<H", clut, at)[0]] = np.frombuffer(clut, np.uint8, 2048, at + 16).reshape(2, 256, 4)
    out = {}
    for i in range(struct.unpack_from("<H", tex, 6)[0]):
        e = 0x10 + 0x20 * i
        identity, _, colours, _, w, h = struct.unpack_from("<6H", tex, e)
        end, start = e + struct.unpack_from("<I", tex, e + 16)[0], e + struct.unpack_from("<I", tex, e + 24)[0]
        four = tex[e + 13] == 4   # bits a texel; 5: eight
        row, tall = ((w + 1) // 2 if four else w) + 15 & ~15, h + 7 & ~7
        raw = np.zeros(row * tall, np.uint8)
        some = min(row * tall, end - start)
        raw[:some] = np.frombuffer(tex, np.uint8, some, start)
        b = raw.reshape(tall // 8, row // 16, 8, 16).transpose(0, 2, 1, 3).reshape(tall, row)[:h]
        index = np.stack([b & 15, b >> 4], -1).reshape(h, row * 2)[:, :w] if four else b[:, :w]
        mask = None
        if identity in paint:
            palette, mask = paint[identity]
        else:
            colours = colours or 256
            palette = np.zeros((256, 4), np.uint8)
            palette[:colours] = np.frombuffer(tex, np.uint8, 4 * colours, end).reshape(colours, 4)
        palette = palette.astype(int)
        if palette[:, 3].max() <= 0x80:
            palette[:, 3] = np.minimum(palette[:, 3] * 2, 255)
        height, width = 1 << (h - 1).bit_length(), 1 << (w - 1).bit_length()
        rgba = np.zeros((height, width, 4), np.uint8)
        rgba[:h, :w] = palette.astype(np.uint8)[index]
        if mask is not None:
            full = np.zeros((height, width), np.uint8)
            full[:h, :w] = mask[:, :3].max(1)[index]
            mask = full
        out[identity] = (rgba, mask)
    return out


class Car:
    """position, normal, uv: of every vertex, strip after strip; picture: the id of the picture a vertex is drawn with; pictures: as `textures` gives them."""

    def __init__(self, files):
        model = files["Mdl"]
        self.pictures = textures(files["Tex"], files["Clut"])
        lists = display_lists(model)
        named = [struct.unpack_from("<H", model, start - 0x18)[0] for start, _, _ in lists]
        missing, unused = sorted(set(named) - set(self.pictures)), sorted(set(self.pictures) - set(named))
        other = dict(zip(missing, unused))
        p, n, t, x, s = [], [], [], [], []
        for (start, end, strips), name in zip(lists, named):
            base = (end + 4 + 15) // 16 * 16 - strips[0][1]
            for form, offset, count in strips:
                fields, stride = layout(form)

                def field(key, zero):
                    if key not in fields:
                        return np.zeros((count, zero))
                    at, many, size = fields[key]
                    kind = np.dtype({"names": ["v"], "formats": [(READ[size], many)], "offsets": [at], "itemsize": stride})
                    return np.frombuffer(model, kind, count, base + offset)["v"]
                uv = field("t", 2)
                if uv.dtype == np.dtype("<i2"):
                    uv = (uv.astype(int) & 0xFFFF) / 32768
                p.append(field("p", 3).astype(float))
                n.append(field("n", 3).astype(float))
                t.append(uv.astype(float))
                x.append(np.full(count, other.get(name, name)))
                s.append(np.full(count, len(s)))
        self.position, self.normal, self.uv, self.picture, self.strip = (np.concatenate(a) for a in (p, n, t, x, s))
