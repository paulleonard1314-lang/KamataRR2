"""What was put right in the RR2 courses after the patches of courses.py were made: small files of a course's folder (course.pack, anim.txt), each as its difference from the file as it was.
It needs no disc, so a game that was set up before gets it too; a new one has the files of before for a moment, and then these.

    python course_fixes.py make <courses as they were> <the changed files, <course>/<file>> <patch file>     (the maker's side: checks that everything comes back)
    python course_fixes.py apply <courses> <patch file>                                                      (the player's side)

A file that is neither as it was nor as it should be is the player's own, and stays."""
import glob
import hashlib
import json
import lzma
import os
import sys

import bsdiff4

PATCH = "courses.r2b"


def read(path):
    with open(path, "rb") as f:
        return f.read()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def make(before, changed, path):
    head, bodies = {}, []
    for f in sorted(glob.glob(os.path.join(changed, "*", "*"))):
        name = "/".join(f.replace(os.sep, "/").split("/")[-2:])
        was, now = read(os.path.join(before, name)), read(f)
        if was == now:
            continue
        bodies.append(bsdiff4.diff(was, now))
        assert bsdiff4.patch(was, bodies[-1]) == now, name
        head[name] = [len(bodies[-1]), digest(was), digest(now)]
    words = json.dumps(head).encode()
    with lzma.open(path, "wb") as f:
        f.write(len(words).to_bytes(4, "little") + words + b"".join(bodies))
    print(len(head), "files,", os.path.getsize(path), "bytes")


def apply(courses, path):
    """How many files it changed."""
    with lzma.open(path) as f:
        whole = f.read()
    at, count = 4 + int.from_bytes(whole[:4], "little"), 0
    for name, (length, before, after) in json.loads(whole[4:at]).items():
        body, to = whole[at:at + length], os.path.join(courses, name)
        at += length
        was = read(to) if os.path.exists(to) else b""
        if digest(was) != before:
            if digest(was) != after:
                print(f"{name}: not as the setup made it; left as it is", file=sys.stderr)
            continue
        now = bsdiff4.patch(was, body)
        if digest(now) != after:
            raise ValueError(f"{name}: not as it should be")
        with open(to + ".new", "wb") as f:
            f.write(now)
        os.replace(to + ".new", to)
        count += 1
    return count


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5) or sys.argv[1] != {5: "make", 4: "apply"}[len(sys.argv)]:
        raise SystemExit(__doc__)
    print((make if sys.argv[1] == "make" else apply)(*sys.argv[2:]) or "")
