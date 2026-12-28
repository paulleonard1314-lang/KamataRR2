#include "host/near_cars.h"

#include <algorithm>
#include <cstdlib>

#include "sim/cars_by_ref.h"
#include "sim/race_flow_stage.h"
#include "sim/rules_view.h"

namespace kamata::host {

namespace {

constexpr std::int64_t kTicksPerSecond = 60, kMillisecondsPerSecond = 1000;

// The pool's index of a list's car; the pool's size for none.
std::size_t poolIndexOf(const sim::SimState& state, std::uint32_t ref) { return ref == 0 ? state.cars.size() : std::min<std::size_t>(sim::poolIndexOfRef(ref), state.cars.size()); }

}  // namespace

void NearCars::record(const sim::SimState& state) {
  if (ticks_ % kSampleTicks == 0) {
    if (keys_.empty()) keys_.assign(static_cast<std::size_t>(kSamples) * sim::kMaxRaceCars, 0);
    const std::size_t row = static_cast<std::size_t>(ticks_ / kSampleTicks % kSamples) * sim::kMaxRaceCars;
    for (std::size_t car = 0; car < std::min<std::size_t>(state.cars.size(), sim::kMaxRaceCars); ++car) keys_[row + car] = static_cast<std::int32_t>(state.cars[car].trackKey);
  }
  ++ticks_;
}

std::int32_t NearCars::since(const sim::SimState& state, std::size_t ahead, std::int32_t key) const {
  if (ticks_ == 0) return -1;
  const std::uint32_t now = ticks_ - 1, last = now / kSampleTicks;
  const std::uint32_t held = std::min(last + 1, kSamples);
  std::int64_t laterKey = static_cast<std::int32_t>(state.cars[ahead].trackKey), laterTick = now;
  if (laterKey <= key) return 0;   // side by side
  for (std::uint32_t back = 0; back < held; ++back) {
    const std::uint32_t number = last - back;
    const std::int64_t at = sample(ahead, number), tick = static_cast<std::int64_t>(number) * kSampleTicks;
    if (at <= key) {
      const std::int64_t span = laterKey - at, part = key - at;   // (over 0: the later key is past `key`)
      const std::int64_t agoTimesSpan = (now - tick) * span - (laterTick - tick) * part;
      return static_cast<std::int32_t>(agoTimesSpan * kMillisecondsPerSecond / (span * kTicksPerSecond));
    }
    laterKey = at;
    laterTick = tick;
  }
  return -1;
}

void NearCars::step(const sim::SimState& state, std::array<view::HudNearFacts, view::kNearDrivers>& out, view::HudClassFacts& ownClass) {
  const sim::Race& race = state.race;
  if (list_.on && sim::raceIsPaused(race)) return;
  const std::array<view::HudNearFacts, view::kNearDrivers> before = out;
  out = {};
  ownClass = {};
  const std::size_t player = poolIndexOf(state, race.playerList[0]);
  if (!list_.on || player == state.cars.size() || race.gameMode < sim::kModeCountdown || race.gameMode >= sim::kModeFinished) {
    ticks_ = 0;   // a race that starts again has its own record
    return;
  }
  record(state);

  const auto rankOf = [&](std::size_t car) { return static_cast<std::int32_t>(state.cars[car].rank); };
  const std::int32_t own = rankOf(player);
  const std::int32_t computers = std::min<std::int32_t>(race.computerCount, static_cast<std::int32_t>(std::size(race.computerList)));
  const auto put = [&](std::size_t place, std::int32_t driver, std::size_t car) {
    view::HudNearFacts& row = out[place];
    row.driver = driver;
    row.place = rankOf(car) + 1;
    if (before[place].driver == driver && ticks_ % kShownTicks != 0) {
      row.gap = before[place].gap;
      return;
    }
    const bool leads = rankOf(car) < own;
    row.gap = leads ? since(state, car, static_cast<std::int32_t>(state.cars[player].trackKey)) : since(state, player, static_cast<std::int32_t>(state.cars[car].trackKey));
  };
  if (list_.classed) {
    ownClass = {1, 1};
    for (std::int32_t k = 0; k < computers; ++k) {
      const std::size_t car = poolIndexOf(state, race.computerList[static_cast<std::size_t>(k)]);
      if (car == state.cars.size() || list_.otherClass[static_cast<std::size_t>(k)]) continue;
      ++ownClass.cars;
      if (rankOf(car) < own) ++ownClass.place;
    }
  }
  bool mateListed = false;
  for (std::int32_t k = 0; k < computers; ++k) {
    const std::size_t car = poolIndexOf(state, race.computerList[static_cast<std::size_t>(k)]);
    if (car == state.cars.size()) continue;
    const std::int32_t away = rankOf(car) - own;   // under 0: ahead
    if (away == 0 || away < -view::kNearAhead || away > view::kNearBehind) continue;
    put(static_cast<std::size_t>(away < 0 ? view::kNearAhead + away : view::kNearAhead + away - 1), k, car);
    mateListed = mateListed || k == list_.mate;
  }
  if (mateListed || list_.mate < 0 || list_.mate >= computers) return;
  if (const std::size_t car = poolIndexOf(state, race.computerList[static_cast<std::size_t>(list_.mate)]); car != state.cars.size()) put(view::kNearMate, list_.mate, car);
}

}  // namespace kamata::host
