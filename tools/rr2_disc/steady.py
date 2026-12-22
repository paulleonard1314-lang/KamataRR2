"""The same numbers on every computer, bit by bit: import it before numpy.

The patches fit only what they were made on, and the online rooms compare the courses' and the cars' files. Sums, products and roots are the same everywhere (IEEE 754); two things are not:
- OpenBLAS and numpy choose their code by the processor, and add in another order or with fused steps: they are held to what every x86-64 processor has;
- sines, logarithms and the like are the system's own, with a last bit of its own: here they are made of sums and products (the series of fdlibm).

A product of matrices whose sums are hundreds long is still not the same everywhere (OpenBLAS cuts them by the processor's cache): no tool here has one, but of whole numbers.

    python steady.py      prints digests of all of it, steady.txt: the same are wanted on Linux and on Windows (.github/workflows/rr2-setup.yml)
"""
import os
import sys

if "numpy" in sys.modules and "OPENBLAS_CORETYPE" not in os.environ:
    raise ImportError("steady comes before numpy")
os.environ.setdefault("OPENBLAS_CORETYPE", "Nehalem")
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
os.environ.setdefault("NPY_DISABLE_CPU_FEATURES", "X86_V3 X86_V4")

import numpy as np  # noqa: E402

HALF_PI = float.fromhex("0x1.921fb54400000p+0"), float.fromhex("0x1.0b4611a600000p-34"), float.fromhex("0x1.3198a2e037073p-69")
LN2 = float.fromhex("0x1.62e42fee00000p-1"), float.fromhex("0x1.a39ef35793c76p-33")
SIN = -1 / 6, 8.33333333332248946124e-03, -1.98412698298579493134e-04, 2.75573137070700676789e-06, -2.50507602534068634195e-08, 1.58969099521155010221e-10
COS = 4.16666666666666019037e-02, -1.38888888888741095749e-03, 2.48015872894767294178e-05, -2.75573143513906633035e-07, 2.08757232129817482790e-09, -1.13596475577881948265e-11
ATAN = (3.33333333333329318027e-01, -1.99999999998764832476e-01, 1.42857142725034663711e-01, -1.11111104054623557880e-01, 9.09088713343650656196e-02, -7.69187620504482999495e-02,
        6.66107313738753120669e-02, -5.83357013379057348645e-02, 4.97687799461593236017e-02, -3.65315727442169155270e-02, 1.62858201153657823623e-02)
LOG = 2 / 3, 2 / 5, 2 / 7, 2 / 9, 2 / 11, 2 / 13, 2 / 15, 2 / 17, 2 / 19, 2 / 21


def series(x, factors):
    total = np.zeros_like(x)
    for f in reversed(factors):
        total = total * x + f
    return total


def ours(function):
    """In double precision, and out as numpy's own function has it."""
    def called(*values):
        values = [np.asarray(v) if isinstance(v, (list, tuple)) else v for v in values]
        kind = np.result_type(*values)
        kind = kind if kind.kind == "f" else np.float64
        with np.errstate(all="ignore"):
            return function(*(np.asarray(v, np.float64) for v in values)).astype(kind)[()]
    return called


def sine(x, quarters):
    turns = np.rint(x / (np.pi / 2))
    r = ((x - turns * HALF_PI[0]) - turns * HALF_PI[1]) - turns * HALF_PI[2]
    z, which = r * r, (turns.astype(np.int64) + quarters) % 4
    value = np.where(which % 2 == 0, r + r * z * series(z, SIN), 1 - (0.5 * z - z * z * series(z, COS)))
    return np.where(which >= 2, -value, value)


def arctan2(y, x):
    y, x = np.broadcast_arrays(y, x)
    a, b = np.abs(y), np.abs(x)
    t = np.where(np.maximum(a, b) > 0, np.minimum(a, b) / np.maximum(np.maximum(a, b), 5e-324), 0)
    far = t > 0.4142135623730950        # past an eighth of a turn's half: from the eighth
    t = np.where(far, (t - 1) / (t + 1), t)
    z = t * t
    angle = np.where(far, np.pi / 4, 0) + (t - t * z * series(z, ATAN))
    angle = np.where(a > b, np.pi / 2 - angle, angle)
    angle = np.where(np.signbit(x), np.pi - angle, angle)
    return np.where(np.signbit(y), -angle, angle)


def exp(x):
    turns = np.rint(np.clip(x, -745, 709) / (LN2[0] + LN2[1]))
    r = (np.clip(x, -745, 709) - turns * LN2[0]) - turns * LN2[1]
    total = np.ones_like(r)
    for k in range(14, 0, -1):
        total = 1 + total * r / k
    return np.ldexp(total, turns.astype(np.int64).astype(np.int32))


def log(x):
    part, power = np.frexp(x)
    low = part < 0.7071067811865476
    part, power = np.where(low, part * 2, part), power - low
    f = part - 1
    s = f / (2 + f)
    z = s * s
    value = power * LN2[0] + (f - (s * (f - z * series(z, LOG)) - power * LN2[1]))
    return np.where(x > 0, value, np.where(x == 0, -np.inf, np.nan))


def least_squares(a, b, rcond):
    """numpy.linalg.lstsq for two unknowns: one turn makes the two columns square to each other."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    if a.shape[1:] != (2,) or b.ndim != 1:
        raise ValueError("least squares of two unknowns only")
    p, q = a[:, 0], a[:, 1]
    slope, aslant = ((q * q).sum() - (p * p).sum()) / 2, (p * q).sum()
    t = 0.0 if aslant == 0 else (1.0 if slope >= 0 else -1.0) * aslant / (abs(slope) + np.sqrt(slope * slope + aslant * aslant))
    c = 1 / np.sqrt(1 + t * t)
    s = c * t
    turned = [(c * p - s * q, c, -s), (s * p + c * q, s, c)]
    size = [np.sqrt((u * u).sum()) for u, _, _ in turned]
    x = np.zeros(2)
    for (u, first, second), long in zip(turned, size):
        if long > rcond * max(size):
            part = ((u / long) * b).sum() / long
            x += part * first, part * second
    return x, None, None, None


def hold():
    """numpy's functions from here on."""
    np.sin, np.cos = ours(lambda x: sine(x, 0)), ours(lambda x: sine(x, 1))
    np.tan = ours(lambda x: sine(x, 0) / sine(x, 1))
    np.arctan2, np.exp, np.log = ours(arctan2), ours(exp), ours(log)
    np.arccos = ours(lambda x: 2 * arctan2(np.sqrt(1 - x), np.sqrt(1 + x)))
    np.linalg.lstsq = least_squares
    np.hypot = ours(lambda x, y: np.sqrt(x * x + y * y))


hold()


def digests():
    """(what, digest) of each kind of sum."""
    import hashlib
    draw = np.random.default_rng(5)
    def note(what, x):
        return what, hashlib.sha256(np.ascontiguousarray(x).tobytes()).hexdigest()[:12]
    for kind in np.float64, np.float32:
        for shape in ((3,), (4,), (3, 3), (4, 4), (7, 3), (200, 3), (5000, 3), (300, 90)):
            x = draw.normal(size=shape).astype(kind)
            square = draw.normal(size=(shape[-1], shape[-1])).astype(kind)
            of = f"{kind.__name__} {shape} "
            yield note(of + "drawn", x)
            yield note(of + "x @ square", x @ square)
            yield note(of + "x @ vector", x @ square.T[:, 0])
            yield note(of + "x @ x.T", x @ x.T if len(x) < 400 else x[:90].T @ x[:90])
            yield note(of + "turned round", x[..., ::-1] @ square)
            yield note(of + "norm", np.linalg.norm(x))
            yield note(of + "norms", np.linalg.norm(x, axis=-1))
            yield note(of + "sum", x.sum())
            yield note(of + "means", x.mean(-1))
            yield note(of + "cumsum", np.cumsum(x))
            if x.ndim == 2:
                yield note(of + "einsum", np.einsum("ij,ij->i", x, x))
                yield note(of + "einsum product", np.einsum("ij,jk->ik", x, square))
                yield note(of + "stack", x[None, :, :3] @ np.stack([square[:3, :3]] * 5))
        x = draw.normal(size=20001).astype(kind) * 9
        few = np.stack([np.linalg.lstsq(square, wanted, rcond=1e-4)[0] for square, wanted in zip(x[:12000].reshape(-1, 3, 2), x[12000:18000].reshape(-1, 3))])
        yield note(f"{kind.__name__} least squares", few)
        for name, y in (("sin", np.sin(x)), ("cos", np.cos(x)), ("tan", np.tan(x)), ("arctan2", np.arctan2(x, x[::-1])), ("arccos", np.arccos(np.sin(x))), ("exp", np.exp(x)), ("log", np.log(np.abs(x))),
                        ("hypot", np.hypot(x, x[::-1])), ("sqrt", np.sqrt(np.abs(x))), ("convolve", np.convolve(x, x[:91], "valid")), ("interp", np.interp(x, np.sort(x[:500]), x[500:1000])),
                        ("inv", np.linalg.inv(x[:9].reshape(3, 3))), ("cross", np.cross(x[:3000].reshape(-1, 3), x[3000:6000].reshape(-1, 3))), ("divide", x / x[::-1]), ("square", x ** 2)):
            yield note(f"{kind.__name__} {name}", y)


if __name__ == "__main__":
    for line in digests():
        print(*line, sep="\t")
