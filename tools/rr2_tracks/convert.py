"""Makes the folder of a mod course (mods/courses/<name>) out of a Ridge Racers 2 course (docs: README.md here).

Usage: python convert.py <BOOT.BIN> <RRP.DAT> <RR5 course pack of group 0> <RR2 course, e.g. City, or City_R the other way round> <folder out>
"""
import argparse
import os

import numpy as np
from scipy.spatial import cKDTree

import kcs
import road
import rr2
import scene


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "base", "course", "out"):
        a.add_argument(name)
    a = a.parse_args()
    archive = rr2.Archive(a.boot, a.dat)
    course = a.course if a.course.endswith("_R") else a.course + "_N"
    files = archive.files(f"Course{course}")
    pictures = rr2.pictures(archive.files(f"Course{course}_Free")["TexVram"])
    if len(files["TexMem"]) > 32:
        pictures = {**rr2.pictures(files["TexMem"]), **pictures}
    parts, meshes = rr2.parts(files["MapClip"]), rr2.meshes(files["Model"])

    def world(wanted):
        some = [m.vertices["p"][m.triangles] for m in meshes if parts[m.part].stands and wanted(m)]
        return np.concatenate(some).astype(float) * [0.001, -0.001, -0.001]

    solid = world(lambda m: not m.state.get(0x21) and m.state.get(0xDB, 0) & 0xFF != 6)
    line = road.Road(files, solid, world(lambda m: parts[m.part].sub == 1 or "road" in parts[m.part].name.lower()))
    made, blocks, about = scene.make(parts, meshes, pictures, line.points)
    os.makedirs(a.out, exist_ok=True)
    kcs.write(os.path.join(a.out, "scene.kcs"), made, blocks)
    with open(a.base, "rb") as f:
        pack = line.pack(f.read())
    some = [m for m in meshes if parts[m.part].stands]
    light = np.concatenate([m.vertices["c"][m.triangles][:, :, :3].mean((1, 2)) for m in some])
    near = cKDTree(world(lambda m: True).mean(1)).query_ball_point(line.points, 6.0)
    tunnels = line.tunnels(solid, np.array([light[i].mean() if len(i) else light.mean() for i in near]))
    with open(os.path.join(a.out, "course.pack"), "wb") as f:
        f.write(road.light_lamps(pack, tunnels))
    with open(os.path.join(a.out, "tunnels.txt"), "w", newline="\n") as f:
        f.write("; tunnels: node ranges [start, end) of course.pack\n" + "".join("%d %d\n" % t for t in tunnels))
    with open(os.path.join(a.out, "intro.txt"), "w", newline="\n") as f:
        f.write("; RR2 %s: the course's own race-start shots\n; shot <ticks> <eye kind> <target kind> <node hint>  eye x y z focal  target x y z roll  (start)  then the same (end); "
                "kinds: 0 car, 1 car turned, 2 absolute\n" % a.course + "\n".join(road.shots(files["Replay"], line)) + "\n")
    print(f"{a.course}: {line.count} nodes, {line.length.sum():.0f} m, {len(blocks)} blocks, {sum(len(b.indices) for b in blocks) // 3} triangles, {len(made)} pictures, tunnels {tunnels}")
    for number, (identity, names, by_view) in enumerate(about):
        if by_view:
            print(f"  picture {number} is mapped by the view: {sorted(names)}")


if __name__ == "__main__":
    main()
