#include "load/disc_game.h"

#include "assets/team_career.h"
#include "assets/mod_car.h"
#include "assets/hud/kmh_label.h"
#include "assets/hud/rr2_gauge.h"
#include "assets/speed_unit.h"
#include "assets/mod_course.h"
#include "sim/car_build.h"
#include "assets/course_pack.h"
#include "sim/draw_select_course.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include "core/race_mode.h"

#include "assets/hud/hud_art_build.h"

#include <string>
#include <vector>

#include "assets/geometry/course_geometry.h"
#include "assets/render_assets_build.h"
#include "load/camera_constants_load.h"
#include "load/car_model_load.h"
#include "load/draw_data_load.h"
#include "load/fog_data_load.h"
#include "load/intro_path_load.h"
#include "load/light_data_load.h"
#include "load/mod_handling_load.h"
#include "load/pad_data_load.h"
#include "load/race_tables_load.h"
#include "load/reflection_data_load.h"
#include "load/scenery_data_load.h"
#include "load/specification_load.h"

namespace kamata::load {

core::Outcome<std::unique_ptr<DiscGame>> DiscGame::open(const std::filesystem::path& disc, std::span<const std::filesystem::path> mods) {
  using Result = core::Outcome<std::unique_ptr<DiscGame>>;
  auto files = assets::GameFiles::open(disc, mods);
  if (!files.ok()) return Result::failure("opening the disc: " + files.error);
  auto bytes = assets::readWholeFile(files.value->files(), files.value->release().bootExecutable);
  if (!bytes.ok()) return Result::failure("reading the executable: " + bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure("parsing the executable: " + image.error);
  return Result::success(std::unique_ptr<DiscGame>(new DiscGame(std::move(files.value), std::move(image.value))));
}

core::Outcome<LoadedRace> DiscGame::raceData(const RaceSelection& selection) {
  assets::selectModCourseFor(selection.group, selection.courseSub, selection.mode == core::RaceMode::Demo);   // RR2 project: options.txt's course_<group>_<sub>
  using Result = core::Outcome<LoadedRace>;
  auto race = loadRaceData(release(), image_, selection, archiveEntryReader(*files_));
  if (!race.ok()) return race;
  // Before the mod cars' measures, so the bodies are made on the same car models as the loader's.
  if (const auto status = placeModHandlings(image_, selection, race.value.entries, archiveEntryReader(*files_), *race.value.data); !status.ok()) return Result::failure(status.error);
  // The mod test car (assets/mod_car.h) draws the first player's car: its wheels' anchors and its body's sides and reaches replace the menu car's, so the wheels turn in its
  // arches (the rest of the physics is the menu car's, or the pack's own `handling`: load/mod_handling_load.h).
  for (std::size_t p = 0; p < static_cast<std::size_t>(selection.carCount) && p < race.value.entries.size(); ++p) {   // the players' and (M3) the computer cars drawn as mod cars
    const assets::ModCarPack* mod = assets::modCar(drawnModCarOf(selection, race.value.entries, p));
    if (mod == nullptr) continue;
    sim::CarModel& model = race.value.data->carModels[p];
    for (std::size_t w = 0; w < 4; ++w) {
      model.anchors[w].x = mod->anchors[w][0];
      model.anchors[w].y = mod->anchors[w][1];
      model.anchors[w].z = mod->anchors[w][2];
    }
    model.sideFirst = mod->sideFirst;
    model.sideSecond = mod->sideSecond;
    model.reachRear = mod->reachRear;
    model.reachFront = mod->reachFront;
    // RR2 project: its exhaust flames from its own tips. The tips are in the body's frame (the meshes': origin at the rear axle), the flames in the car's, whose origin is the body's
    // centre offset (sim/car_build.h: ride bias in y, half the front axle's z), so each tip is moved by it, as the body's draw moves the meshes (sim/body_matrix.h). [measured: RR5 model 0's
    // exhaust tip, at (0.53, 0.05, -0.90) in its body, is (0.53, 0.35, -2.22) in its car's frame, and the game's flame spot for its class is (0.53, 0.35, -2.20)]
    const core::Vec4 centre = sim::centreOffsetOf(model, sim::kGameCarBuildConstants);
    race.value.data->exhaustSpots[p].clear();
    for (const auto& tip : mod->exhausts) race.value.data->exhaustSpots[p].push_back(core::Vec4{tip[0] - centre.x, tip[1] - centre.y, tip[2] - centre.z, 1.0f});
    // RR2 project: a player's mod car runs its own engine (its pack's `power` and `redline`) on its base engine's data: the torque times the power; the revs the HUD shows (the output revs) reach the
    // pack's redline at the base's (the physics' revs stay the base engine's). The computer cars keep their class's engine.
    // One with another car's engine has all of it already (`swapEngine`).
    if (p < sim::kPlayerSpecCount && static_cast<std::int32_t>(p) < selection.playerCount && !selection.players[p].engine) {
      sim::EngineData& engine = race.value.data->engines[sim::kClassSpecCount + p];
      if (mod->power > 0.0f && mod->power != 1.0f)
        for (float& t : engine.torqueCurve) t *= mod->power;
      if (mod->redline > 0.0f && engine.redline > 0.0f) engine.outputScale *= mod->redline / engine.redline;
    }
  }
  auto pad = loadPadData(image_);
  if (!pad.ok()) return Result::failure("the pad driver's tables: " + pad.error);
  race.value.data->pad = std::move(pad.value);
  return race;
}

core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>> DiscGame::demoCars() {
  using Result = core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>>;
  const EntryReader readEntry = archiveEntryReader(*files_);
  std::array<std::int32_t, sim::kDemoRampGroups> cars{};
  // Only the groups the selector's list holds (0 to 6) have a demo; group 7's entry is no demo's class table (its first word is 15) and the selector never picks it, so its count stays 0.
  for (std::uint32_t group = 0; group < sim::kDemoListSize; ++group) {
    const std::string name = "the demo of group " + std::to_string(group);
    const auto number = classTableEntry(image_, {core::RaceMode::Demo, 0, 0, static_cast<std::int32_t>(group)});
    if (!number.ok()) return Result::failure(name + ": " + number.error);
    if (!number.value) return Result::failure(name + " has no class table");
    const auto table = readEntry(*number.value);
    if (!table.ok()) return Result::failure(name + ": the class table (entry " + std::to_string(*number.value) + "): " + table.error);
    const auto count = classCountOf(table.value);
    if (!count.ok()) return Result::failure(name + ": " + count.error);
    if (count.value != 10 && count.value != 12) return Result::failure(name + ": no measured wait for " + std::to_string(count.value) + " cars (the loads measured have 10 or 12)");
    cars[group] = count.value;
  }
  return Result::success(cars);
}

core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>> DiscGame::previewCars() {
  using Result = core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>>;
  const EntryReader readEntry = archiveEntryReader(*files_);
  std::array<std::int32_t, sim::kDemoRampGroups> cars{};
  for (std::uint32_t group = 0; group < sim::kDemoListSize; ++group) {
    const std::string name = "the music player's preview of group " + std::to_string(group);
    const auto number = classTableEntry(image_, {core::RaceMode::Demo, 0, 1, static_cast<std::int32_t>(group)});
    if (!number.ok()) return Result::failure(name + ": " + number.error);
    if (!number.value) continue;
    const auto table = readEntry(*number.value);
    if (!table.ok()) return Result::failure(name + ": the class table (entry " + std::to_string(*number.value) + "): " + table.error);
    const auto count = classCountOf(table.value);
    if (count.ok() && count.value > 0) cars[group] = count.value;
  }
  return Result::success(cars);
}

core::Outcome<sim::SoundData> DiscGame::soundData(const SoundLoadRequest& request) {
  return loadSoundData(image_, request, archiveEntryReader(*files_));
}

namespace {

// RR2 project: the view's data of a mod course (assets/mod_course.h), made over the chosen course's: the visibility lists from the mod's blocks (every list of a section the
// blocks RR2 draws from there, seen.txt, or else the nearest to the section's middle node; nearest first, up to the 255 a list holds, the same for the eight headings: choice), the light tables cut to the mod's node count (the
// first record for every node, no stations), the fog's first keyframe for the whole lap, and no scenery events (the course's are placed on its own nodes).
core::Status applyModCourseView(const assets::ModCourse& mod, std::uint32_t group, sim::ViewData& view) {
  const auto pack = assets::parseCoursePack(assets::modCoursePackFor(mod, group == 2 ? 0 : group), group == 2 ? 0 : group);
  if (!pack.ok()) return core::failed("the mod course " + mod.folder + ": " + pack.error);
  const std::size_t n = pack.value.nodes.size();
  sim::DrawData& draw = view.draw;
  draw.nodeShift = 0;
  const std::size_t sections = (n + static_cast<std::size_t>(sim::kNodesPerSection) - 1) / static_cast<std::size_t>(sim::kNodesPerSection);
  draw.visibility.assign(sections * sim::kVisibilityOctants, {});
  std::vector<std::pair<float, std::uint16_t>> near(mod.blocks.size());
  for (std::size_t sec = 0; sec < sections; ++sec) {
    const auto& p = pack.value.nodes[std::min(n - 1, sec * static_cast<std::size_t>(sim::kNodesPerSection) + static_cast<std::size_t>(sim::kNodesPerSection) / 2)].point;
    near.resize(mod.blocks.size());
    for (std::size_t b = 0; b < mod.blocks.size(); ++b) {
      const float dx = mod.blocks[b].centre[0] - p[0], dy = mod.blocks[b].centre[1] - p[1], dz = mod.blocks[b].centre[2] - p[2];
      near[b] = {std::sqrt(dx * dx + dy * dy + dz * dz), static_cast<std::uint16_t>(b)};
    }
    // a course with RR2's own lists (seen.txt) draws the section's; without them (or a section RR2 has no square for) the nearest blocks
    if (mod.seen.size() == sections && !mod.seen[sec].empty()) {
      std::vector<std::pair<float, std::uint16_t>> seen;
      for (const std::uint16_t block : mod.seen[sec]) seen.push_back(near[block]);
      near = std::move(seen);
    }
    std::sort(near.begin(), near.end());
    sim::VisibilityList list;
    const std::size_t count = std::min<std::size_t>(near.size(), 255);
    for (std::size_t i = 0; i < count; ++i) list.blocks.push_back(near[i].second);
    list.count = static_cast<std::uint32_t>(count);
    list.countView1 = list.countView23 = static_cast<std::uint8_t>(std::min<std::size_t>(count, 160));
    std::size_t nearCount = 0;
    while (nearCount < count && near[nearCount].first < 120.0f) ++nearCount;
    list.nearOther = list.nearView1 = static_cast<std::uint8_t>(std::min<std::size_t>(nearCount, 255));
    for (std::size_t o = 0; o < sim::kVisibilityOctants; ++o) draw.visibility[sec * sim::kVisibilityOctants + o] = list;
  }
  sim::LightData& light = draw.light;
  std::optional<std::uint8_t> openRecord;
  if (light.nodeCount != 0 && !light.runsA.empty() && !light.runsB.empty()) {
    const auto runsOf = [&](std::uint8_t record) {
      std::vector<std::uint8_t> runs;
      for (std::size_t left = n; left > 0;) {
        const std::size_t len = std::min<std::size_t>(left, 255);
        runs.push_back(record);
        runs.push_back(static_cast<std::uint8_t>(len));
        left -= len;
      }
      return runs;
    };
    // RR2 project: the open road takes the RR5 course's most used record, the mod's tunnels the record with the weakest directions (a tunnel's light has no sun) [choice]
    std::vector<std::size_t> uses(256, 0);
    for (std::size_t i = 0; i + 1 < light.runsA.size(); i += 2) uses[light.runsA[i]] += light.runsA[i + 1];
    std::uint8_t open = light.runsA[0], covered = light.runsA[0];
    // the open road takes the RR5 course's record with the strongest directions (its sun: the RT bake takes its sun from the start's record, and the most used record
    // can have none [his screenshots: outdoors the car stayed matte, with the plain shadow]); the tunnels the weakest [choice]
    float weakest = 1e30f, strongest = -1.0f;
    for (std::size_t r = 0; r < uses.size() && r < light.directions.size(); ++r) {
      if (uses[r] == 0) continue;
      float sum = 0;
      for (const core::Vec4& row : light.directions[r].row) sum += std::fabs(row.x) + std::fabs(row.y) + std::fabs(row.z);
      if (sum < weakest) { weakest = sum; covered = static_cast<std::uint8_t>(r); }
      if (sum > strongest) { strongest = sum; open = static_cast<std::uint8_t>(r); }
    }
    // the strongest alone can be a record of one warm corner (its tint went to the tyre smoke: orange smoke by day [his report]): the open road takes the most used of the records
    // with at least 60% of the strongest's directions [escolha minha]
    {
      std::size_t mostUses = 0;
      for (std::size_t r = 0; r < uses.size() && r < light.directions.size(); ++r) {
        if (uses[r] == 0) continue;
        float sum = 0;
        for (const core::Vec4& row : light.directions[r].row) sum += std::fabs(row.x) + std::fabs(row.y) + std::fabs(row.z);
        if (sum >= 0.6f * strongest && uses[r] > mostUses) { mostUses = uses[r]; open = static_cast<std::uint8_t>(r); }
      }
    }
    openRecord = open;
    if (mod.light && covered == open && light.directions.size() < 255) {   // (one record for both: the tunnels get a copy)
      covered = static_cast<std::uint8_t>(light.directions.size());
      light.directions.push_back(light.directions[open]);
      light.colours.push_back(light.colours[open]);
    }
    std::vector<bool> tunnel(n, false);
    for (const auto& [a, b] : mod.tunnels)
      for (std::uint32_t k = a; k != b && k < n;) {
        tunnel[k] = true;
        if (++k == n && b < n) k = 0;   // over the start line; an end at the node count or past it is the last node
      }
    const auto runsByTunnel = [&]() {
      std::vector<std::uint8_t> runs;
      for (std::size_t k = 0; k < n;) {
        const std::uint8_t record = tunnel[k] ? covered : open;
        std::size_t len = 0;
        while (k + len < n && len < 255 && (tunnel[k + len] ? covered : open) == record) ++len;
        runs.push_back(record);
        runs.push_back(static_cast<std::uint8_t>(len));
        k += len;
      }
      return runs;
    };
    if (!mod.tunnels.empty()) {
      light.runsA = runsByTunnel();
      light.runsB = light.runsA;
    } else {
      light.runsA = runsOf(open);
      light.runsB = runsOf(open);
    }
    // the cars' reflection: the tunnel's strips (mode 1) in the tunnels, the RR5 tables' most used other mode elsewhere; one table, repeated for every surface word
    if (!draw.reflection.empty()) {
      std::array<std::size_t, sim::kMaxReflectionMode + 1> modeUse{};
      for (const sim::ReflectionRow& row : draw.reflection.rows)
        if (row.mode <= sim::kMaxReflectionMode && row.mode >= 2) modeUse[row.mode] += static_cast<std::size_t>(std::max(0.0f, row.end - row.start));
      std::uint32_t outside = 2;   // the open road's sky (2 or 3): mode 0 left the car without a map outdoors [his screenshot]
      if (modeUse[3] > modeUse[2]) outside = 3;
      std::vector<sim::ReflectionRow> table;
      for (std::size_t k = 0; k < n;) {
        const std::uint32_t mode = tunnel[k] ? 1u : outside;
        std::size_t e = k;
        while (e < n && (tunnel[e] ? 1u : outside) == mode) ++e;
        table.push_back({static_cast<float>(k), static_cast<float>(e == n ? n + 1 : e), mode});
        k = e;
      }
      const std::size_t groups = draw.reflection.first.size();
      draw.reflection.rows.clear();
      draw.reflection.first.clear();
      for (std::size_t g = 0; g < groups; ++g) {
        draw.reflection.first.push_back(static_cast<std::uint32_t>(draw.reflection.rows.size()));
        draw.reflection.rows.insert(draw.reflection.rows.end(), table.begin(), table.end());
      }
    }
    for (auto& station : light.stations) station.assign((n + 1) / 2, 0);
    light.nodeCount = static_cast<std::uint32_t>(n);
  }
  if (draw.fog.keys.size() > 1) {
    sim::FogKey only = draw.fog.keys[1];
    only.key = 0;
    draw.fog.keys.resize(1);
    draw.fog.keys.push_back(only);
  }
  // RR2 project: the course's own light and fog (light.txt): the open road's record is made anew, the tunnels keep theirs
  if (mod.light) {
    if (openRecord) {
      core::Mat4& directions = light.directions[*openRecord];
      core::Mat4& colours = light.colours[*openRecord];
      const auto lane = [&](std::size_t axis) { return core::Vec4{mod.light->lamps[0].direction[axis], mod.light->lamps[1].direction[axis], mod.light->lamps[2].direction[axis], 0.0f}; };
      for (std::size_t axis = 0; axis < 3; ++axis) directions.row[axis] = lane(axis);
      for (std::size_t k = 0; k < mod.light->lamps.size(); ++k) {
        const std::array<float, 3>& c = mod.light->lamps[k].colour;
        colours.row[k] = {c[0], c[1], c[2], colours.row[k].w};
      }
      colours.row[3] = {mod.light->ambient[0], mod.light->ambient[1], mod.light->ambient[2], colours.row[3].w};
    }
    if (mod.light->fog.size() > 1) {
      constexpr float kUnits = 16.0f;   // to the metre
      draw.fog.keys.clear();
      for (const assets::ModFogKey& key : mod.light->fog) {
        const core::Vec4 colour{key.colour[0], key.colour[1], key.colour[2], 0.0f};
        draw.fog.keys.push_back({static_cast<std::int32_t>(key.node), colour, colour, key.start * kUnits, key.end * kUnits});
      }
      draw.fog.keys.front().key = std::max(draw.fog.keys.front().key, static_cast<std::int32_t>(n));
      draw.fog.keys.back().key = 0;
    }
  }
  // the objects the course has of its own are heard with the game's sounds of its helicopter, aeroplanes and monorail (sounds.txt)
  const sim::ScenerySoundFactors factors = view.scenery.sound;
  view.scenery = {};
  view.scenery.sound = factors;
  for (const assets::ModMovingObject& o : mod.movers) {
    if (o.sound < 0) continue;
    for (const assets::ModMotion& motion : mod.motions) {
      if (motion.id != o.motion) continue;
      sim::ModSoundingObject heard;
      heard.word = o.sound;
      for (const std::array<float, 12>& f : motion.frames) heard.path.push_back({f[0], f[1], f[2], 1.0f});
      heard.ticksPerFrame = o.ticksPerFrame > 0.0f ? o.ticksPerFrame : motion.ticksPerFrame;
      heard.firstFrame = o.firstFrame;
      heard.once = o.once;
      heard.firstNode = o.firstNode;
      heard.lastNode = o.lastNode;
      heard.lap = o.lap;
      view.scenery.modSounding.push_back(std::move(heard));
      break;
    }
  }
  return core::done();
}

}  // namespace

core::Outcome<sim::ViewData> DiscGame::viewData(const RaceSelection& selection) {
  assets::selectModCourseFor(selection.group, selection.courseSub, selection.mode == core::RaceMode::Demo);   // RR2 project: options.txt's course_<group>_<sub>
  using Result = core::Outcome<sim::ViewData>;
  const auto course = assets::courseIndexOf(release(), selection.group, selection.courseSub);
  if (!course.ok()) return Result::failure("the view's course: " + course.error);
  const auto file = files_->archive().readUnpacked(release().geometry.courseEntries[course.value]);
  if (!file.ok()) return Result::failure("the course file: " + file.error);
  auto lifted = assets::geometry::liftCourse(assets::geometry::FileView::stored(file.value));
  if (!lifted.ok()) return Result::failure("the course geometry: " + lifted.error);
  auto draw = loadDrawData(lifted.value.visibility, image_);
  if (!draw.ok()) return Result::failure("the draw data: " + draw.error);
  auto camera = loadCameraConstants(image_);
  if (!camera.ok()) return Result::failure("the camera's constants: " + camera.error);
  const std::uint32_t courseKey = assets::courseKeyOf(release(), selection.group, selection.courseSub);
  const auto lightEntry = lightEntryOf(release(), image_, courseKey);
  if (!lightEntry.ok()) return Result::failure(lightEntry.error);
  const auto lightFile = files_->archive().readUnpacked(lightEntry.value);
  if (!lightFile.ok()) return Result::failure("the light file: " + lightFile.error);
  auto light = loadLightData(lightFile.value, image_, release().light);
  if (!light.ok()) return Result::failure("the light data: " + light.error);
  draw.value.light = std::move(light.value);
  draw.value.cull.projectionYScale = camera.value.projectionYScale;
  auto fog = loadFogData(image_, release().fog, courseKey);
  if (!fog.ok()) return Result::failure("the fog data: " + fog.error);
  draw.value.fog = std::move(fog.value);
  auto reflection = loadReflectionData(image_, release().reflection);
  if (!reflection.ok()) return Result::failure("the reflection modes: " + reflection.error);
  draw.value.reflection = std::move(reflection.value);
  auto billboard = loadBillboardTint(image_, courseKey);
  if (!billboard.ok()) return Result::failure("the billboards' colour weight: " + billboard.error);
  draw.value.billboard = billboard.value;
  const auto pathFile = readRaceCameraPath(release(), image_, selection, archiveEntryReader(*files_));
  if (!pathFile.ok()) return Result::failure(pathFile.error);
  auto intro = loadIntroPath(pathFile.value);
  if (!intro.ok()) return Result::failure("the flyover's shots: " + intro.error);
  const auto sceneryPack = files_->archive().readUnpacked(release().scenery.firstPackEntry + static_cast<std::uint32_t>(selection.group));
  if (!sceneryPack.ok()) return Result::failure("the scenery pack: " + sceneryPack.error);
  // A viewed run is never a demo or a replay (`sim::isViewed`), so the race's table of events is the one it reads.
  const SceneryRequest sceneryRequest{static_cast<std::uint32_t>(selection.group), static_cast<std::uint32_t>(selection.courseSub), selection.reverse, selection.mode == core::RaceMode::Demo, draw.value.light.nodeCount};   // the demo reads the silent table (scenery-objects.md 1.4)
  auto scenery = loadSceneryData(release(), image_, sceneryPack.value, sceneryRequest);
  if (!scenery.ok()) return Result::failure(scenery.error);
  auto demo = loadDemoPath(pathFile.value);
  if (!demo.ok()) return Result::failure("the demo camera's shots: " + demo.error);
  sim::ViewData view;
  view.camera = camera.value;
  view.scenery = std::move(scenery.value);
  view.intro = std::move(intro.value);
  view.demo = std::move(demo.value);
  view.draw = std::move(draw.value);
  if (const assets::ModCourse* mod = assets::activeModCourse(); mod != nullptr) {
    if (const core::Status made = applyModCourseView(*mod, static_cast<std::uint32_t>(selection.group), view); !made.ok()) return Result::failure(made.error);
  }
  return Result::success(std::move(view));
}

core::Outcome<sim::CarModel> DiscGame::carModel(std::int32_t model) {
  using Result = core::Outcome<sim::CarModel>;
  const assets::GeometryRelease& cars = release().geometry;
  if (model < 0 || model >= static_cast<std::int32_t>(cars.carModels)) return Result::failure("the car model " + std::to_string(model) + " is not one of the disc's " + std::to_string(cars.carModels));
  const auto body = files_->archive().readUnpacked(bodyEntryOf(cars, model));
  if (!body.ok()) return Result::failure("the body file of car model " + std::to_string(model) + ": " + body.error);
  return loadCarModel(body.value);
}

// RR2 project: the paints of a mod car's race of one make, a car after the other (a game car has the course's own table of colours). No number of them divides by the three designs, so each colour comes in all.
constexpr std::array<std::array<std::uint8_t, 3>, 11> kOneMakePaints = {{{200, 20, 26}, {20, 56, 172}, {236, 236, 236}, {246, 208, 20}, {12, 84, 44}, {240, 120, 16}, {28, 28, 32}, {110, 200, 236}, {104, 44, 168}, {168, 214, 32}, {150, 156, 164}}};

core::Outcome<assets::RenderAssets> DiscGame::renderAssets(const RaceSelection& selection, const GridEntries& entries, unsigned threads) {
  assets::selectModCourseFor(selection.group, selection.courseSub, selection.mode == core::RaceMode::Demo);
  using Result = core::Outcome<assets::RenderAssets>;
  if (const core::Status valid = validateSelection(selection); !valid.ok()) return Result::failure(valid.error);
  const auto course = assets::courseIndexOf(release(), selection.group, selection.courseSub);
  if (!course.ok()) return Result::failure(course.error);

  std::vector<assets::RaceCarRequest> cars;
  for (std::int32_t n = 0; n < selection.carCount; ++n) {
    const CarEntry& car = entries[static_cast<std::size_t>(n)];
    assets::RaceCarRequest request;
    request.model = drawnModelOf(selection, entries, static_cast<std::size_t>(n));   // a mod car (assets/mod_car.h) or the entry's model
    request.bodyVariant = car.bodyVariant;
    request.partSet = car.partSet;   // the wheel type (issue #29)
    request.colour = car.colour;
    if (car.number >= 0) request.number = static_cast<std::uint32_t>(car.number);
    if (car.colour < 0) {
      if (n >= selection.playerCount) return Result::failure("car " + std::to_string(n) + " is a computer car with no colour entry");
      const PlayerMenu& menu = selection.players[static_cast<std::size_t>(n)];
      for (std::size_t i = 0; i < request.ownColours.size(); ++i) {
        for (std::size_t c = 0; c < request.ownColours[i].size(); ++c) {
          const std::int32_t value = menu.ownColours[i][c];
          if (value < 0 || value > 255) return Result::failure("player " + std::to_string(n) + "'s own colour " + std::to_string(i) + " has the channel " + std::to_string(c) + " at " + std::to_string(value) + ", not a byte");
          request.ownColours[i][c] = static_cast<std::uint8_t>(value);
        }
      }
    }
    if (selection.oneMake && n >= selection.playerCount) request.paint = kOneMakePaints[static_cast<std::size_t>(n) % kOneMakePaints.size()];
    if (n < selection.playerCount) request.livery = assets::team::liveryOf(selection.players[static_cast<std::size_t>(n)].livery);
    for (const RaceSelection::TeamCar& team : selection.teamCars) {
      if (selection.playerCount + team.car != n || car.colour < 0) continue;
      if (const assets::ModCarPack* own = assets::modCar(drawnModCarOf(selection, entries, static_cast<std::size_t>(n))); own != nullptr && own->team == team.badge) request.paint = team.livery.colours[0];
      else request.livery = assets::team::liveryOf(team.livery);
      request.number = static_cast<std::uint32_t>(team.number);
    }
    if (isMate(selection, static_cast<std::size_t>(n))) request.livery = assets::team::liveryOf(selection.mate.livery);
    cars.push_back(request);
  }
  // The same table of events `viewData` loads (a viewed run is never a demo or a replay).
  const auto scenery = sceneryTypeRequests(release(), image_, static_cast<std::uint32_t>(selection.group), selection.reverse, selection.mode == core::RaceMode::Demo);
  if (!scenery.ok()) return Result::failure(scenery.error);
  return raceRenderAssets(course.value, static_cast<std::uint32_t>(selection.group), cars, threads, scenery.value);
}

core::Outcome<assets::RenderAssets> DiscGame::raceRenderAssets(std::size_t courseIndex, std::uint32_t group, std::span<const assets::RaceCarRequest> cars, unsigned threads, std::span<const assets::SceneryTypeRequest> scenery) {
  using Result = core::Outcome<assets::RenderAssets>;
  const auto modes = loadReflectionData(image_, release().reflection);
  if (!modes.ok()) return Result::failure("the reflection modes: " + modes.error);
  auto built = assets::buildRenderAssets(*files_, image_, courseIndex, group, cars, threads, scenery);
  if (!built.ok()) return built;
  if (const core::Status picture = checkModeThreePicture(modes.value, group, built.value.reflection.hasModeThree); !picture.ok()) return Result::failure(picture.error);
  return built;
}

core::Outcome<assets::HudArt> DiscGame::hudArt(const RaceSelection& selection, std::int32_t kind) {
  assets::selectModCourseFor(selection.group, selection.courseSub, selection.mode == core::RaceMode::Demo);   // RR2 project: options.txt's course_<group>_<sub>
  // The HUD's map is the race's group's, not the course key's (the original hands the hub's group word to the HUD's loader, `0x251710`, which keeps it for the map markers' row and the
  // map file; observed against Fukami's frame of the owner's race, group 2: docs/behaviour/hud.md 9.4).
  if (selection.group < 0) return core::Outcome<assets::HudArt>::failure("the race's group is " + std::to_string(selection.group));
  auto art=assets::buildHudArt(*files_, image_, kind, static_cast<std::uint32_t>(selection.group), static_cast<std::uint32_t>(rankTableEntry(selection)));
  if (art.ok() && selection.finishPlace > 0) art.value.rankLimit = selection.finishPlace;
  if (art.ok() && assets::speedInKmh()) assets::showKmh(art.value);   // RR2 project: the speed's unit
  if(art.ok() && (selection.mode!=core::RaceMode::TwoPlayers || selection.onlinePlayer>=0))
    assets::loadRr2Gauge(art.value,assets::modCar(drawnModCarOf(selection,static_cast<std::size_t>(std::max(selection.onlinePlayer,0)))));
  return art;
}

core::Outcome<LogoData> DiscGame::logoData() {
  using Result = core::Outcome<LogoData>;
  auto file = assets::loadLogoFile(*files_);
  if (!file.ok()) return Result::failure("the logo's file: " + file.error);
  auto words = assets::readLogoWords(image_, release());
  if (!words.ok()) return Result::failure("the logo's words: " + words.error);
  auto sceneWords = assets::readLogoSceneWords(image_, release());
  if (!sceneWords.ok()) return Result::failure("the logo's scene words: " + sceneWords.error);
  return Result::success(LogoData{std::move(file.value), words.value, sceneWords.value});
}

core::Outcome<TitleData> DiscGame::titleData() {
  using Result = core::Outcome<TitleData>;
  const auto words = assets::readTitleWords(image_, release());
  if (!words.ok()) return Result::failure("the title's words: " + words.error);
  auto art = assets::readTitleArt(image_, release());
  if (!art.ok()) return Result::failure(art.error);
  return Result::success(TitleData{words.value, std::move(art.value)});
}

core::Outcome<assets::LoadingArt> DiscGame::loadingData() { return assets::readLoadingArt(image_, release()); }

}  // namespace kamata::load
