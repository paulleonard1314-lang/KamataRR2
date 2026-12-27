#include "host/race_load.h"

#include "assets/mod_car.h"

#include <string>
#include <utility>

#include "core/race_mode.h"
#include "host/flow_music.h"
#include "load/car_sound_records.h"
#include "load/disc_game.h"
#include "load/grid_order.h"
#include "sim/car_sound_identity.h"
#include "sim/race_music_ids.h"

namespace kamata::host {

std::uint32_t soundLoadFrameWord(const RaceStart& start, core::RaceMode mode) {
  const std::uint32_t lead = mode == core::RaceMode::Demo ? kDemoLoadLeadFrames : kRaceLoadLeadFrames;
  return start.frameWordStart + 1 - lead;
}

std::uint32_t libraryRandomAtStart(const RaceStart& start, bool fromReplay, bool heard, const sim::SoundData& sound) {
  return !fromReplay && heard && sound.enabled ? sound.libraryAfterLoad : start.config.libraryRandom;
}

namespace {

// The sound tables of the race `start` names, made by the loader the original runs before the race (K4 Q2). The cars' engines the loader loads banks for come from the words the original's 0x217528 reads (the
// players' menu words, the line-up's models: docs/behaviour/car-sound.md 4.6).
core::Outcome<sim::SoundData> soundTablesOf(load::DiscGame& game, const RaceStart& start, const load::GridEntries& entries, const sim::SimData* data) {
  using Result = core::Outcome<sim::SoundData>;
  const load::RaceSelection& selection = start.selection;
  const auto records = load::carSoundRecordsOf(selection, entries);
  if (!records.ok()) return Result::failure("the cars' sound records: " + records.error);
  load::SoundLoadRequest request{selection.mode, selection.courseSub, static_cast<std::int32_t>(start.config.rampWord), soundLoadFrameWord(start, selection.mode)};
  request.engineCars = records.value.cars;
  // RR2 project: the cars drawn as mod cars with an engine sound of their own, and the red line of the engine each is built from (the sound's revs are scaled to it). The sound's records
  // hold the players first and the computer cars from the third (sim::soundPlayerRecords); the line-up holds the computer cars after the players.
  if (data != nullptr) {
    const std::size_t playerRecords = sim::soundPlayerRecords(static_cast<std::size_t>(selection.playerCount));
    for (std::size_t car = 0; car < request.engineCars.size(); ++car) {
      const std::int32_t at = car < playerRecords ? static_cast<std::int32_t>(car) : selection.playerCount + static_cast<std::int32_t>(car - playerRecords);
      if (car < playerRecords && static_cast<std::int32_t>(car) >= selection.playerCount) continue;
      if (at < 0 || static_cast<std::size_t>(at) >= entries.size() || static_cast<std::size_t>(at) >= data->carBodies.size()) continue;
      const load::PlayerMenu* player = car < playerRecords ? &selection.players[car] : nullptr;
      const std::int32_t mod = player != nullptr && player->engine ? player->engine->modCar : load::drawnModCarOf(selection, entries, static_cast<std::size_t>(at));   // another car's engine is heard as in that car
      const assets::ModCarPack* pack = assets::modCar(mod);
      const std::int32_t sound = pack == nullptr ? -1 : car >= playerRecords && pack->engineSoundAi >= 0 ? pack->engineSoundAi : pack->engineSound;
      if (sound < 0) continue;
      const std::uint32_t spec = data->carBodies[static_cast<std::size_t>(at)].spec;
      if (!sim::isSpecRef(spec)) continue;
      request.engineCars[car].modSound = sound;
      request.engineCars[car].simRedline = sim::engineOf(*data, spec).redline;
    }
  }
  request.difficulty = selection.difficulty;
  request.rangeSelector = records.value.rangeSelector;
  auto tables = game.soundData(request);
  if (!tables.ok()) return Result::failure("the sound tables: " + tables.error);
  return Result::success(std::move(tables.value));
}

// The data of the screens before the race (the logo's, the title's, the loading screen's, the demo selector's) and, with `music`, the cinematic's music at the levels `sound` gives it.
core::Status loadFlowParts(load::DiscGame& game, const sim::SoundData& sound, bool music, std::optional<FlowData>& flow, std::optional<FlowMusicParts>& flowMusic) {
  auto logo = game.logoData();
  if (!logo.ok()) return core::failed("the logo: " + logo.error);
  auto title = game.titleData();
  if (!title.ok()) return core::failed("the title: " + title.error);
  auto loading = game.loadingData();
  if (!loading.ok()) return core::failed("the loading screen: " + loading.error);
  flow = FlowData{std::move(logo.value), std::move(title.value), std::move(loading.value)};
  auto ramps = game.demoRamps();
  if (!ramps.ok()) return core::failed("the demo selector: " + ramps.error);
  flow->demoRamps = ramps.value;
  auto cars = game.demoCars();
  if (!cars.ok()) return core::failed("the demo selector: " + cars.error);
  flow->demoCars = cars.value;
  auto preview = game.previewCars();
  if (!preview.ok()) return core::failed("the music player's preview: " + preview.error);
  flow->previewCars = preview.value;
  if (music) {   // the cinematic's music: its stream is read from the disc as it plays (no bank, no clip), and the levels the options give it
    auto stream = loadSoundAssets(game.files(), SoundWants{});
    if (!stream.ok()) return core::failed("the cinematic's music: " + stream.error);
    flowMusic = FlowMusicParts{std::move(stream.value), cinematicMusicLevels(sound)};
  }
  return core::done();
}

}  // namespace

core::Outcome<RaceLoad> loadRace(const std::filesystem::path& disc, const RaceStart& start, std::int32_t hudKind, unsigned threads, const core::Clock& clock, RaceLoadParts parts) {
  using Result = core::Outcome<RaceLoad>;
  RaceLoad out;
  const load::RaceSelection& selection = start.selection;
  const core::Nanoseconds begin = clock.now();
  core::Nanoseconds mark = begin;
  // The part of the load done after each step, by the steps' times on the owner's PC (playtest 8's log: 4.1 s, the course and cars 3.0 s of it, the HUD's art 0.8 s); a step that is not asked for says it too.
  constexpr float kAfterData = 0.01f, kAfterRenderAssets = 0.75f, kAfterHud = 0.95f, kAfterSound = 0.97f;
  const auto lap = [&](core::Nanoseconds& into, float done) {
    const core::Nanoseconds now = clock.now();
    into = now - mark;
    mark = now;
    if (parts.progress) parts.progress(done);
  };

  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure("the disc: " + game.error);
  lap(out.times.open, kAfterData);

  auto race = game.value->raceData(selection);
  if (!race.ok()) return Result::failure("the loader: " + race.error);
  out.data = std::move(race.value.data);
  out.entries = race.value.entries;
  lap(out.times.raceData, kAfterData);

  if (parts.carSound) {
    auto tables = soundTablesOf(*game.value, start, out.entries, out.data.get());
    if (!tables.ok()) return Result::failure(tables.error);
    out.data->sound = std::move(tables.value);
  }
  lap(out.times.soundTables, kAfterData);

  auto view = game.value->viewData(selection);
  if (!view.ok()) return Result::failure("the view's data: " + view.error);
  out.view = std::move(view.value);
  lap(out.times.viewData, kAfterData);

  auto assets = game.value->renderAssets(selection, out.entries, threads);
  if (!assets.ok()) return Result::failure("the renderer's assets: " + assets.error);
  out.assets = std::move(assets.value);
  lap(out.times.renderAssets, kAfterRenderAssets);

  auto hud = game.value->hudArt(selection, hudKind);
  if (!hud.ok()) return Result::failure("the HUD's art: " + hud.error);
  out.hudArt = std::move(hud.value);
  lap(out.times.hudArt, kAfterHud);

  // The banks, streams and clips the sound tables name, in memory for the mixer.
  if (parts.soundAssets) {
    SoundWants wants = soundWantsOf(out.data->sound);
    if (start.config.trackChoice >= 0) {   // RR2 project: the race's track, when it is a mod track (stream id 6 + the choice)
      const std::uint32_t entry = static_cast<std::uint32_t>(sim::kRaceTrackFirstId + start.config.trackChoice - 1);
      if (assets::modTrackOfEntry(entry) != nullptr) wants.modTracks.push_back(entry);
    }
    auto sound = loadSoundAssets(game.value->files(), wants);
    if (!sound.ok()) return Result::failure("the sound: " + sound.error);
    out.sound = std::move(sound.value);
  }
  lap(out.times.sound, kAfterSound);

  if (parts.flow) {
    if (const core::Status flow = loadFlowParts(*game.value, out.data->sound, parts.soundAssets, out.flow, out.flowMusic); !flow.ok()) return Result::failure(flow.error);
    lap(out.times.screens, 1.0f);
  }

  out.times.total = clock.now() - begin;
  if (parts.progress) parts.progress(1.0f);
  return Result::success(std::move(out));
}

core::Outcome<FlowScreensLoad> loadFlowScreens(const std::filesystem::path& disc, const RaceStart& start, std::int32_t hudKind, const core::Clock& clock, bool music) {
  using Result = core::Outcome<FlowScreensLoad>;
  const core::Nanoseconds begin = clock.now();
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure("the disc: " + game.error);
  auto race = game.value->raceData(start.selection);   // (only for its line-up, which the sound tables read)
  if (!race.ok()) return Result::failure("the loader: " + race.error);
  auto tables = soundTablesOf(*game.value, start, race.value.entries, race.value.data.get());
  if (!tables.ok()) return Result::failure(tables.error);
  FlowScreensLoad out;
  auto hud = game.value->hudArt(start.selection, hudKind);
  if (!hud.ok()) return Result::failure("the HUD's art: " + hud.error);
  out.hudArt = std::move(hud.value);
  std::optional<FlowData> flow;
  if (const core::Status loaded = loadFlowParts(*game.value, tables.value, music, flow, out.music); !loaded.ok()) return Result::failure(loaded.error);
  out.flow = std::move(*flow);
  out.time = clock.now() - begin;
  return Result::success(std::move(out));
}

core::Outcome<std::array<CarAppearance, sim::kMaxRaceCars>> carAppearance(const load::GridEntries& entries, const load::RaceSelection* selection) {
  using Result = core::Outcome<std::array<CarAppearance, sim::kMaxRaceCars>>;
  std::array<CarAppearance, sim::kMaxRaceCars> out{};
  for (std::size_t i = 0; i < out.size(); ++i) {
    const std::int32_t model = selection != nullptr ? load::drawnModelOf(*selection, entries, i) : entries[i].model;
    if (model < 0 || model > 255) return Result::failure("car " + std::to_string(i) + " is model " + std::to_string(model) + ", which the view's facts cannot hold");
    out[i].model = static_cast<std::uint8_t>(model);
  }
  return Result::success(out);
}

core::Status checkCarModelsAgree(const std::array<CarAppearance, sim::kMaxRaceCars>& appearance, const sim::SimData& data, std::int32_t carCount) {
  if (carCount < 0 || carCount > sim::kMaxRaceCars) return core::failed("the race's car count " + std::to_string(carCount) + " is outside the pool of " + std::to_string(sim::kMaxRaceCars));
  for (std::size_t i = 0; i < static_cast<std::size_t>(carCount); ++i) {
    if (assets::isModCarModel(appearance[i].model)) continue;   // a mod car is drawn over the body chosen in the menu (assets/mod_car.h)
    if (appearance[i].model != data.carModelNumbers[i]) {
      return core::failed("car " + std::to_string(i) + " is drawn as model " + std::to_string(appearance[i].model) + " but its body and anchors were loaded from model " + std::to_string(data.carModelNumbers[i]));
    }
  }
  return core::done();
}

}  // namespace kamata::host
