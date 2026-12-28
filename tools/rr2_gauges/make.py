"""Draws the gauges of the RR2 cars and writes mods/rr2_gauges/<body>.krg, which the game reads (src/assets/hud/rr2_gauge.cpp).

    python make.py <mods folder> [body ...]

Nothing is read but the fonts here: the same files come out on every computer. The files are not for the repository."""
import os
import struct
import sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageChops  # noqa: E402

import draw  # noqa: E402
import gauges  # noqa: E402
import secret  # noqa: E402


# The pixels of a picture for one unit, across and down: those of the game's own 640 x 448 screen, one for one (kAcross and kDown of src/render/hud/rr2_gauge_layer.cpp), as RRV's gauges have them, so that
# the cars' new gauges look as sharp as those, no more and no less. Every piece of the sheet starts and ends on whole pixels.
ACROSS, DOWN = 14 / 8, 13 / 8


def as_sharp_as_rrv(image):
    """The picture at RRV's own resolution; the colours weighed by their alpha, so that an edge keeps the shape's colour."""
    size = round(image.width / draw.PIXELS * ACROSS), round(image.height / draw.PIXELS * DOWN)
    return image.convert("RGBa").resize(size, Image.HAMMING).convert("RGBA")


def bled(image):
    """Gives the clear pixels beside a drawn one its colour, so that no dark rim comes in when the picture is made smaller."""
    colour, alpha = image.convert("RGB"), image.getchannel("A")
    known = alpha.point(lambda v: 255 if v else 0)
    for _ in range(2):
        first, seen = colour.copy(), known.copy()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            near, there = (Image.new(i.mode, i.size) for i in (first, seen))
            near.paste(first, (dx, dy))
            there.paste(seen, (dx, dy))
            new = ImageChops.subtract(there, known)
            colour.paste(near, (0, 0), new)
            known = ImageChops.lighter(known, there)
    return Image.merge("RGBA", (*colour.split(), alpha))


def packed(image):
    """Runs of whole pixels: a count, its top bit set when that many different pixels follow, else one that repeats."""
    data = image.tobytes()
    pixels = [data[i:i + 4] for i in range(0, len(data), 4)]
    out, i, n = [], 0, len(pixels)
    loose = []

    def flush():
        if loose:
            out.append(struct.pack("<H", 0x8000 | len(loose)) + b"".join(loose))
            loose.clear()
    while i < n:
        j = i + 1
        while j < n and j - i < 0x7FFF and pixels[j] == pixels[i]:
            j += 1
        if j - i > 1:
            flush()
            out.append(struct.pack("<H", j - i) + pixels[i])
        else:
            loose.append(pixels[i])
            if len(loose) == 0x7FFF:
                flush()
        i = j
    flush()
    return b"".join(out)


def words(d, cell):
    """The numbers of `Rr2Gauge`, in its order."""
    out = [*d["lamp"], *d["digits"], *d["shift"][0], *d["shift"][1], cell, *(v for p in d["gears"] for v in p), *d["unit"], d["red"] * 1000]
    boost = d.get("boost")
    out += [1.0, *boost] if boost else [0.0] * 7
    if "dial" in d:
        dial = d["dial"]
        out += [*d["needle"], dial.one, (dial.end - dial.one) / (dial.top - 1), 1.0 if dial.slow else 0.0, dial.top * 1000]
    else:
        b = d["bars"]
        out += [0.0] * 4 + [b.first, b.each, 1.0 if b.slow else 0.0, b.top * 1000]
        out += [v for edge in b.edges for place in edge for v in place]
    return out


def write(job):
    folder, body = job
    face, pieces, d = secret.ALL[body]() if body in secret.ALL else gauges.ALL[body[:-2]](int(body[-1]))
    pictures = [face(0).image, face(1).image, pieces.p.image] + ([d["art"](k).image for k in (0, 1)] if "art" in d else [])
    numbers = words(d, pieces.cell)
    data = [b"KRG1", struct.pack("<I", len(numbers)), struct.pack(f"<{len(numbers)}f", *(round(v, 4) for v in numbers)), struct.pack("<I", len(pictures))]
    for image in pictures:
        image = as_sharp_as_rrv(image)
        runs = packed(bled(image))
        data += [struct.pack("<III", *image.size, len(runs)), runs]
    if "warn" in d:                                                 # blinks at the red line: the whole scale of bars, or, with a needle, what it shows over the face
        image = as_sharp_as_rrv(d["warn"].image)
        runs = packed(bled(image))
        data += [b"WARN", struct.pack("<III", *image.size, len(runs)), runs]
    data = b"".join(data)
    with open(os.path.join(folder, body + ".krg"), "wb") as f:
        f.write(data)
    return body, len(data)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    to = os.path.join(sys.argv[1], "rr2_gauges")
    os.makedirs(to, exist_ok=True)
    bodies = [f"{n}_{g}" for n in gauges.ALL for g in (0, 1)] + list(secret.ALL)
    jobs = [(to, b) for b in bodies if len(sys.argv) == 2 or b in sys.argv[2:]]
    with Pool() as pool:
        for name, size in pool.imap(write, jobs):
            print(name, size)
