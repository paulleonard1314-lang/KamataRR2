"""Draws "km/h" for RRV's own gauges, in lettering near each one's "mph", as small as the game's sprites: src/assets/hud/kmh_labels.inc.

    python units.py <folder of the fonts> <kmh_labels.inc>

The fonts (all under the SIL Open Font License or the Apache License, from Fontsource): anton, barlow-500, barlow-condensed, kaushan-script, lora (medium italic), michroma-400, oxanium-500, permanent-marker,
saira-500, saira-600 and saira-semi-condensed."""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

FINE = 16
# The first HUD kind with the lettering; the font, the h's height, the word's width, its lean, how much bolder; and how far right of the end
# of the "mph" sprite the word ends, and how far under its foot it stands.
LABELS = [
    (0, "saira-semi-condensed", 11, 32, 0.0, 0.3, -8, -4),
    (3, "anton", 13, 31, 0.0, 0.0, -3, -4),
    (6, "saira-600", 8, 41, 0.3, 0.0, -4, -2),
    (9, "saira-600", 8, 38, 0.3, 0.0, -5, -1),
    (12, "kaushan-script", 9, 31, 0.0, 0.3, -6, -2),
    (15, "barlow-500", 11, 32, 0.2, 0.2, -6, -3),
    (18, "barlow-condensed", 9, 17, 0.0, 0.0, -2, -3),
    (19, "barlow-condensed", 13, 25, 0.35, 0.0, -1, -5),
    (20, "permanent-marker", 8, 24, 0.1, 0.0, -1, 0),
    (21, "lora", 11, 35, 0.0, 0.2, -3, -3),
    (22, "oxanium-500", 13, 34, 0.0, 0.4, -11, 0),
    (23, "saira-600", 7, 28, 0.25, 0.0, -26, -4),
    (27, "saira-semi-condensed", 8, 24, 0.0, 0.2, 0, -3),
]


def label(fonts, font, high, wide, lean, bold):
    probe = ImageFont.truetype(os.path.join(fonts, font + ".ttf"), 1000, layout_engine=ImageFont.Layout.BASIC)
    face = ImageFont.truetype(os.path.join(fonts, font + ".ttf"), round(high * FINE * 1000 / -probe.getbbox("h", anchor="ls")[1]), layout_engine=ImageFont.Layout.BASIC)
    pen = round(bold * FINE / 2)
    x0, y0, x1, y1 = face.getbbox("km/h", anchor="ls", stroke_width=pen)
    below = 2 * FINE                                                 # the bar of some fonts goes under the line
    im = Image.new("L", (x1 - x0, high * FINE + below))
    ImageDraw.Draw(im).text((-x0, high * FINE), "km/h", 255, face, anchor="ls", stroke_width=pen)
    reach = round(high * FINE * lean)
    im = im.resize((wide * FINE - reach, im.height), Image.BICUBIC)
    if reach:
        im = im.transform((im.width + reach, im.height), Image.AFFINE, (1, lean, -reach, 0, 1, 0), Image.BICUBIC)
    return im.resize((wide, high + 2), Image.BOX)


def main(fonts, out):
    lines = ["// Made by tools/rr2_gauges/units.py: \"km/h\" for the kinds of gauge, a digit a pixel, 0 clear to F full. A row is good for its kind and those up to the next row's.",
             "// {first kind, right, down (from the right bottom corner of the \"mph\" sprite to the word's), width, height, pixels}"]
    for first, font, high, wide, lean, bold, right, down in LABELS:
        im = label(fonts, font, high, wide, lean, bold)
        data = im.tobytes()
        rows = "".join("%X" % (v * 15 // 255) for v in data)
        lines.append(f"{{{first}, {right}, {down + 2}, {wide}, {high + 2},")
        lines += [f' "{rows[k:k + wide]}"' for k in range(0, len(rows), wide)]
        lines[-1] += "},"
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main(*sys.argv[1:])
