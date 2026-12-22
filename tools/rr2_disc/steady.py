"""The same numbers on every computer, bit by bit: import it before numpy.

The patches fit only what they were made on, and the online rooms compare the courses' and the cars' files. Sums, products and roots are the same everywhere (IEEE 754); two things are not:
- OpenBLAS and numpy choose their code by the processor, and add in another order or with fused steps: they are held to what every x86-64 processor has;
- sines, logarithms and the like are the system's own, with a last bit of its own: here they are made of sums and products (the series of fdlibm).

    python steady.py      prints a digest of all of it: the same number is wanted on Linux and on Windows (.github/workflows/rr2-setup.yml)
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


def hold():
    """numpy's functions from here on."""
    np.sin, np.cos = ours(lambda x: sine(x, 0)), ours(lambda x: sine(x, 1))
    np.tan = ours(lambda x: sine(x, 0) / sine(x, 1))
    np.arctan2, np.exp, np.log = ours(arctan2), ours(exp), ours(log)
    np.arccos = ours(lambda x: 2 * arctan2(np.sqrt(1 - x), np.sqrt(1 + x)))
    np.hypot = ours(lambda x, y: np.sqrt(x * x + y * y))


hold()


def digest():
    import hashlib
    draw, total = np.random.default_rng(5), hashlib.sha256()
    def note(x):
        total.update(np.ascontiguousarray(x).tobytes())
    for kind in np.float64, np.float32:
        for shape in ((3,), (4,), (3, 3), (4, 4), (7, 3), (200, 3), (5000, 3), (300, 90), (64, 5000)):
            x = draw.normal(size=shape).astype(kind)
            square = draw.normal(size=(shape[-1], shape[-1])).astype(kind)
            for y in x @ square, x @ square.T[:, 0], x @ x.T if len(x) < 400 else x.T @ x, x[..., ::-1] @ square, np.linalg.norm(x), np.linalg.norm(x, axis=-1), x.sum(), x.mean(-1), np.cumsum(x):
                note(y)
            if x.ndim == 2:
                note(np.einsum("ij,ij->i", x, x))
                note(np.einsum("ij,jk->ik", x, square))
                note(x[None, :, :3] @ np.stack([square[:3, :3]] * 5))
        x = draw.normal(size=20001).astype(kind) * 9
        for y in np.sin(x), np.cos(x), np.tan(x), np.arctan2(x, x[::-1]), np.arccos(np.sin(x)), np.exp(x), np.log(np.abs(x)), np.hypot(x, x[::-1]), np.sqrt(np.abs(x)), np.convolve(x, x[:91], "valid"), \
                np.interp(x, np.sort(x[:500]), x[500:1000]), np.linalg.inv(x[:9].reshape(3, 3)), np.cross(x[:3000].reshape(-1, 3), x[3000:6000].reshape(-1, 3)), x / x[::-1], x ** 2:
            note(y)
    return total.hexdigest()


if __name__ == "__main__":
    print(digest())
