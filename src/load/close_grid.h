#pragma once
// RR2 project: a start grid with the cars closer together than the course's own (25 to 35 m from one to the next), so that a race of more cars starts on the same stretch of road.
#include <cstdint>

#include "sim/start_grid_record.h"

namespace kamata::load {

// The grid of `slots` cars (at most the pool's), `gap` metres from one to the next, on the road between the course's first slot and its last, which the last car keeps. The cars stand left and right in
// turn, on the same two lines as the course's. A gap too wide for that stretch is narrowed to fit it.
[[nodiscard]] sim::StartGrid closeGrid(const sim::StartGrid& course, std::int32_t slots, float gap);

}  // namespace kamata::load
