"""The lamps of a mod course raced by night (lamps.txt), from Ridge Racers 2: where its street lamps shine, and the panels that shine by themselves (the arrows of the bends, the big screens).

RR2 stands a picture of a glow at each lamp's head (its Event file's steady lights); the lines give the place and the colour, and the game makes the RR5's own lamps of them: the halo, and with
RT lighting the light on the road, the walls and the trees. A lamp post RR2 left dark (it is not near the road) takes the lamp of a lit one of its shape.

    lamp <x y z> <r g b>    a street lamp: its place in the RR5's units and its colour (0 to 255)
    panel <x y z> <r g b> [reach]   the light of a panel, weaker and with no halo: a big screen's, and with a reach of its own a sign's, an arrow's or a tunnel's lamp's (shine.py)
    lit <part> ...          the parts of props.kcs that have their picture's own colours, by day and night

Usage: python lamps.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. City_N> <mod course folder, already through light.py and moving.py>
"""
import argparse
import os
import re

import numpy as np

import moving
import rr2
import shine
from scene import TO_WORLD

STEADY, SCREEN = 0x01, 0x17     # kinds of event
SHINING = re.compile("kanran|merrygoround|screen", re.I)   # moving parts covered with lamps: the big wheel, the roundabout; and the boards that count the laps
WHEEL = re.compile("kanran", re.I)
WHEEL_LAMPS, WHEEL_COLOUR = 8, (110, 96, 100)   # the wheel's light on what stands around it, from this many places of its rim
SAME = 0.5 * 16                 # lamps this near are one, listed for two stretches of the road
AT_POST = 1.5                   # metres from a post's head to its glow
POST = re.compile("lam?pp?ost|gaitou", re.I)
SMALL = 3000                    # millimetres: a smaller glow is a warning light's
WHITE = 0.35                    # how much of its colour a street lamp gives up for white
PANEL = 0.35                    # of a street lamp's light


def pieces(triangles):
    """The connected pieces of a part (n x 3 x 3), each as its points."""
    points, corner = np.unique(triangles.reshape(-1, 3).round(), axis=0, return_inverse=True)
    corner = corner.reshape(-1, 3)
    group = np.arange(len(points))
    while True:
        least = group[corner].min(1)
        before = group.copy()
        for k in range(3):
            np.minimum.at(group, corner[:, k], least)
        group = group[group]
        if (group == before).all():
            break
    return [points[group == g] for g in np.unique(group)]


class Post:
    """A lamp post, in metres, y up: its foot, its height and the way its arm reaches."""

    def __init__(self, points):
        p = points / 1000
        self.points, low, high = p, p[:, 1].min(), p[:, 1].max()
        self.height, self.corners = high - low, len(p)
        foot = p[p[:, 1] < low + 0.25 * self.height]
        self.foot = np.array([foot[:, 0].mean(), low, foot[:, 2].mean()])
        out = (p - self.foot)[:, [0, 2]]
        far = np.linalg.norm(out, axis=1)
        self.reach = far.max()
        self.way = out[far.argmax()] / max(self.reach, 1e-6)

    def like(self, other):
        return abs(self.height - other.height) < 0.5 and abs(self.reach - other.reach) < 0.5

    def of(self, place):
        """A place as this post sees it: along the arm, up, and across it."""
        x, y, z = place - self.foot
        return x * self.way[0] + z * self.way[1], y, z * self.way[0] - x * self.way[1]

    def at(self, along, up, across):
        return self.foot + [along * self.way[0] - across * self.way[1], up, along * self.way[1] + across * self.way[0]]


def colour_of(meshes, pictures):
    """The colour a glow gives, its strongest channel full."""
    total = np.zeros(3)
    for mesh in meshes:
        palette, indices = pictures[mesh.picture]
        texels = palette[indices].reshape(-1, 4).astype(float)
        weight = texels[:, 3:] if texels[:, 3].any() else 1
        paint = mesh.vertices["c"][:, :3].astype(float).mean(0)
        total += (texels[:, :3] * weight).mean(0) * (paint if paint.any() else 255)
    return total / max(total.max(), 1e-6) * 255


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "course", "folder"):
        a.add_argument(name)
    a = a.parse_args()
    archive = rr2.Archive(a.boot, a.dat)
    files = archive.files(f"Course{a.course}")
    pictures = rr2.pictures(archive.files(f"Course{a.course}_Free")["TexVram"])
    if len(files["TexMem"]) > 32:
        pictures = {**rr2.pictures(files["TexMem"]), **pictures}
    parts, meshes = rr2.parts(files["MapClip"]), rr2.meshes(files["Model"])
    by_part = {}
    for mesh in meshes:
        by_part.setdefault(mesh.part, []).append(mesh)
    with open(os.path.join(a.folder, "light.txt")) as f:
        night = "painted 1.00" in f.read()

    glows, screens, shining = [], [], []   # (place in metres, colour), (place in RR5's units, part) twice
    for kind, words, floats in moving.events(files["Event"]):
        part, place = words[7], np.array(floats[4:7]) / 1000
        if kind == STEADY and part in by_part:
            size = max(np.ptp(m.vertices["p"], axis=0).max() for m in by_part[part])
            colour = colour_of([m for m in by_part[part] if m.picture in pictures], pictures)
            if size >= SMALL and max(colour[1:]) > 64:   # (a red one warns the aircraft)
                glows.append((place, colour * (1 - WHITE) + 255 * WHITE))
        elif kind == SCREEN and part in by_part:
            screens.append((np.array(floats[4:7]) * TO_WORLD, part))
        elif kind in (moving.TURNING, moving.STILL) and part in by_part and SHINING.search(parts[part].name):
            shining.append((np.array(floats[4:7]) * TO_WORLD, part))

    posts = [Post(p) for i, part in enumerate(parts) if part.stands and POST.search(part.name) and i in by_part
             for p in pieces(np.concatenate([m.vertices["p"][m.triangles] for m in by_part[i]]))]
    posts = [p for p in posts if p.height > 4]
    lit, dark = [], []
    for post in posts:
        near = [(post.of(place), colour) for place, colour in glows if np.linalg.norm(post.points - place, axis=1).min() < AT_POST]
        (lit if near else dark).append((post, near))
    added = 0
    for post, _ in dark:
        same = [(np.linalg.norm(other.foot - post.foot), k) for k, (other, _) in enumerate(lit) if other.like(post)]
        if same:
            glows += [(post.at(*where), colour) for where, colour in lit[min(same)[1]][1]]
            added += 1

    lines, places = [], []
    for place, colour in glows if night else []:
        at = place * 1000 * TO_WORLD
        if not places or np.linalg.norm(np.array(places) - at, axis=1).min() > SAME:
            places.append(at)
            lines.append("lamp %.2f %.2f %.2f %d %d %d" % (*at, *colour.round()))
    # the screens stand in anim.txt at the event's place
    shown = set()
    with open(os.path.join(a.folder, "anim.txt")) as f:
        stills = [line.split() for line in f if line.startswith("still ")]
    for at, part in screens:
        for still in stills:
            if np.abs(np.array(still[8:11], float) - at).max() < 0.01:
                shown.update(map(int, still[20:]))
                if night:
                    front = np.array(still[11:20], float).reshape(3, 3)[:, 2]
                    middle = np.concatenate([m.vertices["p"] for m in by_part[part]]) * TO_WORLD
                    centre = at + np.array(still[11:20], float).reshape(3, 3) @ ((middle.max(0) + middle.min(0)) / 2)
                    for side in (1, -1):   # (which side it is seen from the event does not say)
                        lines.append("panel %.2f %.2f %.2f %d %d %d" % (*(centre + side * 24 * front), *(colour_of(by_part[part], pictures) * PANEL).round()))
                break
    for at, part in shining:
        for still in stills:
            if np.abs(np.array(still[8:11], float) - at).max() < 0.01:
                shown.update(map(int, still[20:]))
                if night and WHEEL.search(parts[part].name):
                    turn = np.array(still[11:20], float).reshape(3, 3)
                    rim = np.ptp(np.concatenate([m.vertices["p"] for m in by_part[part]]) * TO_WORLD, axis=0).max() / 2 * 0.8
                    for angle in np.arange(WHEEL_LAMPS) * 2 * np.pi / WHEEL_LAMPS:
                        lines.append("panel %.2f %.2f %.2f %d %d %d" % (*(at + turn @ [rim * np.cos(angle), rim * np.sin(angle), 0]), *WHEEL_COLOUR))
                break
    around = shine.lights(a.folder, a.course, night)
    lines += ["panel %.2f %.2f %.2f %d %d %d %.0f" % (*place, *colour.round(), reach) for place, colour, reach in around]
    if shown:
        lines.append("lit " + " ".join(map(str, sorted(shown))))
    path = os.path.join(a.folder, "lamps.txt")
    if os.path.exists(path):
        os.remove(path)
    if lines:
        with open(path, "w", newline="\n") as f:
            f.write(f"; RR2 {a.course}: its lamps and the panels that shine (tools/rr2_tracks/lamps.py; src/assets/mod_course.cpp reads them)\n" + "\n".join(dict.fromkeys(lines)) + "\n")
    print(f"{a.course}: {'night' if night else 'day'}; {len(places)} lamps, {len(posts)} posts ({len(lit)} lit by RR2, {added} given a lamp, {len(dark) - added} left dark); {len(screens)} screens, {len(shown)} lit parts; {len(around)} lights of the scenery")


if __name__ == "__main__":
    main()
