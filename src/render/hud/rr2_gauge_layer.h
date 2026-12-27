#pragma once
// RR2 project: an RR2 car's gauge (assets/hud/rr2_gauge.h) over the HUD's layer, in the bottom right corner of a layer `width` wide. Nothing for a car without one or for the two-player race.
// `raceTicks` is the race's own clock (`view::ViewFacts::raceTicks`), which what blinks goes by: it counts from the countdown on and stands still with the race.
#include <cstdint>

#include "assets/hud/hud_art.h"
#include "render/frontend/layer2d.h"
#include "view/view_facts.h"

namespace kamata::render::hud {

void appendRr2Gauge(Layer2d& layer, const assets::HudArt& art, const view::HudFacts& hud, float width, std::uint32_t raceTicks = 0);

}  // namespace kamata::render::hud
