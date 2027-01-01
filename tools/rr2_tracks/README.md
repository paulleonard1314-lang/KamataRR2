# RR2 tracks: the scenery tools

Python 3 with numpy (OpenCV for `glass.py --sheet`, scipy for `visible.py`). They work on the files of `mods/courses/<name>/`; none of the game's art is kept in the repository.

- `kcs.py` reads and writes `scene.kcs` (KCS1, `src/assets/mod_course.h`).
- `convert.py` makes a course's folder (`scene.kcs`, `course.pack`, `tunnels.txt`, `intro.txt`) out of a Ridge Racers 2 disc:

      python convert.py BOOT.BIN RRP.DAT <RR5 course pack of group 0> City <folder out>

  `rr2.py` reads the archive, the models and the pictures, `scene.py` makes the scenery, `road.py` the driving line, the walls, the tunnels and the intro's cameras. BOOT.BIN must be
  decrypted. The course pack is the unpacked one of the RR5 disc: its rows are the pattern for the parts RR2 has no match for. The edge of the course is the wall one sees, as on RR5's own courses (lane points, widths and rooms alike): a car that
   touches it is thrown back at 8 m/s, so an edge short of the wall swings a drifting car round. Where a kerb with 2 m or more behind it (palms, lamps, a pavement) stands on RR2's own limit, the kerb is the edge. RR2 does not draw the backs of its walls and RR5 does: `far_sides` moves them out of the near sides' way, except where a kerb's or a parapet's top joins the two. A race-start shot from under the road is left out. In a tunnel of 40 nodes or more the nodes have the bit (30) that turns the cars' lamps on, as in RR5's own packs. The moving objects, the sky and the light are other tools' (below).
  `convert.py` measures the walls on all the scenery, also on what RR2 draws only from afar, which can stand inside the real wall and is then a wall nobody sees. Two places are known: the Extreme Oval
  (nodes 84 to 110, and 1158 to 1186 the other way round), whose rooms were put right by hand in its `course.pack`, and Lakeside Gate (1185 to 1210, and 1377 to 1395), as converted. After converting one again, look there.
  Checked against the courses ported before it: the same triangles and pictures, and the road within half a metre.
  `City_R` makes the course the other way round, as RR2 has it: its own signs and driving line, a folder of its own (`city_r`).
- `glass.py` marks a scene's window glass, so that it takes RR5's own window reflection:

      python glass.py <original scene.kcs> <folder out> --course helterskelter --sheet panes.png

  It writes a new `scene.kcs` and `glass.txt`; copy both into the course's folder. `COURSES` lists the glass of the 21 courses. A reversed course takes `<name>_r`. Always start from the scene as it was before marking.
- `visible.py` cuts the scenery into the pieces RR2 draws and drops, and lists what each stretch of the road sees, from RR2's own lists (it runs after `glass.py`):

      python visible.py BOOT.BIN RRP.DAT City_N <course folder> <folder out>

  It writes a new `scene.kcs` and `glass.txt`, and `seen.txt`. Without `seen.txt` the nearest 255 blocks are drawn, and the far road behind a hill shows in the sky.
- `moving.py` finds what moves: the pictures that slide (water, signs: `slide.txt`) and the objects (trains, aeroplanes, balloons, windmills, flags, screens, flashes: `props.kcs`, `anim.txt`). Each object's own speed on its path is the last number of its `mover` line. A part's solid triangles go apart from its translucent ones, or a fuselage with windows in its picture is seen from the inside.
  The place of RR2's flashes is the middle of the foot of their wall: half of them stood under the stand, over the road, before the height ran up from there.
  The scene must be the one the course is played with (it matches the sliding pictures to its ranges):

      python moving.py BOOT.BIN RRP.DAT City_N <course folder>

  Not made: the billboard trees, the blinking lamps, the birds, the cows and the fireworks.
- `light.py` makes the hour RR2 races the course at: its sky (`sky.kcs`: the dome, then what is blended over it), and its sun, ambient light and fog along the road (`light.txt`):

      python light.py BOOT.BIN RRP.DAT City_N <course folder>

  `painted` in `light.txt` is how much of the light painted into the scenery RT lighting keeps: a quarter by day, all of it by night.
  `overcast` (0 to 1, by hand; none: 0) is how much the clouds hide the sun with RT lighting: a weaker sun, more light from the sky, lighter shadows.
  `colours` is what the pictures and the painted light are times to come down to the RR5's levels; with it the game also calms the colours purer than the RR5's, the blue of the glass most (`takeRr5Colours`).

- `sharpen.py` makes the pictures four times RR2's size with a super-resolution network (Real-ESRGAN's x4plus, as ONNX), so that they stand beside the RR5's: the scenery's go to
  `textures.kcs`, the props' and the sky's are rewritten in place (run it after `light.py`):

      python sharpen.py x4plus.onnx general-x4v3.onnx <cache folder> <course folder>...
- `lamps.py` makes a night course's lamps (`lamps.txt`), after `light.py` and `moving.py`: RR2's own glows at the heads of its street lamps, which the game turns into the RR5's lamps (the halo, and with RT lighting the light
  around), the big wheel's lights, and a light with no halo (`panel`, its reach in metres at the end) for each picture that shines: the arrows, signs, screens, neon and shop windows at night, the tunnels' lamps by day too.
  Those pictures are listed in `shine.py` by their numbers in `scene.kcs`: run it again if those numbers or `props.kcs`'s parts change. Run it on every course:

      python lamps.py BOOT.BIN RRP.DAT City_N <course folder>
- `night_sky.py` repaints a night course's `sky.kcs`, after `sharpen.py`: near black, a deep green glow over the horizon, as in Ridge Racer Type 4. Edge of the Earth (both ways round) has it in place
  of RR2's purple:

      python night_sky.py <course folder>
- `rough.py` lists where the road is cobbled, earth or slabs, for the controller's rumble (`rough.txt`; `src/host/road_rumble.h`). It writes no other file:

      python rough.py <course folder>...

  `COURSES` names the pictures. `mods/options.txt`: `road_rumble = off`, or how strong in percent (100 when unsaid, up to 200).
- `untile.py` lists the pictures whose repeats show (grass, earth, rock, walls, tunnel walls), for the game to break them up (`untile.txt`; `sampleSurface` in `src/render/execute/shaders/scene.hlsl`).
  The game parts the surface into patches by a slow noise of the place in the world, reads the picture in each from another place of it, and lays a slow light and shade over them. It writes no other file,
  and a reversed course takes the base course's:

      python untile.py <course folder>...

  `COURSES` names the pictures and how each may be moved: joints, bricks and tiles are not, or by whole panels alone. Without the file the course is drawn as before.
- `rocks.py` (with `rocks.cpp`, which it compiles) gives the cliffs a natural relief: RR2's are a few flat faces, which show as triangles and cubes. It cuts the faces of the rock pictures into small ones,
  rounds their edges and pushes them in and out by a noise of the place in the world. What the rock stands against, the road's sides, the tunnels and the replay's cameras keep their places; the trees on it
  go with it. Then it looks from all along the road for sky that shows through where it did not, and puts the rock back there. The pictures, the blocks and the order of the ranges stay, so the other files go on
  fitting. Run it last of what changes `scene.kcs`, on a scene it has not done yet (it leaves `rocks.txt`), before `card.py`:

      python rocks.py <course folder>...

  `COURSES` names the pictures. To make it again, start from the scene as it was.
- `tours.py` writes `mods/rr2_tours.txt`, RR2's World Tours (their courses, races and texts), out of the same disc:

      python tours.py BOOT.BIN RRP.DAT <game>/mods/rr2_tours.txt

  The game lists the 20 of RR2's classes 1 to 3 after the Grand Prix of STANDARD and the other 36 after the four of EXTRA, each for that class's cars (`src/assets/rr2_tours.h`): RR2 has each car in one of the classes 1 to 3 and again three above it, and those are the STANDARD and the EXTRA car here. `mods/options.txt`: `rr2_tours = on` opens the first of each list, then each by the win of the one before it, `open` opens them all, `off` hides them; the ones won
  are kept in `mods/rr2_tours_won.txt`, or, for a career begun since each has its own, in `mods/careers/<id>/rr2_tours_won.txt`, beside its cars' `progress.txt`. A tour whose course is not in `mods/courses` is left out. The races on Seaside Route 765 and Ridge City Highway are on RR5's own Sunny Beach and
  Green Field, the same roads (the `game` lines); a game from before those lines leaves their tours out.
- `panes.py` keeps the reflection to the panes: `glass.py` marks a facade by its colours, and by night a whole facade is as dark as its glass. `PANES` gives each facade the rectangles of its
  windows, lit and dark, as RR5's own pictures have them; walls, frames and signs get none. Run after `sharpen.py`, once or more, the courses before their reversed ones:

      python panes.py <course folder>...
- `sounds.py` lists which moving objects are heard (`sounds.txt`), after `moving.py`: the helicopters, the aeroplanes and the trains, with RR5's own positional sounds of its helicopter, aeroplanes and
  monorail (`src/sim/mod_scenery_sound.h`):

      python sounds.py BOOT.BIN RRP.DAT City_N <course folder>
- `fog.py` gives the course RR5's haze, which ends some 620 m away by day and 900 m by night, in the colour that the course's own sky has over the horizon: blue under a blue sky, orange at dusk, near
  black at night, and less of it inside the tunnels. RR2's own ended at 1,300 m or more and was hardly seen. The game keeps a quarter of what is farther still (`FogFacts::leastSeen`).
  After `light.py` and `night_sky.py`:

      python fog.py <course folder>...
- `balloon.py` lights the hot air balloon of Brightest Nite and Shooting Hoops from inside, with a coloured flame (after `moving.py`):

      python balloon.py <course folder>...
- `day_sky.py` repaints the `sky.kcs` of the courses that came from Rage Racer as a Mediterranean sky at RR2's own hour (Overpass City midday, Lakeside Gate late afternoon, Mythical Coast sunset),
  with the sun where `light.txt` has it, and gives `light.txt` the haze's fog and brighter scenery. The clouds are those of RR2's own Overpass City sky, so keep that file. The Extreme Oval keeps its own
  overcast picture, without the green and the seam. The last step for the sky, after `fog.py`; it
  changes `light.txt` each time, so run it once on what `light.py` made:

      python day_sky.py <RR2's own sky.kcs of Overpass City> <course folder>...

- `apart.py` parts the faces that lie back to back in one plane (a footbridge's deck and its underside), which flicker through each other as RR5 draws both sides:

      python apart.py <course folder>...

- `pops.py` (with `pops.cpp`, which it compiles) settles `seen.txt` so that far scenery neither comes nor goes against the sky in plain sight, nor hangs there. After `visible.py`, before `replay.py`:

      python pops.py BOOT.BIN RRP.DAT OverPassCity_N <course folder>

- `replay.py` writes `replay.txt`, the cameras of the game's Replay, from RR2's own trackside cameras (the course's `Replay` file). Where a hill or a building stands between a camera and the
  car, the next camera takes over, or a shot that rides with the car. After the scene is made; without the file the Replay follows the car from behind:

      python replay.py BOOT.BIN RRP.DAT City_N <course folder>

- `card.py` makes the flight over the course on the card before a race (`card.bin`): the scenery as flat orange faces, the road's line, the START/GOAL and sector marks. It runs on the finished scene:

      python card.py <a course card of the RR5 disc, unpacked> <course folder>...

- `photo.py` makes the picture behind the course on a tour's page (`photo.bin`). `view` writes the race-start shot of the place chosen for each course; the picture of a race with it goes to `pack`:

      python photo.py view <course folder> > intro.txt
      python photo.py pack <picture> <course folder>

  A course without `card.bin` keeps its map on the card, one without `photo.bin` a plain backdrop. The road drawn over the picture is made by the game, from `course.pack`.

## How RR5's glass works

The facade is drawn with alpha 0 on its panes. The same triangles are then drawn again with the course's reflection picture, a skyline, only where that alpha is below 0x80. A pane
of alpha 255 therefore never shows a reflection.

The reflection's coordinates are a cylinder round a point of the building (measured over the disc's courses; 99.9 % of the triangles agree). With y down and 16 units to the metre:

    u = atan2(x - px, z - pz) / 2pi + azimuth(outward wall normal) / 2pi - 0.25
    v = 1 + (y - py) / 1280

The point stands about 234 units above the building's foot. Each frame the game slides the reflection by the direction from the camera to that point, which is the parallax
(`src/render/frontend/detail/window_reflection.h`). `glassRedraw` in `src/assets/render_assets.cpp` makes the same coordinates for a range of flag 16, with the point of `glass.txt`.

## RR2's colours

The GE doubles the colour of what RR2 draws (TEXFUNC with the colour doubled), so a vertex colour of 128 is the picture as it is: the scenes hold `colour * 2 / 255`, and the alpha over 255.
Scenes made before this was found are half as bright as they should be.
