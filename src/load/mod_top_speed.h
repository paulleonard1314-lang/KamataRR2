#pragma once
// RR2 project: the top speeds the menus show for the mod cars. A mod car drives as a car of the game with numbers of its own (assets/mod_handling.h), and its data page used to show those of its base row,
// another car's. The page starts from the game's figure for the car it drives as; this says by how much the mod car is the faster.
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/status.h"
#include "load/entry_reader.h"
#include "sim/car_resistance.h"
#include "sim/engine_data_record.h"

namespace kamata::load {

// The speed (metres a second) at which, on the flat and with no one ahead, the engine's pull in its best gear is what the air and the road take, or its red line is reached.
float topSpeedOf(const sim::EngineData& engine, const sim::DragConstants& drag);

// Works out `ModCarPack::topSpeedShare` of every mod car (assets::setModTopSpeedShare), from the players' specifications on the disc.
core::Status measureModTopSpeeds(const assets::ExecutableImage& image, const assets::LoaderRelease& release, const EntryReader& readEntry);

}  // namespace kamata::load
