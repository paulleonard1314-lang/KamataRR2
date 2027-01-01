# Ridge Racers 2, out of the player's own disc

These tools remake what the mod takes from Ridge Racers 2 from the player's own copy, the European UMD (UCES-00422, v1.00), byte for byte as the mod has it. Neither the game's files nor
its art are in this repository. What the disc does not have (our own changes) is in the patch files `make` writes; they are not in this repository either.

Python 3 with numpy and Pillow; the cars' last step also needs what `tools/rr2_cars` does. Each file made is checked against its SHA-256, and a wrong one stops the tool.

- `extras.py`: the four makers' logos and the 42 songs.

      python extras.py apply <PSP_GAME folder> <patch file> <mods folder out>

- `engines.py`: the engine sounds out of the disc alone, tuned as RR2 plays them. No patch; it says how RR2 plays an engine.

      python engines.py <PSP_GAME folder> <mods folder out>

- `cars.py`: the 54 cars and the 7 secret ones as they were before `tools/rr2_cars` worked on them.

      python cars.py apply BOOT.BIN RRP.DAT <patch folder> <folder out>

- `secret_cars.py`: RR2's secret cars but the Angelus (RR5's own stands in the World Tour's duel), which had no pack before: it makes one out of the disc's model alone, and `cars.py make` takes it from there as any other car.

      python secret_cars.py BOOT.BIN RRP.DAT <folder out>

- `bodies.py`: those cars through the steps of `tools/rr2_cars`, as the mod has them. Shape, measures and corners are checked against their SHA-256; the pictures a network draws are not.
- `courses.py`: the 38 courses, by the steps of `tools/rr2_tracks` and a small patch each: the scene, the road, the lists, the background picture.
- `closed_cars.py`: the WILD GANG with its engine under a lid (ours, begun from the secret one), its body without prints (`clean.kmb`) and the marks traced from the games' art, all out of the secret car's finished pack and a patch, `own.r2b`.
- `course_fixes.py`: what was put right in the courses after `courses.py`'s patches were made, in `courses.r2b`: the game that is set up already gets it too.
- `model.py`: RR2's models and pictures. `discs.py`: the files of an ISO, a CSO or a PSP_GAME folder, and of the unpacked Ridge Racer V disc.
- `steady.py`: the same numbers on every processor and system, bit by bit, without which no patch would fit. The workflow compares `steady.txt` with what Windows gives.

`make` is the maker's side of `extras.py`, `cars.py`, `bodies.py` and `courses.py` (in that order for the cars): it writes the patches out of an installed mods folder, and checks that each file comes back.

## The setup

A game that an older setup finished gets only what is new, in a few seconds and without the disc: `RELEASE` in `install.py`, which the workflow writes into `rr2_setup/version.txt`, goes up when the setup makes something more.

`install.py` does all of it into a game's `mods` folder, on as many processors as half of the free memory allows, and draws the larger pictures with the networks (Real-ESRGAN x4plus and general-x4v3): on the graphics card through DirectML where
there is one, else on the processor. It can be stopped, and goes on where it was. `window.py` is its window. `.github/workflows/rr2-setup.yml` makes `rr2_setup.exe` of it.

The game (`src/host/live/rr2_setup_launch.cpp`) runs `rr2_setup\rr2_setup.exe <game folder> <disc folder>` at a start while `mods/rr2_ready.txt` is not there or has a lower number than `rr2_setup/version.txt`. A release holds:

    kamata.exe and what comes with it
    mods/          our own files: cars.txt, cars/<car>/car.txt, engine_models, stickers, rr2_gauges (tools/rr2_gauges), number_plates.txt, options.txt, music.txt, logos/TEAM_CAREER.kma, logos/FREE_RACE.kma (tools/team_career/mode_icons.py)
    rr2_setup/     the workflow's folder, and patch/ (*.r2p, *.r2c, own.r2b, courses.r2b, own_textures.txt)
