"""The whole way of a car: RR2's disc and the patch (cars.py), then the rounder bodies and sharper pictures (tools/rr2_cars), as the installed packs were made.

`whole(name, archive, patches, sharpened, finished)` gives the finished pack; `sharpened(pack)` is `pictures.sharpen` with its network. All but the pictures is checked against its SHA-256.

    python bodies.py make <BOOT.BIN> <RRP.DAT> <folder of installed packs: car/car.kmc> <patch folder>      adds to the patches of cars.py what `settled` needs
"""
import hashlib
import os
import sys

sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rr2_cars")]
import steady  # noqa: E402, F401  before numpy
import cars  # noqa: E402
import cover  # noqa: E402
import finish  # noqa: E402
import glows  # noqa: E402
import lamps  # noqa: E402
import lantern  # noqa: E402
import lids  # noqa: E402
import model  # noqa: E402
import refine  # noqa: E402
import soften  # noqa: E402
import swing  # noqa: E402

import bsdiff4  # noqa: E402
import numpy as np  # noqa: E402

LAMPS = ("eo", "esperanza", "fatalita")               # painted on the bodywork: finish.py makes lamps of them, by the S car's
POP_UP = ("raggio_0", "fatalita_0", "fatalita_1", "yamasa_raggio")     # swing.py opens them as far as RR2 does, lids.py shuts them flush

COVERS = 2                                            # the pictures cover.py cuts out


def shape(pack):
    return cars.pack_bytes(dict(pack, pics=[]))


def laid_out(pack):
    """The shape with the near shell's corners one by one, as recess.py cuts them: in a list of single vertices a new one would move all the others."""
    parts = [dict(p, v=p["v"][p["i"]], i=p["i"][:0]) if (p["ws"], p["index"]) == (0, 0) else p for p in pack["parts"]]
    return shape(dict(pack, parts=parts))


def listed(done):
    """The near shell's single vertices again, each once."""
    for p in done["parts"]:
        if (p["ws"], p["index"]) == (0, 0):
            single, corners = np.unique(p["v"].view(f"V{p['v'].dtype.itemsize}"), return_inverse=True)
            p.update(v=single.view(p["v"].dtype), i=corners.ravel().astype("<u4"))
    return done


def settled(name, pack, patch):
    """The lamps set into the body (recess.py: its cuts are of a library whose last bits are not the same everywhere, so what it makes is in the patch, its small pictures too), the installed pack's
    own choice where two ways to cut a face are as good, and its own last bits, and the check."""
    done = listed(cars.pack_of(bsdiff4.patch(laid_out(pack), patch["shape"].tobytes())))
    if "list" in patch:         # a shell whose vertices are listed in another order
        done = cars.pack_of(bsdiff4.patch(shape(done), patch["list"].tobytes()))
    if hashlib.sha256(shape(done)).digest() != patch["whole"].tobytes():
        raise SystemExit(f"{name}: not the car it should be after its last steps")
    added = [[patch[f"new_{k}"], None, 0] for k in range(int(patch["new"]))]
    return dict(done, pics=pack["pics"] + added)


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
        lids.close(pack)
    for p in pack["parts"]:
        if p["ws"] == 0 and p["index"] < 6:
            glows.give_back(p)
    return pack


def whole(name, archive, patches, sharpened, finished):
    """`finished`: the folder with the cars that are done, for the one that takes pictures of another's (`cover.py`)."""
    pack = made(name, archive, patches, sharpened)
    before, light, patch = pack, lamps.drawn(pack), patches[name]
    pack = settled(name, pack, patch)
    if "lit" in patch:      # the disc's own light, without its blotches
        pack["pics"][int(patch["lit"])] = lantern.lit(pack["pics"][light])[0]
    worn = before if "cover" in patch else pack       # soften.py measures the pictures where the car wears them, and that car had not lost its sheet of carbon yet
    pictures = soften.soften(dict(pack, parts=worn["parts"]))["pics"]
    had = len(before["pics"])
    for k in range(had, len(pictures)):         # the patch has these as they are at the end
        if k != int(patch.get("lit", -1)):
            pictures[k] = pack["pics"][k]
    if "cover" in patch:
        stand_in = dict(before, parts=[dict(p) for p in before["parts"]], pics=pictures[:had])
        cover.open_bay(stand_in, cars.kmc.read(os.path.join(finished, donor(name), "car.kmc")))
        pictures[int(patch["cover"]):] = stand_in["pics"][had:]
    return dict(pack, pics=pictures)


def donor(name):
    return name.replace("raggio_1", "raggio_0")


def make(work):
    boot, dat, installed, path = work
    archive, patches = cars.rr2.Archive(boot, dat), cars.load(path)
    for name, patch in patches.items():
        ours, theirs = made(name, archive, patches, lambda pack: pack), cars.kmc.read(os.path.join(installed, name, "car.kmc"))
        had = len(ours["pics"])
        new = [p[0] for p in theirs["pics"][had:]]
        if any(mask is not None or flags for _, mask, flags in theirs["pics"][had:]) or [p[2] for p in ours["pics"]] != [p[2] for p in theirs["pics"][:had]]:
            raise ValueError(f"{name}: not the pictures recess.py leaves")
        if name.startswith("prophetie"):    # its light is the disc's picture, cleaned: `whole` makes it
            patch["lit"] = np.array(had + 2)
            new[2] = new[2][:1, :1] * 0
        if name.startswith("raggio_1"):     # the engine under its glass cover is drawn with the other Raggio's pictures: `whole` cuts them out
            patch["cover"] = np.array(had + len(new) - COVERS)
            new[-COVERS:] = [p[:1, :1] * 0 for p in new[-COVERS:]]
        for old in [k for k in patch if k in ("cut_at", "cut", "move_at", "move", "list") or k.startswith("new")]:
            del patch[old]
        patch.update({f"new_{k}": p for k, p in enumerate(new)}, new=np.array(len(new)))
        patch.update(shape=np.frombuffer(bsdiff4.diff(laid_out(ours), laid_out(theirs)), np.uint8), whole=np.frombuffer(hashlib.sha256(shape(theirs)).digest(), np.uint8))
        ordered = shape(listed(cars.pack_of(laid_out(theirs))))
        if ordered != shape(theirs):
            patch["list"] = np.frombuffer(bsdiff4.diff(ordered, shape(theirs)), np.uint8)
        settled(name, ours, patch)
    cars.save(path, patches)
    return os.path.basename(path), {name: len(p["shape"]) for name, p in patches.items()}


if __name__ == "__main__":
    if len(sys.argv) != 6 or sys.argv[1] != "make":
        raise SystemExit(__doc__)
    paths = [os.path.join(sys.argv[5], f) for f in sorted(os.listdir(sys.argv[5])) if f.endswith(".r2p") and f not in ("extras.r2p", "musicas.r2p")]
    with cars.multiprocessing.Pool(min(4, os.cpu_count() or 1)) as pool:
        for done in pool.imap_unordered(make, [(*sys.argv[2:5], path) for path in paths]):
            print(*done, flush=True)
