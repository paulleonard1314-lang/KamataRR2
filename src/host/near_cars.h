#pragma once
// RR2 project (ours, not the game's): which cars are near the player's in the race, and by how much time, for the HUD's list of the team career (`view::HudFacts::nearby`).
//
// A gap is the time between the two cars at one point of the road: how long ago the car ahead was where the car behind is now. So each car's place along the course (`Car::trackKey`, which grows over the laps)
// is kept for the last minute. Until the car behind has come to where the other one's record starts (the first moments after the grid) the gap is not known. It only reads the race: nothing here goes back to it.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sim/sim_state.h"
#include "view/view_facts.h"

namespace kamata::host {

// Whether a race has the list, and its computer car (from 0) that is the player's team's second one, which is always in it; -1: none.
struct NearList {
  bool on = false;
  std::int32_t mate = -1;
  bool classed = false;   // the grid has two classes: the player's place in its own is told too
  std::array<bool, sim::kMaxRaceCars> otherClass{};   // of the computer cars
};

class NearCars {
 public:
  NearCars() = default;
  explicit NearCars(const NearList& list) : list_(list) {}

  // The tick's list into `out`. A car that takes a place of the list is there at once; the gaps change `kShownTicks` apart, so that they can be read. The list stands still in the pause and is empty but for the race's
  // start and its laps.
  void step(const sim::SimState& state, std::array<view::HudNearFacts, view::kNearDrivers>& out, view::HudClassFacts& ownClass);

 private:
  static constexpr std::uint32_t kSampleTicks = 6, kSamples = 600, kShownTicks = 15;   // a tenth of a second, a minute, a quarter of a second

  void record(const sim::SimState& state);
  // Milliseconds since the car `ahead` of the pool was at the place `key`; -1: not known.
  std::int32_t since(const sim::SimState& state, std::size_t ahead, std::int32_t key) const;
  std::int32_t sample(std::size_t car, std::uint32_t number) const { return keys_[static_cast<std::size_t>(number % kSamples) * sim::kMaxRaceCars + car]; }

  NearList list_;
  std::vector<std::int32_t> keys_;   // `kSamples` rows of a key for each car of the pool, a ring
  std::uint32_t ticks_ = 0;          // of the race that were recorded
};

}  // namespace kamata::host
