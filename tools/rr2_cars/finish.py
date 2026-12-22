"""The last steps for the Himmel EO, the Esperanza and the Fatalita, whose lamps RR2 only paints on: the head lamps' cover, the tail lamps' depth, the fitted gap.

    python finish.py <car.kmc made by improve.py> <the S car's> <car.kmc to write> <the car's name, as eo_0_r>"""
import sys
import numpy as np
import kmc
import depth
import lens
import seals


def gather(pack, family):
    """The Esperanza keeps a piece of its tail lamps' reflectors among the window glass: back to the shell with it"""
    if 'cover' not in depth.CARS[family]:
        return pack
    box = (.879, .27, .912, .385)   # the opaque amber; what is left of it there is the lamp's own red cover
    parts = {(p['ws'], p['index']): p for p in pack['parts']}
    shell, cabin = parts[(0, 0)], parts[(0, 1)]
    kept, ranges, taken = [], [], []
    for first, count, picture, kind in cabin['r']:
        start = len(kept)
        for f in range(first, first + count, 3):
            v = cabin['v'][cabin['i'][f:f + 3]]
            m = v['uv'].mean(0)
            if kind == 3 and v['p'][:, 2].max() < 5 and pack['pics'][picture][0].shape == pack['pics'][1][0].shape and (m > box[:2]).all() and (m < box[2:]).all():
                taken.append(v)
            else:
                kept += cabin['i'][f:f + 3].tolist()
        if len(kept) > start:
            ranges.append((start, len(kept) - start, picture, kind))
    if not taken:
        return pack
    n = 3 * len(taken)
    whole = dict(shell, v=np.concatenate([shell['v'], *taken]), i=np.concatenate([shell['i'], np.arange(n, dtype='<u4') + len(shell['v'])]), r=shell['r'] + [(len(shell['i']), n, 1, 0)])
    rest = dict(cabin, i=np.array(kept, '<u4'), r=ranges)
    return dict(pack, parts=[whole if p is shell else rest if p is cabin else p for p in pack['parts']])


def finish(pack, pattern, car):
    family = car.split('_')[0]
    pack, pattern = gather(pack, family), gather(pattern, family)
    if family in seals.DEEP:
        pack = lens.cover(pack)
    pack, *told = depth.sink(pack, pattern, car)
    if family != 'fatalita':   # its lamps end in a black frame of their own
        pack, lines = seals.seal(pack, pattern, car)
        told.append(lines)
    return pack, told


if __name__ == '__main__':
    result, told = finish(kmc.read(sys.argv[1]), kmc.read(sys.argv[2]), sys.argv[4])
    print(*told)
    kmc.write(result, sys.argv[3])
