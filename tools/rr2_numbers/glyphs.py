"""Writes src/assets/car_number_glyphs.h: the digits of Anton (SIL OFL 1.1), their curves as short lines, scaled to RR2's digits.

    python glyphs.py anton-latin-400-normal.woff2 ../../src/assets/car_number_glyphs.h      (fonttools, brotli)
"""
import sys

from fontTools.pens.basePen import decomposeQuadraticSegment
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont

HEIGHT = 1000
WIDTHS = (540, 365, 550, 573, 610, 580, 573, 520, 573, 540)  # the widths of RR2's digits, 0 to 9, for that height
STEPS = 6  # the lines of a curve

HEAD = '''#pragma once
// The digits written on the mod cars' number plates (assets/car_number.h): the outlines of Anton's 0 to 9 (Copyright 2020 The Anton Project Authors, SIL Open Font License 1.1;
// third_party/PROVENANCE.md), their curves as short lines, scaled to a height of 1000 and to the widths of the digits RR2 paints. Made by tools/rr2_numbers/glyphs.py.
#include <array>
#include <cstdint>
#include <span>

namespace kamata::assets {

struct NumberPoint { std::int16_t x, y; };   // y down
struct NumberGlyph {
  std::int16_t width;
  std::array<std::span<const NumberPoint>, 3> contours;
};

'''


def contours(font, digit):
    glyphs = font.getGlyphSet()
    pen = DecomposingRecordingPen(glyphs)
    glyphs[font.getBestCmap()[ord(str(digit))]].draw(pen)
    out = []
    for op, args in pen.value:
        if op == 'moveTo':
            out.append([args[0]])
        elif op == 'lineTo':
            out[-1].append(args[0])
        elif op == 'qCurveTo':
            for control, end in decomposeQuadraticSegment(args):
                start = out[-1][-1]
                for i in range(1, STEPS + 1):
                    t = i / STEPS
                    out[-1].append(tuple((1 - t) ** 2 * start[k] + 2 * t * (1 - t) * control[k] + t * t * end[k] for k in (0, 1)))
    return out


def main():
    font = TTFont(sys.argv[1])
    text, table = [HEAD], []
    for digit, width in enumerate(WIDTHS):
        shapes = contours(font, digit)
        xs = [x for c in shapes for x, _ in c]
        ys = [y for c in shapes for _, y in c]
        names = []
        for i, shape in enumerate(shapes):
            points = []
            for x, y in shape:
                p = (round((x - min(xs)) * width / (max(xs) - min(xs))), round((max(ys) - y) * HEIGHT / (max(ys) - min(ys))))
                if not points or p != points[-1]:
                    points.append(p)
            if points[0] == points[-1]:
                points.pop()
            names.append(f'kDigit{digit}Contour{i}')
            cells = [f'{{{x}, {y}}}' for x, y in points]
            rows = ''.join('    ' + ', '.join(cells[j:j + 14]) + ',\n' for j in range(0, len(cells), 14))
            text.append(f'inline constexpr NumberPoint {names[-1]}[] = {{\n{rows}}};\n')
        table.append(f'    {{{width}, {{{", ".join(names)}}}}},\n')
    text.append('\ninline constexpr NumberGlyph kNumberGlyphs[10] = {\n' + ''.join(table) + '};\n\n}  // namespace kamata::assets\n')
    with open(sys.argv[2], 'w', newline='\n') as out:
        out.write(''.join(text))


if __name__ == '__main__':
    main()
