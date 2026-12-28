#pragma once
// RR2 project (ours, not the game's): the team career's list of the drivers near the player's car, under the left panels: the two ahead, the two behind, and the team's second car, in green, wherever it is.
// A row is a lap row of the original with a name in it: its bar and dark band, the place in the labels' yellow, the driver's surname in the signs' name font, and the time between the two cars in the lap times'
// digits. In a race of two classes the player's own row stands between them, with the class and the place in it, and the drivers of the other class are grey. A driver who has a rivalry with the player has a longer band with the rivalry's word at its end.
#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud {

// Appends the list of `hud.nearby`, whose names are `art.drivers`; nothing in a race without it.
void layoutNearDrivers(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);

}  // namespace kamata::render::hud
