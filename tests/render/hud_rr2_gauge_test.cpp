// RR2 project: an RR2 car's gauge (assets/hud/rr2_gauge.h, render/hud/rr2_gauge_layer.h) from a file made here, and the speed's unit on RRV's own gauges (assets/hud/kmh_label.h).
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/hud/hud_art.h"
#include "assets/hud/kmh_label.h"
#include "assets/mod_car.h"
#include "check.h"
#include "render/hud/hud_layer.h"
#include "render/hud/rr2_gauge_layer.h"

using namespace kamata;
using namespace kamata::render;
using namespace kamata::render::hud;

namespace {

void word(std::string& out, std::uint32_t v) {
  for (int k = 0; k < 4; ++k) out += static_cast<char>(v >> (8 * k) & 0xFF);
}

// A gauge's file: the 41 numbers of `Rr2Gauge`, `bars` bars and 3 or 5 pictures of 4 x 2 pixels: a run of six, then two loose ones.
std::string fileOf(std::size_t bars) {
  std::vector<float> n = {60, 32, 50, 100, 40, 51, 40, 59, 16};   // the lamp, the digits, MT, AT, the gear's cell
  for (int gear = 0; gear < 7; ++gear) n.insert(n.end(), {57, static_cast<float>(10 * gear)});
  n.insert(n.end(), {84, 112, 7000});                               // the unit, the red line
  n.insert(n.end(), {1, 20, 108, 13, 3, -90, 180});                 // the boost needle
  n.insert(n.end(), {64, 70, 52, 4});                               // the needle
  n.insert(n.end(), bars == 0 ? std::initializer_list<float>{-50, 25, 1, 9000} : std::initializer_list<float>{2, 4, 0, 5000});
  if (bars > 0)
    for (std::size_t k = 0; k <= bars; ++k) n.insert(n.end(), {static_cast<float>(k), 10, static_cast<float>(k), 20});
  std::string out = "KRG1";
  word(out, static_cast<std::uint32_t>(n.size()));
  out.append(reinterpret_cast<const char*>(n.data()), n.size() * sizeof(float));
  const std::uint32_t pictures = bars > 0 ? 5 : 3;
  word(out, pictures);
  for (std::uint32_t k = 0; k < pictures; ++k) {
    word(out, 4);
    word(out, 2);
    word(out, 6 + 10);
    out += std::string("\x06\x00", 2) + "abcd" + std::string("\x02\x80", 2) + "efghijkl";
  }
  return out;
}

struct Folder {
  std::filesystem::path mods = std::filesystem::temp_directory_path() / "kamata_rr2_gauge_test";
  assets::ModCarPack car;
  Folder() {
    std::filesystem::create_directories(mods / "rr2_gauges");
    car.name = "fiera_0_s";
    car.folder = mods / "cars" / car.name;
  }
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(mods, ignored);
  }
  assets::HudArt load(const std::string& bytes) {
    std::ofstream(mods / "rr2_gauges" / "fiera_0.krg", std::ios::binary) << bytes;
    assets::HudArt art;
    art.sheets.resize(2);
    assets::loadRr2Gauge(art, &car);
    return art;
  }
};

void theFileIsReadWholeOrNotAtAll() {
  Folder folder;
  const std::string good = fileOf(0);
  const auto art = folder.load(good);
  CHECK(art.rr2.present() && art.sheets.size() == 5 && art.rr2.face[0] == 2 && art.rr2.face[1] == 3 && art.rr2.pieces == 4 && art.rr2.edges.empty());
  CHECK(art.sheets[2].width == 4 && art.sheets[2].height == 2 && std::string(art.sheets[2].rgba.begin(), art.sheets[2].rgba.end()) == "abcdabcdabcdabcdabcdabcdefghijkl");
  CHECK(art.rr2.gears[6][1] == 60.0f && art.rr2.redline == 7000.0f && art.rr2.hasBoost && art.rr2.boostTo == 180.0f && art.rr2.pivot[1] == 70.0f && art.rr2.top == 9000.0f);
  // 1000 revs to the first angle, half the step below it, no further than the scale's end.
  CHECK(art.rr2.reading(1000) == -50.0f && art.rr2.reading(3000) == 0.0f && art.rr2.reading(0) == -62.5f && art.rr2.reading(20000) == 150.0f);
  for (const std::size_t size : {std::size_t{0}, std::size_t{3}, std::size_t{40}, good.size() - 1}) {
    const auto cut = folder.load(good.substr(0, size));
    CHECK(!cut.rr2.present() && cut.sheets.size() == 2);
  }
  std::string wrong = good;
  wrong[good.size() - 16] = 7;   // a run longer than the picture
  CHECK(!folder.load(wrong).rr2.present());
}

void theGaugeIsDrawnInItsCorner() {
  Folder folder;
  assets::HudArt art = folder.load(fileOf(0));
  view::HudFacts facts;
  facts.manual = 1;
  facts.gear = 3;
  facts.shownSpeed = 200;
  facts.revs = 3000;
  Layer2d layer;
  layer.quads.resize(3);
  layer.triangles.emplace_back();   // one after every quad, as the pointer's
  appendRr2Gauge(layer, art, facts, 796.0f);
  CHECK(layer.quads.size() == 3 + 7);   // the face, MT, the gear, three digits, the unit
  const Quad2d& face = layer.quads[3];
  CHECK(face.x + face.width == 796.0f && face.y + face.height == kLayer2dHeight && face.width == 224.0f && face.height == 208.0f);
  CHECK(std::abs(face.width / kLayer2dShownRows / (face.height / kLayer2dHeight) - 1.0f) < 0.01f);   // round on the screen, where 480 units across are as long as 448 down
  for (std::size_t k = 3; k < layer.quads.size(); ++k) CHECK(layer.quads[k].x == std::floor(layer.quads[k].x) && layer.quads[k].y == std::floor(layer.quads[k].y) && layer.quads[k].angle == 0.0f);
  CHECK(layer.quads[6].u0 == 1.0f / 8.0f && layer.quads[7].u0 == 2.0f / 8.0f && layer.quads[8].u0 == 4.0f / 8.0f);   // 124 mph
  CHECK(layer.quads[9].u0 == 0.5f);                                                                                    // "mph"
  // Two triangles for each needle, the boost's first. The needle at 3000 is level: its piece's corners stand 52 left and 4 above its pivot, (64, 70) of the face.
  CHECK(layer.triangles.size() == 5 && layer.triangles[3].quadsBefore == 10 && trianglesInOrder(layer));
  const Triangle2d& needle = layer.triangles[2];
  CHECK(std::abs(needle.x0 - (face.x + face.width * 12.0f / 128.0f)) < 0.01f && std::abs(needle.y0 - (face.y + face.height * 66.0f / 128.0f)) < 0.01f && std::abs(needle.y1 - needle.y0) < 0.01f);
  art.kmh = true;
  facts.revs = 7000;
  facts.lit = true;
  Layer2d lit;
  appendRr2Gauge(lit, art, facts, 796.0f);
  CHECK(lit.quads.size() == 8 && lit.quads[0].texture == hudTextureId(3));   // and the lamp
  CHECK(lit.quads[4].u0 == 2.0f / 8.0f && lit.quads[5].u0 == 0.0f && lit.quads[7].u0 == 0.25f);   // 200, "km/h" by night
  facts.raceMode = core::RaceMode::TwoPlayers;
  Layer2d half;
  appendRr2Gauge(half, art, facts, 796.0f);
  CHECK(half.quads.empty());
}

void theWholeScaleBlinksAtTheRedLine() {
  Folder folder;
  const std::string good = fileOf(10);
  const std::string picture = good.substr(good.size() - 28);
  CHECK(folder.load(good).rr2.warning == -1 && folder.load(good + "WARN" + picture.substr(0, 20)).rr2.warning == -1 && folder.load(good + "ELSE" + picture).rr2.warning == -1);
  const assets::HudArt art = folder.load(good + "WARN" + picture);
  CHECK(art.rr2.present() && art.sheets.size() == 8 && art.rr2.warning == 7);
  struct Drawn {
    std::size_t bars, warning, quads;
  };
  const auto drawn = [&](std::int32_t revs, std::uint32_t clock) {
    view::HudFacts facts;
    facts.revs = revs;
    Layer2d layer;
    appendRr2Gauge(layer, art, facts, 640.0f, clock);
    Drawn out{0, 0, layer.quads.size()};
    for (const auto& t : layer.triangles) {
      if (t.texture == hudTextureId(5)) ++out.bars;
      if (t.texture == hudTextureId(7)) ++out.warning;
    }
    return out;
  };
  const Drawn below = drawn(6999, 600), red = drawn(7000, 600), dark = drawn(7000, 606);
  CHECK(below.bars == 20 && below.warning == 0);
  CHECK(red.bars == 0 && red.warning == 20 && dark.bars == 0 && dark.warning == 0);
  CHECK(red.quads == below.quads && dark.quads == below.quads);   // and no lamp
  CHECK(drawn(7000, 605).warning == 20 && drawn(7000, 611).warning == 0 && drawn(7000, 612).warning == 20);   // with no total time yet, as before the first crossing of the line
}

void theFaceBlinksUnderANeedle() {
  Folder folder;
  const std::string good = fileOf(0);
  const assets::HudArt art = folder.load(good + "WARN" + good.substr(good.size() - 28));
  CHECK(art.rr2.present() && art.sheets.size() == 6 && art.rr2.warning == 5);
  const auto drawn = [&](std::int32_t revs, std::uint32_t clock) {
    view::HudFacts facts;
    facts.revs = revs;
    Layer2d layer;
    appendRr2Gauge(layer, art, facts, 640.0f, clock);
    return layer;
  };
  const Layer2d below = drawn(6999, 600), red = drawn(7000, 600), dark = drawn(7000, 606);
  CHECK(below.quads.size() == 7 && dark.quads.size() == 7 && red.quads.size() == 8);   // and no lamp
  const Quad2d &face = red.quads[0], &warning = red.quads[1];                           // over the face, under the pieces
  CHECK(warning.texture == hudTextureId(5) && warning.x == face.x && warning.y == face.y && warning.width == face.width && warning.height == face.height);
  CHECK(red.triangles.size() == below.triangles.size() && trianglesInOrder(red));
}

void theBarsFollowTheRevs() {
  Folder folder;
  const assets::HudArt art = folder.load(fileOf(10));
  CHECK(art.sheets.size() == 7 && art.rr2.edges.size() == 11 && art.rr2.bars[1] == 6);
  const auto bars = [&](std::int32_t revs) {
    view::HudFacts facts;
    facts.revs = revs;
    Layer2d layer;
    layer.quads.resize(1);
    layer.triangles.emplace_back();
    appendRr2Gauge(layer, art, facts, 640.0f);
    CHECK(trianglesInOrder(layer) && layer.triangles.back().quadsBefore == kAfterAllQuads);
    return (layer.triangles.size() - 1) / 2 - 1;   // the boost needle's two
  };
  CHECK(bars(0) == 0 && bars(1000) == 2 && bars(2000) == 6 && bars(2600) == 8 && bars(9000) == 10);
}

void theWordOfTheUnitIsReplaced() {
  assets::HudArt art;
  art.kind = 4;
  art.sprites.resize(5 * 8);
  art.sheets.resize(1);
  art.sheets[0].width = art.sheets[0].height = 64;
  art.sheets[0].rgba.assign(64 * 64 * 4, 0);
  const std::size_t at = 4 * (20 * 64 + 10);
  const std::uint8_t ink[4] = {250, 120, 30, 255};
  std::memcpy(&art.sheets[0].rgba[at], ink, 4);
  assets::HudArtSprite& sprite = art.sprites[4 * 8 + 7];
  sprite = {.x = 592, .y = 420, .u = 0, .v = 10, .width = 32, .height = 18, .sheet = 0, .litSheet = 0};
  assets::showKmh(art);
  CHECK(art.kmh && art.sheets.size() == 3 && sprite.sheet == 1 && sprite.litSheet == 2 && sprite.width == 31 && sprite.x + sprite.width == 592 + 32 - 3);
  const auto& picture = art.sheets[1];
  CHECK(picture.rgba.size() == static_cast<std::size_t>(sprite.width) * static_cast<std::size_t>(sprite.height) * 4 && picture.rgba[0] == 250 && picture.rgba[2] == 30 && picture.rgba[3] == 0x77);
  art.kind = 9;   // no picture of its own
  assets::showKmh(art);
  CHECK(art.kmh && art.sheets.size() == 3);
}

}  // namespace

int runHudRr2GaugeUnit() {
  g_failures = 0;
  theFileIsReadWholeOrNotAtAll();
  theGaugeIsDrawnInItsCorner();
  theBarsFollowTheRevs();
  theWholeScaleBlinksAtTheRedLine();
  theFaceBlinksUnderANeedle();
  theWordOfTheUnitIsReplaced();
  return g_failures == 0 ? 0 : 1;
}
