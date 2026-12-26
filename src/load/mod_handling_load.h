#pragma once
// RR2 project: puts the mod cars' own handling (assets/mod_handling.h) on the players' specifications of a race.
#include "assets/executable_image.h"
#include "assets/mod_car.h"
#include "assets/mod_handling.h"
#include "core/status.h"
#include "load/entry_reader.h"
#include "load/grid_order.h"
#include "load/race_selection.h"
#include "load/specification_load.h"
#include "sim/sim_data.h"

namespace kamata::load {

// `handling`'s numbers on the specification of its class.
void applyModHandling(const assets::ModHandling& handling, Specification& specification);

// Puts the drivetrain of the car `donor` is the specification of in `car`: its engine and gearbox (a mod pack's `power` with them), the wheels it drives and most of the difference in weight, which the steering feels: a light car with a big engine answers later, so it does not beat
// the car the engine was made for in everything. The brakes stay the
// car's, and so does its dashboard: the needle reaches the dial's own red line at the new engine's. The packs are the two cars' (none for a car of the game).
void swapEngine(const assets::ModCarPack* carPack, const Specification& donor, const assets::ModCarPack* donorPack, Specification& car);

// Each player's mod car that has a handling of its own drives as the specification of that handling's class, in the player's variant, with its numbers; the bodies are then made again
// from the specifications, on the car models `data` holds. A player's car with another's engine (`PlayerMenu::engine`) has it put in before its
// tuning. Nothing changes for the other players' cars, for the computer cars, or with options.txt's `rr2_handling = off`.
core::Status placeModHandlings(const assets::ExecutableImage& image, const RaceSelection& selection, const GridEntries& entries, const EntryReader& readEntry, sim::SimData& data);

}  // namespace kamata::load
