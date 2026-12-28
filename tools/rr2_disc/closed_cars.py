"""The WILD GANG with its engine under a lid, which is ours and begins from RR2's secret one, and the marks traced from the games' art. Both come out of the secret car's pack that the setup has made (bodies.py),
so a game that was set up before them needs no disc again.

    python closed_cars.py make <the secret car.kmc> <folder of <car>/car.kmc, and clean.kmb where there is one> <folder of marks, *.klg> <patch file>     (the maker's side: checks that everything comes back)
    python closed_cars.py apply <the secret car.kmc> <patch file> <mods folder>                                         (the player's side)

The patch names for every corner the secret car's nearest one and keeps how it differs, and keeps a picture as its difference from the secret car's; the marks and the bodies without prints (clean.kmb) are locked with that car's corners.
Shapes come back bit by bit. The pictures the network draws may be a texel's step apart on another PC, and so may what is made from them."""
import glob
import hashlib
import lzma
import os
import sys

import steady  # noqa: F401  before numpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "rr2_cars"), HERE]
import cars  # noqa: E402
import kmc  # noqa: E402

BASE, PATCH, CLEAN = "wild_gang_x", "own.r2b", "clean.kmb"


def corners(pack):
    return np.concatenate([p["v"] for p in pack["parts"]])


def digest(pack):
    """Of all but the pictures' texels, the same on every system (a .npz is not: its zip names the system)."""
    h = hashlib.sha256(pack["magic"] + np.array([pack["base"]], "<i4").tobytes())
    h.update(np.array([*pack["anch"], *pack["ext"], *(x for hinge in pack["hinges"] for x in hinge)], "<f4").tobytes())
    h.update(np.array([(*a.shape, f) for a, _, f in pack["pics"]], "<i4").tobytes())
    for p in pack["parts"]:
        h.update(np.array([p["ws"], p["kind"], p["index"]], "<i4").tobytes())
        h.update(p["v"].tobytes() + p["i"].tobytes() + np.array(p["r"], "<i4").tobytes())
    return np.frombuffer(h.digest(), np.uint8)


def locked(data, base):
    """`data` with the secret car's corners laid over it; done twice it is as it was."""
    key = np.frombuffer(corners(base).tobytes(), np.uint8)
    return data ^ np.resize(key, len(data))


def packed(path, base):
    with open(path, "rb") as f:
        return locked(np.frombuffer(lzma.compress(f.read(), preset=9), np.uint8), base)


def make_car(base, pack):
    from scipy.spatial import cKDTree
    was = corners(base)
    tree = cKDTree(was["p"].astype(float))
    out = {"head": np.frombuffer(cars.head(pack), np.uint8), "sha256": digest(pack)}
    for k, part in enumerate(pack["parts"]):
        nearest = tree.query(part["v"]["p"].astype(float))[1]
        out[f"source{k}"] = np.diff(nearest, prepend=0).astype("<i4")
        out[f"vertex{k}"] = cars.difference(part["v"], was[nearest]).reshape(-1, 8).T.copy()
        out[f"index{k}"], out[f"range{k}"] = np.diff(part["i"].astype("<i4"), prepend=0), np.array(part["r"], "<i4")
    for i, (rgba, mask, _) in enumerate(pack["pics"]):
        old, old_mask = theirs(base, i, rgba.shape)
        out[f"picture{i}"] = (rgba.astype("<i2") - old).reshape(-1, 4).T.copy()
        if mask is not None:
            out[f"mask{i}"] = mask.astype("<i2") - old_mask
    return out


def theirs(base, number, shape):
    if number < len(base["pics"]) and base["pics"][number][0].shape == shape:
        rgba, mask, _ = base["pics"][number]
        return rgba, np.zeros(shape[:2], np.uint8) if mask is None else mask
    return np.zeros(shape, np.uint8), np.zeros(shape[:2], np.uint8)


def made_car(base, patch):
    import io
    h = np.load(io.BytesIO(patch["head"].tobytes()))
    pack = {"magic": h["magic"].tobytes(), "base": int(h["base"]), "anch": h["anch"].tolist(), "ext": h["ext"].tolist(), "hinges": [(int(r[0]), *r[1:].tolist()) for r in h["hinges"]], "parts": [], "pics": []}
    was = corners(base)
    for k, (wheel, kind, number) in enumerate(h["parts"].tolist()):
        v = cars.restored(patch[f"vertex{k}"].T.ravel(), was[np.cumsum(patch[f"source{k}"])])
        pack["parts"].append(dict(ws=wheel, kind=kind, index=number, v=v, i=np.cumsum(patch[f"index{k}"]).astype("<u4"), r=[tuple(r) for r in patch[f"range{k}"].tolist()]))
    for i, (w, t, flags) in enumerate(h["pictures"].tolist()):
        old, old_mask = theirs(base, i, (t, w, 4))
        rgba = np.clip(patch[f"picture{i}"].T.reshape(t, w, 4) + old, 0, 255).astype(np.uint8)
        pack["pics"].append([rgba, np.clip(patch[f"mask{i}"] + old_mask, 0, 255).astype(np.uint8) if flags & 1 else None, flags])
    return pack


def make(secret, folder, marks, path):
    base, patches, seen = kmc.read(secret), {}, {}
    for f in sorted(glob.glob(os.path.join(folder, "*", "car.kmc"))):
        name, pack = os.path.basename(os.path.dirname(f)), kmc.read(f)
        patches[name] = {}
        for k, v in make_car(base, pack).items():      # the three teams' cars share nearly everything: a thing is kept once
            key = k, v.tobytes()
            first = seen.setdefault(key, name)
            patches[name][k] = v if first == name else np.array(first)
        clean = os.path.join(folder, name, CLEAN)
        if os.path.exists(clean):
            patches[name][CLEAN] = packed(clean, base)
    drawn = {}
    for f in sorted(glob.glob(os.path.join(marks, "*.klg"))):
        drawn[os.path.basename(f)[:-4]] = packed(f, base)
    cars.save(path, dict(patches, marks=drawn))
    for name, made in everything(base, path):
        if isinstance(made, bytes):
            with open(os.path.join(folder if name.endswith(CLEAN) else marks, name), "rb") as g:
                assert g.read() == made, name
        else:
            with open(os.path.join(folder, name, "car.kmc"), "rb") as g:
                assert g.read() == cars.pack_bytes(made), name
        print(name, flush=True)
    print(os.path.getsize(path))


def everything(base, path):
    """(car, its pack), (car/clean.kmb, its bytes) and (mark's file, its bytes), one at a time"""
    patches = cars.load(path)
    for name, data in patches.pop("marks").items():
        yield name + ".klg", lzma.decompress(locked(data, base).tobytes())
    for name, patch in patches.items():
        if CLEAN in patch:
            yield f"{name}/{CLEAN}", lzma.decompress(locked(patch.pop(CLEAN), base).tobytes())
        whole = {k: v if v.dtype.kind != "U" else patches[str(v)][k] for k, v in patch.items()}
        pack = made_car(base, whole)
        if (digest(pack) != whole["sha256"]).any():
            raise ValueError(f"{name}: not the car it should be")
        yield name, pack


def apply(secret, path, mods):
    for name, made in everything(kmc.read(secret), path):
        if isinstance(made, bytes):
            to = os.path.join(mods, "cars" if name.endswith(CLEAN) else "stickers", name)
            os.makedirs(os.path.dirname(to), exist_ok=True)
            with open(to, "wb") as f:
                f.write(made)
            continue
        to = os.path.join(mods, "cars", name, "car.kmc")
        os.makedirs(os.path.dirname(to), exist_ok=True)
        kmc.write(made, to + ".new")
        os.replace(to + ".new", to)


if __name__ == "__main__":
    if len(sys.argv) not in (5, 6) or sys.argv[1] != {6: "make", 5: "apply"}[len(sys.argv)]:
        raise SystemExit(__doc__)
    (make if sys.argv[1] == "make" else apply)(*sys.argv[2:])
