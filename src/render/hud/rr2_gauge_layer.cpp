#include "render/hud/rr2_gauge_layer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "assets/hud/hud_art.h"
#include "render/hud/hud_layer.h"

namespace kamata::render::hud {

namespace {

using Gauge = assets::Rr2Gauge;
using Place = Gauge::Place;

// The PSP's picture is 272 rows high and the gauge stands in its bottom right corner, 128 a side. The layer's units are not square (layer2d.h): the output's height is 448 of them down and
// 480 across, so a round face needs a scale for each way: 480 / 272 and 448 / 272, or rather the nearest eighths, those of the gauge's pictures (tools/rr2_gauges/make.py). A pixel of the pictures is
// then one of the layer's, whole and not smoothed, as RRV's own gauges have them: they look as sharp as those, no more and no less.
constexpr float kAcross = 14.0f / 8.0f, kDown = 13.0f / 8.0f;
constexpr float kRadians = 0.017453292519943295f;
constexpr float kDigitStep = 10.0f, kMphInKmh = 0.621371f;
constexpr std::int32_t kMostSpeed = 999;

struct Cell {
  float x, y, w, h;   // on the sheet of the pieces, in units
};

class Painter {
 public:
  Painter(Layer2d& layer, const Gauge& gauge, float width) : layer_(layer), gauge_(gauge), left_(std::floor(width - Gauge::kUnits * kAcross)), top_(kLayer2dHeight - Gauge::kUnits * kDown) {}

  void whole(std::int32_t sheet) { quad(sheet, {0, 0, Gauge::kUnits, Gauge::kUnits}, {0, 0, 1, 1}); }

  void piece(const Cell& cell, Place at) { quad(gauge_.pieces, {at[0], at[1], cell.w, cell.h}, onSheet(cell)); }

  // A needle's piece points left: `hub` of it stands on `pivot` of the face, turned clockwise. Its corners are turned in the face's own units: the layer's turn of a quad would bend it, its units
  // not being square.
  void needle(const Cell& cell, Place pivot, Place hub, float degrees) {
    const float c = std::cos(degrees * kRadians), s = std::sin(degrees * kRadians);
    const auto corner = [&](float right, float down) {
      const float dx = right * cell.w - hub[0], dy = down * cell.h - hub[1];
      return Corner{x(pivot[0] + dx * c - dy * s), y(pivot[1] + dx * s + dy * c), (cell.x + right * cell.w) / Gauge::kUnits, (cell.y + down * cell.h) / Gauge::kPiecesHeight};
    };
    const Corner a = corner(0, 0), b = corner(1, 0), d = corner(1, 1), e = corner(0, 1);
    triangle(gauge_.pieces, a, b, d, Filter2d::Linear);   // a turned picture: smoothed, or its edges would be steps
    triangle(gauge_.pieces, a, d, e, Filter2d::Linear);
  }

  // The part of the bars' picture between two of their lines.
  void bar(std::int32_t sheet, const Gauge::Bar& from, const Gauge::Bar& to) {
    triangle(sheet, onFace(from.outer), onFace(to.outer), onFace(to.inner), Filter2d::Point);
    triangle(sheet, onFace(from.outer), onFace(to.inner), onFace(from.inner), Filter2d::Point);
  }

 private:
  struct Corner {
    float x, y, u, v;
  };

  float x(float unit) const { return left_ + unit * kAcross; }
  float y(float unit) const { return top_ + unit * kDown; }
  Corner onFace(Place at) const { return {x(at[0]), y(at[1]), at[0] / Gauge::kUnits, at[1] / Gauge::kUnits}; }
  static Cell onSheet(const Cell& c) { return {c.x / Gauge::kUnits, c.y / Gauge::kPiecesHeight, c.w / Gauge::kUnits, c.h / Gauge::kPiecesHeight}; }

  void quad(std::int32_t sheet, const Cell& place, const Cell& uv) {
    Quad2d q;
    q.x = std::round(x(place.x));
    q.y = std::round(y(place.y));
    q.width = place.w * kAcross;
    q.height = place.h * kDown;
    q.u0 = uv.x;
    q.v0 = uv.y;
    q.u1 = uv.x + uv.w;
    q.v1 = uv.y + uv.h;
    q.pivotX = q.x;
    q.pivotY = q.y;
    q.filter = Filter2d::Point;
    q.texture = hudTextureId(static_cast<std::size_t>(sheet));
    layer_.quads.push_back(q);
  }

  void triangle(std::int32_t sheet, const Corner& a, const Corner& b, const Corner& c, Filter2d filter) {
    Triangle2d t;
    t.x0 = a.x, t.y0 = a.y, t.u0 = a.u, t.v0 = a.v;
    t.x1 = b.x, t.y1 = b.y, t.u1 = b.u, t.v1 = b.v;
    t.x2 = c.x, t.y2 = c.y, t.u2 = c.u, t.v2 = c.v;
    t.texture = hudTextureId(static_cast<std::size_t>(sheet));
    t.filter = filter;
    t.quadsBefore = static_cast<std::uint32_t>(layer_.quads.size());
    layer_.triangles.push_back(t);
  }

  Layer2d& layer_;
  const Gauge& gauge_;
  float left_, top_;
};

// The boost needle's part of its way. The race has no boost to show (its engines are RRV's), so it follows the revs: a little vacuum at idle, all of it from two thirds of the scale on.
float boostAt(const Gauge& gauge, float revs) {
  constexpr float kIdle = 0.15f, kFrom = 0.2f, kFull = 0.66f;
  const float way = std::clamp((revs / gauge.top - kFrom) / (kFull - kFrom), 0.0f, 1.0f);
  return kIdle + (0.94f - kIdle) * way * way * (3.0f - 2.0f * way);
}

// Whether the picture that warns is shown now: five times a second, by the race's frame counter (60 a second), which runs from the countdown on; the race's time does not run before the start line is crossed. It stands still with the race.
bool warningLit(const view::HudFacts& hud) {
  constexpr std::int32_t kHalfTicks = 6;
  return hud.frame / kHalfTicks % 2 == 0;
}

}  // namespace

void appendRr2Gauge(Layer2d& layer, const assets::HudArt& art, const view::HudFacts& hud, float width) {
  const Gauge& gauge = art.rr2;
  if (!gauge.present() || hud.raceMode == core::RaceMode::TwoPlayers) return;
  const std::size_t night = hud.lit ? 1 : 0;
  const float revs = static_cast<float>(std::max(hud.revs, 0));
  Painter paint(layer, gauge, width);
  const bool over = revs >= gauge.redline, blinks = over && gauge.warning >= 0;
  paint.whole(gauge.face[night]);
  if (blinks && gauge.edges.empty()) {
    if (warningLit(hud)) paint.whole(gauge.warning);
  } else if (blinks) {
    if (warningLit(hud))
      for (std::size_t k = 0; k + 1 < gauge.edges.size(); ++k) paint.bar(gauge.warning, gauge.edges[k], gauge.edges[k + 1]);
  } else if (!gauge.edges.empty()) {
    const auto lit = std::clamp(static_cast<std::int32_t>(gauge.reading(revs)), 0, static_cast<std::int32_t>(gauge.edges.size()) - 1);
    for (std::size_t k = 0; k < static_cast<std::size_t>(lit); ++k) paint.bar(gauge.bars[night], gauge.edges[k], gauge.edges[k + 1]);
  }
  if (over && !blinks) paint.piece({32, 48, 16, 16}, {gauge.lamp[0] - 4.0f, gauge.lamp[1] - 4.0f});   // the light around the 8 x 8 lamp
  const std::size_t box = hud.manual != 0 ? 0 : 1;
  paint.piece({16.0f * static_cast<float>(box), 48, 16, 8}, gauge.shift[box]);
  const std::int32_t gear = std::clamp(hud.gear, 0, static_cast<std::int32_t>(gauge.gears.size()) - 1);   // the car's gear counts from 0: first is 0, as in the game's own HUDs
  paint.piece({16.0f * static_cast<float>(gear), 32, gauge.gearCell, gauge.gearCell}, gauge.gears[static_cast<std::size_t>(gear)]);
  const std::int32_t speed = std::clamp(art.kmh ? hud.shownSpeed : static_cast<std::int32_t>(static_cast<float>(hud.shownSpeed) * kMphInKmh), 0, kMostSpeed);
  const std::array<std::int32_t, 3> digits{speed / 100, speed / 10 % 10, speed % 10};
  for (std::size_t k = 0; k < digits.size(); ++k) {
    const Cell cell{static_cast<float>(digits[k] % 8) * 16.0f, static_cast<float>(digits[k] / 8) * 16.0f, 16, 16};
    paint.piece(cell, {gauge.digits[0] + kDigitStep * static_cast<float>(k), gauge.digits[1]});
  }
  paint.piece({(art.kmh ? 0.0f : 64.0f) + 32.0f * static_cast<float>(night), 80, 32, 8}, gauge.unit);
  if (gauge.hasBoost) paint.needle({64, 64, 32, 8}, gauge.boostPivot, gauge.boostHub, gauge.boostFrom + (gauge.boostTo - gauge.boostFrom) * boostAt(gauge, revs));
  if (gauge.edges.empty()) paint.needle({0, 64, 64, 8}, gauge.pivot, gauge.hub, gauge.reading(revs));
  std::stable_sort(layer.triangles.begin(), layer.triangles.end(), [](const Triangle2d& a, const Triangle2d& b) { return a.quadsBefore < b.quadsBefore; });
}

}  // namespace kamata::render::hud
