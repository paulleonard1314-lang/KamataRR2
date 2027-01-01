"""Puts into the game's mods folder what it takes from Ridge Racers 2, out of the player's own disc: the cars, courses, sounds, songs, logos, gauges and tours.

    python install.py <RR2: ISO, CSO or PSP_GAME folder> <game folder> <the unpacked Ridge Racer V disc> <the setup's folder: patch, networks>

What is made is noted in mods/rr2_setup.json as it is made, so a setup that was stopped goes on where it was. mods/rr2_ready.txt is written last: the game asks for the disc while it is not there.
A game that an older setup has made ready gets only what is new, which needs no disc: `Setup.needs_disc` says so.
The pictures drawn by the networks may differ by a texel from one PC to another; everything else is checked against its SHA-256. `Setup.run` calls `said(done, whole, words)`, which returns false to stop."""
import json
import os
import shutil
import sys
from concurrent.futures import FIRST_COMPLETED, ProcessPoolExecutor, wait

if sys.stdout is None:                # a program with no console
    sys.stdout = sys.stderr = open(os.devnull, "w")
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "rr2_cars"), os.path.join(HERE, "..", "rr2_tracks"), os.path.join(HERE, "..", "team_career")]
import steady  # noqa: E402, F401  before numpy
import courses  # noqa: E402
import discs  # noqa: E402

VERSION = "1"          # of the notes: another one makes everything again
RELEASE = 4            # of what the setup makes in all: rr2_setup/version.txt and rr2_ready.txt hold it, and the game runs the setup again where the second is the smaller
READY, NOTES = "rr2_ready.txt", "rr2_setup.json"
DAY_SKIES, NIGHT_SKIES, BALLOONS = ("overpasscity", "lakesidegate", "mythicalcoast", "theextremeoval"), ("edgeoftheearth",), ("brightestnite", "shootinghoops")
FREE_SPACE = 5 << 30
COURSE_MEMORY = 700 << 20    # what a process takes at most while it makes a course


class Stopped(Exception):
    pass


def session(path):
    """A network on the graphics card where onnxruntime has DirectML, else on the processor."""
    import onnxruntime
    options = onnxruntime.SessionOptions()
    if "DmlExecutionProvider" in onnxruntime.get_available_providers():
        options.enable_mem_pattern = False
        options.execution_mode = onnxruntime.ExecutionMode.ORT_SEQUENTIAL
        try:
            return onnxruntime.InferenceSession(path, options, providers=["DmlExecutionProvider", "CPUExecutionProvider"])
        except Exception as why:   # a card or a driver that will not
            print("no DirectML:", why, file=sys.stderr)
    return OnProcessor(onnxruntime.InferenceSession(path, options, providers=["CPUExecutionProvider"]))


class OnProcessor:
    """A session that gives its memory back after every picture: it would keep the most that any size has taken."""
    def __init__(self, opened):
        import onnxruntime
        self.opened, self.how = opened, onnxruntime.RunOptions()
        self.how.add_run_config_entry("memory.enable_memory_arena_shrinkage", "cpu:0")

    def run(self, wanted, given):
        return self.opened.run(wanted, given, self.how)


def free_memory():
    """Bytes, or None where the system does not say."""
    if sys.platform != "win32":
        try:
            return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")
        except (ValueError, OSError):
            return None
    import ctypes

    class Status(ctypes.Structure):
        _fields_ = [("length", ctypes.c_uint32), ("load", ctypes.c_uint32)] + [(n, ctypes.c_uint64) for n in ("total", "free", "page_total", "page_free", "virtual_total", "virtual_free", "extended")]
    status = Status(length=ctypes.sizeof(Status))
    return status.free if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)) else None


def workers():
    """As many processes as there are processors, but no more than half of the free memory holds."""
    free = free_memory()
    fit = 8 if free is None else free // 2 // COURSE_MEMORY
    return int(max(1, min(8, (os.cpu_count() or 2) - 1, fit)))


def network(path):
    """The network of that name: in two pieces where it is given so (x4plus, in_pieces.py)."""
    end = path.removesuffix(".onnx") + "-end.onnx"
    if not os.path.exists(end):
        return session(path)
    import in_pieces
    return in_pieces.InPieces(session(path), session(end))


# ---- the processes' work: each leaves its result in the work folder or in mods

def to_draw(course, disc, ours):
    """The pictures that are drawn larger: ours, but where only panes.py has cleared alphas, which it does last: those are still the disc's."""
    import panes
    late = {int(p.split(":")[1]) for listed, _ in panes.PANES for p in listed.split() if p.split(":")[0] == course.removesuffix("_r")}

    def same(a, b):
        return a.palette is not None and b.palette is not None and a.indices.shape == b.indices.shape and (a.palette[a.indices][..., :3] == b.palette[b.indices][..., :3]).all()
    return [a if number in late and a.palette is not None and a.palette[a.indices][..., 3].any() and same(a, b) else b for number, (a, b) in enumerate(zip(disc, ours))]


def convert(psp, pack, card, patches, work, mods, course):
    """A course's folder in mods, all but its pictures, which wait in the work folder as the disc has them."""
    import warnings

    import kcs
    warnings.filterwarnings("ignore")
    made = courses.base(psp, pack, course, work)
    scene = os.path.join(made, "scene.kcs")
    from_disc = kcs.read(scene)[0]
    courses.apply(psp, pack, card, patches, work, os.path.join(mods, "courses"), course, made)
    pictures, blocks = kcs.read(scene)
    kcs.write(scene, to_draw(course, from_disc, pictures), blocks)
    waiting = os.path.join(work, "pictures", course)
    shutil.rmtree(waiting, ignore_errors=True)
    os.makedirs(os.path.dirname(waiting), exist_ok=True)
    shutil.move(made, waiting)


def extras(psp, patches, mods, tours):
    import engines
    import extras as e
    engines.make(e.Disc(psp), mods)
    for name in ("extras.r2p", "musicas.r2p"):
        e.apply(e.Disc(psp), os.path.join(patches, name), mods)
    courses.step("tours", os.path.join(psp, "SYSDIR", "BOOT.BIN"), os.path.join(psp, "USRDIR", "Data", "RRP.DAT"), tours)


# ---- what needs the networks

def sharpen_course(sharpener, work, mods, course, own):
    import kcs
    import sharpen
    folder, there = os.path.join(work, "pictures", course), os.path.join(mods, "courses", course)
    if course.removesuffix("_r") == "overpasscity" and not os.path.exists(os.path.join(work, "clouds.kcs")):
        shutil.copyfile(os.path.join(folder, "sky.kcs"), os.path.join(work, "clouds.kcs"))
    for name in ("scene", "props", "sky"):
        path = os.path.join(folder, name + ".kcs")
        if not os.path.exists(path) or (name == "scene" and not own):
            continue
        pictures, blocks = kcs.read(path)
        made = sharpen.sharpened(sharpener, pictures, blocks, name == "sky")
        kcs.write(os.path.join(folder, "textures.kcs") if name == "scene" else path, made, [] if name == "scene" else blocks)
    if own:
        courses.step("panes", folder)
    base = course.removesuffix("_r")
    if base in NIGHT_SKIES:
        courses.step("night_sky", folder)
    if base in BALLOONS:
        courses.step("balloon", folder)
    if base in DAY_SKIES:
        courses.step("day_sky", os.path.join(work, "clouds.kcs"), folder)
    for name in ("textures.kcs", "props.kcs", "sky.kcs"):
        if os.path.exists(os.path.join(folder, name)):
            shutil.move(os.path.join(folder, name), os.path.join(there, name))
    shutil.rmtree(folder)


class Setup:
    def __init__(self, given, game, disc, own, said):
        self.given, self.game, self.said = given, game, said
        self.mods, self.disc = os.path.join(game, "mods"), disc
        self.patches, self.networks = os.path.join(own, "patch"), os.path.join(own, "networks")
        self.work = os.path.join(game, "rr2_setup_work")
        if os.path.exists(os.path.join(own, "rocks.exe")):
            os.environ["RR2_ROCKS"] = os.path.join(own, "rocks.exe")
        with open(os.path.join(self.patches, "own_textures.txt"), encoding="utf-8") as f:
            self.own = set(f.read().split())      # the courses with sharp pictures of their own; a reversed course without takes the other's
        self.notes_path = os.path.join(self.mods, NOTES)
        self.done = set()
        if os.path.exists(self.notes_path):
            with open(self.notes_path, encoding="utf-8") as f:
                notes = json.load(f)
            if notes.get("version") == VERSION:
                self.done = set(notes["done"])

    def note(self, what):
        self.done.add(what)
        with open(self.notes_path + ".new", "w", encoding="utf-8") as f:
            json.dump({"version": VERSION, "done": sorted(self.done)}, f)
        os.replace(self.notes_path + ".new", self.notes_path)

    def needs_disc(self):
        """Whether anything is still to be made out of the disc: a game that an older version's setup finished has it all."""
        made = ["extras"] + ["pictures " + c for c in courses.COURSES] + ["car " + c for c in self.cars()]
        return not (self.done.issuperset(made) and os.path.exists(os.path.join(self.mods, READY)))

    def cars(self):
        import secret_cars
        families = sorted(n[:-4] for n in os.listdir(self.patches) if n.endswith(".r2p") and n not in ("extras.r2p", "musicas.r2p"))
        return [f"{f}_{paint}" for f in families for paint in ("x" if f + "_x" in secret_cars.SECRET else "srz")]

    def run(self):
        os.makedirs(self.mods, exist_ok=True)
        if self.needs_disc():
            self.from_disc()
        self.ours()
        with open(os.path.join(self.mods, READY), "w", encoding="utf-8") as f:
            f.write(f"; the setup has put Ridge Racer 2's cars, courses and sounds here (tools/rr2_disc). Without this file the game asks for the disc again.\nversion = {RELEASE}\n")
        shutil.rmtree(self.work, ignore_errors=True)
        self.tell(1, "Done")

    def ours(self):
        """What is made of what is there: the WILD GANG with a lid, its body without prints, the marks of the team career, and what was put right in the courses."""
        import closed_cars
        import course_fixes
        import game_marks
        self.tell(0.99, "Making the WILD GANG and the sponsors' marks")
        made = os.path.join(self.mods, "cars")
        closed_cars.apply(os.path.join(made, closed_cars.BASE, "car.kmc"), os.path.join(self.patches, closed_cars.PATCH), self.mods)
        game_marks.make(made, os.path.join(self.mods, "stickers"))
        course_fixes.apply(os.path.join(self.mods, "courses"), os.path.join(self.patches, course_fixes.PATCH))

    def from_disc(self):
        if not self.given:
            raise ValueError("The setup needs the Ridge Racer 2 disc image.")
        os.makedirs(self.work, exist_ok=True)
        if shutil.disk_usage(self.game).free < FREE_SPACE:
            raise ValueError("The setup needs 5 GB of free space.")
        self.tell(0, "Reading the disc")
        psp = discs.unpack_rr2(self.given, os.path.join(self.work, "PSP_GAME"), lambda a, b: self.tell(0.03 * a / b, "Reading the disc"))
        rr5 = []
        for number in (discs.COURSE_PACK, discs.COURSE_CARD):
            rr5.append(os.path.join(self.work, f"{number}.bin"))
            with open(rr5[-1], "wb") as f:
                f.write(discs.rr5_entry(self.disc, number))
        self.together(psp, *rr5)
        self.pictures(psp)

    def tell(self, part, words):
        if self.said(part, words) is False:
            raise Stopped

    def together(self, psp, pack, card):
        """The courses and the small files, on as many processors as there are."""
        work = {}
        if "extras" not in self.done:
            work["extras"] = (extras, psp, self.patches, self.mods, os.path.join(self.mods, "rr2_tours.txt"))
        for course in courses.COURSES:
            if f"course {course}" not in self.done and not ("pictures " + course) in self.done:
                work[f"course {course}"] = (convert, psp, pack, card, self.patches, self.work, self.mods, course)
        if not work:
            return
        os.environ["OMP_NUM_THREADS"] = "1"   # of each process
        with ProcessPoolExecutor(workers()) as pool:
            going = {pool.submit(*job): name for name, job in work.items()}
            whole = len(going)
            try:
                while going:
                    ended, _ = wait(going, timeout=0.5, return_when=FIRST_COMPLETED)
                    for one in ended:
                        name = going.pop(one)
                        one.result()
                        self.note(name)
                    self.tell(0.03 + 0.27 * (whole - len(going)) / whole, f"Making the courses and sounds: {whole - len(going)} of {whole}")
            except BaseException:
                pool.shutdown(wait=False, cancel_futures=True)
                raise
        os.environ.pop("OMP_NUM_THREADS")

    def pictures(self, psp):
        import bodies
        import cars
        import kmc
        import pictures
        import rr2
        import sharpen
        archive = rr2.Archive(os.path.join(psp, "SYSDIR", "BOOT.BIN"), os.path.join(psp, "USRDIR", "Data", "RRP.DAT"))
        opened, cache = {}, os.path.join(self.work, "drawn")

        def once(path):
            if path not in opened:
                opened[path] = network(path)
            return opened[path]
        large, quick = (os.path.join(self.networks, n) for n in ("x4plus.onnx", "general-x4v3.onnx"))
        for_courses, for_cars = sharpen.Sharpener(large, quick, cache, session=once), pictures.Sharpener(large, cache, once)
        order = sorted(courses.COURSES, key=lambda c: (not c.startswith("overpasscity"), c))     # its clouds are the other skies'
        jobs = [("course", c) for c in order] + [("car", c) for c in self.cars()]
        held = (None, None)
        for k, (kind, name) in enumerate(jobs):
            self.tell(0.3 + 0.69 * k / len(jobs), f"Drawing the {kind}s' pictures: {k + 1} of {len(jobs)}")
            if f"{'pictures' if kind == 'course' else 'car'} {name}" in self.done:
                continue
            if kind == "course":
                sharpen_course(for_courses, self.work, self.mods, name, name in self.own)
                self.note("pictures " + name)
                continue
            if held[0] != name[:-2]:
                held = name[:-2], cars.load(os.path.join(self.patches, name[:-2] + ".r2p"))
            cars.checked(name, archive, held[1][name])
            pack = bodies.whole(name, archive, held[1], lambda p: pictures.sharpen(p, for_cars), os.path.join(self.mods, "cars"))
            folder = os.path.join(self.mods, "cars", name)
            os.makedirs(folder, exist_ok=True)
            kmc.write(pack, os.path.join(folder, "car.new"))
            os.replace(os.path.join(folder, "car.new"), os.path.join(folder, "car.kmc"))
            self.note("car " + name)


def check(own):
    """Everything the setup runs can be imported, and the networks draw."""
    import bodies, cars, closed_cars, course_fixes, engines, extras, game_marks, pictures, secret_cars, sharpen  # noqa: E401, F401
    import numpy as np
    for name in ("convert", "glass", "visible", "moving", "light", "lamps", "panes", "night_sky", "balloon", "day_sky", "card", "rocks", "tours"):
        try:
            courses.step(name)        # with no words it only says how it is used
        except (SystemExit, IndexError):
            pass
    assert 1 <= workers() <= 8 and free_memory()
    for name in ("x4plus.onnx", "general-x4v3.onnx"):
        drawn, = network(os.path.join(own, "networks", name)).run(None, {"in": np.zeros((1, 3, 16, 16), np.float32)})
        assert drawn.shape == (1, 3, 64, 64)


def main():
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    Setup(*sys.argv[1:], lambda part, words: print(f"{part:6.1%} {words}", flush=True)).run()


if __name__ == "__main__":
    main()
