"""The whole way of a car: RR2's disc and the patch (cars.py), then the rounder bodies and sharper pictures (tools/rr2_cars), as the installed packs were made.

`whole(name, archive, patches, sharpened)` gives the finished pack; `sharpened(pack)` is `pictures.sharpen` with its network."""
import os
import sys

sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rr2_cars")]
import cars  # noqa: E402
import finish  # noqa: E402
import model  # noqa: E402
import refine  # noqa: E402
import swing  # noqa: E402

LAMPS = ("eo", "esperanza", "fatalita")               # painted on the bodywork: finish.py makes lamps of them, by the S car's
POP_UP = ("raggio_0", "fatalita_0", "fatalita_1")     # swing.py opens them as far as RR2 does


def whole(name, archive, patches, sharpened):
    def improved(car):
        files = archive.files(car + "_S")
        return sharpened(refine.refine(cars.apply(model.Car(files), patches[car]))), files
    pack, files = improved(name)
    if name.split("_")[0] in LAMPS:
        plain = name[:-1] + "s"
        pack, _ = finish.finish(pack, pack if name == plain else improved(plain)[0], name)
    if name[:-2] in POP_UP:
        swing.swing(pack, files["Mdl"])
    return pack
