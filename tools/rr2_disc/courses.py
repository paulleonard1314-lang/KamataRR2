"""The 38 courses of Ridge Racers 2 (mods/courses), out of the player's own discs, by the steps of tools/rr2_tracks and small patches of our changes.

    python courses.py make <PSP_GAME folder> <RR5 course pack of group 0> <RR5 course card> <mods/courses> <scenes before rocks.py> <work folder> <patch folder> [course...]
    python courses.py lists <mods/courses> <patch folder> [course...]      only the lists (*.txt) anew: for a mod where nothing else changed
    python courses.py apply <PSP_GAME folder> <RR5 course pack of group 0> <RR5 course card> <patch folder> <work folder> <mods/courses out> [course...]

`base` is what the steps give; the patch turns it into the files the mod has: the scene before its cliffs' relief, the lists, the course's pack. `rocks.py` and `card.py` then run on that. The pictures
(textures.kcs, props.kcs, sky.kcs) are `pictures.py`'s: they need the networks.
"""
import contextlib
import hashlib
import io
import json
import lzma
import os
import runpy
import shutil
import sys

import steady  # noqa: F401  before numpy
import bsdiff4
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
if getattr(sys, "frozen", False):     # rr2_setup.exe holds the tools as they are
    HERE = os.path.join(sys._MEIPASS, "tools", "rr2_disc")
TRACKS = os.path.join(HERE, "..", "rr2_tracks")
sys.path[:0] = [HERE]
if TRACKS not in sys.path:
    sys.path.append(TRACKS)           # after rr2_cars: each has a lamps.py, and only the cars' is imported

NAMES = """Mountain Advanced OverPassCity HeavenAndHell City Plateau Novice LakeSideGate WonderHill Town Expert MythicalCoast TheExtremeOval HelterSkelter OutOfBlue EdgeOfTheEarth BrightestNite
Phantomile ShootingHoops""".split()
COURSES = {(name + turn).lower(): name + turn for name in NAMES for turn in ("", "_R")}
PATCHED = "scene.kcs", "course.pack", "anim.txt", "glass.txt", "intro.txt", "lamps.txt", "light.txt", "replay.txt", "rough.txt", "seen.txt", "slide.txt", "sounds.txt", "tunnels.txt", "untile.txt", "photo.bin"
MADE_AFTER = "card.bin", "rocks.txt"


def step(name, *words):
    """One of rr2_tracks's tools, as from its command line."""
    was, said = sys.argv, io.StringIO()
    sys.argv = [name, *map(str, words)]
    try:
        with contextlib.redirect_stdout(said):
            runpy.run_path(os.path.join(TRACKS, name + ".py"), run_name="__main__")
    except BaseException:
        sys.stderr.write(said.getvalue())
        raise
    finally:
        sys.argv = was


def base(psp, pack, course, work):
    """The course's folder as the converter's steps leave it, with its pictures as the disc has them."""
    disc = os.path.join(psp, "SYSDIR", "BOOT.BIN"), os.path.join(psp, "USRDIR", "Data", "RRP.DAT")
    name = COURSES[course]
    ours = name if name.endswith("_R") else name + "_N"
    first, second, out = (os.path.join(work, part, course) for part in ("converted", "glass", "base"))
    for folder in (first, second, out):
        shutil.rmtree(folder, ignore_errors=True)
    step("convert", *disc, pack, name, first)
    step("glass", os.path.join(first, "scene.kcs"), second, "--course", course)
    for f in ("course.pack", "intro.txt", "tunnels.txt"):
        shutil.copyfile(os.path.join(first, f), os.path.join(second, f))
    step("visible", *disc, ours, second, out)
    step("moving", *disc, ours, out, "--flashes-around-foot")     # course_fixes.py puts them right; to go when the patches are made anew
    step("light", *disc, ours, out)
    step("lamps", *disc, ours, out)
    shutil.rmtree(first)
    shutil.rmtree(second)
    return out


def read(path):
    with open(path, "rb") as f:
        return f.read()


def finish(folder, card, rocks):
    """The card's flight, then the cliffs' relief: the card is of the scene before it."""
    step("card", card, folder)
    if rocks:
        step("rocks", folder)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def make(psp, pack, card, installed, before_rocks, work, patches, course):
    out, there = base(psp, pack, course, work), os.path.join(installed, course)
    os.makedirs(patches, exist_ok=True)
    recipe, bodies = {"files": {}, "rocks": os.path.exists(os.path.join(there, "rocks.txt"))}, []
    for name in PATCHED:
        path = os.path.join(there, name)
        if name == "scene.kcs" and recipe["rocks"]:
            path = os.path.join(before_rocks, course, name)
        if not os.path.exists(path):
            continue
        wanted, ours = read(path), os.path.join(out, name)
        ours = read(ours) if os.path.exists(ours) else b""
        alone = name.endswith(".txt") and ours != wanted      # a list we changed goes whole: it is small, and then it needs no base
        body = wanted if alone else bsdiff4.diff(ours, wanted)
        recipe["files"][name] = [len(body), digest(wanted), alone]
        bodies.append(body)
    recipe["after"] = {name: digest(read(os.path.join(there, name))) for name in (*MADE_AFTER, "scene.kcs") if os.path.exists(os.path.join(there, name))}
    save(patches, course, recipe, bodies)
    # the relief again, from this patch: what its last bits have otherwise goes into the patch too
    made = os.path.join(work, "made")
    apply(psp, pack, card, patches, work, made, course, out)
    ours, theirs = (np.frombuffer(read(os.path.join(folder, course, "scene.kcs")), np.uint32) for folder in (made, installed))
    shutil.rmtree(os.path.join(made, course))
    if len(ours) == len(theirs) and (ours != theirs).any():
        at = np.nonzero(ours != theirs)[0]
        recipe["last"] = [len(at), digest(ours.tobytes())]
        save(patches, course, recipe, [*bodies, at.astype("<u4").tobytes(), theirs[at].tobytes()])


def save(patches, course, recipe, bodies):
    head = json.dumps(recipe).encode()
    with lzma.open(os.path.join(patches, course + ".r2c"), "wb") as f:
        f.write(len(head).to_bytes(4, "little") + head + b"".join(bodies))


def opened(patches, course):
    with lzma.open(os.path.join(patches, course + ".r2c")) as f:
        whole = f.read()
    at = 4 + int.from_bytes(whole[:4], "little")
    return json.loads(whole[4:at]), whole, at


def lists(installed, patches, course):
    recipe, whole, at = opened(patches, course)
    files, bodies, there = {}, [], os.path.join(installed, course)
    for name, (length, sha256, alone) in recipe["files"].items():
        body, path = whole[at:at + length], os.path.join(there, name)
        at += length
        wanted = read(path) if name.endswith(".txt") and os.path.exists(path) else b""
        if name.endswith(".txt") and digest(wanted) != sha256:
            continue                      # it comes below, or is no more
        files[name] = [length, sha256, alone]
        bodies.append(body)
    for name in PATCHED:
        path = os.path.join(there, name)
        if name.endswith(".txt") and name not in files and os.path.exists(path):
            wanted = read(path)
            alone = recipe["files"].get(name, [0, "", True])[2]     # else the converter's own steps make it, changed like the list: `apply` says if they do not
            bodies.append(wanted if alone else bsdiff4.diff(wanted, wanted))
            files[name] = [len(bodies[-1]), digest(wanted), alone]
    print(course, "new:", *(name for name in files if files[name] != recipe["files"].get(name)), flush=True)
    recipe["files"] = files
    save(patches, course, recipe, [*bodies, whole[at:]])


def apply(psp, pack, card, patches, work, courses, course, made=None):
    recipe, whole, at = opened(patches, course)
    out, folder = made or base(psp, pack, course, work), os.path.join(courses, course)
    os.makedirs(folder, exist_ok=True)
    for name in MADE_AFTER:           # of a run that was cut short: rocks.py would take the scene for one that already has its relief
        if os.path.exists(os.path.join(folder, name)):
            os.remove(os.path.join(folder, name))
    wrong = []
    for name, (length, sha256, alone) in recipe["files"].items():
        ours = os.path.join(out, name)
        data = whole[at:at + length]
        if not alone:
            data = bsdiff4.patch(read(ours) if os.path.exists(ours) else b"", data)
        at += length
        if digest(data) != sha256:
            wrong.append(name)
        for there in (folder, out) if name == "scene.kcs" else (folder,):    # the pictures are drawn larger from the scene as it is here, before the relief
            with open(os.path.join(there, name), "wb") as f:
                f.write(data)
    if wrong:
        raise SystemExit(f"{course}: not as they should be: {', '.join(wrong)}; are the discs Ridge Racer V (SLUS-20002) and Ridge Racer 2 (UCES-00422)?")
    finish(folder, card, recipe["rocks"])
    scene = read(os.path.join(folder, "scene.kcs"))
    if "last" in recipe and digest(scene) == recipe["last"][1]:
        places, words = np.frombuffer(whole[at:], "<u4").reshape(2, -1)
        scene = np.frombuffer(scene, np.uint32).copy()
        scene[places] = words
        scene.tofile(os.path.join(folder, "scene.kcs"))
    # only drawn, so the last bit of a number that another processor rounds its own way does no harm here
    near = [name for name, sha256 in recipe["after"].items() if digest(read(os.path.join(folder, name))) != sha256]
    print(course, f"as it should be but for the rounding of {', '.join(near)}" if near else "as it should be", flush=True)


if __name__ == "__main__":
    count = {"make": 8, "lists": 3, "apply": 7}.get(sys.argv[1] if len(sys.argv) > 1 else "", 99)
    if len(sys.argv) <= count:
        raise SystemExit(__doc__)
    for one in sys.argv[count + 1:] or COURSES:
        {"make": make, "lists": lists, "apply": apply}[sys.argv[1]](*sys.argv[2:count + 1], one)
