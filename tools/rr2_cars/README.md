# RR2 cars: rounder bodies and wheels, sharper pictures

Python 3 with numpy, scipy, OpenCV and onnxruntime (onnx for `network.py`). They work on `mods/cars/<name>/car.kmc`; none of the game's art is kept in the repository.

    python network.py RealESRGAN_x4plus.pth x4plus.onnx
    python improve.py x4plus.onnx <cache folder> <original car.kmc> <new car.kmc>
    python check.py <original car.kmc> <new car.kmc>
    python view.py both.png <original car.kmc> <new car.kmc>

Always start from the original pack: a pack made by `improve.py` must not go through it again.

- `refine.py` curves the near shell and the near wheels. Lamps, lenses, glass, exhaust tips, tow hooks and cut-out pictures keep their triangles bit for bit; thin plates (wings) stay flat.
- `pictures.py` doubles the pictures. Around texels that are not opaque, and for every alpha, it is only the linear filter. The last picture (glass, lamps, wipers) is left alone.
- `in_pieces.py` runs that network with a quarter of the memory and the same result, from the two files `python network.py RealESRGAN_x4plus.pth x4plus.onnx x4plus-end.onnx` writes; the disc's setup uses it.
- `check.py` fails if any of that changed, or if a hole or a lost lamp pixel shows from 16 sides. It draws with `view.py`, which needs `g++ -O2 -shared -fPIC -o ras.so ras.cpp`.

The Himmel EO, the Fatalita and the Esperanza have their tail lamps painted on the bodywork's own surface. After `improve.py` and `check.py`, `finish.py` makes lamps of them:

    python finish.py <new car.kmc> <the S car's new car.kmc> <car.kmc to write> eo_0_r

- `lamps.py` finds the lamps from the glows that lie on them. The S car's paint is the plainest, so its lamps are used for the R and the Z too.
- `depth.py` sinks the tail lamps and their glow behind a clear cover, with dark sides (`deep` sets how far). They are drawn without the paint's reflection; the cover has the glass's.
- `lens.py` adds the cover the Esperanza's head lamps lack.
- `seals.py` lays a thin dark gap round the lamps and windows of the Himmel and the Esperanza. `WIDE` and `DEPTH` set how much it shows.
- What they add comes last in the pack, with pictures of its own. `check.py` is for the pack before `finish.py`.

RR2's Raggio and Fatalita have pop-up lamps. The packs opened them by the Solare's 35 degrees; RR2 opens them by 19 and 22, an angle each model carries. `swing.py` writes it into the hinges' scale:

    python swing.py <car.kmc> <the car's Mdl.bin from RR2> <car.kmc to write>

Shut, RR2's lids lie under the hood: by 2 cm at the Fatalita's front edge. `lids.py` turns them up until they are flush, and takes the same angle off the swing, so that open lamps stand where they did:

    python lids.py <car.kmc> <car.kmc to write>

Then, on every car, `glows.py` gives back to the lamps the light the first conversion had left among the trim and the paint, where it is always drawn (the red wedge on the Abeille's tail lamps; from afar, the Bisonte 1, the Himmel and the Esperanza 1 R too). Only the kind of those triangles changes, and `check.py` would report that. It says `nothing to move`, and writes no file, for the other cars:

    python glows.py <car.kmc> <car.kmc to write>

Then, on every car, `recess.py` (needs shapely) sets the tail lamps into the body as RRV does: each lamp lies 1 to 2 cm behind the shell, with dark sides and the shade of the edge on it, and a lens stands 5 mm out of the body. RRV's own measure is .15 to .33 units (16 to a metre). Run it once:

    python recess.py <car.kmc> <car.kmc to write> <the car's name, as raggio_0_r>

The whole order is improve, check, finish (Himmel, Fatalita, Esperanza), swing and lids (Raggio 0, Fatalita, Yamasa Raggio), glows, recess, soften, cover (Raggio EXTRA). RR2's own pictures and their order do not change; the new ones come last. The secret cars go the same way; of them `recess.py` cuts only the Angelus's, the Crinale's and the Yamasa Raggio's lamps, as the others' stand on the body or lie deep in it already.

`lantern.py` draws the inside of three of these lamps anew for `recess.py`: the Prophetie's, which RR2 has in few, scattered colours, the Himmel's, as light diodes, unlit and lit, and the Fiera's red bars, which lie behind one lens on each side as the FIARO's do. Nothing in it comes from the game but the lamps' places in the cars' pictures.

Last, on every car, `soften.py` brings the pictures to the sharpness of RRV's own cars, which carry half the texels ours do: a blur of .5 cm on the body, .35 on the lamps, .25 on the wheels. The pictures' sizes, the alphas and the meshes stay as they are. Run it once (a second run blurs again):

    python soften.py <car.kmc> <car.kmc to write>

`cover.py` then gives the Raggio EXTRA (`raggio_1_*`) the glass engine cover, the engine and the bay of the STANDARD in the same paint, in place of RR2's closed sheet of carbon. Both cars must be finished:

    python cover.py <car.kmc of raggio_1_x> <car.kmc of raggio_0_x> <car.kmc to write>
