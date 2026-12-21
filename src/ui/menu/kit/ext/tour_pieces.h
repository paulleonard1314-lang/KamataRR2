#pragma once
// RR2 project: what the Grand Prix's pages show of an RR2 tour (assets/rr2_tours.h) in place of the game's own pictures: its name for the title plate ("<sponsor> GrandPrix"), its caption for the class line, and the
// map of its race's course, which the game has no picture of.
#include <cstddef>
#include <cstdint>

#include "assets/rr2_tours.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// "BASIC tour / 3 rounds / class 1" as a text of the frame.
std::uint32_t tourCaption(MenuKit& kit, const assets::Rr2Tour& tour);
// The tour's name, centred, its row `y` the title plate's.
void tourTitle(MenuKit& kit, Site site, const assets::Rr2Tour& tour, int y, std::uint32_t colour);

struct OutlinePlace {
  float x = 320.0f, y = 204.0f, half = 108.0f;   // the map's middle and half its side
};
// The first `shown` stretches of the course's road from above (a stretch a point: `Rr2TourCourse::outline`), and a mark at the start line.
void courseOutline(MenuKit& kit, Site site, const assets::Rr2TourCourse& course, const OutlinePlace& place, std::size_t shown, std::uint32_t colour);

}  // namespace kamata::ui::menu::kit::ext
