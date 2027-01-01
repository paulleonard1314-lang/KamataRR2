"""Tries rr2_setup.exe on a game that an older setup finished, with made-up cars: python try_update.py <the program's folder> <an empty folder>. The workflow runs it on Windows; it takes nothing of a game."""
import json
import os
import shutil
import subprocess
import sys

import install
import closed_cars
import course_fixes
import courses
import game_marks
import kmc
import numpy as np


def car(seed, pictures):
    r = np.random.default_rng(seed)
    v = np.zeros(60, kmc.VT)
    v["p"], v["n"], v["uv"] = r.random((60, 3)), r.random((60, 3)), r.random((60, 2))
    part = dict(ws=0, kind=6, index=0, v=v, i=np.arange(60, dtype="<u4"), r=[(0, 60, 0, 0)])
    drawn = [np.repeat(np.repeat(r.integers(0, 255, (32, 32, 4), np.uint8), 8, 0), 8, 1) for _ in range(pictures)]
    return dict(magic=b"KMC7", base=0, anch=[0.0] * 12, ext=[0.0] * 4, hinges=[], pics=[[p, None, 0] for p in drawn], parts=[part])


def put(folder, name, pack):
    os.makedirs(os.path.join(folder, name), exist_ok=True)
    kmc.write(pack, os.path.join(folder, name, "car.kmc"))


def main(program, work):
    own, game, ours, marks = (os.path.join(work, n) for n in ("rr2_setup", "game", "ours", "marks"))
    shutil.copytree(program, own)
    os.makedirs(os.path.join(own, "patch"))
    os.makedirs(marks)
    open(os.path.join(own, "patch", "own_textures.txt"), "w").close()
    cars = os.path.join(game, "mods", "cars")
    put(cars, closed_cars.BASE, car(1, 4))
    for n, mark in enumerate(game_marks.MARKS.values()):
        put(cars, mark[0], car(100 + n, 4))
    put(ours, "wild_gang_0_s", car(2, 4))
    with open(os.path.join(ours, "wild_gang_0_s", closed_cars.CLEAN), "wb") as f:
        f.write(b"KMB1 a body")
    with open(os.path.join(marks, "MARK.klg"), "wb") as f:
        f.write(b"KLG1 a mark")
    closed_cars.make(os.path.join(cars, closed_cars.BASE, "car.kmc"), ours, marks, os.path.join(own, "patch", closed_cars.PATCH))
    installed, changed = os.path.join(game, "mods", "courses"), os.path.join(work, "changed")
    for folder, kind in ((installed, b"before"), (changed, b"after")):
        os.makedirs(os.path.join(folder, "mountain"))
        with open(os.path.join(folder, "mountain", "anim.txt"), "wb") as f:
            f.write(b"a list " * 50 + kind)
    course_fixes.make(installed, changed, os.path.join(own, "patch", course_fixes.PATCH))
    with open(os.path.join(game, "mods", install.NOTES), "w") as f:
        json.dump({"version": install.VERSION, "done": ["extras"] + ["pictures " + c for c in courses.COURSES]}, f)
    ready = os.path.join(game, "mods", install.READY)
    with open(ready, "w") as f:
        f.write("; an older setup's\nversion = 1\n")
    subprocess.run([os.path.join(own, "rr2_setup.exe"), game, work], timeout=120, check=True)      # its window closes by itself
    with open(ready) as f:
        assert f"version = {install.RELEASE}\n" in f.read()
    made = [(os.path.join(ours, "wild_gang_0_s", n), os.path.join(cars, "wild_gang_0_s", n)) for n in ("car.kmc", closed_cars.CLEAN)]
    made.append((os.path.join(changed, "mountain", "anim.txt"), os.path.join(installed, "mountain", "anim.txt")))
    for a, b in (*made, (os.path.join(marks, "MARK.klg"), os.path.join(game, "mods", "stickers", "MARK.klg"))):
        with open(a, "rb") as f, open(b, "rb") as g:
            assert f.read() == g.read(), b
    assert len(os.listdir(os.path.join(game, "mods", "stickers"))) == len(game_marks.MARKS) + 1
    print("brought up to date without a disc")


if __name__ == "__main__":
    main(*sys.argv[1:])
