#include "ui/menu/screens/select_car/select_car.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "career/rules/course_kind.h"

#include "ui/menu/kit/ext/car_scene.h"
#include "ui/menu/kit/ext/course_data.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/screens/select_car/select_car_state.h"
#include "ui/menu/kit/ext/prelude.h"
#include "view/view_facts.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;

namespace {

// ---- Sites (the trace's `ra`; a site marked "(disassembly)" is not reached by W1 and is the `jal` address plus 8) -----------------------------------------------------------------------------------------------
// 0x2694D0, the machine.
constexpr Site kFadeIn = 0x269810, kLayoutIntro = 0x26983C, kStopMusic = 0x26986C, kStopJobs = 0x269874, kVoiceDuck = 0x26988C;
constexpr Site kResourceA = 0x269C28, kResourceB = select_car::kListLoadSite, kMusicQueryIn = 0x269D08, kMusicStartIn = 0x269D1C;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCarTable = 0x304A48;          // 12 bytes a car: halfwords (model, engine file, ...)
constexpr std::uint32_t kClassAddress = 0x1E2D14A, kClassSideAddress = 0x1E2D14C;

constexpr std::size_t kWord854 = blockIndex(0x1E30854);
constexpr std::size_t kWord848 = blockIndex(0x1E30848);
constexpr std::size_t kWord84C = blockIndex(0x1E3084C);

using select_car::CarState;
using select_car::kMaxList;
namespace car = kit::ext::car;

// The call sites of the list's step (case 7 of `0x2694D0`).
constexpr Site kHintOne = 0x269D40, kHintMany = 0x269D50, kSceneFill = 0x269DA0, kListNav = 0x269E18, kListConfirm = 0x269E20, kListCancel = 0x269F34;
constexpr Site kCancelLayout[6] = {0x269F94, 0x269FA8, 0x269FBC, 0x269FD0, 0x269FE4, 0x269FF8};
// Case 8 (the colours) and case 9 (the gearbox).
constexpr Site kHintColourOne = 0x26A158, kHintColourMany = 0x26A168, kColourNav = 0x26A17C, kColourConfirm = 0x26A184, kColourCancel = 0x26A2E4;
constexpr Site kHintGearbox = 0x26A31C, kGearFadeIn = 0x26A334, kGearConfirm = 0x26A408, kGearFadeOut = 0x26A418, kGearCancel = 0x26A464, kGearNav = 0x26A49C, kGearColour = 0x26A4CC, kGearSprite = 0x26A4EC;
// Case 10 (the engine page).
constexpr Site kEngineHint = 0x26A5B4, kEngineFadeIn = 0x26A620, kEngineConfirm = 0x26A658, kEngineFillRise = 0x26A698, kEngineFillHold = 0x26A6B4, kEngineCancel = 0x26A738, kEngineFadeOut = 0x26A748;
constexpr Site kCancelMusicStop = 0x26A00C, kCancelMusicQuery = 0x26A014, kCancelMusicStart = 0x26A024;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

// RR2 project: a mod family's row (assets::modRowOf) reads its base row (the standard pack's plus its column: the game's Standard, Extra, Oval) for everything but the model, which is its pack's.
int baseRowOf(int car) { return assets::isModCarRow(car) ? assets::modBaseRowOfRow(car) : car; }
std::uint32_t carHalf(MenuKit& kit, int car, int column) {
  if (assets::isModCarRow(car) && column == 0) return asWord(assets::kFirstModCarModel + assets::modPackOfRow(car));
  return kit.exeHalf(kCarTable + asWord(baseRowOf(car)) * 12u + asWord(column) * 2u);
}
// The game's model a car's tables are read by (a mod car's: its pack's base model).
std::uint32_t tableModelOf(std::uint32_t model) { return asWord(assets::baseModelOf(static_cast<std::int32_t>(model))); }

// The lists `0x2694D0` builds every call (0x1E30B20, 0x1E30B58): the cars of the models that the player may choose and the cars of the variants. Their counts are 0x1E30B50 and 0x1E30B88.
struct CarLists {
  int a[kMaxList] = {};
  int b[kMaxList] = {};
  int countA = 0;
  int countB = 0;
};

// RR2 project: whether a mod family is open (its `after`: a Grand Prix class of the game won at least once).
bool familyOpen(const career::Record& record, std::size_t f) {
  const int after = assets::modFamilies()[f].after;
  return after <= 0 || (static_cast<std::size_t>(after - 1) < record.gp_wins.size() && record.gp_wins[static_cast<std::size_t>(after - 1)] > 0);
}

// RR2 project: the team career's dealer (assets/team_career.h) shows the cars on sale: no gearbox to choose, and the engine page's decision buys.
bool atDealer() { return assets::team::showroom() != nullptr && assets::team::showroom()->dealer; }
bool skipsGearbox() { return atDealer() || (assets::team::showroom() != nullptr && assets::team::showroom()->driver); }   // the team's driver has no choice of it either
constexpr std::size_t kDealerTexts = 0x100;   // its slots of the career's texts

CarLists buildLists(MenuKit& kit, std::uint32_t mode) {
  CarLists lists;
  if (const assets::team::Showroom* showroom = assets::team::showroom(); showroom != nullptr) {   // RR2 project: the team career's dealer, or its garage
    for (const std::int32_t row : showroom->rows)
      if (lists.countA < static_cast<int>(kMaxList)) lists.a[lists.countA++] = lists.b[lists.countB++] = assets::modPaintRow(row);
    return lists;
  }
  const career::Record& record = kit.record();
  const std::uint32_t side = runner::prefixHalf(kit, kClassSideAddress);
  const int classValue = static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress));
  auto stateOf = [&](int index) { return static_cast<int>(static_cast<std::int8_t>(record.car_state[static_cast<std::size_t>(index)])); };
  auto addA = [&](int v) { lists.a[lists.countA++] = v; };
  auto addB = [&](int v) { lists.b[lists.countB++] = v; };
  // RR2 project: a mod car is listed once, at its first paint's place, in the paint last picked (stepPaint).
  const auto isListed = [](std::size_t f) { return assets::modModelRow(assets::modRowOf(static_cast<int>(f), 0)) == assets::modRowOf(static_cast<int>(f), 0); };
  const auto paintedRow = [](std::size_t f, int column) { return assets::modPaintRow(assets::modRowOf(static_cast<int>(f), column)); };
  if (side == 0) {
    for (int group = 0; group < 6; ++group) {
      const int car = group * 3;
      if (mode == 0) {
        addA(car);
        addB(car);
      } else if (stateOf(car) > 1) {
        addA(car);
        addB(car);
      }
    }
    // RR2 project: the mod families' Standard rows, after the game's own, by their own progression (assets::modRowState: won, or available in mode 0, as the game's cars).
    for (std::size_t f = 0; f < assets::modFamilies().size() && lists.countA < kMaxList && lists.countB < kMaxList; ++f) {
      if (!isListed(f) || assets::modRowState(paintedRow(f, 0)) < (mode == 0 ? 1 : 2)) continue;
      addA(paintedRow(f, 0));
      addB(paintedRow(f, 0));
    }
  } else if (side == 1) {
    const int limit = mode == 0 ? 1 : 2;
    const bool narrow = mode < 2;
    for (int index = 0; index < 0x12; ++index) {
      const int column = index % 3;
      if (column == 0 || stateOf(index) < limit) continue;
      if (narrow || mode == 4) {
        if (mode == 0 && classValue == 4) {
          if (column == 2) {
            addA(index);
            addB(index);
          }
        } else if (column == 1) {
          addA(index);
          addB(index);
        }
      } else {
        if (column == 1) addA(index);
        addB(index);
      }
    }
    // RR2 project: the mod families' Extra and Oval rows, by the same rules on their own states (assets::modRowState).
    for (std::size_t f = 0; f < assets::modFamilies().size() && lists.countA < kMaxList - 1 && lists.countB < kMaxList - 1; ++f) {
      for (int column = 1; column < 3 && isListed(f); ++column) {
        const int row = paintedRow(f, column);
        if (assets::modRowState(row) < limit) continue;
        if (narrow || mode == 4) {
          if (mode == 0 && classValue == 4) {
            if (column == 2) {
              addA(row);
              addB(row);
            }
          } else if (column == 1) {
            addA(row);
            addB(row);
          }
        } else {
          if (column == 1) addA(row);
          addB(row);
        }
      }
    }
  } else if (side == 2) {
    for (int index = 0x12; index < 0x1B; ++index)
      if (stateOf(index) > 1) {
        addA(index);
        addB(index);
      }
  }
  if (mode == 5) {
    lists.countB = 1;
    lists.b[0] = 0x16;
    lists.countA = 1;
    lists.a[0] = 0x16;
  }
  // RR2 project: with the mod cars the lists go by price, cheapest first (a car's Extra and Oval rows are of one price, so they stay side by side, as `variantsOf` needs them); the game alone keeps its own order.
  if (!assets::modFamilies().empty()) {
    assets::team::sortByPrice({lists.a, static_cast<std::size_t>(lists.countA)});
    assets::team::sortByPrice({lists.b, static_cast<std::size_t>(lists.countB)});
  }
  return lists;
}

// RR2 project: the place the list opens on: the showroom's car (`Showroom::at`), else the first.
int openingPlace(const CarLists& lists) {
  const assets::team::Showroom* const showroom = assets::team::showroom();
  if (showroom == nullptr || showroom->at < 0) return 0;
  const int* const end = lists.a + lists.countA;
  const int* const found = std::find_if(lists.a, end, [car = assets::modModelRow(showroom->at)](int row) { return assets::modModelRow(row) == car; });
  return found != end ? static_cast<int>(found - lists.a) : 0;
}

// ---- The library's file loader as the machines use it (`0x222258` and its poll `0x222430`) ----------------------------------------------------------------------------------------------------------------------
// One call of `0x222258(file)`: the first call of a read notes the file and polls it; a later call polls it again. The poll is the services' (`LoaderFn::FileLoad`, the file read): done when it answers 1.
// True while the file is still being read.
bool libraryFile(MenuKit& kit, CarState& s, std::uint32_t file) { return kit::ext::libraryFile(kit, s.pending, &s.pendingFile, file); }

// `0x222430`: whether the read in progress is still busy (polls it only while one is pending).
bool libraryBusy(MenuKit& kit, CarState& s) { return s.pending != 0 && libraryFile(kit, s, s.pendingFile); }

// `0x22C598` and the loaders it feeds: a car model is read in four files, one step a call (`0x22C730`, the step word 0x333B90); a file another car already read is not read again. True when the model is loaded.
bool earlierSlotHas(const CarState& s, int table, std::uint32_t file) {
  for (std::uint32_t j = 0; j < s.carSlot; ++j)
    if (s.files[table][j] == file) return true;
  return false;
}

bool carModelStep(MenuKit& kit, CarState& s, std::uint32_t model, std::uint32_t second, std::uint32_t third) {
  const std::uint32_t base = model * 10 + 0x10D;
  switch (s.carStage) {
    case 0:
      if (libraryBusy(kit, s)) return false;
      s.files[0][s.carSlot] = base;
      s.files[1][s.carSlot] = base + second + 1;
      s.files[2][s.carSlot] = base + third + 7;
      if (!earlierSlotHas(s, 0, base)) libraryFile(kit, s, base);
      ++s.carStage;
      return false;
    case 1:
      if (libraryBusy(kit, s)) return false;
      if (!earlierSlotHas(s, 1, s.files[1][s.carSlot])) libraryFile(kit, s, s.files[1][s.carSlot]);
      ++s.carStage;
      return false;
    case 2:
      if (libraryBusy(kit, s)) return false;
      libraryFile(kit, s, model * 10 + second + 0x111);
      ++s.carStage;
      return false;
    case 3:
      if (libraryBusy(kit, s)) return false;
      if (!earlierSlotHas(s, 2, s.files[2][s.carSlot])) libraryFile(kit, s, s.files[2][s.carSlot]);
      ++s.carStage;
      return false;
    case 4:
      if (libraryBusy(kit, s)) return false;
      s.carStage = 0;
      ++s.carSlot;
      return true;
    default:
      return false;
  }
}

// `0x27DA68(course)`: the course's data, one step a call (gp - 0x6550). True when it is done.
bool courseDataStep(MenuKit& kit, CarState& s) {
  return kit::ext::courseDataStep(kit, {s.courseStep, s.pending, &s.pendingFile}, s.mode, s.course, s.reverse);
}

// The class's row of the car (`0x304A48 + car * 12`: the model, the engine file, the class ...) and the data the drawing takes from it.
std::uint32_t modelOf(MenuKit& kit, int car) { return carHalf(kit, car, 0); }

// RR2 project: up and down on the list change the paint of the mod car the cursor stands on (its name says which). True when it changed: the lists then name another row.
bool stepPaint(MenuKit& kit, const CarLists& lists) {
  if (asInt(kit.word(word::kCounter)) <= 0x10D) return false;   // as the list's cursor
  const std::uint16_t repeat = kit.pads().pad[0].repeat;
  const int step = (repeat & kPadDown) != 0 ? 1 : (repeat & kPadUp) != 0 ? -1 : 0;
  const std::vector<std::int32_t> paints = assets::modPaintRows(lists.a[asInt(kit.word(word::kSelH))]);
  const int count = static_cast<int>(paints.size());
  if (step == 0 || count < 2) return false;
  const int at = static_cast<int>(std::find(paints.begin(), paints.end(), lists.a[asInt(kit.word(word::kSelH))]) - paints.begin());
  assets::pickModPaint(paints[static_cast<std::size_t>((at + step + count) % count)]);
  kit.sound(kListNav, SoundFn::Cue, {3, 0xFFFF, 3});
  return true;
}

// Case 7 of `0x2694D0`: the list of cars (the colour choice follows, case 8). The drawing is `0x266F40` in mode 1.
void listStep(MenuKit& kit, CarState& s, const CarLists& lists) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& counter = kit.word(word::kCounter);
  career::Record& record = kit.record();
  if (lists.countA == 1) hintSet(kit, kHintOne, 0xC);
  else hintSet(kit, kHintMany, 1);
  if (sub == 0xFFFFFFFEu) {
    car::sceneFill(kit, kSceneFill, 0, 0, 0, asWord(((0x3C - asInt(counter)) * 0x7F) / 0x3C));
    if (counter == 0x3C) sub = 0xFFFFFFFFu;
  }
  s.listSel = kit.word(word::kSelH);
  const int place = asInt(s.listSel);
  if (counter > 0x10D) {
    kit.word(word::kTextId) = tableModelOf(modelOf(kit, lists.a[place])) + 1;
    // RR2 project: a mod car with a description shows it (assets::kModCarTextFirst + its index), a page every seven seconds, round again after the last.
    static int modTextTicks = 0;
    static int modTextPlace = -1;
    // (Its first paint's, so that a change of paint does not start the text again.)
    const std::uint32_t modText = assets::kModCarTextFirst + asWord(assets::modPackOfRow(assets::modModelRow(lists.a[place])));
    if (assets::isModCarRow(lists.a[place]) && assets::modCarText(modText) != nullptr) {
      kit.word(word::kTextId) = modText;
      if (modTextPlace != place) modTextTicks = 0;
      if (++modTextTicks >= 420) {
        modTextTicks = 0;
        if (!kit.infoNextPage()) kit.state().kit.info.lineOffset = 0;
      }
    }
    modTextPlace = place;
    kit.listNav(kListNav, lists.countA, 3, 0, 3);
    const bool confirmed = kit.listConfirm(kListConfirm, 0) != 0;
    const std::uint32_t colourSel = s.colourSel;
    if (confirmed) {
      assets::saveModPaints();
      // The car's class, its paint row and the emblem go to the car's builder (the loading block's words `0x1DBFDA0`...).
      s.paint[0] = carHalf(kit, lists.a[place], 4);
      if (s.paint[0] < 6) {
        const std::uint32_t slot = static_cast<std::uint8_t>(record.colour_slot);
        s.paint[5] = asWord(static_cast<std::int8_t>(record.emblem_variant));
        s.paint[4] = static_cast<std::uint8_t>(record.emblem_index);
        for (std::size_t row = 0; row < 4; ++row) {
          const career::Rgb& rgb = record.team_colours[slot % 3][row];
          s.paint[12 + row * 4] = rgb.r;
          s.paint[13 + row * 4] = rgb.g;
          s.paint[14 + row * 4] = rgb.b;
        }
        s.paint[6] = 0xFFFFFFFFu;
      } else {
        s.paint[6] = 0;
      }
      kit.word(word::kSelH) = colourSel;
      ++flag;
      sub = 0;
    }
    if (sub == 1 && kit.listCancel(kListCancel, 0) != 0) {
      // Back to the class screen: the runner's layout block of the mode, the class music (not walked).
      assets::saveModPaints();
      --kit.word(word::kState);
      kit.word(word::kTimer20) = 0;
      flag = 0;
      s.entered = 0;
      sub = 0;
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelHPrev) = 0;
      counter = 0;
      if (s.mode < 6) kit.layoutBlock(kCancelLayout[s.mode], kit.state().outside[outside_word::kLayoutRunner]);
      kit.word(word::kPrelude) = kPreludeProfileAndHelp;
      kit.sound(kCancelMusicStop, SoundFn::Fn2A0558, {});
      if (kit.sound(kCancelMusicQuery, SoundFn::MusicQuery, {}) != 4) kit.sound(kCancelMusicStart, SoundFn::MusicStart, {4, 0});
    }
  }
  // The drawing takes the car the step saw before the cursor moved (`0x333F34`): its nameplate byte, model and class row.
  const int shown = lists.a[place];
  const std::uint32_t model = modelOf(kit, shown);
  // RR2 project: a mod car's maker (its pack's nameplate, `maker =`) in place of its base model's.
  const assets::ModCarPack* shownMod = assets::modCarOfRow(shown);
  const int plate = shownMod != nullptr && shownMod->maker >= 0 ? shownMod->maker : asInt(kit.exeByte(0x304B9B + tableModelOf(model) * 0x18));
  select_car::drawCarScreen(kit, s, lists.a, plate, asInt(model), asInt(carHalf(kit, shown, 1)), lists.countA, 1);
}

// The models of the list that share the chosen car's place: how many colours it comes in (`variants`) and where the car stands in the second list (`at`), as cases 8, 9 and 10 count them.
struct Variants {
  int count = 1;
  int at = 0;
};

// RR2 project: the nameplate of the engine pages for the row `row`: a mod row's pack's maker (its logo), else the class's.
int modPlateOr(int row, int plate) {
  const assets::ModCarPack* mod = assets::isModCarRow(row) ? assets::modCarOfRow(row) : nullptr;
  return mod != nullptr && mod->maker >= 0 ? mod->maker : plate;
}

Variants variantsOf(MenuKit& kit, const CarLists& lists, int place) {
  Variants v;
  const std::uint32_t side = runner::prefixHalf(kit, kClassSideAddress);
  for (int k = 0; k < lists.countB; ++k) {
    if (side == 1 && lists.b[k] == lists.a[place] + 1) ++v.count;
    if (lists.b[k] == lists.a[place]) v.at = k;
  }
  return v;
}

// The class row of the colour the choice shows (the second list's entry the colour selection stands on).
int shownCar(const CarState& s, const CarLists& lists, const Variants& v) { return lists.b[static_cast<int>(s.colourSel) + v.at]; }

// Case 8 of `0x2694D0`: the colour choice (the drawing in mode 2). Writes the record's chosen car and its new-car notice.
void colourStep(MenuKit& kit, CarState& s, const CarLists& lists) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  career::Record& record = kit.record();
  const int place = asInt(s.listSel);
  const Variants v = variantsOf(kit, lists, place);
  s.colourSel = kit.word(word::kSelH);
  if (v.count == 1) hintSet(kit, kHintColourOne, 0xC);
  else hintSet(kit, kHintColourMany, 1);
  kit.listNav(kColourNav, v.count, 3, 0, 3);
  if (skipsGearbox()) {
    if (sub == 2 || (sub < 2 && kit.listConfirm(kColourConfirm, 0) != 0)) {
      sub = 2;
      if (kit.fadeOutStep(kGearFadeOut)) {
        kit.word(word::kTimer18) = 0;
        flag += 2;
        sub = 0;
      }
    }
  } else if (kit.listConfirm(kColourConfirm, 0) != 0) {
    ++flag;
    kit.word(word::kSelV) = asWord(record.car_select_choice);
    s.paint[1] = carHalf(kit, lists.a[place] + asInt(s.colourSel), 5);
  }
  const int shown = shownCar(s, lists, v);
  const std::uint32_t cls = carHalf(kit, shown, 1);
  select_car::drawCarScreen(kit, s, lists.a, modPlateOr(lists.a[place] + asInt(s.colourSel), asInt(kit.exeByte(0x304D93 + cls * 0x2E))), place, asInt(cls), v.count, 2);
  // RR2 project: a mod car is recorded as its pack's base row (every rule of the game reads a car of the game) and chosen beside the record (assets::setChosenModRow).
  const int chosen = lists.a[place] + asInt(s.colourSel);
  assets::setChosenModRow(chosen);
  record.selected_car = static_cast<std::int16_t>(baseRowOf(chosen));
  // RR2 project: a mod car's engine has its own text.
  const std::uint32_t engineText = assets::kModEngineTextFirst + asWord(assets::modPackOfRow(shown));
  kit.word(word::kTextId) = assets::isModCarRow(shown) && assets::modCarText(engineText) != nullptr ? engineText : asWord(baseRowOf(shown) + 0x16);
  // RR2 project: a mod car never claims the game's car it races as (-1: `claimNewCar` claims nothing); its own win is the results' (assets::claimModWin).
  record.new_car_notice = assets::isModCarRow(chosen) ? std::int8_t{-1} : static_cast<std::int8_t>(static_cast<std::int8_t>(record.car_state[static_cast<std::size_t>(baseRowOf(lists.a[place + asInt(s.colourSel)]))]) < 2 ? 0 : -1);
  if (!(skipsGearbox() && sub == 2) && kit.listCancel(kColourCancel, 0) != 0) {
    kit.word(word::kSelH) = s.listSel;
    --flag;
    sub = 0;
  }
}

// Case 9: the gearbox choice (the drawing in mode 3): the leaving fade after the choice, the cancel back to the colours. Writes the record's gearbox choice.
void gearboxStep(MenuKit& kit, CarState& s, const CarLists& lists) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  career::Record& record = kit.record();
  hintSet(kit, kHintGearbox, 2);
  if (sub == 0xFFFFFFFFu && kit.fadeInStep(kGearFadeIn) == 1) sub = 1;
  const int place = asInt(s.listSel);
  const Variants v = variantsOf(kit, lists, place);
  s.paint[2] = kit.word(word::kSelV);
  bool leaving = sub == 2;
  if (!leaving && sub == 1 && kit.listConfirm(kGearConfirm, 0) != 0) leaving = true;
  if (leaving) {
    if (!kit.fadeOutStep(kGearFadeOut)) {
      sub = 2;
    } else {
      kit.word(word::kTimer18) = 0;
      ++flag;
      record.car_select_choice = static_cast<std::int8_t>(kit.word(word::kSelV));
      sub = 0;
    }
  }
  if (sub == 1) {
    if (kit.listCancel(kGearCancel, 0) != 0) {
      --flag;
      kit.word(word::kSelH) = s.colourSel;
    }
    if (sub == 1) kit.listNav(kGearNav, 2, 0, 0, 0);
  }
  const std::uint32_t colour = kit.colour(kGearColour, 0xFB);
  kit.sprite(kGearSprite, 0x6E, 0x185, asInt(kit.word(word::kSelV)) * 0x44 + 0x70, 0xFFFFFF, 1, colour);
  const int shown = shownCar(s, lists, v);
  const std::uint32_t cls = carHalf(kit, shown, 1);
  select_car::drawCarScreen(kit, s, lists.a, modPlateOr(lists.a[place] + asInt(s.colourSel), asInt(kit.exeByte(0x304D93 + cls * 0x2E))), place, asInt(cls), v.count, 3);
  const std::int32_t sheet = assets::modSheetRow(assets::modCarOfRow(shown), asInt(cls));   // RR2 project: the gears of the car it drives as
  kit.word(word::kTextId) = asWord(static_cast<std::int8_t>(kit.exeByte(0x304DAC + asWord(sheet) * 0x2E)) * 2 + asInt(s.paint[2]) + 0x31);
}

// Case 10: the engine page (`0x268BD8`), then the leaving fade (the scene's fill rises to black over 0x50 ticks) and the hand-over to the runner: the flag word becomes 0xB and the state word moves on. A cancel
// fades the page out and returns to the gearbox (not walked).
void enginePageStep(MenuKit& kit, CarState& s, const CarLists& lists) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  const int place = asInt(s.listSel);
  hintSet(kit, kEngineHint, 0xC);
  const Variants v = variantsOf(kit, lists, place);
  if (sub == 0 && kit.fadeInStep(kEngineFadeIn) == 1) sub = 1;
  const bool dealer = atDealer(), afforded = !dealer || assets::team::canBuy(lists.a[place]);
  if (sub == 1 && !afforded && kit.pads().pad[0].decision != 0) kit.sound(kEngineConfirm, SoundFn::Cue, {0x235, 0xFFFF, 3});
  if (sub == 2 || (sub == 1 && afforded && kit.listConfirm(kEngineConfirm, 0) != 0)) {
    if (timer18 < 0x3D) car::sceneFill(kit, kEngineFillRise, 0, 0, 0, (timer18 * 0x7F) / 0x3C);
    else car::sceneFill(kit, kEngineFillHold, 0, 0, 0, 0x80);
    if (timer18 == 0x50) {
      flag = 0xB;
      s.entered = 0;   // the next entry derives the mode, course and direction again
      ++kit.word(word::kState);
      kit.word(word::kPrelude) = kPreludeNone;
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      kit.word(word::kCounter) = 0;
      sub = 0;
    } else {
      sub = 2;
    }
    timer18 += 1;
  }
  if (sub == 3 || (sub == 1 && kit.listCancel(kEngineCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kEngineFadeOut)) {
      sub = 3;
    } else {
      sub = 0xFFFFFFFFu;
      flag -= dealer ? 2 : 1;
    }
  }
  const std::uint32_t cls = carHalf(kit, shownCar(s, lists, v), 1);
  const std::vector<int> rows = select_car::listRows(lists.a, lists.countA);
  const int slot = static_cast<int>(std::find(rows.begin(), rows.end(), lists.a[place]) - rows.begin()) % static_cast<int>(view::kMaxCars);   // (as the list's cars: `view::car_list_focus_word`)
  select_car::drawEnginePage(kit, s, slot, asInt(modelOf(kit, lists.a[place])), asInt(cls), static_cast<std::int8_t>(kit.record().car_select_choice),
                             assets::isModCarRow(lists.a[place]) ? assets::modCarOfRow(lists.a[place] + asInt(s.colourSel)) : nullptr);
  kit.word(word::kTextId) = 0x41;
  if (!dealer) return;
  const std::string price = assets::team::moneyText(assets::team::carPrice(lists.a[place])), money = assets::team::moneyText(assets::team::team().money);
  const std::int32_t asked = assets::team::fameToBuy(lists.a[place]), fame = assets::team::team().fame;
  kit.word(word::kTextId) = fame < asked ? assets::team::setText(kDealerTexts + 2, "EXTRA cars are for well known teams. This one needs fame " + std::to_string(asked) + ", your team has " + std::to_string(fame) + ".")
                            : afforded ? assets::team::setText(kDealerTexts, "Buy this car for " + price + "? Your team has " + money + ".")
                                       : assets::team::setText(kDealerTexts + 1, "This car costs " + price + ". Your team has only " + money + ".");
}

// A row that starts inside the screen: the hand-over is what the Grand Prix runner writes when the class screen ends (the course of the class's first round, the direction of class 3).
void startMidScreen(MenuKit& kit, CarState& s) {
  const int classValue = static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress));
  const int classRow = (kit.record().gp_progress < 5 || classValue < 1 || classValue > 3) ? classValue : 6;
  s.entered = 1;
  s.mode = 0;
  s.course = runner::roundCourse(kit, asWord(classRow), 0);
  s.reverse = classValue == 3 ? 1u : 0u;
  s.cameraZ = s.smooth = car::bits(-1800.0f);   // the screen's entry: the camera at its first place
  const auto& outside = kit.state().outside;
  if (outside[outside_word::kSeedValid] != 0) {   // a row that starts mid-screen: the game's own words as the trace holds them at the tick before
    s.cameraZ = outside[outside_word::kSeedCarCameraZ];
    s.cameraYaw = outside[outside_word::kSeedCarCameraYaw];
    s.smooth = outside[outside_word::kSeedCarSmooth];
    s.listSel = outside[outside_word::kSeedCarListSel];
    s.colourSel = outside[outside_word::kSeedCarColourSel];
    s.pulse = static_cast<std::int32_t>(outside[outside_word::kSeedCarPulse]);
    s.pulseFalling = outside[outside_word::kSeedCarPulseFalling];
    s.gearPulse = static_cast<std::int32_t>(outside[outside_word::kSeedCarGearPulse]);
  }
}

// Flag 0: the screen's fade in, then the layout and the stop of the music and the jobs.
void stepFadeIn(MenuKit& kit, CarState& s) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  kit.word(word::kPrelude) = kPreludeNone;
  if (sub == 0) {
    const int stepped = kit.fadeInStep(kFadeIn);
    if (stepped == 1) {
      kit.layoutBlock(kLayoutIntro, kit.state().outside[outside_word::kLayoutCarSelect]);
      ++flag;
      sub = 1;
      kit.word(word::kSelV) = 0;
      kit.word(word::kSelH) = 0;
      s.loopIndex = 0;
    } else if (stepped == 2) {
      kit.word(word::kTimer20) = 0;
      kit.sound(kStopMusic, SoundFn::MusicStop, {});
      kit.sound(kStopJobs, SoundFn::Fn2A0898, {});
      kit.sound(kVoiceDuck, SoundFn::Fn2A0460, {0x28A, 700, 0xFFFF, 0xFFFF, 2});
    }
  }
}

// Flag 2: the resets the game makes before the cars load; goes on to the flag's next step.
void resetCarLoad(MenuKit& kit, CarState& s) {
  kit.word(word::kSelH) = 0;
  kit.word(word::kCounter) = 0;
  kit.word(kWord854) = 0;
  s.cameraZ = car::bits(-1800.0f);   // 0x1DE0E28, 0x1DE0E14, 0x333F3C and 0x333F34 are reset here by the game
  s.cameraYaw = kit.exeWord(0x33363C);
  s.colourSel = s.listSel = 0;
  kit.word(kWord848) = kit.exeWord(0x333640);
  kit.word(kWord84C) = kit.exeWord(0x33363C);
  s.carStage = 0;
  s.carSlot = 0;
  s.loopIndex = 0;
  std::memset(s.files, 0, sizeof s.files);
  ++kit.word(word::kFlag);
}

// Flag 3: the car models of the first list, one a step.
void stepCarModels(MenuKit& kit, CarState& s, const CarLists& lists) {
  // RR2 project: a mod car reads no file of the disc (its pack is in memory): its step is the next car's, and its load takes no slot of the three tables.
  if (assets::isModCarRow(lists.a[s.loopIndex])) {
    ++s.loopIndex;
    if (s.loopIndex == static_cast<std::uint32_t>(lists.countA)) {
      s.loopIndex = 0;
      ++kit.word(word::kFlag);
    }
    return;
  }
  std::uint32_t model = carHalf(kit, lists.a[s.loopIndex], 0);
  std::uint32_t second = kit.record().emblem_index;
  std::uint32_t third = kit.record().emblem_variant;
  if (model > 0x10) model = 0x11;
  if (model > 0xB) second = third = 0;
  if (carModelStep(kit, s, model, second, third)) {
    ++s.loopIndex;
    if (s.loopIndex == static_cast<std::uint32_t>(lists.countA)) {
      s.loopIndex = 0;
      ++kit.word(word::kFlag);
    }
  }
}

// Flag 4: the library files of the second list's engines, one a step.
void stepEngineFiles(MenuKit& kit, CarState& s, const CarLists& lists) {
  const std::uint32_t entry = carHalf(kit, lists.b[s.loopIndex], 1);
  if (libraryFile(kit, s, entry + 0x21E)) return;
  ++s.loopIndex;
  if (s.loopIndex == static_cast<std::uint32_t>(lists.countB)) {
    s.loopIndex = 0;
    ++kit.word(word::kFlag);
  }
}

// Flag 6: the second resource; once loaded the help strip, the text, and the music of track 5.
void stepSecondResource(MenuKit& kit, int opening) {
  const int loaded = resourceLoad(kit, kResourceB, 0x2F4, 1, 2);
  if (loaded == 1) {
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    ++kit.word(word::kFlag);
    kit.word(word::kTextId) = 0x3F;
    kit.word(word::kSubMode) = 0xFFFFFFFEu;
    kit.word(word::kSelH) = asWord(opening);
    if (kit.sound(kMusicQueryIn, SoundFn::MusicQuery, {}) != 5) kit.sound(kMusicStartIn, SoundFn::MusicStart, {5, 1});
  }
}

// The tail of `0x2694D0`: the timer, the music at timer 0x3D8 and the track 5 restart (sites from the disassembly, not walked; the loading animation `0x245A88` of flags 1 to 5 is not drawn: request u1b-car-scene.md).
void stepTimerAndMusic(MenuKit& kit) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  if (timer20 < 0x7FFFFFFFu) timer20 += 1;
  if (flag - 1 >= 5 && timer20 == 0x3D8) {
    if (flag < 7) kit.word(kWord854) = 1;
    else kit.sound(0x26A880, SoundFn::MusicGo, {});
  }
  if (flag > 6 && kit.word(kWord854) == 1) {
    kit.word(kWord854) = 0;
    if (kit.sound(0x26A8B0, SoundFn::MusicQuery, {}) != 5) kit.sound(0x26A8C4, SoundFn::MusicStart, {5, 0});
  }
}

}  // namespace

void enterSelectCar(MenuKit& kit, std::size_t row, const SelectCarArgs& args) {
  CarState s;
  s.entered = 1;
  s.mode = args.mode;
  s.course = args.course;
  s.reverse = args.reverse;
  s.cameraZ = s.smooth = car::bits(-1800.0f);
  writePool(kit.state(), row, s);
}

MenuResult stepSelectCar(MenuKit& kit, std::size_t row) {
  CarState s = readPool<CarState>(kit.state(), row);
  if (s.entered == 0) startMidScreen(kit, s);
  std::uint32_t& flag = kit.word(word::kFlag);
  CarLists lists = buildLists(kit, s.mode);
  if (flag == 7 && stepPaint(kit, lists)) lists = buildLists(kit, s.mode);
  if (flag >= 2 && flag < 7) {   // RR2 project: a list that opens on another car than its first: the loads begin round it, and the camera stands at it
    if (const int opening = openingPlace(lists); opening > 0) {
      s.listSel = asWord(opening);
      s.cameraZ = car::bits(static_cast<float>(opening) * 200.0f - 1800.0f);
    }
  }
  if (flag >= 2 && flag <= 7) {   // the host's plan, from the car loads to the list's end (playtest 2.3, 2.4): the engines are those case 4 reads
    int engines[kMaxList];
    for (int i = 0; i < lists.countB; ++i) engines[i] = asInt(carHalf(kit, lists.b[i], 1));
    select_car::planRequests(kit, s, lists.a, lists.countA, engines, lists.countB);
  }

  switch (flag) {
    case 0:
      stepFadeIn(kit, s);
      break;
    case 1:
      if (courseDataStep(kit, s)) ++flag;
      break;
    case 2:
      resetCarLoad(kit, s);
      [[fallthrough]];
    case 3:
      stepCarModels(kit, s, lists);
      break;
    case 4:
      stepEngineFiles(kit, s, lists);
      break;
    case 5:
      if (resourceLoad(kit, kResourceA, 0x2E8, 2, 2) == 1) ++flag;
      break;
    case 6:
      stepSecondResource(kit, openingPlace(lists));
      break;
    case 7:
      listStep(kit, s, lists);
      break;
    case 8:
      colourStep(kit, s, lists);
      break;
    case 9:
      gearboxStep(kit, s, lists);
      break;
    case 10:
      enginePageStep(kit, s, lists);
      break;
    default:
      break;
  }
  stepTimerAndMusic(kit);
  writePool(kit.state(), row, s);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
