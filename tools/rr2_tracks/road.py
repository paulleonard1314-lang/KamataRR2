"""A RR2 course's road as RR5 reads it: course.pack (src/assets/course_pack.h), and the tunnels and race-start shots beside it."""
import struct

import numpy as np

ROAD_AREA = np.dtype([("p", "<f4", 3), ("w", "<u2", 4), ("zero", "<u4")])   # x, forward, up in millimetres; the two middle halfwords the road's half widths
STEP = 2.47          # RR5's nodes stand about this far apart, in metres
SHOULDER = 2.5       # the room beside the road where no wall is met
MOST_ROOM = 10.0
KERB = (0.1, 0.16, 0.22)   # how high a kerb stands over the road, for the lines that look for one
STRIP = 2.0          # a kerb with less than this between it and the wall behind is no edge: a car may scrape along the wall one sees
WIDENS = 0.4         # how much the room changes from a node to the next, in metres
LINE_REACH = 4       # nodes the racing line is smoothed over
CAR = 1.0            # half a car: what a lane keeps from the walls
GAPS = (10, 10, 10, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 10, 10, 10, 10)   # nodes between the start line's cars


def turn(a):
    return (a + np.pi) % (2 * np.pi) - np.pi


def smooth(values, reach):
    """A closed track's values, each the weighted mean of its neighbours."""
    weights = np.exp(-0.5 * (np.arange(-3 * reach, 3 * reach + 1) / reach) ** 2)
    weights /= weights.sum()
    n = len(weights) // 2
    wide = np.concatenate([values[-n:], values, values[:n]])
    return np.stack([np.convolve(wide[:, k], weights, "valid") for k in range(values.shape[1])], 1)


class Road:
    """RR5's nodes: they run against RR2's direction, which is the way RR5 numbers its own. In metres, y down."""

    def __init__(self, files, triangles, road_triangles):
        area = np.frombuffer(files["RoadArea"], ROAD_AREA)
        area = area[(area["w"][:, 1] > 0) & (area["w"][:, 2] > 0)]   # the last record closes the ring and has no widths
        line = np.frombuffer(files["ComCarLine"][:8 * len(area)], "<f4").reshape(-1, 2)[:, 0].astype(float)
        p = area["p"].astype(float) / 1000
        table = np.concatenate([np.stack([p[:, 0], -p[:, 2], -p[:, 1]], 1), area["w"][:, 1:3] / 1000.0, line[:, None]], 1)
        table = smooth(table, 2)
        step = np.linalg.norm(np.diff(table[:, [0, 2]], axis=0, append=table[:1, [0, 2]]), axis=1)
        along = np.concatenate([[0], np.cumsum(step)])
        self.count = n = int(round(along[-1] / STEP))
        at = along[-1] * (1 - (np.arange(n) + 1) / n)
        nodes = np.stack([np.interp(at, along, np.append(table[:, k], table[0, k])) for k in range(6)], 1)
        self.points, self.left, self.right, self.line = nodes[:, :3], nodes[:, 3], nodes[:, 4], nodes[:, 5]

        ahead = np.roll(self.points, -1, 0) - self.points
        self.length = np.hypot(ahead[:, 0], ahead[:, 2])
        self.angle = np.arctan2(ahead[:, 2], ahead[:, 0])
        before = np.roll(self.angle, 1)
        self.road_angle = turn(before + turn(self.angle - before) / 2)
        self.bend = turn(np.roll(self.angle, -1) - self.angle)
        # to the right of the direction of the numbers
        self.across = np.stack([-np.sin(self.road_angle), np.zeros(n), np.cos(self.road_angle)], 1)
        self.camber(road_triangles)
        self.rooms(triangles)

    def camber(self, triangles):
        """The road's height at its two edges, from the road's own triangles."""
        self.edges = np.zeros((self.count, 2))
        for side, (sign, width) in enumerate(((-1, self.left), (1, self.right))):
            # outwards from the middle, a step at a time: a steep bank's edge is metres off the middle's height, and other roads pass over and under
            height, reached = self.points[:, 1].copy(), np.zeros(self.count)
            slope, lost = np.zeros(self.count), np.zeros(self.count, bool)
            steps = 8
            for k in range(1, steps + 1):
                out = (width - 0.4) * k / steps
                at = self.points + self.across * (sign * out)[:, None]
                at[:, 1] = height + slope * (out - reached)
                here = heights(triangles, at, 0.9)
                found = np.isfinite(here) & ~lost
                slope = np.where(found, (here - height) / np.maximum(out - reached, 0.1), slope)
                height, reached = np.where(found, here, height), np.where(found, out, reached)
                lost |= ~np.isfinite(here) & (k > 1)
            self.edges[:, side] = np.where(reached > 0.3 * width, (height - self.points[:, 1]) * width / np.maximum(reached, 0.1), np.nan)
            bad = np.isnan(self.edges[:, side])
            if bad.any() and not bad.all():
                i = np.arange(self.count)
                self.edges[bad, side] = np.interp(i[bad], i[~bad], self.edges[~bad, side], period=self.count)
        self.edges = np.clip(np.nan_to_num(self.edges), -8, 8)
        self.edges = np.median(np.stack([np.roll(self.edges, k, 0) for k in range(-2, 3)]), 0)

    def rooms(self, triangles):
        """How far a car can go to each side: to the first wall of the road's scenery, by level lines at four heights over the road,
        or to the kerb RR2 stops its cars at (its half widths are its walls): behind one stand palms and lamps, where there is room for them."""
        rooms = []
        radius = self.length / np.maximum(np.abs(smooth(self.bend[:, None], 2)[:, 0]), 1e-4)
        for sign, width in ((-1, self.left), (1, self.right)):
            slope = self.edges[:, 0 if sign < 0 else 1] / width   # the lines follow a bank
            way = self.across * sign + slope[:, None] * [0, 1, 0]
            seen = np.stack([walls(triangles, self.points - [0, up, 0], way, 60.0, 0.6 * width) for up in (0.4, 0.6, 0.9, 1.3)])
            wall = np.where(np.isfinite(seen), seen, np.inf).min(0)
            none = ~np.isfinite(wall) | (wall > width + MOST_ROOM)
            wall[none] = (width + SHOULDER)[none]
            first = np.maximum(width - 1.2, 0.6 * width)
            low = np.stack([walls(triangles, self.points - [0, up, 0], way, 60.0, first) for up in KERB])
            low = np.where(low < (width + 1.2), low, np.nan)
            kerb = np.isfinite(low).sum(0) > 1
            low = np.where(np.isfinite(low), low, np.inf).min(0)
            low = np.where(np.isfinite(low), low, width)
            most = lambda some, reach: np.convolve(np.concatenate([some[-reach:], some, some[:reach]]), np.ones(2 * reach + 1), "valid") > reach
            room = most(wall - low > STRIP, 10)   # a stretch of it, not a step in one place
            room = np.convolve(np.tile(room, 3), np.ones(31), "same") > 0   # and one edge through a short narrow part
            room = (np.convolve(room, np.ones(31), "same") > 30)[self.count:2 * self.count]
            kerb = most(kerb, 3) & room
            wall = np.where(kerb, np.minimum(wall, low), wall)
            turned = lambda reach: np.median(np.stack([np.roll(wall, k) for k in range(-reach, reach + 1)]), 0)
            wall = np.minimum(turned(3), turned(1))   # a pole or a sign is no wall
            wall = np.minimum(wall, np.maximum(0.8 * radius, 0.6 * width))   # past the middle of a tight bend the nodes' lines cross
            for _ in range(2):
                for i in range(self.count):
                    wall[i] = min(wall[i], wall[i - 1] + WIDENS)
                for i in range(self.count - 1, -1, -1):
                    wall[i] = min(wall[i], wall[(i + 1) % self.count] + WIDENS)
            rooms.append(wall)
        self.left_room, self.right_room = rooms

    # ---- the pack

    def pack(self, base):
        """`base`: an RR5 course pack of group 0 (R5.ALL entry 253), whose class rows, draw packet and colours it keeps."""
        n = self.count
        offsets = struct.unpack_from("<9I", base, 4)
        old = [base[offsets[i]:offsets[i + 1]] for i in range(8)]
        total = float(self.length.sum())
        nodes = np.zeros(n, np.dtype([("p", "<f4", 4), ("lanes", [("o", "<i2", 3), ("f", "<u2")], 6)]))
        nodes["p"][:, :3] = self.points
        # The original's edge points, widths and rooms are all the wall: a car meets the edge at the outer points, whatever the room says. The road is the plane between
        # the two edges, so they move out on it.
        tilt = (self.edges[:, 1] - self.edges[:, 0]) / (self.left + self.right)
        middle = self.edges[:, 0] + tilt * self.left
        edges = np.stack([middle - tilt * self.left_room, middle + tilt * self.right_room], 1)
        for k in range(6):
            sign, width, side = (-1, self.left_room, 0) if k < 3 else (1, self.right_room, 1)
            offset = self.across * (sign * width)[:, None]
            offset[:, 1] = edges[:, side]
            nodes["lanes"]["o"][:, k] = np.round(offset * 100)
            nodes["lanes"]["f"][:, k] = 0x8000 if k in (2, 3) else 0
        segments = np.zeros(n, np.dtype([("w", "<i4"), ("f", "<f4", 9)]))
        segments["w"] = np.round(self.length * 100)
        segments["f"] = np.stack([self.road_angle, self.left_room, self.right_room, self.left_room, self.right_room, self.angle, self.length, -self.bend, self.bend], 1)
        section0 = pad(struct.pack("<IfII", n, total, 16, 16 + 64 * n) + nodes.tobytes() + segments.tobytes())

        # the racing line: RR2's own cars' (across the road, to the right of the numbers)
        line = smooth(self.line[:, None], LINE_REACH)[:, 0]
        line = np.clip(line, -(np.minimum(self.left, self.left_room) - CAR), np.minimum(self.right, self.right_room) - CAR)
        path = self.points + self.across * line[:, None]
        ahead = np.roll(path, -1, 0) - path
        heading = np.arctan2(ahead[:, 2], ahead[:, 0])
        lanes = np.zeros(n, np.dtype([("s", "<i2", 4), ("f", "<f4", 6)]))
        lanes["s"][:, :3] = np.round((self.across * line[:, None] + np.stack([0 * line, self.height_at(line), 0 * line], 1)) * 100)
        lanes["f"] = np.stack([heading, np.hypot(ahead[:, 0], ahead[:, 2]), -turn(np.roll(heading, -1) - heading), line, self.left_room - CAR + line, self.right_room - CAR - line], 1)
        section2 = struct.pack("<4I", 0, 0, 16, 16 + 32 * n) + lanes.tobytes() * 2

        half, quarter = (n - 1) // 2, (n - 1) // 4
        far = int(round((n - 1) * 0.75))
        section1 = self.grid((n - 1, half, quarter, 2), 2.2, 1, 1) + self.grid((5, 5 + n // 2, 5 + 3 * n // 4, -3), 1.8, 2, -1)
        section3 = struct.pack("<16I", far, far - 25, half, half - 25, quarter, quarter - 25, 0, 0,
                               5 + n // 4, 30 + n // 4, 5 + n // 2, 30 + n // 2, 5 + 3 * n // 4, 30 + 3 * n // 4, 0, 0)
        # the class rows hold the drivers' times: they grow with the lap
        rows = np.frombuffer(old[4], "<u4").reshape(2, 27, 4).copy()
        rows[rows > 1] = np.round(rows[rows > 1] * (total / struct.unpack_from("<f", old[0], 4)[0]))
        section7 = pad(struct.pack("<II", 0, n) + np.full(n, 0x10, "<u4").tobytes())
        sections = [section0, section1, section2, section3, rows.tobytes(), old[5], old[6], section7]
        starts = 0x30 + np.cumsum([0] + [len(s) for s in sections])
        return struct.pack("<I9I2I", 8, *starts.tolist(), 0, 0) + b"".join(sections)

    def height_at(self, across):
        return np.where(across < 0, -across / self.left * self.edges[:, 0], across / self.right * self.edges[:, 1])

    def grid(self, numbers, side, first, way):
        slots, node = [], first
        for k in range(18):
            i = node % self.count
            x, y, z = self.points[i] + self.across[i] * (-side if k % 2 == 0 else side)
            slots.append((x, y, z, self.angle[i]))
            node += way * GAPS[k]
        out = struct.pack("<6i2f", *numbers, 0, 0, -side, side) + struct.pack("<18h", *(way * g for g in GAPS))
        return out.ljust(0x50, b"\0") + np.array(slots, "<f4").tobytes()

    def nearest(self, point):
        return int(((self.points - point) ** 2).sum(1).argmin())

    def under(self, point):
        """Whether a camera there stands in the road or just under it."""
        i = self.nearest(point)
        away = np.hypot(*(point - self.points[i])[[0, 2]])
        return away < max(self.left_room[i], self.right_room[i]) and -0.2 < point[1] - self.points[i, 1] < 4

    def tunnels(self, triangles, painted):
        """The node ranges in a tunnel, for 12 nodes or more: a roof within 15 m over the road, on the line and to both sides, and a wall 4 m up to both sides. `painted`: how light RR2 paints what is about each node.
        Where a tunnel opens to a second tube behind pillars and its roof and its light go on, it goes on too, but not as a gallery open to the sky: RT lighting shows the light RR2 painted in the tunnels alone."""
        roofed = np.ones(self.count, bool)
        for across in (-0.5, 0.0, 0.5):
            at = self.points + self.across * (across * np.where(across < 0, self.left, self.right))[:, None]
            roofed &= np.isfinite(heights(triangles, at - [0, 9.0, 0], 6.0))
        covered, shut = roofed.copy(), np.ones(self.count, bool)
        for sign, width in ((-1, self.left), (1, self.right)):
            wall = walls(triangles, self.points - [0, 4.0, 0], self.across * sign, 60.0)
            covered &= wall < width + 8
            shut &= wall < width + 40
        close_joints(covered)
        close_joints(roofed)
        found = [(a, b) for a, b in runs(covered) if b - a >= 12]
        covered[:] = False
        for a, b in found:
            covered[a:b] = True
        for a, b in runs(roofed & ~covered):
            beside = [painted[c:d].mean() for c, d in found if c == b or d == a]
            between = len(beside) == 2 and b - a <= 30
            if beside and (between or shut[a:b].mean() > 0.45) and painted[a:b].mean() < 1.25 * max(beside) and painted[a:b].mean() < 0.85 * painted[~roofed].mean():
                covered[a:b] = True
        return [(a, b % self.count if a else b) for a, b in runs(covered)]   # one that ends with the last node ends at 0, over the start line


LAMPS_LIT = 1 << 30   # of a node's flag word: RR5's cars turn their lamps on here
LAMPS_LEAST = 40      # nodes: a shorter roof is a bridge, over before the lamps are up (the shortest of RR5's own tunnels has 88)


def light_lamps(pack, tunnels):
    """The course.pack with the cars' lamps on in the tunnels, as RR5's own packs have them, and off elsewhere."""
    at = struct.unpack_from("<9I", pack, 4)[7]
    count = struct.unpack_from("<2I", pack, at)[1]
    inside = np.zeros(count, bool)
    for a, b in tunnels:
        inside[np.arange(a, b if b > a else b + count) % count] = True
    first = int(np.argmin(inside))   # an open node: a tunnel over the start line is one
    inside = np.roll(inside, -first)
    for a, b in runs(~inside):
        if a and b < count and b - a <= 12:
            inside[a:b] = True
    for a, b in runs(inside):
        inside[a:b] = b - a >= LAMPS_LEAST
    words = np.frombuffer(pack, "<u4", count, at + 8)
    words = np.where(np.roll(inside, first), words | LAMPS_LIT, words & ~np.uint32(LAMPS_LIT)).astype("<u4")
    return pack[:at + 8] + words.tobytes() + pack[at + 8 + 4 * count:]


def runs(marks):
    edges = np.where(np.diff(np.concatenate([[0], marks.astype(int), [0]])))[0].reshape(-1, 2)
    return [(int(a), int(b)) for a, b in edges]


def close_joints(marks):
    """A gap of up to three nodes is a joint."""
    n = len(marks)
    for i in np.where(~marks)[0]:
        if marks[(i - 3) % n:i].any() and marks[i + 1:i + 4].any():
            marks[i] = True


def pad(data):
    return data + b"\0" * (-len(data) % 16)


def near(triangles, at, reach):
    """For each point, the triangles whose bounds in x and z come within `reach`, by a grid."""
    size = 16.0
    low, high = np.floor((triangles[:, :, [0, 2]].min(1) - reach) / size).astype(int), np.floor((triangles[:, :, [0, 2]].max(1) + reach) / size).astype(int)
    cells = {}
    for i, (a, b) in enumerate(zip(low, high)):
        if (b - a).max() > 200:
            continue
        for x in range(a[0], b[0] + 1):
            for z in range(a[1], b[1] + 1):
                cells.setdefault((x, z), []).append(i)
    cells = {k: np.array(v) for k, v in cells.items()}
    none = np.zeros(0, int)
    return [cells.get((int(x // size), int(z // size)), none) for x, z in at[:, [0, 2]]]


def heights(triangles, at, reach):
    """The height of the nearest surface over or under each point, or nan where none is within `reach`."""
    out = np.full(len(at), np.nan)
    for i, some in enumerate(near(triangles, at, 0.0)):
        if not len(some):
            continue
        a, b, c = triangles[some, 0], triangles[some, 1], triangles[some, 2]
        x, z = at[i, 0], at[i, 2]
        area = (b[:, 0] - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (b[:, 2] - a[:, 2])
        flat = np.abs(area) > 1e-6
        area = np.where(flat, area, 1)
        u = ((x - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (z - a[:, 2])) / area
        v = ((b[:, 0] - a[:, 0]) * (z - a[:, 2]) - (x - a[:, 0]) * (b[:, 2] - a[:, 2])) / area
        y = a[:, 1] + u * (b[:, 1] - a[:, 1]) + v * (c[:, 1] - a[:, 1])
        hit = flat & (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4) & (np.abs(y - at[i, 1]) <= reach)
        if hit.any():
            out[i] = y[hit][np.abs(y[hit] - at[i, 1]).argmin()]
    return out


def walls(triangles, at, way, most, least=0.1):
    """How far each line goes before it meets a triangle, `least` or more away, or nan. `way` has a length of one in the plan."""
    least = np.broadcast_to(least, len(at))
    out = np.full(len(at), np.nan)
    low, high = triangles[:, :, 1].min(1), triangles[:, :, 1].max(1)
    for i, some in enumerate(near(triangles, at, 25.0)):
        rise = abs(way[i, 1]) * 25.0
        some = some[(low[some] <= at[i, 1] + rise) & (high[some] >= at[i, 1] - rise)]
        if not len(some):
            continue
        a, b, c = (triangles[some, k] - at[i] for k in range(3))
        e1, e2 = b - a, c - a
        h = np.cross(np.broadcast_to(way[i], e2.shape), e2)
        d = (e1 * h).sum(1)
        ok = np.abs(d) > 1e-9
        d = np.where(ok, d, 1)
        u = (-a * h).sum(1) / d
        q = np.cross(-a, e1)
        v = (q * way[i]).sum(1) / d
        t = (e2 * q).sum(1) / d
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > least[i]) & (t < most)
        if hit.any():
            out[i] = t[hit].min()
    return out


def shots(replay, road):
    """RR2's own race-start cameras: up to three of the shots that end the course's Replay file."""
    lines = []
    end = struct.unpack_from("<I", replay, 4)[0]
    for k in range(3, 13):
        at = end - 152 * k
        if at < 0 or len(lines) == 3:
            break
        f = np.frombuffer(replay, "<f4", 38, at)
        if not (np.isfinite(f[:20]).all() and 0.2 < f[18] < 2.5 and 0.2 < f[19] < 2.5 and f[30] == 4 and f[32] == 6 and np.abs(f[:3]).max() > 1000 and np.abs(f[6:9]).max() > 1000):
            continue
        world = f[:12].astype(float).reshape(4, 3) * [0.016, -0.016, -0.016]
        if any(road.under(eye / 16) for eye in world[:2]):
            continue
        focal = 320 / np.tan(f[18:20].astype(float) / 2)
        numbers = [*world[0], focal[0], *world[2], 0, *world[1], focal[1], *world[3], 0]
        lines.append("shot 180 2 2 %d  " % road.nearest(world[0] / 16) + " ".join("%.3f" % v for v in numbers))
    lines.append("shot 300 1 0 0  -35.200 -20.800 44.800 530.000 0.000 -8.000 0.000 0.000  -51.200 -14.400 -40.000 530.000 0.000 -8.000 0.000 0.000")
    return lines
