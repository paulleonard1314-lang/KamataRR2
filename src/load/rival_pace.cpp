#include "load/rival_pace.h"

#include <algorithm>

namespace kamata::load {

float rivalPaceOf(std::string_view course) {
  const auto at = std::find_if(kRivalPaces.begin(), kRivalPaces.end(), [&](const RivalPace& row) { return row.course == course; });
  return at != kRivalPaces.end() ? at->pace : 1.0f;
}

float racePaceOf(const RaceSelection& selection, std::string_view course) { return selection.mode == core::RaceMode::GrandPrix && selection.computerCars > 1 ? rivalPaceOf(course) : 1.0f; }

}  // namespace kamata::load
