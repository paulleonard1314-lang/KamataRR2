"""The whole way of a car: RR2's disc and the patch (cars.py), then the rounder bodies and sharper pictures (tools/rr2_cars), as the installed packs were made.

`whole(name, archive, patches, sharpened)` gives the finished pack; `sharpened(pack)` is `pictures.sharpen` with its network. All but the pictures is checked against its SHA-256.

    python bodies.py make <BOOT.BIN> <RRP.DAT> <folder of installed packs: car/car.kmc> <patch folder>      adds to the patches of cars.py what `settled` needs
"""
import hashlib
import os
import sys

sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rr2_cars")]
import steady  # noqa: E402, F401  before numpy
import cars  # noqa: E402
import finish  # noqa: E402
import glows  # noqa: E402
import model  # noqa: E402
import refine  # noqa: E402
import swing  # noqa: E402

import numpy as np  # noqa: E402

LAMPS = ("eo", "esperanza", "fatalita")               # painted on the bodywork: finish.py makes lamps of them, by the S car's
POP_UP = ("raggio_0", "fatalita_0", "fatalita_1")     # swing.py opens them as far as RR2 does


def shape(pack):
    return cars.pack_bytes(dict(pack, pics=[]))


WORDS = {"i": "cut", "v": "move"}      # a pack's corners and vertices, and what the patch calls their changes


def words(pack, what):
    return np.concatenate([np.frombuffer(p[what].tobytes(), np.uint32) for p in pack["parts"]])


def settled(name, pack, patch):
    """The installed pack's own choice where two ways to cut a face are as good, and its own last bits, and the check."""
    for what, key in WORDS.items():
        at, every = 0, words(pack, what)
        every[patch[key + "_at"]] = patch[key]
        for p in pack["parts"]:
            size = p[what].nbytes // 4
            p[what] = every[at:at + size].view(p[what].dtype)
            at += size
    if hashlib.sha256(shape(pack)).digest() != patch["whole"].tobytes():
        raise SystemExit(f"{name}: not the car it should be after its last steps")
    return pack


def made(name, archive, patches, sharpened):
    def improved(car):
        files = archive.files(car + "_S")
        return sharpened(refine.refine(cars.apply(model.Car(files), patches[car]))), files
    pack, files = improved(name)
    if name.split("_")[0] in LAMPS:
        plain = name[:-1] + "s"
        pack, _ = finish.finish(pack, pack if name == plain else improved(plain)[0], name)
    if name[:-2] in POP_UP:
        swing.swing(pack, files["Mdl"])
    for p in pack["parts"]:
        if p["ws"] == 0 and p["index"] < 6:
            glows.give_back(p)
    return pack


def whole(name, archive, patches, sharpened):
    return settled(name, made(name, archive, patches, sharpened), patches[name])


def make(work):
    boot, dat, installed, path = work
    archive, patches = cars.rr2.Archive(boot, dat), cars.load(path)
    for name, patch in patches.items():
        ours, theirs = made(name, archive, patches, lambda pack: pack), cars.kmc.read(os.path.join(installed, name, "car.kmc"))
        for what, key in WORDS.items():
            was, wanted = words(ours, what), words(theirs, what)
            at = np.nonzero(was != wanted)[0]
            patch.update({key + "_at": at.astype(np.uint32), key: wanted[at]})
        patch.update(whole=np.frombuffer(hashlib.sha256(shape(theirs)).digest(), np.uint8))
        settled(name, ours, patch)
    cars.save(path, patches)
    return os.path.basename(path), {name: (len(p["cut"]), len(p["move"])) for name, p in patches.items()}


if __name__ == "__main__":
    if len(sys.argv) != 6 or sys.argv[1] != "make":
        raise SystemExit(__doc__)
    paths = [os.path.join(sys.argv[5], f) for f in sorted(os.listdir(sys.argv[5])) if f.endswith(".r2p") and f not in ("extras.r2p", "musicas.r2p")]
    with cars.multiprocessing.Pool(min(4, os.cpu_count() or 1)) as pool:
        for done in pool.imap_unordered(make, [(*sys.argv[2:5], path) for path in paths]):
            print(*done, flush=True)
