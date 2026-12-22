"""The replay's cameras of a mod course (replay.txt), out of a Ridge Racers 2 course's Replay file (docs: README.md here).

Usage: python replay.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. City_N, or City_R the other way round> <mod course folder>
"""
import argparse
import os
import struct

import numpy as np

import kcs
import road
import rr2
from visible import SECTION, node_points

TO_EYE = np.array([0.016, -0.016, -0.016])   # RR2's millimetres, y up, in the eye's units, y down
LAP = 2             # of the file's seven laps, the one that RR2 has its trackside cameras placed for
TRACKSIDE = 4       # a cut's kind: the trackside cameras; the others ride with the car
PER_DISTANCE = 3.5  # RR5's own automatic lens: the focal length is the distance times this
# The cameras that ride with the car, as RR5's own do: places on the road counted in nodes from the car's (nodes ahead of it are lower), height and sideways, with the focal length; then the target.
FRONT = "4 4  -14 -27 0 1292  0 -8 0 0"
CHASE = "4 4  5 -28 0 584  -3 0 0 0"
BEHIND = "4 4  14 -37 0 1003  -4 -9 0 0"
RIDING = {5: FRONT, 2: CHASE, 3: BEHIND}   # by a cut's kind (its low half)
FAR = 280 * 16             # (eye units; 16 a metre) a trackside camera farther than this from the car gives way
SHORT = 28                 # nodes, a bit over a second at speed: no shot is shorter, so a post or a tree the car passes behind makes no cut


def track(data, at, form):
    """A list by the distance along the lap, in metres, which one below zero ends."""
    out = []
    while True:
        entry = struct.unpack_from(form, data, at)
        if entry[0] < 0:
            return out
        out.append(entry)
        at += struct.calcsize(form)


def lens(angle):
    return 320 / np.tan(max(float(angle), 0.02) / 2)   # an angle of 0: none is set


class Sight:
    """What stands between a camera and the car, of the blocks that the course draws for the camera's place (seen.txt)."""

    def __init__(self, folder, points):
        self.points = points * 16
        path = os.path.join(folder, "seen.txt")
        self.lists = []
        if os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                self.lists = [np.array(line.split()[2:], int) for line in f if line.startswith("seen ")]
        pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
        solid = [(p.palette[p.indices] if p.palette is not None else p.indices)[..., 3].mean() > 128 for p in pictures]
        corners = [(k, b.vertices[b.indices[f:f + n], :3].reshape(-1, 3, 3)) for k, b in enumerate(blocks) for f, n, p, flags in b.ranges
                   if not flags & 1 and (not flags & 2 or p < 0 or solid[p])]
        self.block = np.concatenate([np.full(len(c), k) for k, c in corners])
        self.blocks = len(blocks)
        t = np.concatenate([c for _, c in corners]).astype(np.float64)
        self.at, self.sides = t[:, 0], (t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        self.low, self.high = t.min(1), t.max(1)
        self.cars = points * 16 + [0, -20, 0]   # the car's roof, over the road's middle
        self.known, self.drawn = {}, {}

    def shown(self, eye):
        """The triangles drawn for a camera at `eye`: its nearest node's section's."""
        section = int(np.argmin(((self.points - eye) ** 2).sum(1))) // SECTION
        if section not in self.drawn:
            blocks = np.ones(self.blocks, bool)
            if section < len(self.lists) and len(self.lists[section]):
                blocks[:] = False
                blocks[self.lists[section]] = True
            self.drawn[section] = blocks[self.block]
        return self.drawn[section]

    def clear(self, eye, node):
        key = (tuple(eye), node)
        if key not in self.known:
            self.known[key] = self.look(np.asarray(eye, float), self.cars[node])
        return self.known[key]

    def look(self, eye, car):
        way = car - eye
        if np.linalg.norm(way) > FAR:
            return False
        k = np.nonzero(((self.low <= np.maximum(eye, car)) & (self.high >= np.minimum(eye, car))).all(1) & self.shown(eye))[0]
        e, g = self.sides[0][k], self.sides[1][k]
        h = np.cross(way, g)
        d = (e * h).sum(1)
        d[np.abs(d) < 1e-9] = np.inf
        s = eye - self.at[k]
        q = np.cross(s, e)
        u, v, t = (s * h).sum(1) / d, (q * way).sum(1) / d, (g * q).sum(1) / d
        return not ((u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0.01) & (t < 0.98) & np.isfinite(d)).any()


def runs(row):
    """[first, end, value] of each run of equal values."""
    edges = [0, *(np.nonzero(np.diff(row))[0] + 1), len(row)]
    return [[a, b, int(row[a])] for a, b in zip(edges, edges[1:])]


def without_short(row):
    """The row with no run under SHORT: the shortest goes to its longer neighbour, one after the other."""
    row = row.copy()
    while True:
        r = runs(row)
        k = min(range(len(r)), key=lambda i: r[i][1] - r[i][0])
        if len(r) == 1 or r[k][1] - r[k][0] >= SHORT:
            return row
        beside = max((r[i] for i in (k - 1, k + 1) if 0 <= i < len(r)), key=lambda x: x[1] - x[0])
        row[r[k][0]:r[k][1]] = beside[2]


def shots(replay, length, count, sight):
    """The lines of replay.txt for a course of `length` metres and `count` nodes."""
    cuts, cameras = struct.unpack_from("<2I", replay, 28 + 8 * LAP)
    cuts, cameras = track(replay, cuts, "<fii"), track(replay, cameras, "<fI")

    def trackside(at, wide):
        f = np.frombuffer(replay, "<f4", 7, at + 12).astype(float)   # the place, then the lens far off (its angle, its distance) and close by
        near = np.frombuffer(replay, "<f4", 1, at + 32)[0]
        least, most = min(lens(near), 1000.0), float(np.clip(lens(f[3]), 4000.0, 9000.0))
        scale = 0.5 if wide else 1.0
        eye = f[:3] * TO_EYE
        return "2 0  %.2f %.2f %.2f %.0f  0 -8 0 0  auto %.2f %.0f %.0f" % (*eye, least, PER_DISTANCE * scale, least * scale, most * scale)

    eyes = [np.round(np.frombuffer(replay, "<f4", 3, c[1] + 12) * TO_EYE, 2) for c in cameras]
    ride = [FRONT, CHASE, BEHIND]

    def section(number, with_cuts, wide):
        # each node's shot, along the lap: a camera's number, or below zero one that rides (-1 - its number)
        row = np.empty(count, int)
        turn = 0
        for along in range(count):
            metres = along * length / count
            own = max(sum(c[0] <= metres for c in cameras) - 1, 0)
            kind = ([c[1] for c in cuts if c[0] <= metres] or [TRACKSIDE])[-1] & 0xFFFF if with_cuts else TRACKSIDE
            if kind != TRACKSIDE:
                row[along] = -1 - ride.index(RIDING.get(kind, CHASE))
                continue
            at = count - 1 - along
            sees = [c for c in (own, own + 1, own - 1) if 0 <= c < len(eyes) and sight.clear(eyes[c], at)]
            row[along] = sees[0] if sees else -9
        row = without_short(row)
        for first, end, shot in runs(row):   # where no camera sees the car, one that rides with it: each in turn
            if shot == -9:
                row[first:end] = -1 - (1, 2, 0)[turn % 3]
                turn += 1
        return ["view %d %d %d  %s" % (number, count - 1 - first, count - end if end < count else 0, ride[-1 - shot] if shot < 0 else trackside(cameras[shot][1], wide))
                for first, end, shot in runs(row)]

    # 1: the replay's Race Analysis; 2 and 3: its Normal, on the odd laps and the even
    return section(1, False, True) + section(2, True, False) + section(3, False, False)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "course", "folder"):
        a.add_argument(name)
    a = a.parse_args()
    files = rr2.Archive(a.boot, a.dat).files(f"Course{a.course}")
    area = np.frombuffer(files["RoadArea"], road.ROAD_AREA)
    p = area["p"][(area["w"][:, 1] > 0) & (area["w"][:, 2] > 0)].astype(float) / 1000
    length = np.linalg.norm(np.diff(p, axis=0, append=p[:1]), axis=1).sum()
    with open(os.path.join(a.folder, "course.pack"), "rb") as f:
        pack = f.read()
    count = struct.unpack_from("<I", pack, struct.unpack_from("<I", pack, 4)[0])[0]
    lines = shots(files["Replay"], length, count, Sight(a.folder, np.asarray(node_points(pack))))
    with open(os.path.join(a.folder, "replay.txt"), "w", newline="\n") as f:
        f.write("; RR2 %s: the course's own replay cameras (tools/rr2_tracks/replay.py)\n; view <section> <node, the higher end> <the lower end> <eye kind> <target kind>  eye x y z focal  "
                "target x y z roll  (auto <focal length per distance> <least> <most>)\n" % a.course + "\n".join(lines) + "\n")
    print(f"{a.course}: {count} nodes, {length:.0f} m, {len(lines)} cameras")


if __name__ == "__main__":
    main()
