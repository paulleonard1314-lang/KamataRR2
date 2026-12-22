"""The engine sounds (mods/engines), the makers' logos (mods/logos), the instruments (mods/rr2_hud_v3) and the music (mods/music), out of the player's own Ridge Racers 2.

    python extras.py make <PSP_GAME folder> <mods folder> <patch file>       (the maker's side: checks that every file comes back byte for byte)
    python extras.py apply <PSP_GAME folder> <patch file> <mods folder out>  (the player's side)
"""
import collections
import glob
import hashlib
import io
import lzma
import os
import struct
import sys

import steady  # noqa: F401  before numpy
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "rr2_tracks"), HERE]
import model  # noqa: E402
import rr2  # noqa: E402

LOGOS = {"AGE": 0, "ASSOLUTO": 1, "GNADE": 3, "TERRAZI": 8}   # their pictures among the main menu's
OURS = 320                                                    # 48000 samples a second, over 150
RATES = 294, 147, 588                                         # the disc's: 44100, 22050 and 88200


class Disc:
    def __init__(self, folder):
        self.archive = rr2.Archive(os.path.join(folder, "SYSDIR", "BOOT.BIN"), os.path.join(folder, "USRDIR", "Data", "RRP.DAT"))
        self.music = os.path.join(folder, "USRDIR", "Data", "Sound", "bgm_nps_pack.bin")
        self.samples = {}

    def bank(self, name):
        sector, sectors, first = self.archive.packages[name][:3]
        length = struct.unpack_from("<I", self.archive.boot, rr2.FILES + 24 * first + rr2.HEADER + 12)[0]
        self.archive.dat.seek(sector * 2048)
        return self.archive.dat.read(sectors * 2048)[:length]

    def banks(self):
        return [n for n in self.archive.packages if n.startswith("EngineSample") and n.endswith("_Free")]

    def sample(self, name, first, blocks, rate):
        """An engine's sample at the game's rate."""
        key = name, first, blocks, rate
        if key not in self.samples:
            self.samples[key] = at_our_rate(adpcm(self.bank(name)[first * 16:(first + blocks) * 16]), rate)
        return self.samples[key]


FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def adpcm(data):
    out, one, two = [], 0, 0
    for at in range(0, len(data), 16):
        shift, (a, b) = data[at] & 15, FILTERS[min(data[at] >> 4, 4)]
        for byte in data[at + 2:at + 16]:
            for four in (byte & 15, byte >> 4):
                value = (((four - 16 if four > 7 else four) << 12) >> shift) + ((one * a + two * b + 32) >> 6)
                one, two = max(-32768, min(32767, value)), one
                out.append(one)
    return np.array(out, np.int64)


def length_at_our_rate(length, rate):
    return (length * OURS * 2 + rate) // (rate * 2)


def at_our_rate(x, rate):
    t = np.arange(length_at_our_rate(len(x), rate), dtype=np.int64) * rate
    i, f = t // OURS, t % OURS
    y = np.append(x, x[-1:])
    total = y[np.minimum(i, len(x))] * (OURS - f) + y[np.minimum(i + 1, len(x))] * f
    return ((2 * total + OURS) // (2 * OURS)).astype("<i2")


def read_kme(b):
    at, samples = 16, []
    for _ in range(struct.unpack_from("<I", b, 12)[0]):
        frames, loop = struct.unpack_from("<Ii", b, at)
        samples.append((loop, np.frombuffer(b, "<i2", frames, at + 8)))
        at += 8 + (frames * 2 + 3 & ~3)
    return b[4:12], samples, b[at:]


# ---- one maker per kind: `find` (the maker's side) gives the recipe, `cook` the bytes

def find_engine(disc, b):
    head, samples, tail = read_kme(b)
    recipe = {"head": np.frombuffer(head, np.uint8), "tail": np.frombuffer(tail, np.uint8)}
    where = []
    for k, (loop, s) in enumerate(samples):
        best = (1 << 60,)
        for number, name in enumerate(disc.banks()):
            data = disc.bank(name)
            start = 0
            for end in np.flatnonzero(np.frombuffer(data, np.uint8)[1::16] & 1).tolist():
                blocks = end + 1 - start
                for rate in RATES:
                    if length_at_our_rate(blocks * 28, rate) == len(s):
                        off = int(np.abs(disc.sample(name, start, blocks, rate).astype(int) - s).sum())
                        best = min(best, (off, number, start, blocks, rate))
                start = end + 1
        if len(best) == 1:
            raise SystemExit("a sample that is not on the disc")
        where.append((loop, *best[1:]))
        recipe[f"s{k}"] = (s.view("<u2") - disc.sample(disc.banks()[best[1]], *best[2:]).view("<u2"))
    return dict(recipe, where=np.array(where, "<i4"))


def cook_engine(disc, r):
    out = [b"KME1", r["head"].tobytes(), struct.pack("<I", len(r["where"]))]
    for k, (loop, bank, start, blocks, rate) in enumerate(r["where"].tolist()):
        s = (disc.sample(disc.banks()[bank], start, blocks, rate).view("<u2") + r[f"s{k}"]).tobytes()
        out += [struct.pack("<Ii", len(s) // 2, loop), s, b"\0" * (-len(s) % 4)]
    return b"".join(out) + r["tail"].tobytes()


def find_logo(disc, b):
    return {"place": np.frombuffer(b, "<i4", 4, 4)}   # its size and where it is drawn


def cook_logo(disc, r, name):
    data = disc.archive.files("MainMenuEN")["SwgTex"]
    picture, = (t[0] for t in model.textures(data[struct.unpack_from("<I", data, 16 + 8 * LOGOS[name])[0]:], bytes(16)).values())
    y, x = np.nonzero(picture[..., 3])
    logo = Image.fromarray(picture).crop((x.min(), y.min(), x.max() + 1, y.max() + 1))
    return b"KLG1" + r["place"].astype("<i4").tobytes() + logo.resize(r["place"][:2].tolist(), Image.LANCZOS).tobytes()


def instruments(disc, car):
    return {k: next(iter(model.textures(v, bytes(16)).values()))[0] for k, v in disc.archive.files(car + "_M").items() if k.startswith("m_") and not k.endswith("MPH")}


def cut(picture, w, h):
    out = np.zeros((h, w, 4), np.uint8)
    some = picture[:h, :w]
    out[:some.shape[0], :some.shape[1]] = some
    return out


def find_hud(disc, b, car):
    pictures, at, k, sheets, recipe = instruments(disc, car), 4, 0, [], {}
    while at < len(b):
        w, h = struct.unpack_from("<II", b, at + 4)
        is_ = np.frombuffer(b, np.uint8, w * h * 4, at + 12).reshape(h, w, 4)
        wrong, name = min((int((cut(p, w, h)[..., :3] != is_[..., :3]).sum()) + int((cut(p, w, h)[..., 3] != is_[..., 3]).sum()), n) for n, p in pictures.items())
        sheets.append((int(name[2:], 16), w, h))
        recipe[f"p{k}"] = (is_ - cut(pictures[name], w, h)).ravel()
        at, k = at + 12 + w * h * 4, k + 1
    return dict(recipe, sheets=np.array(sheets, "<i4"))


def cook_hud(disc, r, car):
    pictures, out = instruments(disc, car), [b"R2HD"]
    for k, (name, w, h) in enumerate(r["sheets"].tolist()):
        out += [b"R2TX", struct.pack("<II", w, h), (cut(pictures[f"m_{name:x}"], w, h).ravel() + r[f"p{k}"]).tobytes()]
    return b"".join(out)


def song(disc, number, blocks):
    """The disc's song in the game's order: its two channels in turns of 0x100 bytes (RR2's: 0x800)."""
    with open(disc.music, "rb") as f:
        at = 0
        for _ in range(number + 1):
            f.seek(at)
            head = f.read(0x800)
            if head[:4] != b"NPSF":
                raise SystemExit("the disc's music is not as it should be")
            start, runs = at + 0x800, -(-struct.unpack_from("<I", head, 8)[0] // 0x800)
            at = start + runs * 0x1000
        f.seek(start)
        data = np.frombuffer(f.read(runs * 0x1000), np.uint8).reshape(runs, 2, 8, 0x100).transpose(0, 2, 1, 3).reshape(-1, 16).copy()[:blocks]
    data[~data[:, 1:].any(1), 0] = 0   # silence says nothing of its filter
    return data


def find_song(disc, b, name):
    number = int(name.split("_")[1])
    is_ = np.frombuffer(b, np.uint8).reshape(-1, 16)
    was = song(disc, number, len(is_))
    changed = np.flatnonzero((is_[:len(was)] != was).any(1))
    if len(was) != len(is_) or len(changed) > 5000:
        raise SystemExit(f"{name}: not the disc's song {number} ({len(changed)} blocks)")
    return {"length": np.array(len(is_)), "at": changed.astype("<i4"), "blocks": is_[changed]}


def cook_song(disc, r, name):
    data = song(disc, int(name.split("_")[1]), int(r["length"]))
    data[r["at"]] = r["blocks"]
    return data.tobytes()


KINDS = {   # by folder: the ending, the finder, the maker
    "engines": (".kme", lambda d, b, n: find_engine(d, b), lambda d, r, n: cook_engine(d, r)),
    "logos": (".klg", lambda d, b, n: find_logo(d, b), cook_logo),
    "rr2_hud_v3": (".r2h", find_hud, cook_hud),
    "music": (".kms", find_song, cook_song),
}


def skipped(folder, name):
    return name.startswith("fatalita_vita") or (folder == "logos" and name not in LOGOS)   # not RR2's


def make(disc, mods, path):
    recipes = {}
    for folder, (ending, find, cook) in KINDS.items():
        files = [f for f in sorted(glob.glob(os.path.join(mods, folder, "*" + ending))) if not skipped(folder, os.path.basename(f)[:-4])]
        for f in files:
            name = os.path.basename(f)[:-4]
            with open(f, "rb") as g:
                wanted = g.read()
            r = find(disc, wanted, name)
            if cook(disc, r, name) != wanted:
                raise SystemExit(f"{folder}/{name}: the patch does not give the file back")
            recipes[f"{folder}/{name}"] = dict(r, sha256=np.frombuffer(hashlib.sha256(wanted).digest(), np.uint8))
        print(folder, len(files), flush=True)
    whole = io.BytesIO()
    np.savez(whole, **{f"{k}/{n}": v for k, r in recipes.items() for n, v in r.items()})
    with lzma.open(path, "wb", preset=6) as f:
        f.write(whole.getvalue())


def apply(disc, path, mods):
    with lzma.open(path) as f:
        z = np.load(io.BytesIO(f.read()))
    recipes = collections.defaultdict(dict)
    for k in z.files:
        folder, name, part = k.split("/")
        recipes[folder, name][part] = z[k]
    for (folder, name), r in recipes.items():
        made = KINDS[folder][2](disc, r, name)
        if hashlib.sha256(made).digest() != r["sha256"].tobytes():
            raise SystemExit(f"{folder}/{name}: not the file it should be; is this the European Ridge Racer 2 (UCES-00422)?")
        os.makedirs(os.path.join(mods, folder), exist_ok=True)
        with open(os.path.join(mods, folder, name + KINDS[folder][0]), "wb") as f:
            f.write(made)


if __name__ == "__main__":
    if len(sys.argv) != 5 or sys.argv[1] not in ("make", "apply"):
        raise SystemExit(__doc__)
    if sys.argv[1] == "make":
        make(Disc(sys.argv[2]), *sys.argv[3:])
    else:
        apply(Disc(sys.argv[2]), *sys.argv[3:])
