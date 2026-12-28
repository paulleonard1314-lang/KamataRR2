#pragma once
// RR2 project: the gauge of an RR2 car, mods/rr2_gauges/<body>.krg (drawn by tools/rr2_gauges): its pictures, and where its pieces go, in units of the PSP's 128 x 128 picture of a gauge.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::assets {

struct HudArt;
struct ModCarPack;

struct Rr2Gauge {
  using Place = std::array<float, 2>;
  struct Bar { Place outer{}, inner{}; };   // the line where a bar begins (and the one before it ends)
  // The pieces' cells on their sheet (units; tools/rr2_gauges/gauges.py `Pieces`): eight digits a row, the gears from 1, MT and AT, the lamp, the two needles, km/h by day and by night, mph likewise.
  static constexpr float kUnits = 128.0f, kPiecesHeight = 88.0f;

  std::array<std::int32_t, 2> face{-1, -1}, bars{-1, -1};   // sheets of `HudArt::sheets`, by day and with the lights on; `bars` of a gauge with bars in place of a needle
  std::int32_t warning = -1;      // the picture that blinks from the red line on, in place of the lamp: over the bars' whole scale, or, with a needle, over the whole face and under its pieces; -1: the gauge has none
  std::int32_t pieces = -1;
  Place lamp{}, digits{};         // the corners: the lamp's 8 x 8, the first of the three 16 x 16 digits, 10 apart
  std::array<Place, 2> shift{};   // MT's and AT's 16 x 8
  float gearCell = 0.0f;
  std::array<Place, 7> gears{};
  Place unit{};                   // the unit's 32 x 8
  float redline = 0.0f;           // the revs the lamp lights at
  bool hasBoost = false;
  Place boostPivot{}, boostHub{};
  float boostFrom = 0.0f, boostTo = 0.0f;   // degrees, clockwise from a needle that points left
  Place pivot{}, hub{};           // on the face, and on the needle's 64 x 8
  float first = 0.0f, each = 0.0f;   // at 1000 revs, and for every 1000 more: degrees, or bars
  bool slow = false;              // half as much below 1000
  float top = 0.0f;               // the revs the scale ends at
  std::vector<Bar> edges;         // one more than the bars

  bool present() const { return pieces >= 0; }
  // What the needle (degrees) or the bars (their number) show at `revs`.
  float reading(float revs) const;
};

// Gives `art` the gauge of the mod car `car` (none for no car, a car with no gauge of its own or a file that does not read: the race keeps the stock gauge).
void loadRr2Gauge(HudArt& art, const ModCarPack* car);

}  // namespace kamata::assets
