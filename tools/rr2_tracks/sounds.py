"""Lists which moving objects of a course are heard (sounds.txt), after moving.py: python sounds.py BOOT.BIN RRP.DAT City_N <course folder>

RR2's courses have helicopters, aeroplanes and trains but no sound of their own for them; RR5 has one for each (its helicopter, its aeroplanes, its monorail), heard from where the object is. A line
of sounds.txt gives a kind (`helicopter`, `aeroplane`, `train`) and the number of the object's path in anim.txt. The kinds are told by the names of RR2's models. Airships, balloons and boats stay
silent, as nothing of RR5's is theirs. The file may be edited by hand."""
import os
import sys

import moving
import rr2

KINDS = {"helicopter": ("heri", "heli"), "aeroplane": ("cessna", "curtiss", "jet"), "train": ("mono", "train")}


def kind_of(model):
    model = model.lower()
    return next((kind for kind, words in KINDS.items() if any(w in model for w in words)), None)


def main(boot, dat, course, folder):
    with open(os.path.join(folder, "anim.txt"), encoding="utf-8") as f:
        ridden = {int(line.split()[1]) for line in f if line.startswith("mover ")}
    files = rr2.Archive(boot, dat).files(f"Course{course}")
    parts, heard = rr2.parts(files["MapClip"]), {}
    for kind, words, _ in moving.events(files["Event"]):
        if kind not in (moving.PATH, moving.PATH_WITH_ROTOR) or not 0 <= words[7] < len(parts):
            continue
        path = words[9 if words[1] & 4 else 8]
        model = parts[words[7]].name
        if path in ridden and "kage" not in model and kind_of(model):   # (kage: a helicopter's shadow)
            heard[path] = kind_of(model)
    out = os.path.join(folder, "sounds.txt")
    if heard:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(f"; RR2 {course}: what is heard of the moving objects (tools/rr2_tracks/sounds.py): the kind, the path's number in anim.txt\n")
            f.writelines(f"{kind} {path}\n" for path, kind in sorted(heard.items()))
    elif os.path.exists(out):
        os.remove(out)
    print(f"{course}: " + (", ".join(f"{path} {kind}" for path, kind in sorted(heard.items())) or "none"))


if __name__ == "__main__":
    main(*sys.argv[1:5])
