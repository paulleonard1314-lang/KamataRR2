// RR2 project: the light trails of a mod car, on its own tail lamps.
#pragma once

#include <vector>

#include "assets/geometry/car_model.h"

namespace kamata::assets {

// The trail records of a mod car whose body is `body`, built on the base model `baseTrails` belongs to. As the game's own cars have them (docs/behaviour/render-trails.md 1.4): three ribbons for each lamp, which share a bright
// end at the lamp's middle and are black at the other, towards its inner edge, its outer edge and under it. (These are also where the ray-traced rear lights are: render/frontend/rt_lights.) The lamps are found in the body's own
// ranges of the tail block (type 11): up to two on each side of the car, and one in the middle, which takes the centre brake lamp's channel where the base has one.
// The head lamps' records (channel 0) stay as the base has them. A body with no tail lamp keeps every record of the base.
std::vector<geometry::TrailRecord> modTrails(const std::vector<geometry::TrailRecord>& baseTrails, const std::vector<geometry::CarPart>& body);

}  // namespace kamata::assets
