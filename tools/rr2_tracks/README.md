# RR2 tracks: the scenery tools

Python 3 with numpy (and OpenCV for `--sheet`). They work on the files of `mods/courses/<name>/`; none of the game's art is kept in the repository.

- `kcs.py` reads and writes `scene.kcs` (KCS1, `src/assets/mod_course.h`).
- `convert.py` makes a course's folder (`scene.kcs`, `course.pack`, `tunnels.txt`, `intro.txt`) out of a Ridge Racers 2 disc:

      python convert.py BOOT.BIN RRP.DAT <RR5 course pack of group 0> City <folder out>

  `rr2.py` reads the archive, the models and the pictures, `scene.py` makes the scenery, `road.py` the driving line, the walls, the tunnels and the intro's cameras. BOOT.BIN must be
  decrypted. The course pack is the unpacked one of the RR5 disc: its rows are the pattern for the parts RR2 has no match for. Moving objects (`props.kcs`, `anim.txt`) are not made.
  Checked against the courses ported before it: the same triangles and pictures, and the road within half a metre.
  `City_R` makes the course the other way round, as RR2 has it: its own signs and driving line, a folder of its own (`city_r`).
- `glass.py` marks a scene's window glass, so that it takes RR5's own window reflection:

      python glass.py <original scene.kcs> <folder out> --course helterskelter --sheet panes.png

  It writes a new `scene.kcs` and `glass.txt`; copy both into the course's folder. `COURSES` lists the glass of the 21 courses. A reversed course takes `<name>_r`. Always start from the scene as it was before marking.
- `tours.py` writes `mods/rr2_tours.txt`, RR2's World Tours (their courses, races and texts), out of the same disc:

      python tours.py BOOT.BIN RRP.DAT <game>/mods/rr2_tours.txt

  The game lists them after the four Grand Prix of EXTRA (`src/assets/rr2_tours.h`). `mods/options.txt`: `rr2_tours = on` opens them grade by grade, `open` opens them all, `off` hides them; the ones won
  are kept in `mods/rr2_tours_won.txt`. A tour whose course is not in `mods/courses` is left out. The races on Seaside Route 765 and Ridge City Highway are left out too: they are RR5's own Sunny Beach
  and Green Field.

## How RR5's glass works

The facade is drawn with alpha 0 on its panes. The same triangles are then drawn again with the course's reflection picture, a skyline, only where that alpha is below 0x80. A pane
of alpha 255 therefore never shows a reflection.

The reflection's coordinates are a cylinder round a point of the building (measured over the disc's courses; 99.9 % of the triangles agree). With y down and 16 units to the metre:

    u = atan2(x - px, z - pz) / 2pi + azimuth(outward wall normal) / 2pi - 0.25
    v = 1 + (y - py) / 1280

The point stands about 234 units above the building's foot. Each frame the game slides the reflection by the direction from the camera to that point, which is the parallax
(`src/render/frontend/detail/window_reflection.h`). `glassRedraw` in `src/assets/render_assets.cpp` makes the same coordinates for a range of flag 16, with the point of `glass.txt`.
