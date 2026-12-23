"""Writes mods/rr2_tours.txt (src/assets/rr2_tours.h): the World Tours of a Ridge Racers 2 disc, with their courses, races and texts.

Usage: python tours.py <BOOT.BIN> <RRP.DAT> <file out>
"""
import argparse
import re
import struct

import rr2

GRADES = [16, 32, 48, 56]            # the last tour of BASIC, PRO, EX and MAX
NOT_TOURS = {"? ? ?", "min. tour"}   # lines among the tours' names, and
NO_TOUR = "This tour is unavailable."   # among their descriptions, that belong to no tour
NAMES, TEXTS = ("Initiation", "Deus"), ("The World Tour begins", "The final MAX tour")   # the first and the last of each run
TIME_OF_DAY = {"OutOfBlue": 1, "HeavenAndHell": 1, "MythicalCoast": 1, "Long": 1, "Novice": 1,   # the RR5 time nearest the course's light: 1 evening,
               "BrightestNite": 2, "EdgeOfTheEarth": 2, "City": 2, "Town": 2, "ShootingHoops": 2}                                             # 2 night; the others are raced by day
RR5_COURSES = {"Short": 0, "Long": 1}   # RR5's own Sunny Beach and Green Field again (the same road and heights, the same way round): raced on RR5's, by its number
FEET = 3.28084
SPECIAL = 7   # from this class on a car is one of RR2's special ones: its tour is a duel with it, and gives it to the winner
GAME_CARS = {"angelus_x": "angelus"}   # RR2's special cars that are RR5's own, the same model: RR5's drives the duel, and is still won as in RR5, not by the tour
GIVEN = re.compile(r" [^.!?]*\bwill be yours\b[^.!?]*[.!?]")   # the sentence of a tour's text that promises its car
SIGNS = {1: " ", 10: " ", 0x40: "!", 0x41: '"', 0x45: "&", 0x46: "'", 0x47: "(", 0x48: ")", 0x4B: ",", 0x4C: "-", 0x4D: ".", 0x4F: ":", 0x54: "?"}


def table(data):
    """The rows of a DB file, by name: each a dictionary by column."""
    columns, count, types, offsets, names, row_names = struct.unpack_from("<6I", data)
    words = lambda at, n: struct.unpack_from("<%dI" % n, data, at)
    text = lambda at: data[at:data.index(b"\0", at)].decode("latin1")
    form = {1: "B", 2: "H"}
    held = []
    for kind, at in zip(words(types, columns), words(offsets, columns)):
        values = struct.unpack_from("<%d%s" % (count, form.get(kind, "I")), data, at)
        held.append([text(v) for v in values] if kind == 5 else values)
    keys = [text(at) for at in words(names, columns)]
    return {text(at): dict(zip(keys, row)) for at, row in zip(words(row_names, count), zip(*held))}


def letter(code):
    if 2 <= code <= 0x1B:
        return chr(code - 2 + ord("A"))
    if 0x1C <= code <= 0x35:
        return chr(code - 0x1C + ord("a"))
    if 0x36 <= code <= 0x3F:
        return chr(code - 0x36 + ord("0"))
    return SIGNS.get(code, " " if code > 0xFF else "")


def texts(data):
    """The strings of a message list, in order."""
    out, line = [], []
    for (code,) in struct.iter_unpack("<H", data[:len(data) & ~1]):
        if code:
            line.append(letter(code))
        elif line:
            out.append(re.sub(" +", " ", "".join(line)).strip())
            line = []
    return out


def run(strings, first, last):
    start = next(i for i, s in enumerate(strings) if s.startswith(first))
    end = next(i for i, s in enumerate(strings) if i > start and s.startswith(last))
    return [s for s in strings[start:end + 1] if s and s not in NOT_TOURS and s != NO_TOUR]


def folder(course):
    return course[:-2].lower() + ("_r" if course.endswith("_R") else "")


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("boot", "dat", "out"):
        a.add_argument(name)
    a = a.parse_args()
    archive = rr2.Archive(a.boot, a.dat)
    files = archive.files("DB")
    strings = texts(archive.files("MsgListEN")["Text"])
    names, about = run(strings, *NAMES), run(strings, *TEXTS)
    tours = {}
    for name, row in table(files["Race"]).items():
        if name.startswith("wt_"):
            tours.setdefault(row["TourNum"], []).append(row)
    if not len(names) == len(about) == len(tours) == GRADES[-1]:
        raise SystemExit(f"{len(tours)} tours, {len(names)} names and {len(about)} texts: {GRADES[-1]} of each were expected")

    lines = ["; The World Tours of Ridge Racers 2 (tools/rr2_tracks/tours.py)", "; course <folder> <feet> <0 day, 1 evening, 2 night> <music> <name>",
             "; game <the name of a RR5 course in the races below> <its number> <1 reversed> <0 day, 1 evening, 2 night> <music>"]
    for course, row in table(files["Course"]).items():
        if course[:-2] in RR5_COURSES:
            lines.append("game %s %d %d %d rr2_%02d" % (folder(course), RR5_COURSES[course[:-2]], course.endswith("_R"), TIME_OF_DAY.get(course[:-2], 0), row["Bgm"] - 1))
        elif not course.startswith("Test"):
            lines.append("course %s %d %d rr2_%02d %s" % (folder(course), round(row["SelectLength"] * FEET), TIME_OF_DAY.get(course[:-2], 0), row["Bgm"] - 1, row["CourseName"]))
    lines += ["; tour <0 BASIC, 1 PRO, 2 EX, 3 MAX> <class of its machines> <name>", "; race <folder> <laps> <last place that passes> <rivals>", "; duel <the car, a folder of mods/cars, that the tour's one rival drives and its winner is given; or one of RR5's own: spectra, crinale, rumeur, angelus, which the tour does not give>"]
    prizes = {row["SelectNum"]: car for car, row in table(files["Car"]).items() if row["Class"] >= SPECIAL}
    raced = 0
    for number, races in sorted(tours.items()):
        races.sort(key=lambda r: r["TourSubNum"])
        raced += len(races)
        duel = {prizes.get(r["Prize"]) for r in races if r["CCar_Num"] == 1} - {None}
        text = GIVEN.sub("", about[number - 1]) if duel & GAME_CARS.keys() else about[number - 1]
        lines += ["tour %d %d %s" % (sum(number > last for last in GRADES), races[0]["MyCar_Level"], names[number - 1]), "text " + text]
        lines += ["duel " + GAME_CARS.get(car, car) for car in duel]
        lines += ["race %s %d %d %d" % (folder(r["CourseNumber"]), r["Laps"], r["QualifyPos"], r["CCar_Num"]) for r in races]
    with open(a.out, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{len(tours)} tours, {raced} races")


if __name__ == "__main__":
    main()
