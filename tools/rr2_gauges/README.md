# The RR2 cars' gauges

Ridge Racer 2's nine cars (two generations each) and its secret cars have gauges of their own, pictures of 128 x 128 pixels on the PSP. Here they are drawn again as shapes, eight times larger, then brought to the resolution of RRV's own gauges (`ACROSS` and `DOWN` of `make.py`), and the game puts the pieces where RR2 does.

    python make.py <mods folder> [body ...]        (Python 3 with Pillow)

writes `rr2_gauges/<body>.krg` (`fiera_0`, `fiera_1`, ..., `hijack`, ...). It reads nothing but the fonts here, so the same files come out on every computer. The files are not for the repository.

- `gauges.py`: the gauges. A unit is a pixel of the PSP's picture. The places of the digits, the gears, the lamp and the needles, and the needles' angles, are those of RR2's table (`0x1f527c` of its `BOOT.BIN`, 0xF4 bytes a gauge).
- `secret.py`: those of the secret cars, one each (`hijack`, `wild_gang`, `crinale`, `angelus_kid`, `crinale_kid`, `pac_man`, `yamasa_raggio`; the Angelus is RR5's own).
- `draw.py`: shapes to smooth pictures.
- `make.py`: the file: `KRG1`, the numbers of `Rr2Gauge` (`src/assets/hud/rr2_gauge.h`), then the pictures (face by day, face with the lights on, the small pieces, and the bars by day and with the lights on of a gauge that has them), each its width, its height and its runs of pixels. Any gauge may end with `WARN` and one picture more: from the red line on it blinks in place of the lamp, over the whole scale of a gauge with bars, or over the face and under the digits, the gear and the needle of one with a needle (a game from before it does not read it and lights the lamp).

What differs from RR2 on purpose:

- A needle or a row of bars always agrees with the scale drawn on the face (RR2's own are up to 300 rpm off on some faces).
- The race has no boost to show, so the boost needle follows the revs (`src/render/hud/rr2_gauge_layer.cpp`).

The fonts are under the SIL Open Font License (`fonts/OFL-*.txt`).
