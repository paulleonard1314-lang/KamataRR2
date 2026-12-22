"""Makes the car packs out of the player's own Ridge Racers 2, and the patch they are made with.

A patch holds no picture and no model of the game's: it names, vertex by vertex, where RR2's own model has it, and keeps what was changed by hand as the difference from what the disc gives.

    python cars.py make <BOOT.BIN> <RRP.DAT> <folder of <car>/car.kmc> <patch folder>     (the maker's side: checks that every pack comes back byte for byte)
    python cars.py apply <BOOT.BIN> <RRP.DAT> <patch folder> <folder out>                  (the player's side)
"""
import collections
import glob
import hashlib
import io
import itertools
import lzma
import multiprocessing
import os
import sys

import steady  # noqa: F401  before numpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "rr2_cars"), os.path.join(HERE, "..", "rr2_tracks"), HERE]
import kmc  # noqa: E402
import model  # noqa: E402
import rr2  # noqa: E402

UNIT = 0.002   # RR2's unit in the game's
SIGNS = [np.array(s, float) for s in itertools.product((1, -1), repeat=3)]
BODY = 3       # of SIGNS: x as it is, y and z turned


# ---- what the disc says, before the patch

def vertices(car, source, sign, centre):
    """The game's vertices for RR2's vertices `source` (-1: none, all zero)."""
    out = np.zeros(len(source), kmc.VT)
    some = source >= 0
    j = source[some]
    n = car.normal[j] * sign
    length = np.sqrt(n[:, 0] ** 2 + n[:, 1] ** 2 + n[:, 2] ** 2)
    n = np.where(length[:, None] > 0, n / np.where(length > 0, length, 1)[:, None], [0.0, -1.0, 0.0])
    out["p"][some], out["n"][some], out["uv"][some] = car.position[j] * UNIT * sign + centre, n + 0.0, car.uv[j]
    return out


def cubic(f):
    a = -0.75
    near = lambda d: ((a + 2) * d - (a + 3)) * d * d + 1
    far = lambda d: ((a * d - 5 * a) * d + 8 * a) * d - 4 * a
    return np.stack([far(1 + f), near(f), near(1 - f), far(2 - f)])


def sample(picture, x, y):
    """The picture at texel coordinates, by the cubic filter."""
    x, y = x - 0.5, y - 0.5
    left, top = np.floor(x).astype(int), np.floor(y).astype(int)
    across, down = cubic(x - left), cubic(y - top)
    out = np.zeros((len(x), 4))
    for r in range(4):
        line = np.zeros((len(x), 4))
        for c in range(4):
            line += picture[np.clip(top + r - 1, 0, picture.shape[0] - 1), np.clip(left + c - 1, 0, picture.shape[1] - 1)] * across[c][:, None]
        out += line * down[r][:, None]
    return np.clip(np.floor(out + 0.5), 0, 255).astype(np.uint8)


def sheet(car, pack, sources, number, shape):
    """The sheet of the glass and the lamps (picture `number`) as RR2's own pictures fill it."""
    out, seen = np.zeros(shape, np.uint8), set()
    for part, source in zip(pack["parts"], sources):
        for first, count, picture, kind in part["r"]:
            if picture != number or kind == 3:   # 3: the glass, drawn by hand
                continue
            index = part["i"][first:first + count]
            uv, taken = part["v"]["uv"][index].astype(float).reshape(-1, 3, 2) * [shape[1], shape[0]], source[index].reshape(-1, 3)
            for a, j in zip(uv, taken):
                key = (a.tobytes(), j.tobytes())
                if (j < 0).any() or key in seen:
                    continue
                seen.add(key)
                texture = car.pictures[int(car.picture[j[0]])][0]
                b = car.uv[j] * [texture.shape[1], texture.shape[0]]
                (x0, y0), (x1, y1), (x2, y2) = a
                area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
                if abs(area) < 1e-6:
                    continue
                low, high = np.maximum(np.floor(a.min(0)).astype(int) - 1, 0), np.minimum(np.ceil(a.max(0)).astype(int) + 1, [shape[1], shape[0]])
                x, y = (g.ravel() for g in np.meshgrid(np.arange(low[0], high[0]), np.arange(low[1], high[1])))
                u = ((x + 0.5 - x0) * (y2 - y0) - (x2 - x0) * (y + 0.5 - y0)) / area
                v = ((x1 - x0) * (y + 0.5 - y0) - (x + 0.5 - x0) * (y1 - y0)) / area
                inside = (u >= 0) & (v >= 0) & (u + v <= 1)
                x, y, u, v = x[inside], y[inside], u[inside], v[inside]
                if len(x):
                    at = b[0] + u[:, None] * (b[1] - b[0]) + v[:, None] * (b[2] - b[0])
                    out[y, x] = sample(texture, at[:, 0], at[:, 1])
    return out


# ---- the patch

def difference(is_, was):
    kind = "<u4" if is_.dtype.itemsize == 4 or is_.dtype == kmc.VT else np.uint8
    return np.frombuffer(is_.tobytes(), kind) - np.frombuffer(was.tobytes(), kind)


def restored(patch, was):
    kind = "<u4" if was.dtype.itemsize == 4 or was.dtype == kmc.VT else np.uint8
    return np.frombuffer((np.frombuffer(was.tobytes(), kind) + patch).tobytes(), was.dtype).reshape(was.shape).copy()


def match(car, index, v, sign, centre):
    """RR2's vertex for each of the game's: the one at its place, and of those the one with the nearest picture coordinates and normal; -1 where it was moved by hand."""
    at = (v["p"].astype(float) - centre) / (UNIT * sign)
    whole = np.round(at)
    out = np.full(len(v), -1)
    for i in np.flatnonzero(np.abs(at - whole).max(1) < 0.03):
        some = index.get(tuple(whole[i].astype(int)))
        if some is not None:
            j = np.array(some)
            n = car.normal[j] * sign
            n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1)
            out[i] = j[(np.abs(car.uv[j] - v["uv"][i]).sum(1) * 4 + np.abs(n - v["n"][i]).sum(1)).argmin()]
    return out


def body_centre(car, v):
    out = [0.0]
    for axis in (1, 2):
        by_x = collections.defaultdict(set)
        for x, o in zip(car.position[:, 0], car.position[:, axis]):
            by_x[int(x)].add(o)
        all_ = np.array([float(o) + UNIT * y for x, o in zip(v["p"][:, 0], v["p"][:, axis]) for y in by_x.get(int(round(x / UNIT)), ())])
        best = collections.Counter(np.round(all_, 3).tolist()).most_common(1)[0][0]
        out.append(round(float(np.median(all_[np.abs(all_ - best) < 0.0011])), 5))
    return np.array(out)


def make(car, pack):
    index = collections.defaultdict(list)
    for i, p in enumerate(car.position.astype(int)):
        index[tuple(p)].append(i)
    centre = body_centre(car, max((p for p in pack["parts"] if not p["ws"]), key=lambda p: len(p["v"]))["v"])
    out = {"centre": centre, "head": np.frombuffer(head(pack), np.uint8)}
    sources = []
    for k, part in enumerate(pack["parts"]):
        v = part["v"]
        some = v[::max(1, len(v) // 60)]
        ways = [(s, c) for s in range(8) for c in (0, 1) if not (part["ws"] and c)]
        way = max([(BODY, 1)] + ways, key=lambda w: (match(car, index, some, SIGNS[w[0]], centre * w[1]) >= 0).sum())
        j = match(car, index, v, SIGNS[way[0]], centre * way[1])
        sources.append(j)
        out[f"way{k}"], out[f"source{k}"] = np.array(way, np.uint8), np.diff(j, prepend=0).astype("<i4")
        out[f"vertex{k}"] = difference(v, vertices(car, j, SIGNS[way[0]], centre * way[1])).reshape(-1, 8).T.copy()
        out[f"index{k}"], out[f"range{k}"] = np.diff(part["i"].astype("<i4"), prepend=0), np.array(part["r"], "<i4")
    names = []
    for i, (rgba, mask, _) in enumerate(pack["pics"]):
        same = [(int((t[0] != rgba).any(-1).sum()), n) for n, t in car.pictures.items() if t[0].shape == rgba.shape]
        close, name = min(same, default=(1 << 30, -1))
        if name < 0 or close > rgba.shape[0] * rgba.shape[1] // 2:
            name = -1
        names.append(name)
        was, was_mask = picture(car, pack, sources, i, name, rgba.shape)
        out[f"picture{i}"] = difference(rgba, was).reshape(-1, 4).T.copy()
        if mask is not None:
            out[f"mask{i}"] = difference(mask, was_mask)
    out["names"] = np.array(names, "<i4")
    return out


def picture(car, pack, sources, number, name, shape):
    if name < 0:
        return sheet(car, pack, sources, number, shape), np.zeros(shape[:2], np.uint8)
    rgba, mask = car.pictures[name]
    return rgba, np.zeros(shape[:2], np.uint8) if mask is None else mask


def head(pack):
    """The pack without its vertices, triangles and texels."""
    file = io.BytesIO()
    np.savez(file, magic=np.frombuffer(pack["magic"], np.uint8), base=pack["base"], anch=np.array(pack["anch"], "<f4"), ext=np.array(pack["ext"], "<f4"), hinges=np.array(pack["hinges"], float),
             pictures=np.array([(a.shape[1], a.shape[0], flags) for a, _, flags in pack["pics"]]), parts=np.array([(p["ws"], p["kind"], p["index"]) for p in pack["parts"]]))
    return file.getvalue()


def apply(car, patch):
    h = np.load(io.BytesIO(patch["head"].tobytes()))
    pack = {"magic": h["magic"].tobytes(), "base": int(h["base"]), "anch": h["anch"].tolist(), "ext": h["ext"].tolist(), "hinges": [(int(r[0]), *r[1:].tolist()) for r in h["hinges"]], "parts": [], "pics": []}
    sources = []
    for k, (wheel, kind, number) in enumerate(h["parts"].tolist()):
        sign, centred = patch[f"way{k}"].tolist()
        j = np.cumsum(patch[f"source{k}"])
        sources.append(j)
        v = restored(patch[f"vertex{k}"].T.ravel(), vertices(car, j, SIGNS[sign], patch["centre"] * centred))
        pack["parts"].append(dict(ws=wheel, kind=kind, index=number, v=v, i=np.cumsum(patch[f"index{k}"]).astype("<u4"), r=[tuple(r) for r in patch[f"range{k}"].tolist()]))
    for i, ((w, t, flags), name) in enumerate(zip(h["pictures"].tolist(), patch["names"].tolist())):
        was, was_mask = picture(car, pack, sources, i, name, (t, w, 4))
        pack["pics"].append([restored(patch[f"picture{i}"].T.ravel(), was), restored(patch[f"mask{i}"], was_mask) if flags & 1 else None, flags])
    return pack


# ---- the files

def pack_path():
    return f"/tmp/pack{os.getpid()}.kmc" if os.name != "nt" else os.path.join(os.environ["TEMP"], f"pack{os.getpid()}.kmc")


def pack_bytes(pack):
    path = pack_path()
    kmc.write(pack, path)
    with open(path, "rb") as f:
        out = f.read()
    os.remove(path)
    return out


def pack_of(data):
    path = pack_path()
    with open(path, "wb") as f:
        f.write(data)
    out = kmc.read(path)
    os.remove(path)
    return out


def checked(name, archive, patch):
    """The car's file, when it is what it should be."""
    made = pack_bytes(apply(model.Car(archive.files(name + "_S")), patch))
    if hashlib.sha256(made).digest() != patch["sha256"].tobytes():
        raise SystemExit(f"{name}: not the car it should be; is this the European Ridge Racer 2 (UCES-00422)?")
    return made


def save(path, patches):
    file = io.BytesIO()
    np.savez(file, **{f"{car}/{k}": v for car, p in patches.items() for k, v in p.items()})
    with lzma.open(path, "wb", preset=6) as f:
        f.write(file.getvalue())


def load(path):
    with lzma.open(path) as f:
        z = np.load(io.BytesIO(f.read()))
    out = collections.defaultdict(dict)
    for k in z.files:
        car, name = k.split("/")
        out[car][name] = z[k]
    return out


def make_family(work):
    boot, dat, packs, folder, family, cars = work
    archive, patches = rr2.Archive(boot, dat), {}
    for name in cars:
        path = os.path.join(packs, name, "car.kmc")
        with open(path, "rb") as f:
            wanted = f.read()
        car = model.Car(archive.files(name + "_S"))
        patches[name] = make(car, kmc.read(path))
        if pack_bytes(apply(car, patches[name])) != wanted:
            raise SystemExit(f"{name}: the patch does not give the pack back")
        patches[name]["sha256"] = np.frombuffer(hashlib.sha256(wanted).digest(), np.uint8)
    out = os.path.join(folder, family + ".r2p")
    save(out, patches)
    return family, len(cars), os.path.getsize(out)


def apply_family(work):
    boot, dat, path, folder = work
    archive = rr2.Archive(boot, dat)
    for name, patch in load(path).items():
        made = checked(name, archive, patch)
        os.makedirs(os.path.join(folder, name), exist_ok=True)
        with open(os.path.join(folder, name, "car.kmc"), "wb") as f:
            f.write(made)
    return os.path.basename(path)


def main():
    if len(sys.argv) != 6 or sys.argv[1] not in ("make", "apply"):
        raise SystemExit(__doc__)
    verb, boot, dat, given, folder = sys.argv[1:]
    os.makedirs(folder, exist_ok=True)
    with multiprocessing.Pool(min(4, os.cpu_count() or 1)) as pool:
        if verb == "make":
            families = collections.defaultdict(list)
            for f in sorted(glob.glob(os.path.join(given, "*", "car.kmc"))):
                name = os.path.basename(os.path.dirname(f))
                families[name[:-2]].append(name)
            for r in pool.imap_unordered(make_family, [(boot, dat, given, folder, k, v) for k, v in families.items()]):
                print(*r, flush=True)
        else:
            for r in pool.imap_unordered(apply_family, [(boot, dat, f, folder) for f in sorted(glob.glob(os.path.join(given, "*.r2p")))]):
                print(r, flush=True)


if __name__ == "__main__":
    main()
