#pragma once
// RR2 project: a mod course's rough ground on the controller. RR2's courses have cobbled streets, earth beside the road and slabs; the game's own rumble answers the suspension alone, and the road under
// the wheels is flat there, so nothing is felt. This asks for a light vibration of its own while the player's wheels are on such ground (`sim::Course::rough`, from the course's rough.txt): it grows with
// the speed and shivers with the distance driven, as stones pass under the wheels. It only reads the race: no word of the simulation, no replay and no hash changes. The game's own courses have no rough
// ground, so theirs is the game's rumble untouched.
#include <cstdint>

#include "host/rumble.h"
#include "sim/course_data.h"
#include "sim/pad_controls.h"
#include "sim/sim_state.h"

namespace kamata::host {

// The ground `across` metres beside node `node`'s line (`Car::lateral`'s measure).
sim::RoughGround roughGroundAt(const sim::Course& course, std::int32_t node, float across);

// What the ground under `car`'s left and right wheels asks of the motors: nothing on a smooth road, in the air or (almost) at a stand. `percent`: how strong (modRoadRumble).
RumbleLevels roadRumble(const sim::Car& car, const sim::Course& course, std::int32_t percent);

// `game`, what the race itself asks, with the first player's road added: the stronger of the two for the large motor, and the road's own level for the small one. As the game's rumble it is there only while
// the race is driven, and not for a player who turned the vibration off (`pad`) or has a digital pad.
RumbleLevels withRoad(RumbleLevels game, const sim::SimState& state, const sim::Course& course, const sim::PadSetup& pad, std::int32_t percent, std::size_t player = 0);   // `player`: whose controller this is (1 at the second PC of an online race)

}  // namespace kamata::host
