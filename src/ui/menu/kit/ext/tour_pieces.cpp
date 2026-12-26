#include "ui/menu/kit/ext/tour_pieces.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "core/convert.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext {

namespace {
constexpr std::uint32_t kTitleFont = 2, kMarkRect = 0x1D6ABD0;
constexpr int kMark = 7;                             // the start line's mark, a side
constexpr std::uint32_t kSpecialMachines = 7;        // RR2's special class (Rr2Tour::level)
}  // namespace

std::uint32_t tourCaption(MenuKit& kit, const assets::Rr2Tour& tour) {
  if (!tour.caption.empty()) return runtimeText(kit.context().frame, tour.caption);
  if (!tour.series.empty()) return runtimeText(kit.context().frame, tour.series + " / " + std::to_string(tour.races.size()) + (tour.races.size() == 1 ? " round" : " rounds"));
  const std::string machines = tour.level < static_cast<std::int32_t>(kSpecialMachines) ? "class " + std::to_string(tour.level) : "special class";
  return runtimeText(kit.context().frame, std::string(assets::rr2TourGradeName(tour.grade)) + " tour / " + std::to_string(tour.races.size()) + (tour.races.size() == 1 ? " round / " : " rounds / ") + machines);
}

void tourTitle(MenuKit& kit, Site site, const assets::Rr2Tour& tour, int y, std::uint32_t colour) {
  const std::uint32_t name = runtimeText(kit.context().frame, tour.name);
  kit.text(site, kTitleFont, 0x140 - kit.textWidth(site, kTitleFont, name) / 2, y, name, colour);
}

void courseOutline(MenuKit& kit, Site site, const assets::Rr2TourCourse& course, const OutlinePlace& place, std::size_t shown, std::uint32_t colour) {
  const auto& road = course.outline;
  if (road.size() < 3) return;
  const auto x = [&](std::size_t i) { return core::softFloatToInt32(place.x + road[i % road.size()][0] * place.half); };
  const auto y = [&](std::size_t i) { return core::softFloatToInt32(place.y + road[i % road.size()][1] * place.half); };
  for (std::size_t i = 0; i < std::min(shown, road.size()); ++i) {
    const int x0 = x(i), y0 = y(i), x1 = x(i + 1), y1 = y(i + 1);
    const bool flat = std::abs(x1 - x0) > std::abs(y1 - y0);   // the lines are one pixel thick: a second one beside each, on the side its slope leaves open
    gradientLine(kit, site, x0, y0, x1, y1, colour, colour, 0xFFFFFF);
    gradientLine(kit, site, x0 + (flat ? 0 : 1), y0 + (flat ? 1 : 0), x1 + (flat ? 0 : 1), y1 + (flat ? 1 : 0), colour, colour, 0xFFFFFF);
  }
  kit.fill(site, kMarkRect, x(0) - kMark / 2, y(0) - kMark / 2, kMark, kMark, colour, 0xFFFFFF, 1);
}

}  // namespace kamata::ui::menu::kit::ext
