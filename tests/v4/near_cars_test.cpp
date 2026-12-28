// The cars near the player's (src/host/near_cars.h): who is in the list, the second car's own place, and the time between two cars at one point of the road.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "check.h"
#include "host/near_cars.h"
#include "sim/race_flow_stage.h"

using namespace kamata;

int g_failures = 0;

namespace {

using List = std::array<view::HudNearFacts, view::kNearDrivers>;
constexpr int kCars = 8;   // the player's is the first of the pool
constexpr std::int32_t kSpeed = 50;   // of the road's units a tick, every car's

std::unique_ptr<sim::SimState> makeRace() {
  auto state = std::make_unique<sim::SimState>();
  std::memset(static_cast<void*>(state.get()), 0, sizeof(sim::SimState));
  state->race.carCount = kCars;
  state->race.gameMode = sim::kModeStart;
  state->race.playerList[0] = 1;
  state->race.computerCount = kCars - 1;
  for (int k = 0; k < kCars - 1; ++k) state->race.computerList[static_cast<std::size_t>(k)] = static_cast<std::uint32_t>(k + 2);
  return state;
}

// Car `car` is `rank` (from 0) and `behind` units behind the first after `tick` ticks of driving.
void drive(sim::SimState& state, int car, int rank, std::int32_t behind, std::int32_t tick) {
  sim::Car& at = state.cars[static_cast<std::size_t>(car)];
  at.rank = static_cast<decltype(at.rank)>(rank);
  at.trackKey = static_cast<decltype(at.trackKey)>(100000 + kSpeed * tick - behind);
}

// The player is `playerRank`; the computer cars have the other places in the list's order, 3,000 units (one second) apart.
void driveAll(sim::SimState& state, int playerRank, std::int32_t tick) {
  drive(state, 0, playerRank, 3000 * playerRank, tick);
  for (int k = 0; k < kCars - 1; ++k) {
    const int rank = k < playerRank ? k : k + 1;
    drive(state, k + 1, rank, 3000 * rank, tick);
  }
}

bool about(std::int32_t gap, std::int32_t milliseconds) { return std::abs(gap - milliseconds) <= 20; }

void theTwoAheadAndTheTwoBehind() {
  auto state = makeRace();
  host::NearCars cars(host::NearList{true, 6});
  List list{};
  view::HudClassFacts own{};
  driveAll(*state, 3, 0);
  cars.step(*state, list, own);
  CHECK(list[0].driver == 1 && list[1].driver == 2 && list[2].driver == 3 && list[3].driver == 4 && list[4].driver == 6);
  CHECK(list[0].place == 2 && list[1].place == 3 && list[2].place == 5 && list[3].place == 6 && list[4].place == 8);
  CHECK(list[0].gap == -1 && list[2].gap == -1);   // nobody has been where the car behind is
  for (std::int32_t tick = 1; tick <= 400; ++tick) {
    driveAll(*state, 3, tick);
    cars.step(*state, list, own);
  }
  CHECK(about(list[0].gap, 2000) && about(list[1].gap, 1000) && about(list[2].gap, 1000) && about(list[3].gap, 2000) && about(list[4].gap, 4000));
  const List before = list;
  state->race.padsHeld = 1;   // the pause
  driveAll(*state, 0, 500);
  cars.step(*state, list, own);
  CHECK(list[0].driver == before[0].driver && list[0].gap == before[0].gap);
}

void theEndsOfTheField() {
  auto state = makeRace();
  host::NearCars cars(host::NearList{true, 1});
  List list{};
  view::HudClassFacts own{};
  driveAll(*state, 0, 0);
  cars.step(*state, list, own);
  CHECK(list[0].driver == -1 && list[1].driver == -1 && list[2].driver == 0 && list[3].driver == 1 && list[4].driver == -1);   // the second car is near: it has no row of its own
  driveAll(*state, kCars - 1, 1);
  cars.step(*state, list, own);
  CHECK(list[0].driver == 5 && list[1].driver == 6 && list[2].driver == -1 && list[3].driver == -1 && list[4].driver == 1);
}

void onlyWhileTheRaceRuns() {
  auto state = makeRace();
  driveAll(*state, 3, 0);
  List list{};
  view::HudClassFacts own{};
  host::NearCars none;
  none.step(*state, list, own);
  CHECK(list[0].driver == -1);
  host::NearCars cars(host::NearList{true, -1});
  cars.step(*state, list, own);
  CHECK(list[0].driver == 1 && list[4].driver == -1);
  state->race.gameMode = sim::kModeFinished;
  cars.step(*state, list, own);
  CHECK(list[0].driver == -1 && list[1].driver == -1);
}

void thePlaceInTheClass() {
  auto state = makeRace();
  List list{};
  view::HudClassFacts own{};
  host::NearList classed{true, -1, true};
  classed.otherClass[0] = classed.otherClass[1] = classed.otherClass[4] = true;   // two ahead of the player, one behind
  driveAll(*state, 3, 0);
  host::NearCars(classed).step(*state, list, own);
  CHECK(own.place == 2 && own.cars == 5);
  host::NearCars(host::NearList{true, -1}).step(*state, list, own);   // a race of one class
  CHECK(own.place == 0 && own.cars == 0);
}

}  // namespace

int main() {
  thePlaceInTheClass();
  theTwoAheadAndTheTwoBehind();
  theEndsOfTheField();
  onlyWhileTheRaceRuns();
  if (g_failures == 0) std::printf("near cars tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
