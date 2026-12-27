#include "host/online_race.h"

#include <algorithm>
#include <vector>

#include "core/hash.h"
#include "host/controller_sample.h"
#include "online/room.h"
#include "sim/cars_by_ref.h"
#include "sim/pad_sample.h"
#include "sim/race_outcome.h"

namespace kamata::host {

namespace {

static_assert(online::kSampleBytes == sim::kPadSampleBytes);

online::Sample bytesOf(const sim::PadSample& pad) {
  online::Sample out{};
  sim::encodePadSample(pad, out);
  return out;
}

// What the PCs must have alike: the race and its cars. The sound, the views and what only they read are each PC's own.
std::uint32_t raceHash(const sim::SimState& state) {
  std::uint64_t h = core::fnv1a64(&state.race, sizeof state.race);
  h = core::fnv1a64(&state.cars, sizeof state.cars, h);
  h = core::fnv1a64(&state.raceLeft, sizeof state.raceLeft, h);
  return static_cast<std::uint32_t>(h ^ h >> 32);
}

// The cars as they stand: the players by their seats in the room, then the computer's by their order in the pool.
std::vector<std::int32_t> orderOf(const sim::SimState& state, const std::vector<int>& seats) {
  const std::size_t cars = std::min(static_cast<std::size_t>(std::max(state.race.carCount, 0)), state.cars.size());
  std::vector<std::pair<std::uint32_t, std::int32_t>> ranked;
  std::int32_t computers = 0;
  for (std::size_t i = 0; i < cars; ++i) {
    std::int32_t entrant = -1;
    for (std::size_t player = 0; player < seats.size(); ++player)
      if (const std::uint32_t ref = state.race.playerList[player]; ref != 0 && sim::poolIndexOfRef(ref) == i) entrant = seats[player];
    ranked.emplace_back(state.cars[i].rank, entrant >= 0 ? entrant : online::kFirstComputer + computers++);
  }
  std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<std::int32_t> order;
  for (const auto& [rank, entrant] : ranked) order.push_back(entrant);
  return order;
}

}  // namespace

void OnlineRace::begin(const RaceStage& stage) {
  *this = OnlineRace{};
  active_ = stage.source().start().selection.onlinePlayer >= 0;
  if (!active_) return;
  const online::RaceCard race = online::room().race();
  race_ = race.race;
  seats_ = online::seatsOf(race.seats);
}

std::optional<TickResult> OnlineRace::step(RaceStage& stage, const ControlState& live, std::optional<core::LiveSoundSteps> steps) {
  online::Room& room = online::room();
  const auto tick = static_cast<std::uint32_t>(stage.ticks());
  room.offer(tick, bytesOf(controllerSamples(live)[0]));
  const std::optional<online::TickSamples> samples = room.samples(tick, bytesOf(idlePadSamples()[0]));
  if (!samples) {
    ++waited_;
    over_ = room.state() == online::RoomState::Closed;
    return std::nullopt;
  }
  waited_ = 0;
  OnlinePads pads;
  std::size_t here = 0;
  for (std::size_t player = 0; player < seats_.size() && player < pads.pads.size(); ++player) {
    if (online::hasSeat(samples->gone, seats_[player])) {
      pads.gone |= 1u << player;
      continue;
    }
    ++here;
    if (!sim::decodePadSample(samples->samples[static_cast<std::size_t>(seats_[player])], pads.pads[player])) pads.pads[player] = {};
  }
  if (here < 2) {   // nobody is left to race against, or with
    over_ = true;
    return std::nullopt;
  }
  TickResult result = stage.tick(std::nullopt, sim::PauseChoice::None, steps, &pads);
  introOver_ = introOver_ || result.introEnded;
  if (tick != 0 && tick % online::kHashEvery == 0) room.raceWas(tick, raceHash(stage.observed().state()));
  return result;
}

void OnlineRace::end(const RaceStage& stage) {
  active_ = false;
  const bool finished = stage.observed().outcome() == sim::RaceOutcome::Finished || stage.observed().outcome() == sim::RaceOutcome::TimeUp;
  online::room().setResult({.race = race_, .finished = finished, .order = finished ? orderOf(stage.observed().state(), seats_) : std::vector<std::int32_t>{}});
  leaveOnlineRace();
}

void onlineRaceLoaded() {
  online::Room& room = online::room();
  online::PlayerCard card = room.mine();
  card.loaded = room.race().race;
  room.show(card);
}

bool onlineRaceReady() {
  const online::Room& room = online::room();
  if (room.state() != online::RoomState::Connected) return true;
  const online::RaceCard race = room.race();
  for (const int seat : online::seatsOf(race.seats & room.present())) {
    const std::optional<online::PlayerCard> card = room.card(seat);
    if (card && card->loaded != race.race && card->left != race.race) return false;
  }
  return true;
}

void leaveOnlineRace() {
  online::Room& room = online::room();
  online::PlayerCard card = room.mine();
  card.left = room.race().race;
  card.ready = false;
  room.show(card);
  room.endRace();
}

}  // namespace kamata::host
