# RR2 cars: rounder bodies and wheels, sharper pictures

Python 3 with numpy, scipy, OpenCV and onnxruntime (onnx for `network.py`). They work on `mods/cars/<name>/car.kmc`; none of the game's art is kept in the repository.

    python network.py RealESRGAN_x4plus.pth x4plus.onnx
    python improve.py x4plus.onnx <cache folder> <original car.kmc> <new car.kmc>
    python check.py <original car.kmc> <new car.kmc>
    python view.py both.png <original car.kmc> <new car.kmc>

Always start from the original pack: a pack made by `improve.py` must not go through it again.

- `refine.py` curves the near shell and the near wheels. Lamps, lenses, glass, exhaust tips, tow hooks and cut-out pictures keep their triangles bit for bit; thin plates (wings) stay flat.
- `pictures.py` doubles the pictures. Around texels that are not opaque, and for every alpha, it is only the linear filter. The last picture (glass, lamps, wipers) is left alone.
- `check.py` fails if any of that changed, or if a hole or a lost lamp pixel shows from 16 sides. It draws with `view.py`, which needs `g++ -O2 -shared -fPIC -o ras.so ras.cpp`.
