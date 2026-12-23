# The RR2 cars' menu engines

Blender scripts that make the engines the car select and the turntable show for the Ridge Racers 2 cars (`mods/engine_models/<car>_<generation>.kem`; format: `src/assets/mod_engine_model.h`).
A car names its engine in its `car.txt`: `engine_model = fiera_0`. They follow Ridge Racer V's own engines: size, axes, one block type, strength of the studio reflection by part, painted wear in the picture.

- `engines.py`: the eighteen engines of the nine cars (two generations), and six of the secret cars (`hijack`, `wild_gang`, `angelus`, `crinale`, `ecureuil` for both kids, `pac_man`; the Yamasa Raggio has `raggio_1`). `blocks.py`: their pieces and lettering. `kit.py`: the primitives. `mats.py`: the materials.
- `bake.py`: one 1024 x 1024 picture for the whole engine, and the KEM1 file. `preview.py`: pictures of a finished file.

Run (Python with `bpy`, `numpy` and `Pillow`):

    python3 engines.py fiera_0 fiera_1     # out/fiera_0.kem and out/fiera_0.blend; no name: all of them
    python3 preview.py fiera_0             # out/fiera_0_a.jpg and out/fiera_0_b.jpg

The `art` folder (or the folder `RR2_ENGINE_ART` names) is not in the repository. It holds
`fonts/` (Audiowide, Cinzel, Exo2, Michroma, Orbitron, RacingSansOne and Yellowtail, `.ttf`, from Google Fonts),
`logo_AGE.png`, `logo_ASSOLUTO.png` and `logo_GNADE.png` (the mod's `mods/logos`), and
`rr5/used0.png`, `used1.png`, `used3.png` and `used5.png` (the pictures of the game's menu engines 0, 1, 3 and 5, lifted from the player's own disc by `assets::liftMenuEngine`: the makers' lettering is cut from them).
