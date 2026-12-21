"""The sky and the light of a RR2 course, for a mod course: sky.kcs (its dome, and the distant boards blended over it) and light.txt (the sun, the ambient, the fog along the road).

RR2 races a course at one time of day, which its sky, its MapEnvC (the light on the cars, the sun's place) and its MapEnvD (the fog, by the metre) hold.

Usage: python light.py <BOOT.BIN> <RRP.DAT> <RR2 course, e.g. City_N> <mod course folder>
"""
import argparse
import os
import struct

import numpy as np

import kcs
import rr2
import visible
from road import ROAD_AREA
from scene import ADDITIVE, CLAMP_U, CLAMP_V, COLOUR, LAMP, TO_WORLD

SKY, STANDING_SKY = 2, 1    # a part's kind: a dome about the camera; a dome or a board that stands in the world
# Kamata's levels for RR2's: its cars take about these from the RR5's own light (chosen by comparing the two games' tables)
SUN, NIGHT_SUN, AMBIENT, FILL = 0.3, 0.12, 0.4, 0.35
MOST_LIGHT = 0.55            # the sun and the ambient together: over this the RR5's cars burn out
NIGHT, DAY = 55, 95         # the sky's mean level (0 to 255), above the horizon, of a night and of a day
PAINTED_BY_DAY = 0.5        # with RT lighting: how much of the light painted into the scenery stays (by night all of it: the lamps' light is there alone)
RR5_WALLS, RR5_GROUND = np.array([86, 0.53]), np.array([75, 0.6])   # the mean level of the RR5's pictures (0 to 255) and of its painted light, by day
DIMMEST, DIMMEST_BOTH = 0.7, 0.7   # the least RR2's are times to come down to them, and the two together
LOWEST_SUN = 0.3            # the sine of the lowest sun: a lower one's shadows have no end


def table(data):
    """A MapEnv: its columns by name, each a list of its rows' values."""
    columns, rows, types, values, names = struct.unpack_from("<5I", data, 0)
    out = {}
    for k in range(columns):
        kind, value, name = (struct.unpack_from("<I", data, at + 4 * k)[0] for at in (types, values, names))
        form, size = {4: ("<f", 4), 3: ("<b", 1)}.get(kind, ("<B", 1))
        out[data[name:data.index(b"\0", name)].decode()] = [struct.unpack_from(form, data, value + size * r)[0] for r in range(rows)]
    return out


def sky_of(parts, meshes, pictures, centre):
    """The pictures and the blocks of the sky, the dome first; and its mean level above the horizon."""
    out, numbers, blocks, levels = [], {}, [], []
    dome, over = [], []
    for mesh in meshes:
        part = parts[mesh.part]
        if not part.flags & 0x80 or part.kind not in (SKY, STANDING_SKY) or mesh.picture not in pictures:
            continue
        place = mesh.vertices["p"] - (centre if part.kind == STANDING_SKY else 0)
        away = np.linalg.norm(place[:, [0, 2]], axis=1).mean()
        (over if mesh.state.get(0x21) else dome).append((away, mesh, place))
    over.sort(key=lambda o: -o[0])   # the farthest first
    for solid, layer in ((True, dome), (False, over)):
        vertices, ranges, count = [], [], 0
        for _, mesh, place in layer:
            palette, indices = pictures[mesh.picture]
            key = (mesh.picture, solid)
            if key not in numbers:
                numbers[key] = len(out)
                palette = palette.copy()
                if solid:
                    palette[:, 3] = 255
                elif palette[indices][..., 3].max() <= 0x80:
                    palette[:, 3] = np.minimum(255, palette[:, 3].astype(int) * 2)
                out.append(kcs.Picture(palette, indices))
            v = np.concatenate([place * TO_WORLD, mesh.vertices["c"] * COLOUR, mesh.vertices["t"]], 1).astype(np.float32)
            if solid:
                v[:, 6] = 1
                h, w = indices.shape
                corners = v[mesh.triangles]
                middle = corners.mean(1)
                texel = palette[indices[np.floor(middle[:, 8] * h).astype(int) % h, np.floor(middle[:, 7] * w).astype(int) % w]][:, :3]
                area = np.linalg.norm(np.cross(corners[:, 1, :3] - corners[:, 0, :3], corners[:, 2, :3] - corners[:, 0, :3]), axis=1)
                above = middle[:, 1] < 0
                levels.append(((texel * np.minimum(middle[:, 3:6], 2)).mean(1)[above], area[above]))
            wrap = mesh.state.get(0xC7, 0)
            corners = v[mesh.triangles].reshape(-1, 9)
            ranges.append((count, len(corners), numbers[key], (0 if solid else 1) | (CLAMP_U if wrap & 1 else 0) | (CLAMP_V if wrap & 0x100 else 0)))
            vertices.append(corners)
            count += len(corners)
        if vertices or solid:
            v = np.concatenate(vertices) if vertices else np.zeros((0, 9), np.float32)
            blocks.append(kcs.Block((0, 0, 0), v, np.arange(len(v), dtype=np.uint32), ranges))
    level = np.average(np.concatenate([l for l, _ in levels]), weights=np.concatenate([a for _, a in levels])) if levels else 128
    return out, blocks, level


def colours_of(folder):
    """How far the scenery's pictures and the light painted on it are over the RR5's, by the area they cover."""
    pictures, blocks = kcs.read(os.path.join(folder, "scene.kcs"))
    means = np.array([p.palette[p.indices][..., :3].mean() for p in pictures])
    sums = np.zeros((2, 3))   # of the walls and of the ground: the area, the pictures and the paint over it
    for block in blocks:
        for first, count, picture, flags in block.ranges:
            if picture < 0 or flags & (LAMP | ADDITIVE):
                continue
            v = block.vertices[block.indices[first:first + count]].reshape(-1, 3, 9).astype(float)
            normal = np.cross(v[:, 1, :3] - v[:, 0, :3], v[:, 2, :3] - v[:, 0, :3])
            size = np.linalg.norm(normal, axis=1)
            level, area = np.abs(normal[:, 1]) / np.maximum(size, 1e-9), np.minimum(size, 2e5)   # (the far slopes and the sea would outweigh the town)
            for k, here in enumerate((level < 0.3, level > 0.8)):
                sums[k] += (area[here].sum(), area[here].sum() * means[picture], (area[here] * v[here, :, 3:6].mean((1, 2))).sum())
    walls, ground = sums[:, 1:] / np.maximum(sums[:, :1], 1e-9)
    over = (RR5_WALLS / np.maximum(walls, 1e-6) + RR5_GROUND / np.maximum(ground, 1e-6)) / 2
    over = np.clip(over, DIMMEST, 1)
    if over.prod() < DIMMEST_BOTH:
        over **= np.log(DIMMEST_BOTH) / np.log(over.prod())
    return "colours %.3f %.3f" % tuple(over)


def unit(v):
    v = np.array(v, float)
    return v / max(np.linalg.norm(v), 1e-6)


def light_of(env, level):
    day = float(np.clip((level - NIGHT) / (DAY - NIGHT), 0, 1))
    one = {k: v[0] for k, v in env.items()}
    # the sun stands where the sky shows it; RR2's own light on the cars is only near it. By night, or under a sky with no sun, that light is all there is.
    sun = unit([one["SunS_X"], one["SunS_Y"], one["SunS_Z"]] if one["SunS_Type"] == 1 and day > 0 else [one["DiffX"], one["DiffY"], one["DiffZ"]])
    if sun[1] < LOWEST_SUN:
        flat = unit([sun[0], 0, sun[2]]) * np.sqrt(1 - LOWEST_SUN ** 2)
        sun = np.array([flat[0], LOWEST_SUN, flat[2]])
    colour = np.array([one["CDiffR"], one["CDiffG"], one["CDiffB"]]) / 255 * (NIGHT_SUN + (SUN - NIGHT_SUN) * day)
    ambient = np.array([one["CAmbR"], one["CAmbG"], one["CAmbB"]]) / 255 * AMBIENT
    most = (colour + ambient).max()
    if most > MOST_LIGHT:
        colour, ambient = colour * MOST_LIGHT / most, ambient * MOST_LIGHT / most
    turned = sun * [1, -1, -1]   # y down
    fill = unit([-turned[0], -0.1, -turned[2]])
    lines = ["lamp %.4f %.4f %.4f %.4f %.4f %.4f" % (*turned, *colour), "lamp %.4f %.4f %.4f %.4f %.4f %.4f" % (*fill, *(colour * FILL)),
             "ambient %.4f %.4f %.4f" % tuple(ambient), "painted %.2f" % (1 + (PAINTED_BY_DAY - 1) * day)]
    return lines, day


def fog_of(env, nodes, length):
    """The keys, by falling node (the nodes are numbered against the race's direction)."""
    keys = []
    for row, at in enumerate(env["RZP"]):
        if at < 0:   # what follows is another table
            break
        node = int(round(nodes * (1 - at / length)))
        start, end, least = env["Near"][row], env["Far"][row], env["Min"][row]
        if keys and node >= keys[-1][0] or node <= 0:
            continue
        end = start + (end - start) / (1 - min(least, 200) / 255)   # RR2 leaves the farthest that visible; here the ramp is longer
        keys.append((node, start, end, env["FogR"][row], env["FogG"][row], env["FogB"][row]))
    keys.append((0, *keys[0][1:]))
    return ["fog %d %.1f %.1f %d %d %d" % k for k in keys]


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
    records = np.frombuffer(files["RoadArea"], ROAD_AREA)["p"].astype(float)
    length = np.linalg.norm(np.diff(records, axis=0), axis=1).sum() / 1000
    with open(os.path.join(a.folder, "course.pack"), "rb") as f:
        nodes = len(visible.node_points(f.read()))
    centre = records[:, [0, 2, 1]].mean(0)   # the road's is x, forward, up
    made, blocks, level = sky_of(rr2.parts(files["MapClip"]), rr2.meshes(files["Model"]), pictures, centre)
    kcs.write(os.path.join(a.folder, "sky.kcs"), made, blocks)
    lines, day = light_of(table(files["MapEnvC"]), level)
    lines.append(colours_of(a.folder))
    lines += fog_of(table(files["MapEnvD"]), nodes, length)
    with open(os.path.join(a.folder, "light.txt"), "w", newline="\n") as f:
        f.write(f"; RR2 {a.course}: its light and fog (tools/rr2_tracks/light.py; src/assets/mod_course.h reads them)\n" + "\n".join(lines) + "\n")
    print(f"{a.course}: sky {len(made)} pictures, {sum(len(b.vertices) // 3 for b in blocks)} triangles, level {level:.0f}, day {day:.2f}; {lines[0]}; {lines[4]}; {len(lines) - 5} fog keys")


if __name__ == "__main__":
    main()
