#include "render/hud/rr2_gauge_layer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "assets/hud/hud_art.h"
#include "render/hud/hud_layer.h"

namespace kamata::render::hud {

namespace {

using Gauge = assets::Rr2Gauge;
using Place = Gauge::Place;

constexpr float kScale = kLayer2dShownRows / 272.0f;   // the PSP's picture is 272 rows high and the gauge stands in its bottom right corner, 128 a side
constexpr float kStill = 1e-6f;                         // an angle too small to see: a quad with none is moved to whole pixels, and the gauge's pieces must stay where its face has them
constexpr float kRadians = 0.017453292519943295f;
constexpr float kDigitStep = 10.0f, kMphInKmh = 0.621371f;
constexpr std::int32_t kMostSpeed = 999;

struct Cell {
  float x, y, w, h;   // on the sheet of the pieces, in units
};

class Painter {
 public:
  Painter(Layer2d& layer, const Gauge& gauge, float width) : layer_(layer), gauge_(gauge), left_(width - Gauge::kUnits * kScale), top_(kLayer2dShownRows - Gauge::kUnits * kScale) {}

  void whole(std::int32_t sheet) { quad(sheet, {0, 0, Gauge::kUnits, Gauge::kUnits}, {0, 0, 1, 1}); }

  void piece(const Cell& cell, Place at) { quad(gauge_.pieces, {at[0], at[1], cell.w, cell.h}, onSheet(cell)); }

  // A needle's piece points left: `hub` of it stands on `pivot` of the face, turned clockwise.
  void needle(const Cell& cell, Place pivot, Place hub, float degrees) {
    quad(gauge_.pieces, {pivot[0] - hub[0], pivot[1] - hub[1], cell.w, cell.h}, onSheet(cell));
    Quad2d& q = layer_.quads.back();
    q.pivotX = x(pivot[0]);
    q.pivotY = y(pivot[1]);
    q.angle = degrees * kRadians + kStill;
  }

  // The part of the bars' picture between two of their lines.
  void bar(std::int32_t sheet, const Gauge::Bar& from, const Gauge::Bar& to) {
    triangle(sheet, from.outer, to.outer, to.inner);
    triangle(sheet, from.outer, to.inner, from.inner);
  }

 private:
  float x(float unit) const { return left_ + unit * kScale; }
  float y(float unit) const { return top_ + unit * kScale; }
  static Cell onSheet(const Cell& c) { return {c.x / Gauge::kUnits, c.y / Gauge::kPiecesHeight, c.w / Gauge::kUnits, c.h / Gauge::kPiecesHeight}; }

  void quad(std::int32_t sheet, const Cell& place, const Cell& uv) {
    Quad2d q;
    q.x = x(place.x);
    q.y = y(place.y);
    q.width = place.w * kScale;
    q.height = place.h * kScale;
    q.u0 = uv.x;
    q.v0 = uv.y;
    q.u1 = uv.x + uv.w;
    q.v1 = uv.y + uv.h;
    q.pivotX = q.x;
    q.pivotY = q.y;
    q.angle = kStill;
    q.texture = hudTextureId(static_cast<std::size_t>(sheet));
    layer_.quads.push_back(q);
  }

  void triangle(std::int32_t sheet, Place a, Place b, Place c) {
    Triangle2d t;
    t.x0 = x(a[0]), t.y0 = y(a[1]), t.u0 = a[0] / Gauge::kUnits, t.v0 = a[1] / Gauge::kUnits;
    t.x1 = x(b[0]), t.y1 = y(b[1]), t.u1 = b[0] / Gauge::kUnits, t.v1 = b[1] / Gauge::kUnits;
    t.x2 = x(c[0]), t.y2 = y(c[1]), t.u2 = c[0] / Gauge::kUnits, t.v2 = c[1] / Gauge::kUnits;
    t.texture = hudTextureId(static_cast<std::size_t>(sheet));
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

}  // namespace

void appendRr2Gauge(Layer2d& layer, const assets::HudArt& art, const view::HudFacts& hud, float width) {
  const Gauge& gauge = art.rr2;
  if (!gauge.present() || hud.raceMode == core::RaceMode::TwoPlayers) return;
  const std::size_t night = hud.lit ? 1 : 0;
  const float revs = static_cast<float>(std::max(hud.revs, 0));
  Painter paint(layer, gauge, width);
  paint.whole(gauge.face[night]);
  if (!gauge.edges.empty()) {
    const auto lit = std::clamp(static_cast<std::int32_t>(gauge.reading(revs)), 0, static_cast<std::int32_t>(gauge.edges.size()) - 1);
    for (std::size_t k = 0; k < static_cast<std::size_t>(lit); ++k) paint.bar(gauge.bars[night], gauge.edges[k], gauge.edges[k + 1]);
  }
  if (revs >= gauge.redline) paint.piece({32, 48, 16, 16}, {gauge.lamp[0] - 4.0f, gauge.lamp[1] - 4.0f});   // the light around the 8 x 8 lamp
  const std::size_t box = hud.manual != 0 ? 0 : 1;
  paint.piece({16.0f * static_cast<float>(box), 48, 16, 8}, gauge.shift[box]);
  const std::int32_t gear = std::clamp(hud.gear, 1, static_cast<std::int32_t>(gauge.gears.size())) - 1;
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
