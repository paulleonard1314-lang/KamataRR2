"""The RR2 cars' engine sounds (mods/engines/*.kme), out of the player's own Ridge Racers 2, as RR2 itself plays them.

    python engines.py <PSP_GAME folder> <mods folder out>

How RR2 plays an engine (BOOT.BIN, 0xCDFAC and what it calls). A car's file in EngineSoundData is a list of layers of 96 bytes:

    +0   u16  the tone: numbered over all the EngineSample banks (a bank's first is at +6 of its Hd)
    +2   u8   when it sounds: 0 always, 1 with the throttle, 2 without it, 20 the turbo's release (not made: the game has no place for it)
    +3   u8   its volume in percent; +4 the same for two of the cameras (not used)
    +8   the pitch curve (10 revs, 10 values in cents), the volume curve (10 revs, 10 values in percent); the revs are thousandths of the car's MaxRev, not of its RedRev
    +92  u8   one more percent; 0 silences the layer
    +94  s16  cents, added to the pitch curve

A tone's own rate is at +0x18 of its program (4096: 44100 a second) and its tuning, in cents, at +0x1A. Both are ADDED: with them the tones of one family, recorded at different revs, all
come to one note. The sum of the cents stops at two octaves up.
"""
import math
import os
import struct
import sys

import extras  # steady before numpy
import numpy as np
import rr2

MODELS = [f"{name}_{step}" for name in "abeille bayonet bisonte eo esperanza fatalita fiera prophetie raggio".split() for step in (0, 1)]
MODELS += "hijack", "wild_gang", "angelus", "crinale", "angelus_kid", "crinale_kid", "pac_man", "yamasa_raggio"   # the secret cars
ALWAYS, THROTTLE, RELEASED, TURBO = 0, 1, 2, 20
TOP = 2400          # the most cents RR2 raises a tone by
NOTE = 8            # the note the pitch curves start from, a sample playing at its own rate at note 60: a computer car is up to 3 lower, and the game reads no negative ones
MASTER = 168 / 127 * 130 / 127 * 80 / 127   # the buses an engine goes through (SndCnfg: 10, 30 and 0)
DECIBELS = 36       # RR2's levels are not of the wave but steps of one of these over its whole range (the table its voices' volumes go through)
LOUDEST, LOUDEST_RIVAL = 160, 60       # the highest point of a sound's volume curves. RRV's voices overflow a little over 160; a rival's as loud as they have been
SOFTER = {"abeille": 110, "bayonet": 65}   # these have more of their layers at the highest at once


def package(disc, name):
    """The files of a package, packed or not, by name."""
    archive = disc.archive
    sector, sectors, first, last, packed, packed_size, size = archive.packages[name]
    archive.dat.seek(sector * 2048)
    data = archive.dat.read(sectors * 2048)
    if packed:
        data = rr2.unpack(data[len(data) - packed_size:], size)
    out = {}
    for k in range(first, last):
        name, _, _, _, length, at = struct.unpack_from("<IIhhII", archive.boot, rr2.FILES + 24 * k + rr2.HEADER)
        out[archive._string(name)] = data[at:at + length]
    return out


class Tone:
    """bank, first and blocks (of 16 bytes), loop (the block it goes back to), rate, tuning; stored: the samples a second its KME copy takes it to have"""


def tones(disc):
    out = {}
    for bank in disc.banks():
        head, data = package(disc, bank[:-5])["Hd"], disc.bank(bank)
        number, count = struct.unpack_from("<HH", head, 6)
        for k in range(count):
            at = 16 + 80 * k
            tone = Tone()
            tone.bank, (tone.rate, tone.tuning), (size, start) = bank, struct.unpack_from("<Hh", head, at + 0x18), struct.unpack_from("<II", head, at + 0x38)
            tone.first = start // 16
            flags = np.frombuffer(data, np.uint8)[start + 1:start + size:16]
            tone.blocks = int(np.flatnonzero(flags & 1)[0]) + 1
            starts = np.flatnonzero(flags & 4)
            tone.loop = int(starts[0]) if len(starts) else None   # some that no car uses play once
            tone.stored = 147 if tone.rate < 1100 else 588 if tone.rate > 3000 else 294   # of extras.RATES
            out.setdefault(number + k, tone)
    return out


class Layer:
    """tone, when, percent, pitch and volume: (revs, values)"""


def layers(data):
    out = []
    for k in range(struct.unpack_from("<I", data)[0]):
        at = 16 + 96 * k
        layer = Layer()
        layer.tone, layer.when = struct.unpack_from("<HB", data, at)
        layer.percent = data[at + 3] * data[at + 92] / 100
        curves = np.frombuffer(data, "<i2", 40, at + 8).reshape(4, 10).astype(float)
        layer.pitch = curves[0], curves[1] + struct.unpack_from("<h", data, at + 94)[0]
        layer.volume = curves[2], curves[3]
        out.append(layer)
    return out


def twelve(revs, values):
    """The curve as the KME's 12 points: flat before its first and after its last."""
    points = list(zip(revs, values))
    if points[0][0] > 0:
        points.insert(0, (0, points[0][1]))
    while len(points) < 12:
        points.append((points[-1][0] + 1, points[-1][1]))
    if len(points) != 12:
        raise ValueError("a curve of too many points")
    x, y = (np.array(c) for c in zip(*points))
    return np.rint(x).astype("<i2").tobytes() + np.rint(y).astype("<i2").tobytes()


def pitch_curve(layer, tone):
    revs, cents = layer.pitch[0], layer.pitch[1] + tone.tuning
    points = []
    for k in range(len(revs)):
        if k and (cents[k - 1] < TOP) != (cents[k] < TOP):   # the point where it stops rising
            points.append((revs[k - 1] + (TOP - cents[k - 1]) / (cents[k] - cents[k - 1]) * (revs[k] - revs[k - 1]), TOP))
        points.append((revs[k], min(cents[k], TOP)))
    own = 1200 * math.log2(tone.rate / 4096 * 294 / tone.stored)
    return twelve([p[0] for p in points], [max(p[1] + own + (60 - NOTE) * 100, 0) * 128 / 100 for p in points])


def volumes(layer):
    """RR2's volumes as RRV takes them: parts of the wave."""
    level = np.maximum(layer.volume[1], 0) * layer.percent / 100 / 100 * MASTER
    wave = 10 ** (DECIBELS * (np.minimum(level, 1) - 1) / 20)
    return np.where(level > 0, wave, 0)


def places(car):
    """(set, part, layer): set 1 with the throttle, 0 without it. A tone both have stands at one part, so its voice goes on when the set changes."""
    out, part = [], 0
    released = [layer for layer in car if layer.when == RELEASED]
    for layer in car:
        if layer.when == ALWAYS:
            out += [(0, part, layer), (1, part, layer)]
        elif layer.when == THROTTLE:
            out.append((1, part, layer))
            twin = next((other for other in released if other.tone == layer.tone), None)
            if twin:
                released.remove(twin)
                out.append((0, part, twin))
        else:
            continue
        part += 1
    for layer in released:
        out.append((0, part, layer))
        part += 1
    return out


def engine(disc, all_tones, data, top, loudest):
    car = [layer for layer in layers(data) if layer.when != TURBO and layer.percent > 0]
    used = sorted({layer.tone for layer in car})
    out = [b"KME1", struct.pack("<ffI", top, top, len(used))]   # the game scales the revs so that the second is the engine's red line; the first is a curve's 1000
    for number in used:
        tone = all_tones[number]
        samples = disc.sample(tone.bank, tone.first, tone.blocks, tone.stored).tobytes()
        loop = -1 if tone.loop is None else round(tone.loop * 28 * extras.OURS / tone.stored)
        out += [struct.pack("<Ii", len(samples) // 2, loop), samples, b"\0" * (-len(samples) % 4)]
    louder = loudest / max(volumes(layer).max() for layer in car)
    placed = places(car)
    out.append(struct.pack("<I", len(placed)))
    for set_, part, layer in placed:
        out += [struct.pack("<iiihh", set_, part, used.index(layer.tone), NOTE, 128), pitch_curve(layer, all_tones[layer.tone]), twelve(layer.volume[0], volumes(layer) * louder)]
    return b"".join(out)


def make(disc, mods):
    data, all_tones = package(disc, "EngineSoundData"), tones(disc)
    os.makedirs(os.path.join(mods, "engines"), exist_ok=True)
    for model in MODELS:
        for name, source, loudest in ((model, model, SOFTER.get(model[:-2], LOUDEST)), (model + "_com", "com_" + model, LOUDEST_RIVAL)):
            with open(os.path.join(mods, "engines", name + ".kme"), "wb") as f:
                f.write(engine(disc, all_tones, data[source], MAX_REV[model], loudest))


MAX_REV = {   # the Car table of the disc's DB
    "abeille_0": 8000, "abeille_1": 9500, "bayonet_0": 6500, "bayonet_1": 8000, "bisonte_0": 10000, "bisonte_1": 11000, "eo_0": 8500, "eo_1": 9000, "esperanza_0": 8000, "esperanza_1": 9000,
    "fatalita_0": 9500, "fatalita_1": 10000, "fiera_0": 9000, "fiera_1": 10000, "prophetie_0": 8000, "prophetie_1": 9000, "raggio_0": 9500, "raggio_1": 11000,
    "hijack": 8500, "wild_gang": 12000, "angelus": 14000, "crinale": 12000, "angelus_kid": 8500, "crinale_kid": 8500, "pac_man": 8500, "yamasa_raggio": 11000,
}

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    make(extras.Disc(sys.argv[1]), sys.argv[2])
