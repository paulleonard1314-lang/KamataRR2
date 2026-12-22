# Ridge Racers 2, out of the player's own disc

These tools remake what the mod takes from Ridge Racers 2 from the player's own copy, the European UMD (UCES-00422, v1.00), byte for byte as the mod has it. Neither the game's files nor
its art are in this repository. What the disc does not have (our own changes) is in the patch files `make` writes; they are not in this repository either.

Python 3 with numpy and Pillow; the cars' last step also needs what `tools/rr2_cars` does. Each file made is checked against its SHA-256, and a wrong one stops the tool.

- `extras.py`: the engine sounds, the four makers' logos, the instruments and the 42 songs.

      python extras.py apply <PSP_GAME folder> <patch file> <mods folder out>

- `cars.py`: the 54 cars as they were before `tools/rr2_cars` worked on them.

      python cars.py apply BOOT.BIN RRP.DAT <patch folder> <folder out>

- `bodies.py`: those cars through the steps of `tools/rr2_cars`, as the mod has them.
- `model.py`: RR2's models and pictures.

`make` is the maker's side of `extras.py` and `cars.py`: it writes the patches out of an installed mods folder, and checks that each file comes back.

The courses are `tools/rr2_tracks`'s.
