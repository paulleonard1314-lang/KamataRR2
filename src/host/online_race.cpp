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

constexpr std::uint32_t kLastSamplesTicks = 90;   // the other player has left: how long the samples sent before that may still be on their way

static_assert(online::kSampleBytes == sim::kPadSampleBytes);

online::Sample bytesOf(const sim::PadSample& pad) {
  online::Sample out{};
  sim::encodePadSample(pad, out);
  return out;
}

// What both PCs must have alike: the race and its cars. The sound, the views and what only they read are each PC's own.
std::uint32_t raceHash(const sim::SimState& state) {
  std::uint64_t h = core::fnv1a64(&state.race, sizeof state.race);
  h = core::fnv1a64(&state.cars, sizeof state.cars, h);
  h = core::fnv1a64(&state.raceLeft, sizeof state.raceLeft, h);
  return static_cast<std::uint32_t>(h ^ h >> 32);
}

// The cars as they stand: the two players by their places in the room, then the computer's by their order in the pool.
std::vector<std::int32_t> orderOf(const sim::SimState& state) {
  const std::size_t cars = std::min(static_cast<std::size_t>(std::max(state.race.carCount, 0)), state.cars.size());
  std::vector<std::pair<std::uint32_t, std::int32_t>> ranked;
  std::int32_t computers = 0;
  for (std::size_t i = 0; i < cars; ++i) {
    std::int32_t entrant = -1;
    for (std::int32_t player = 0; player < 2; ++player)
      if (const std::uint32_t ref = state.race.playerList[player]; ref != 0 && sim::poolIndexOfRef(ref) == i) entrant = player;
    ranked.emplace_back(state.cars[i].rank, entrant >= 0 ? entrant : 2 + computers++);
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
  online::room().beginRace(race.race, race.delay, bytesOf(idlePadSamples()[0]));
}

std::optional<TickResult> OnlineRace::step(RaceStage& stage, const ControlState& live, std::optional<core::LiveSoundSteps> steps) {
  online::Room& room = online::room();
  const auto tick = static_cast<std::uint32_t>(stage.ticks());
  room.offer(tick, bytesOf(controllerSamples(live)[0]));
  const std::optional<online::SamplePair> pair = room.samples(tick);
  if (!pair) {
    ++waited_;
    const std::optional<online::PlayerCard> other = room.other();
    over_ = room.state() != online::RoomState::Connected || !other || (other->left == race_ && waited_ > kLastSamplesTicks);
    return std::nullopt;
  }
  waited_ = 0;
  sim::PadSamples pads{};
  for (std::size_t player = 0; player < pads.size(); ++player)
    if (!sim::decodePadSample((*pair)[player], pads[player])) pads[player] = {};
  TickResult result = stage.tick(std::nullopt, sim::PauseChoice::None, steps, &pads);
  introOver_ = introOver_ || result.introEnded;
  if (tick != 0 && tick % online::kHashEvery == 0) room.raceWas(tick, raceHash(stage.observed().state()));
  if (room.parted()) {
    room.leave(online::RoomNotice::RacesParted);
    over_ = true;
  }
  return result;
}

void OnlineRace::end(const RaceStage& stage) {
  active_ = false;
  const bool finished = stage.observed().outcome() == sim::RaceOutcome::Finished || stage.observed().outcome() == sim::RaceOutcome::TimeUp;
  online::room().setResult({.race = race_, .finished = finished, .order = finished ? orderOf(stage.observed().state()) : std::vector<std::int32_t>{}});
  leaveOnlineRace();
}

void onlineRaceLoaded() {
  online::Room& room = online::room();
  online::PlayerCard card = room.mine();
  card.loaded = room.race().race;
  room.show(card);
}

bool onlineRaceReady() {
  online::Room& room = online::room();
  const std::uint16_t race = room.race().race;
  const std::optional<online::PlayerCard> other = room.other();
  return room.state() != online::RoomState::Connected || !other || other->loaded == race || other->left == race;
}

void leaveOnlineRace() {
  online::Room& room = online::room();
  online::PlayerCard card = room.mine();
  card.left = room.race().race;
  card.ready = false;
  room.show(card);
}

}  // namespace kamata::host
