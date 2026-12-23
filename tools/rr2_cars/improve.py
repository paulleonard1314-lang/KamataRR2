"""python improve.py x4plus.onnx <cache folder> <original car.kmc> <car.kmc to write>"""
import sys

import kmc
import pictures
import refine

if __name__ == '__main__':
    network, cache, source, target = sys.argv[1:]
    kmc.write(pictures.sharpen(refine.refine(kmc.read(source)), pictures.Sharpener(network, cache)), target)
