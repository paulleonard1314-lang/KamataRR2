// RR2 project: the new car a Grand Prix won with a mod car opens, over the save: the notice and its car (`Record::new_car_mod_row`) are saved together, so the status report shows the same mod car on every load of
// that save (it once showed the base car the mod car races as, on the second load: the row was kept beside the save and dropped once shown). And the saves made before the row was in the record.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "career/codec.h"
#include "career/rules/challenge_win.h"
#include "career/rules/gp_class_clear.h"
#include "check.h"
#include "ui/menu/machine/menu_machine.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

namespace {

using namespace kamata;
using namespace kamata::ui::menu;
using career::CarState;

constexpr std::int16_t kBaseCar = 3;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn fn, std::span<const std::int32_t>) override { return fn == SoundFn::MusicQuery ? 4 : 0; }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site, LoaderFn, std::span<const std::int32_t>) override { return 1; }
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  career::Record record;
  view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  explicit Rig(const career::Record& r) : record(r) { tables.gaugeDivisor = 1000.0f; }
  void step() {
    frame.clear();
    recorder.reset();
    MenuKit kit(state, pads, context);
    const std::size_t row = static_cast<std::size_t>(findScreenByName("status_report"));
    screenRegistry()[row].step(kit, row);
  }
};

// The save's bytes and back, as the career file keeps a slot.
career::Record reloaded(const career::Record& record) { return career::decode_record(career::encode_record(record)); }

// The car the status report's turntable loads for a career just loaded, or -1: the report goes straight to its page.
std::int32_t shownCar(const career::Record& record) {
  Rig r(record);
  r.state.block[word::kState] = 0;
  for (int tick = 0; tick < 200; ++tick) {
    r.step();
    if (r.state.block[word::kState] >= 3) break;
    for (const auto& scene : r.frame.scenes)
      if (scene.kind == view::kindOf(view::MenuSceneKind::TurntableSet)) return static_cast<std::int32_t>(scene.words[0]);
  }
  CHECK(r.record.new_car_notice == 0);
  return -1;
}

// The smallest pack the reader takes: no hinge, picture or part. Its base car is car 3.
void writePack(const std::filesystem::path& mods, const std::string& name) {
  std::filesystem::create_directories(mods / "cars" / name);
  std::ofstream pack(mods / "cars" / name / "car.kmc", std::ios::binary);
  pack << "KMC7" << std::string(512, '\0');
  std::ofstream(mods / "cars" / name / "car.txt") << "name = " << name << "\nbase_row = " << kBaseCar << "\n";
}

career::Record baseCareer() {
  career::Record r{};
  r.name_long[0] = 'P';
  r.selected_car = kBaseCar;
  r.car_state[kBaseCar] = CarState::Available;   // the mod car races as it; the win does not claim it
  return r;
}

void theModCarIsShownOnEveryLoad() {
  career::Record won = baseCareer();
  const std::int32_t opened = assets::claimModWin(assets::modRowOf(0, 0));
  CHECK(opened == assets::modRowOf(1, 0));   // class 1's win opens the class 2 family
  won.new_car_notice = 1;
  won.new_car_mod_row = static_cast<std::int16_t>(opened);
  const career::Record saved = reloaded(won);
  CHECK(saved == won);
  CHECK(shownCar(saved) == opened);
  CHECK(shownCar(saved) == opened);   // loaded again with no save after the first showing
}

// Won with an Oval car of the game's, whose own notice starts at its engine: the mod car it opened is shown as any other.
void anOvalCarsWinShowsTheModCar() {
  career::Record won = baseCareer();
  won.selected_car = 5;
  won.new_car_notice = 1;
  won.new_car_mod_row = static_cast<std::int16_t>(assets::modRowOf(1, 0));
  Rig r(won);
  r.state.block[word::kState] = 0;
  r.step();
  CHECK(static_cast<std::int32_t>(r.state.block[word::kCounter]) == -2);
  CHECK(shownCar(won) == assets::modRowOf(1, 0));
}

void aSaveWithoutItsCarShowsNone() {
  career::Record old = baseCareer();
  old.new_car_notice = 1;   // a save made before the row was in the record
  CHECK(shownCar(reloaded(old)) == -1);
  old.new_car_mod_row = static_cast<std::int16_t>(assets::modRowOf(2, 0));   // a family no longer in mods/cars.txt
  CHECK(shownCar(reloaded(old)) == -1);
}

void aCarOfTheGamesIsStillShown() {
  career::Record r = baseCareer();
  r.new_car_mod_row = static_cast<std::int16_t>(assets::modRowOf(1, 0));   // left by an earlier win
  CHECK(career::claimNewCar(r, 0) == career::NewCar::Standard);
  CHECK(shownCar(reloaded(r)) == kBaseCar);
  r.new_car_mod_row = static_cast<std::int16_t>(assets::modRowOf(1, 0));
  career::claimChallengeCar(r, 0);
  CHECK(shownCar(reloaded(r)) == r.selected_car);
}

}  // namespace

int main() {
  const std::filesystem::path mods = std::filesystem::temp_directory_path() / ("kamata_new_car_mod_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  writePack(mods, "first");
  writePack(mods, "second");
  std::ofstream(mods / "cars.txt") << "first first first class = 1\nsecond second second class = 2\n";
  assets::configureModCars(mods);
  CHECK(assets::modFamilies().size() == 2);
  theModCarIsShownOnEveryLoad();
  anOvalCarsWinShowsTheModCar();
  aSaveWithoutItsCarShowsNone();
  aCarOfTheGamesIsStillShown();
  std::error_code ignored;
  std::filesystem::remove_all(mods, ignored);
  if (g_failures != 0) {
    std::printf("menu new car of a mod: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("menu new car of a mod: all checks passed\n");
  return 0;
}
