#include "assets/car_livery.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>

namespace kamata::assets {
namespace {

// The teams' files keep a scheme by its place here: new ones go at the end.
constexpr std::int32_t kFirstDesign = 12;
constexpr std::array<std::string_view, 24> kSchemes = {"PLAIN", "TWIN STRIPES", "CENTER STRIPE", "OFFSET STRIPE", "TWO TONE", "SIDE WEDGE", "SLASH", "HALF AND HALF", "ARROW NOSE", "CHECKERS", "WAVE", "LEFT AND RIGHT",
                                                       "CAR DESIGN 1", "CAR DESIGN 2", "CAR DESIGN 3",
                                                       "FLAMES", "BRUSH STROKES", "CITY MAP", "FADE", "DOOR PANEL", "TAIL CUT", "HOOD AND ROOF", "ARCS", "CHECKER FADE"};

using Vec = std::array<float, 3>;
using Paint = std::array<float, 3>;

unsigned channel(std::uint32_t px, unsigned c) { return (px >> (8 * c)) & 0xFF; }

// ---- The shell on the pictures ------------------------------------------------------------------------------------------------------------------------------------------------------------------------

struct Texel {
  Vec position{}, normal{};
  float size = 0;          // the texel's length on the car; 0: no shell here
};

struct Box { Vec low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f}; };

float cross2(const std::array<float, 2>& a, const std::array<float, 2>& b) { return a[0] * b[1] - a[1] * b[0]; }

void layTriangle(const LiveryTriangle& t, const LiverySheet& sheet, std::vector<Texel>& texels) {
  std::array<std::array<float, 2>, 3> at;
  for (std::size_t k = 0; k < 3; ++k) at[k] = {t.uv[k][0] * static_cast<float>(sheet.width), t.uv[k][1] * static_cast<float>(sheet.height)};
  const std::array<float, 2> ab = {at[1][0] - at[0][0], at[1][1] - at[0][1]}, ac = {at[2][0] - at[0][0], at[2][1] - at[0][1]};
  const float area = cross2(ab, ac);
  if (std::abs(area) < 1e-5f) return;
  Vec u{}, v{};
  for (std::size_t k = 0; k < 3; ++k) u[k] = t.position[1][k] - t.position[0][k], v[k] = t.position[2][k] - t.position[0][k];
  const Vec n = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
  const float size = std::sqrt(std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / std::abs(area));
  if (!(size > 0)) return;
  const auto [x0, x1] = std::minmax({at[0][0], at[1][0], at[2][0]});
  const auto [y0, y1] = std::minmax({at[0][1], at[1][1], at[2][1]});
  const int left = std::max(0, static_cast<int>(std::floor(x0 - 1))), right = std::min(static_cast<int>(sheet.width) - 1, static_cast<int>(std::ceil(x1 + 1)));
  const int top = std::max(0, static_cast<int>(std::floor(y0 - 1))), bottom = std::min(static_cast<int>(sheet.height) - 1, static_cast<int>(std::ceil(y1 + 1)));
  // half a texel past the edges, so that a seam between two triangles leaves no gap
  const auto slack = [&](const std::array<float, 2>& edge) { return 0.5f * (std::abs(edge[0]) + std::abs(edge[1])) / std::abs(area); };
  const float slackB = slack(ac), slackC = slack(ab), slackA = slack({at[2][0] - at[1][0], at[2][1] - at[1][1]});
  for (int y = top; y <= bottom; ++y) {
    for (int x = left; x <= right; ++x) {
      const std::array<float, 2> ap = {static_cast<float>(x) + 0.5f - at[0][0], static_cast<float>(y) + 0.5f - at[0][1]};
      const float b = cross2(ap, ac) / area, c = cross2(ab, ap) / area;
      if (b < -slackB || c < -slackC || b + c > 1 + slackA) continue;
      const bool inside = b >= 0 && c >= 0 && b + c <= 1;
      Texel& texel = texels[static_cast<std::size_t>(y) * sheet.width + static_cast<std::size_t>(x)];
      if (texel.size > 0 && !inside) continue;
      for (std::size_t k = 0; k < 3; ++k) {
        texel.position[k] = t.position[0][k] + b * u[k] + c * v[k];
        texel.normal[k] = t.normal[0][k] + b * (t.normal[1][k] - t.normal[0][k]) + c * (t.normal[2][k] - t.normal[0][k]);
      }
      texel.size = size;
    }
  }
}

// The shell's rim a few texels outwards: the smaller levels of the picture mix them in.
void growRim(const LiverySheet& sheet, std::vector<Texel>& texels) {
  constexpr int kRounds = 4;
  const std::size_t w = sheet.width, h = sheet.height;
  for (int round = 0; round < kRounds; ++round) {
    std::vector<std::pair<std::size_t, std::size_t>> grown;
    for (std::size_t y = 0; y < h; ++y) {
      for (std::size_t x = 0; x < w; ++x) {
        const std::size_t i = y * w + x;
        if (texels[i].size > 0) continue;
        if (x > 0 && texels[i - 1].size > 0) grown.push_back({i, i - 1});
        else if (x + 1 < w && texels[i + 1].size > 0) grown.push_back({i, i + 1});
        else if (y > 0 && texels[i - w].size > 0) grown.push_back({i, i - w});
        else if (y + 1 < h && texels[i + w].size > 0) grown.push_back({i, i + w});
      }
    }
    for (const auto& [to, from] : grown) texels[to] = texels[from];
  }
}

// How far the body is turned to its side, evened out over a short way: the corners' normals change from triangle to triangle, and a colour that ends where the top turns into the flank would end in teeth.
// Kept apart for each of the six ways that a face can look, so that a thin fin stays a side whatever lies about it.
class SideField {
 public:
  explicit SideField(const Box& box) : low_(box.low) {
    for (std::size_t k = 0; k < 3; ++k) {
      low_[k] -= 3 * kCell;
      count_[k] = static_cast<std::size_t>(std::max(0.0f, box.high[k] - low_[k]) / kCell) + 6;
    }
    for (std::size_t way = 0; way < 6; ++way) turned_[way].resize(count_[0] * count_[1] * count_[2]), weight_[way].resize(turned_[way].size());
  }
  void add(const LiveryTriangle& t) {
    Vec u{}, v{};
    for (std::size_t k = 0; k < 3; ++k) u[k] = t.position[1][k] - t.position[0][k], v[k] = t.position[2][k] - t.position[0][k];
    const Vec n = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    const float area = 0.5f * std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(area > 0)) return;
    float longest = 0;
    for (std::size_t k = 0; k < 3; ++k) {
      float far = 0;
      for (std::size_t a = 0; a < 3; ++a) far += (t.position[(k + 1) % 3][a] - t.position[k][a]) * (t.position[(k + 1) % 3][a] - t.position[k][a]);
      longest = std::max(longest, far);
    }
    const int parts = std::clamp(static_cast<int>(std::ceil(std::sqrt(longest) / (0.5f * kCell))), 1, 200);
    const float share = area / static_cast<float>(parts * parts);
    for (int i = 0; i < parts; ++i)
      for (int j = 0; j + i < parts; ++j)
        for (int half = 0; half < (i + j + 1 < parts ? 2 : 1); ++half) {
          const float b = (static_cast<float>(i) + (half != 0 ? 0.6667f : 0.3333f)) / static_cast<float>(parts), c = (static_cast<float>(j) + (half != 0 ? 0.6667f : 0.3333f)) / static_cast<float>(parts);
          Vec at{};
          for (std::size_t k = 0; k < 3; ++k) at[k] = t.position[0][k] + b * u[k] + c * v[k];
          Vec normal{};
          for (std::size_t k = 0; k < 3; ++k) normal[k] = t.normal[0][k] + b * (t.normal[1][k] - t.normal[0][k]) + c * (t.normal[2][k] - t.normal[0][k]);
          const float turned = std::abs(normal[0]);
          for (std::size_t k = 0; k < 3; ++k) {
            const std::size_t way = k * 2 + (normal[k] < 0 ? 1 : 0);
            const float much = share * std::abs(normal[k]);
            corners(at, [&](std::size_t cell, float part) { turned_[way][cell] += turned * much * part, weight_[way][cell] += much * part; });
          }
        }
  }
  // Evens it out, and once more.
  void finish() {
    for (int round = 0; round < 2; ++round)
     for (const std::size_t step : {std::size_t{1}, count_[0], count_[0] * count_[1]})
      for (auto* fields : {&turned_, &weight_})
        for (std::vector<float>& field : *fields) {
          const std::vector<float> before = field;
          for (std::size_t i = step; i + step < before.size(); ++i) field[i] = 0.5f * before[i] + 0.25f * (before[i - step] + before[i + step]);
        }
  }
  float at(const Vec& p, const Vec& normal) const {
    float sum = 0, all = 0;
    for (std::size_t k = 0; k < 3; ++k) {
      const std::size_t way = k * 2 + (normal[k] < 0 ? 1 : 0);
      float turned = 0, weight = 0;
      corners(p, [&](std::size_t cell, float part) { turned += turned_[way][cell] * part, weight += weight_[way][cell] * part; });
      if (weight > 1e-6f) sum += turned / weight * normal[k] * normal[k], all += normal[k] * normal[k];
    }
    return all > 1e-6f ? sum / all : std::abs(normal[0]);
  }

 private:
  static constexpr float kCell = 0.8f;
  template <class Each> void corners(const Vec& p, const Each& each) const {
    std::array<std::size_t, 3> cell{};
    Vec part{};
    for (std::size_t k = 0; k < 3; ++k) {
      const float at = std::clamp((p[k] - low_[k]) / kCell, 0.0f, static_cast<float>(count_[k] - 2) + 0.999f);
      cell[k] = static_cast<std::size_t>(at);
      part[k] = at - static_cast<float>(cell[k]);
    }
    for (std::size_t corner = 0; corner < 8; ++corner) {
      std::size_t index = 0;
      float share = 1;
      for (std::size_t k = 3; k-- > 0;) index = index * count_[k] + cell[k] + (corner >> k & 1), share *= (corner >> k & 1) != 0 ? part[k] : 1 - part[k];
      each(index, share);
    }
  }
  Vec low_{};
  std::array<std::size_t, 3> count_{};
  std::array<std::vector<float>, 6> turned_, weight_;
};

// ---- The schemes ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// A point of the body for the schemes: x across and z along in units, h the height above the sills over the body's (0 to 1), l the length from the tail over the body's.
struct Spot { float x, z, h, l, side, unit; };

float cover(float distance, float texel) { return std::clamp(distance / std::max(texel, 0.02f) + 0.5f, 0.0f, 1.0f); }
float band(float at, float from, float to, float texel) { return std::min(cover(at - from, texel), cover(to - at, texel)); }

// A number from 0 to 1 that is always the same for the same place.
float chance(std::int32_t a, std::int32_t b, std::uint32_t kind) {
  std::uint32_t v = static_cast<std::uint32_t>(a) * 0x9E3779B1u ^ static_cast<std::uint32_t>(b) * 0x85EBCA77u ^ kind * 0xC2B2AE3Du;
  v = (v ^ (v >> 15)) * 0x2C1B3C6Du;
  v = (v ^ (v >> 12)) * 0x297A2D39u;
  return static_cast<float>((v ^ (v >> 15)) & 0xFFFFu) / 65535.0f;
}
float smooth(float v) {
  v = std::clamp(v, 0.0f, 1.0f);
  return v * v * (3 - 2 * v);
}

// The schemes after those of the printed designs of the RRV and RR2 cars. `girth`: from the middle of the top out to the shoulder and down the flank.
std::array<float, 2> printedSchemeAt(std::int32_t scheme, const Spot& p, float half, float length, float height) {
  const float t = p.unit, ax = std::abs(p.x), up = p.h * height, along = p.l * length;
  const float girth = ax * (1 - p.side) + p.side * (half + std::max(0.0f, height * 0.62f - up));
  const float sided = p.x < 0 ? -girth : girth;
  switch (scheme) {
    case 15: {   // flames from the nose, each tongue bent and with its own length
      const float back = length - along;
      const float bent = girth + 0.9f * std::sin(back * 0.22f) + back * 0.06f;
      constexpr float kTongue = 3.4f, kLine = 0.45f;
      const auto reach = [&](float at) {
        const float cell = std::floor(at / kTongue), f = at / kTongue - cell;
        const float tip = 1 - std::abs(2 * f - 1);
        return length * (0.13f + (0.16f + 0.24f * chance(static_cast<std::int32_t>(cell), 0, 1)) * std::pow(tip, 1.35f));
      };
      const float in = reach(bent) - back;
      // the line follows the tongue's side, which runs almost along the car
      const float slope = std::abs(reach(bent + 0.05f) - reach(bent - 0.05f)) / 0.1f;
      const float off = in / std::sqrt(1 + slope * slope);
      return {cover(off, t), band(off, -kLine, 0.0f, t)};
    }
    case 16: {   // strokes of a dry brush over the rear quarter and the bonnet
      const float lean = p.side > 0.5f ? up : p.x + half + height * 0.3f;   // (over the top they all lean one way)
      const float run = along + lean * 1.1f, across = lean - along * 0.42f;
      constexpr float kWide = 1.15f;
      const std::int32_t row = static_cast<std::int32_t>(std::floor(across / kWide));
      const float inside = kWide * 0.5f - std::abs(across - (static_cast<float>(row) + 0.5f) * kWide);
      std::array<float, 2> out{};
      const std::array<std::array<float, 2>, 2> places = {{{0.22f, 0.66f}, {1.02f, 1.38f}}};
      for (std::size_t k = 0; k < places.size(); ++k) {
        const std::uint32_t kind = static_cast<std::uint32_t>(k) * 4 + 2;
        const float from = length * (places[k][0] + 0.16f * chance(row, 0, kind)), to = length * (places[k][1] - 0.18f * chance(row, 0, kind + 1));
        const float ends = std::min(run - from, to - run);   // drawn to a round point at both ends
        if (ends <= 0) continue;
        const float share = cover(std::min(inside + kWide * 0.08f, std::sqrt(ends * kWide * 0.3f) - kWide * 0.5f + inside + kWide * 0.08f), t);
        out[chance(row, 0, kind + 2) > 0.78f ? 1 : 0] = std::max(out[chance(row, 0, kind + 2) > 0.78f ? 1 : 0], share);
      }
      return out;
    }
    case 17: {   // the streets of a map: lines on a crooked grid, each piece there or not, a few of them the main roads
      constexpr float kBlock = 4.0f, kStreet = 0.17f, kRoad = 0.34f;
      std::array<float, 2> out{};
      const float x = along + 1.3f * std::sin(sided * 0.21f + 0.5f), y = sided + 1.5f * std::sin(along * 0.13f) + 100 * kBlock;   // (the streets are not straight)
      const auto place = [&](std::int32_t line, std::uint32_t kind) { return (static_cast<float>(line) + 0.55f * (chance(line, 0, kind) - 0.5f)) * kBlock; };
      const auto lines = [&](float at, float beside, std::uint32_t kind, std::uint32_t other) {
        const std::int32_t near = static_cast<std::int32_t>(std::lround(at / kBlock));
        std::int32_t piece = static_cast<std::int32_t>(std::floor(beside / kBlock));
        if (beside < place(piece, other)) --piece;
        else if (beside >= place(piece + 1, other)) ++piece;
        for (std::int32_t line = near - 1; line <= near + 1; ++line) {
          const bool road = chance(line, 0, kind + 1) > 0.80f;
          if (chance(line, road ? piece / 4 : piece, kind + 2) > (road ? 0.85f : 0.62f)) continue;
          const float share = cover((road ? kRoad : kStreet) - std::abs(at - place(line, kind)), t);
          out[road ? 1 : 0] = std::max(out[road ? 1 : 0], share);
        }
      };
      lines(x, y, 11, 21);
      lines(y, x, 21, 11);
      return out;
    }
    case 18: return {smooth((0.78f - 0.62f * p.l - 0.62f * p.h) / 0.42f), 0};   // one colour into the other, from the tail's foot up
    case 19: {   // a panel on the doors, round at the front wheel and pointed over the rear one
      const float l = (p.l - 0.20f) / 0.56f;   // 0 its point, 1 its round front
      const float top = height * (0.30f + 0.24f * smooth(l * 1.5f)) - height * 0.20f * smooth((l - 0.80f) / 0.24f), foot = height * 0.30f * (1 - smooth(l * 2.2f)) - 1.0f * smooth(l * 2.2f);
      const float in = std::min({top - up, up - foot, (p.l - 0.20f) * length, (0.77f - p.l) * length});
      const float tail = cover(length * 0.05f - along, t);
      return {std::max(p.side * cover(in, t), tail), p.side * band(in, -0.5f, 0.0f, t)};
    }
    case 20: {   // the tail in another colour, that runs forward in points
      const auto point = [&](float at, float wide, float far) { return far * std::max(0.0f, 1 - std::abs(p.h - at) / wide); };
      const float flank = std::max(point(0.62f, 0.13f, 0.30f), point(0.34f, 0.09f, 0.16f)), top = 0.14f * std::max(0.0f, 1 - std::abs(ax / half - 0.72f) / 0.22f);
      const float edge = length * (0.25f + p.side * flank + (1 - p.side) * top) - along;
      const float in = edge * 0.30f;   // (the points' sides run along the car)
      return {cover(in, t), band(in, -0.55f, -0.15f, t)};
    }
    case 21: {   // the bonnet, the roof and the boot, narrower towards the nose
      const float in = half * (0.70f - 0.16f * smooth((p.l - 0.60f) / 0.40f)) - ax;
      const float on = std::clamp((0.5f - p.side) * 6 + 0.5f, 0.0f, 1.0f);
      return {on * cover(in, t), on * band(in, -0.85f, -0.35f, t)};
    }
    case 22: {   // crescents that sweep from the nose over the car's length
      const float y = p.side > 0.5f ? up : half * 1.15f - ax;
      std::array<float, 2> out{};
      struct Arc { float l, y, radius; std::size_t colour; float wide; };
      const std::array<Arc, 3> arcs = {{{0.62f, 1.75f, 1.62f, 0, 0.14f}, {0.52f, 2.15f, 1.78f, 1, 0.08f}, {0.18f, -1.05f, 1.42f, 0, 0.12f}}};
      const float size = p.side > 0.5f ? height : half * 1.15f;
      for (const Arc& arc : arcs) {
        const float dx = (along - arc.l * length) * 0.55f, dy = y - arc.y * size, far = std::sqrt(dx * dx + dy * dy);
        const float taper = std::max(0.0f, 1 - std::abs(dx) / (arc.radius * size * 1.02f));
        out[arc.colour] = std::max(out[arc.colour], cover(arc.wide * size * std::sqrt(taper) - std::abs(far - arc.radius * size), t));
      }
      return out;
    }
    case 23: {   // a band along the flanks and the middle that breaks up into squares towards the nose
      const float cell = height * 0.115f;
      const float across = p.side > 0.5f ? up - height * 0.10f : p.x + cell * 2;
      const float in = std::min(across, cell * 4 - across);
      const float fx = along / cell, fy = across / cell;
      const std::int32_t column = static_cast<std::int32_t>(std::floor(fx)), row = static_cast<std::int32_t>(std::floor(fy));
      const float ahead = p.side > 0.5f ? 0.0f : 0.16f;   // on the top the squares lie on the bonnet
      const auto full = [&](std::int32_t c, std::int32_t r) {   // the whole square goes or stays
        const float at = (static_cast<float>(c) + 0.5f) * cell / length - ahead;
        return at < 0.40f || (((c + r) & 1) != 0 ? chance(c, r, 31) > (at - 0.62f) / 0.22f : chance(c, r, 32) > (at - 0.36f) / 0.14f);
      };
      const float left = fx - std::floor(fx), low = fy - std::floor(fy);
      const auto beside = [&](float edge, std::int32_t c, std::int32_t r) { return full(c, r) ? 1.0f : std::min(1.0f, 0.5f + edge * cell / std::max(t, 0.02f)); };
      const float soft = !full(column, row) ? 0.0f : std::min({beside(left, column - 1, row), beside(1 - left, column + 1, row), beside(low, column, row - 1), beside(1 - low, column, row + 1)});
      return {in <= -t ? 0 : soft * cover(in, t), p.l < 0.40f + ahead ? std::max(band(across, -0.55f, -0.1f, t), band(across, cell * 4 + 0.1f, cell * 4 + 0.55f, t)) : 0};
    }
    default: return {0, 0};
  }
}

// The rival teams' own (`TeamScheme`), after their cars in the series' fourth game.
std::array<float, 2> teamSchemeAt(std::int32_t scheme, const Spot& p, float half, float length, float height) {
  const float t = p.unit, up = p.h * height, along = p.l * length;
  const float on = std::clamp((0.5f - p.side) * 6 + 0.5f, 0.0f, 1.0f);   // the top, in place of the flanks
  switch (scheme) {
    case kSchemeMappy: {   // white below and at both ends, under a blue band whose upper edge is jagged
      constexpr float kTooth = 2.2f;
      const float over = p.side > 0.5f ? along : p.x + 100 * kTooth, ends = std::min(p.l, 1 - p.l);
      const float teeth = 0.5f * static_cast<float>(static_cast<std::int32_t>(std::floor(over / kTooth)) & 1) + 0.35f * static_cast<float>(static_cast<std::int32_t>(std::floor(over / (kTooth * 0.37f))) & 1);
      const float flank = height * (0.36f + 0.16f * std::max(0.0f, 1 - p.l * 3)) - up, top = length * 0.09f - ends * length;   // how far under the band's lower edge
      const float under = p.side * flank + (1 - p.side) * top;
      return {cover(under + 1.9f + teeth, t), cover(under, t)};
    }
    case kSchemePac: {   // a yellow tail with stepped edges, and a yellow wing at one side of the nose
      constexpr float kStep = 1.1f;
      const float beside = p.side > 0.5f ? up : p.x + 100 * kStep;
      const bool odd = (static_cast<std::int32_t>(std::floor(beside / kStep)) & 1) != 0;
      return {std::max(cover(length * 0.17f + (odd ? 0.55f : 0.0f) + up * 0.2f - along, t), cover(along - length * 0.80f - (half - p.x) * 1.1f, t)), 0};
    }
    case kSchemeDig: {   // yellow waves with a white line beside them, down the bonnet, over the roof and round the doors
      float yellow = 0, white = 0;
      const auto wave = [&](float off, float wide, float shown) {   // `off`: from the wave's middle, outwards
        if (wide <= 0) return;
        yellow = std::max(yellow, shown * cover(wide - std::abs(off), t));
        white = std::max(white, shown * band(off, wide + 0.25f, wide + 0.25f + wide * 0.35f, t));
      };
      const float bonnet = (p.l - 0.66f) / 0.33f, taper = bonnet > 0 && bonnet < 1 ? std::sin(bonnet * 3.1416f) : 0.0f;
      wave(std::abs(p.x) - half * (0.40f + 0.34f * std::sin(bonnet * 2.6f)), half * 0.075f * taper, on);
      const auto arc = [&](float l, float h, float wide, float towards, float shown) {   // a crescent round a point of the flank, open towards the other end
        const float x = along - l * length, y = up - h * height, far = std::sqrt(x * x + y * y), round = height * 0.33f;
        wave(far - round, height * 0.05f * wide * std::max(0.0f, x * towards / std::max(far, 0.01f)), shown);
      };
      arc(0.40f, 0.34f, 1.2f, -1.0f, p.side);
      arc(0.60f, 0.34f, 0.8f, 1.0f, p.side);
      if (p.l > 0.25f && p.l < 0.62f) {   // the roof's, from one side to the other
        const float x = p.x + half * 0.55f, y = along - length * 0.47f, far = std::sqrt(x * x + y * y);
        wave(far - half * 0.85f, half * 0.12f * std::max(0.0f, x / std::max(far, 0.01f)), on);
      }
      return {yellow, white};
    }
    case kSchemeSolvalou: {   // a white stripe between two blue ones from the nose to the tail, a blue line along the sills, and a blue band that leans back behind the front wheel
      const float x = std::abs(p.x);
      const float lean = along - length * 0.60f - (up - height * 0.35f) * 0.55f;
      const float tail = std::max(0.0f, 1 - p.l / 0.16f) * height * 0.10f;   // the sills' line rises round the tail
      const float sill = cover(height * 0.03f - std::abs(up - height * 0.17f - tail), t);
      return {std::max(on * band(x, half * 0.12f, half * 0.36f, t), p.side * std::max(sill, band(std::abs(lean), -1.0f, 1.3f, t))), std::max(on * cover(half * 0.12f - x, t), p.side * band(lean, -2.5f, -1.8f, t))};
    }
    default: return {0, 0};
  }
}

// The shares of the second and the third colour, the third over the second.
std::array<float, 2> schemeAt(std::int32_t scheme, const Spot& p, float half, float length, float height) {
  const float t = p.unit, ax = std::abs(p.x);
  const float up = p.h * height;   // units above the sills
  const float along = p.l * length;
  switch (scheme) {
    case 1: return {band(ax, 0.9f, half * 0.27f, t), band(ax, half * 0.27f + 0.5f, half * 0.27f + 0.95f, t)};
    case 2: return {band(ax, -1.0f, half * 0.3f, t), band(ax, half * 0.3f, half * 0.3f + 0.7f, t)};
    case 3: return {band(p.x, half * 0.18f, half * 0.52f, t), band(p.x, half * 0.05f, half * 0.11f, t)};
    case 4: return {cover(height * 0.36f - up, t), band(up, height * 0.36f, height * 0.36f + 0.55f, t)};
    case 5: {   // a wedge on the flanks: a point at the front wheel, wide at the tail
      const float reach = std::clamp((0.84f - p.l) / 0.84f, 0.0f, 1.0f);
      const float middle = height * (0.30f + 0.10f * reach), wide = height * 0.27f * reach;
      const float flank = p.side;
      return {std::min(flank, cover(wide - std::abs(up - middle), t)), std::min(flank, band(up, middle + wide + 0.35f, middle + wide + 0.8f, t) * cover(reach - 0.05f, 0.02f))};
    }
    case 6: {
      const float s = along + up * 0.9f;
      return {band(s, length * 0.42f, length * 0.62f, t), std::max(band(s, length * 0.65f, length * 0.69f, t), band(s, length * 0.36f, length * 0.39f, t))};
    }
    case 7: {
      const float s = along - up * 0.7f;
      return {cover(length * 0.40f - s, t), band(s, length * 0.40f, length * 0.44f, t)};
    }
    case 8: {
      const float s = along - ax * 0.95f;
      return {cover(s - length * 0.62f, t), band(s, length * 0.55f, length * 0.59f, t)};
    }
    case 9: {
      const float cell = half * 0.25f;
      const float row = p.side > 0.5f ? up : p.x + 100 * cell;
      const float fx = along / cell, fy = row / cell;
      const bool odd = ((static_cast<int>(std::floor(fx)) + static_cast<int>(std::floor(fy))) & 1) != 0;
      const float edge = std::min({fx - std::floor(fx), std::ceil(fx) - fx, fy - std::floor(fy), std::ceil(fy) - fy}) * cell;
      const float share = odd ? std::min(1.0f, 0.5f + edge / std::max(t, 0.02f)) : std::max(0.0f, 0.5f - edge / std::max(t, 0.02f));
      return {share * cover(length * 0.34f - along, t), band(along, length * 0.34f, length * 0.34f + 0.7f, t)};
    }
    case 10: {
      const float line = height * (0.42f + 0.16f * std::sin(p.l * 6.2831853f * 1.05f + 0.6f)) + (1 - p.l) * height * 0.12f;
      return {cover(line - up, t), band(up, line + 0.35f, line + 0.95f, t) * std::clamp((p.side - 0.45f) / 0.1f, 0.0f, 1.0f)};   // a nearly flat bonnet or deck at the line's height would be its colour all over
    }
    case 11: return {cover(p.x, t), band(p.x, -0.5f, 0.0f, t)};
    default: return scheme >= kSchemeMappy ? teamSchemeAt(scheme, p, half, length, height) : printedSchemeAt(scheme, p, half, length, height);
  }
}

// ---- The stickers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

// A side of the car seen square on: `across` runs to the viewer's right and `down` downwards.
using View = StickerPlace::View;

struct Sighted { float across, down; bool seen; float away; };   // `away`: how far from who looks at it
constexpr float kFlank = 0.8f;   // (a flank's scoops and arches turn away from who looks at it)
Sighted seenFrom(View view, const Vec& p, const Vec& n, float flank = kFlank) {
  constexpr float kFacing = 0.62f;
  switch (view) {
    case View::Left: return {-p[2], p[1], n[0] < -flank, p[0]};      // the -x flank: the nose to the left of who looks at it
    case View::Right: return {p[2], p[1], n[0] > flank, -p[0]};
    case View::Hood: return {-p[0], p[2], n[1] < -kFacing, p[1]};      // read by who stands before the car
    case View::Roof: return {p[0], -p[2], n[1] < -kFacing, p[1]};      // read from behind
    case View::Tail: return {p[0], p[1], n[2] < -kFacing, p[2]};
  }
  return {};
}

// Whether a surface is turned at all to a view.
bool facing(View view, const Vec& n) {
  constexpr float kLeast = 0.35f;
  switch (view) {
    case View::Left: return n[0] < -kLeast;
    case View::Right: return n[0] > kLeast;
    case View::Hood:
    case View::Roof: return n[1] < -kLeast;
    case View::Tail: return n[2] < -kLeast;
  }
  return false;
}

constexpr float kCell = 0.125f;

// Where a view's side has clear paint, in cells.
struct Field {
  float across0 = 0, down0 = 0;
  int columns = 0, rows = 0;
  std::vector<std::uint8_t> clear;
  std::vector<float> away;   // of the surface seen in the cell
  std::vector<int> sums;     // of the cells that are not clear
  int blocked(int x0, int y0, int x1, int y1) const {
    const auto s = [&](int x, int y) { return sums[static_cast<std::size_t>(y * (columns + 1) + x)]; };
    return s(x1, y1) - s(x0, y1) - s(x1, y0) + s(x0, y0);
  }
};

// The body as the stickers find it: its pictures, where their texels lie, and what of them is no clear paint (a gap, a vent, a lamp, a number's plate).
struct Body {
  std::span<const LiveryTriangle> shell;
  std::span<const LiveryFacet> others;
  std::vector<const LiverySheet*> sheets;
  std::vector<const std::vector<Texel>*> texels;
  std::vector<std::vector<std::uint8_t>> bare;   // by sheet; empty for one that only lies over the paint
  Box box;
};

// How bright a texel's paint must be, of the most, to be clear body: less is a vent, a gap, a lamp.
constexpr int kClearPaint = 70, kClearTop = 170;   // (on the top, in full light, what is darker is a stain)

// The share of the body's height, from below, where the sills and skirts stand out: no sticker of a flank lies there.
constexpr float kSill = 0.2f;

// Whether the paint seen at a point of a triangle takes a sticker: clear for a texel around it, and with a picture of its own (the same texels on another place of the car would show the sticker there too).
bool clearAt(const Body& body, const LiveryTriangle& t, const std::array<float, 3>& share, const Vec& position) {
  constexpr float kSame = 1.5f, kCoarse = 0.3f;
  const LiverySheet& sheet = *body.sheets[t.sheet];
  const std::vector<std::uint8_t>& bare = body.bare[t.sheet];
  const float u = share[0] * t.uv[0][0] + share[1] * t.uv[1][0] + share[2] * t.uv[2][0], v = share[0] * t.uv[0][1] + share[1] * t.uv[1][1] + share[2] * t.uv[2][1];
  const int x = static_cast<int>(std::floor(u * static_cast<float>(sheet.width))), y = static_cast<int>(std::floor(v * static_cast<float>(sheet.height)));
  if (x < 0 || y < 0 || x >= static_cast<int>(sheet.width) || y >= static_cast<int>(sheet.height)) return false;
  const Texel& own = (*body.texels[t.sheet])[static_cast<std::size_t>(y) * sheet.width + static_cast<std::size_t>(x)];
  if (own.size > 0) for (std::size_t k = 0; k < 3; ++k) if (std::abs(own.position[k] - position[k]) > kSame) return false;
  if (own.size > kCoarse) return false;   // letters would come out as blocks
  for (int j = std::max(0, y - 1); j <= std::min(static_cast<int>(sheet.height) - 1, y + 1); ++j)
    for (int i = std::max(0, x - 1); i <= std::min(static_cast<int>(sheet.width) - 1, x + 1); ++i) {
      const std::size_t at = static_cast<std::size_t>(j) * sheet.width + static_cast<std::size_t>(i);
      if ((*body.texels[t.sheet])[at].size > 0 && bare[at] != 0) return false;
    }
  return true;
}

// What a view sees between two places along the car, cell by cell: the nearest surface, and whether it is clear paint that goes on evenly. Where the surface steps (the lid over the bumper, a wing over
// the lid), where anything else of the car stands before it and where it turns away, no sticker lies: it would come out cut in two.
Field fieldOf(View view, const Body& body, float from, float to, float flank = kFlank, float sills = kSill) {
  constexpr float kNone = 1e9f, kOver = 0.12f;
  const bool top = view == View::Hood || view == View::Roof;
  const float most = kCell * (top ? 0.35f : 1.3f) + (top ? 0.05f : 0.15f);   // (seen from behind and from the front, a scoop's rise folds what lies on the roof)
  Field field;
  const auto a = seenFrom(view, body.box.low, {}), b = seenFrom(view, body.box.high, {});
  field.across0 = std::min(a.across, b.across);
  field.down0 = std::min(a.down, b.down);
  field.columns = static_cast<int>(std::ceil(std::abs(a.across - b.across) / kCell)) + 1;
  field.rows = static_cast<int>(std::ceil(std::abs(a.down - b.down) / kCell)) + 1;
  const std::size_t cells = static_cast<std::size_t>(field.columns) * static_cast<std::size_t>(field.rows);
  field.away.assign(cells, kNone);
  std::vector<float> others(cells, kNone);
  std::vector<std::uint8_t> good(cells);
  // Each cell's middle under a triangle: `seen(cell, away, shares)`.
  const auto over = [&](const std::array<Vec, 3>& position, const auto& seen) {
    std::array<Sighted, 3> at;
    for (std::size_t k = 0; k < 3; ++k) at[k] = seenFrom(view, position[k], {}), at[k].across = (at[k].across - field.across0) / kCell, at[k].down = (at[k].down - field.down0) / kCell;
    const std::array<float, 2> ab = {at[1].across - at[0].across, at[1].down - at[0].down}, ac = {at[2].across - at[0].across, at[2].down - at[0].down};
    const float area = cross2(ab, ac);
    if (std::abs(area) < 1e-5f) return;
    const auto [x0, x1] = std::minmax({at[0].across, at[1].across, at[2].across});
    const auto [y0, y1] = std::minmax({at[0].down, at[1].down, at[2].down});
    for (int y = std::max(0, static_cast<int>(std::floor(y0 - 0.5f))); y <= std::min(field.rows - 1, static_cast<int>(std::ceil(y1 - 0.5f))); ++y)
      for (int x = std::max(0, static_cast<int>(std::floor(x0 - 0.5f))); x <= std::min(field.columns - 1, static_cast<int>(std::ceil(x1 - 0.5f))); ++x) {
        const std::array<float, 2> ap = {static_cast<float>(x) + 0.5f - at[0].across, static_cast<float>(y) + 0.5f - at[0].down};
        const float p = cross2(ap, ac) / area, q = cross2(ab, ap) / area;
        if (p < -1e-4f || q < -1e-4f || p + q > 1.0001f) continue;
        const std::array<float, 3> share = {1 - p - q, p, q};
        seen(static_cast<std::size_t>(y * field.columns + x), share[0] * at[0].away + share[1] * at[1].away + share[2] * at[2].away, share);
      }
  };
  const float lowest = body.box.high[1] - sills * (body.box.high[1] - body.box.low[1]);
  for (const LiveryTriangle& t : body.shell) {
    if (!t.nearest) continue;
    if (body.bare[t.sheet].empty()) {   // it only lies over the paint: alone, it is no paint
      over(t.position, [&](std::size_t cell, float away, const std::array<float, 3>&) { others[cell] = std::min(others[cell], away); });
      continue;
    }
    over(t.position, [&](std::size_t cell, float away, const std::array<float, 3>& share) {
      if (away >= field.away[cell]) return;
      field.away[cell] = away;
      Vec position{}, normal{};
      for (std::size_t k = 0; k < 3; ++k) for (std::size_t c = 0; c < 3; ++c) position[c] += share[k] * t.position[k][c], normal[c] += share[k] * t.normal[k][c];
      const bool sill = (view == View::Left || view == View::Right) && position[1] > lowest;
      good[cell] = !sill && position[2] >= from && position[2] <= to && seenFrom(view, position, normal, flank).seen && clearAt(body, t, share, position) ? 1 : 0;
    });
  }
  for (const LiveryFacet& t : body.others) over(t, [&](std::size_t cell, float away, const std::array<float, 3>&) { others[cell] = std::min(others[cell], away); });
  for (std::size_t i = 0; i < cells; ++i) if (field.away[i] >= kNone || others[i] < field.away[i] - kOver) good[i] = 0;
  field.clear = good;
  const auto step = [&](std::size_t i, std::size_t j) {
    if (std::abs(field.away[i] - field.away[j]) > most) field.clear[i] = field.clear[j] = 0;
  };
  for (int y = 0; y < field.rows; ++y)
    for (int x = 0; x < field.columns; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * field.columns + x);
      if (x + 1 < field.columns) step(i, i + 1);
      if (y + 1 < field.rows) step(i, i + static_cast<std::size_t>(field.columns));
    }
  // A crease across the top folds a sticker, as seen from behind.
  constexpr float kCrease = 0.03f;
  if (top) for (int y = 1; y + 1 < field.rows; ++y)
    for (int x = 1; x + 1 < field.columns; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * field.columns + x);
      for (const std::size_t by : {std::size_t{1}, static_cast<std::size_t>(field.columns)})
        if (std::abs(field.away[i - by] - 2 * field.away[i] + field.away[i + by]) > kCrease) field.clear[i] = 0;
    }
  field.sums.assign(static_cast<std::size_t>((field.columns + 1) * (field.rows + 1)), 0);
  return field;
}

void sum(Field& f) {
  for (int y = 0; y < f.rows; ++y)
    for (int x = 0; x < f.columns; ++x) {
      const auto at = [&](int cx, int cy) -> int& { return f.sums[static_cast<std::size_t>(cy * (f.columns + 1) + cx)]; };
      at(x + 1, y + 1) = at(x, y + 1) + at(x + 1, y) - at(x, y) + (f.clear[static_cast<std::size_t>(y * f.columns + x)] != 0 ? 0 : 1);
    }
}

using Placed = StickerPlace;

// The widest place for a sticker, up to `most` units, all of it on clear paint; centred on the car when `centred`, and as high there as it goes when `raised`. The place is taken from the field, with
// `margin` cells of clear paint around it and `between` more to the next.
std::optional<Placed> place(Field& field, View view, const LiverySticker& sticker, float most, float least, bool centred, bool raised = false, int margin = 2, int between = 8) {
  constexpr int kRoom = 48;   // cells: how far more clear paint counts
  sum(field);
  const float aspect = static_cast<float>(sticker.height) / static_cast<float>(sticker.width);
  for (float width = most; width >= least; width *= 0.95f) {
    const int w = std::max(1, static_cast<int>(std::ceil(width / kCell))) + 2 * margin, h = std::max(1, static_cast<int>(std::ceil(width * aspect / kCell))) + 2 * margin;
    std::optional<std::array<int, 2>> best;
    float bestAway = 1e9f;
    for (int y = 0; y + h <= field.rows; ++y) {
      for (int x = 0; x + w <= field.columns; ++x) {
        const float ax = field.across0 + (static_cast<float>(x) + static_cast<float>(w) * 0.5f) * kCell;
        if (centred && std::abs(ax) > kCell) continue;
        if (field.blocked(x, y, x + w, y + h) > 0) continue;
        // the roomiest of the places: the middle of the clear ground around it
        int room = 0;
        while (room < kRoom && x - room > 0 && y - room > 0 && x + w + room < field.columns && y + h + room < field.rows && field.blocked(x - room, y - room, x + w + room, y + h + room) == 0) ++room;
        const float away = -static_cast<float>(room) + (centred ? std::abs(ax) : 0);
        if (away < bestAway) bestAway = away, best = std::array<int, 2>{x, y};
      }
    }
    if (!best) continue;
    const int x = (*best)[0];
    int y = (*best)[1];
    while (raised && y > 0 && field.blocked(x, y - 1, x + w, y - 1 + h) == 0) --y;
    Placed placed{view, field.across0 + static_cast<float>(x + margin) * kCell, field.down0 + static_cast<float>(y + margin) * kCell, width, width * aspect, &sticker, 1e9f, -1e9f};
    for (int cy = std::max(0, y - between); cy < std::min(field.rows, y + h + between); ++cy)
      for (int cx = std::max(0, x - between); cx < std::min(field.columns, x + w + between); ++cx) {
        const std::size_t cell = static_cast<std::size_t>(cy * field.columns + cx);
        if (cx >= x && cx < x + w && cy >= y && cy < y + h) placed.nearest = std::min(placed.nearest, field.away[cell]), placed.farthest = std::max(placed.farthest, field.away[cell]);
        field.clear[cell] = 0;
      }
    return placed;
  }
  return std::nullopt;
}

// The same on both sides of the car's middle, as far out as there is room.
std::optional<std::array<Placed, 2>> placePair(Field& field, View view, const LiverySticker& sticker, float most, float least) {
  constexpr int kMargin = 2, kBetween = 4;
  sum(field);
  const float aspect = static_cast<float>(sticker.height) / static_cast<float>(sticker.width);
  const int middle = static_cast<int>(std::lround(-2 * field.across0 / kCell));   // the columns x and middle - x mirror each other
  for (float width = most; width >= least; width *= 0.95f) {
    const int w = static_cast<int>(std::ceil(width / kCell)) + 2 * kMargin, h = static_cast<int>(std::ceil(width * aspect / kCell)) + 2 * kMargin;
    for (int x = 0; x + w + kBetween / 2 <= middle / 2; ++x) {
      const int other = middle - x - w;
      if (other < 0 || other + w > field.columns) continue;
      // The middle of the longest run of free rows.
      int from = 0, longest = 0, at = 0;
      for (int y = 0; y + h <= field.rows; ++y) {
        if (field.blocked(x, y, x + w, y + h) > 0 || field.blocked(other, y, other + w, y + h) > 0) from = y + 1;
        else if (y - from + 1 > longest) longest = y - from + 1, at = from + (y - from) / 2;
      }
      if (longest == 0) continue;
      std::array<Placed, 2> out;
      for (std::size_t k = 0; k < 2; ++k) {
        const int left = k == 0 ? x : other;
        out[k] = {view, field.across0 + static_cast<float>(left + kMargin) * kCell, field.down0 + static_cast<float>(at + kMargin) * kCell, width, width * aspect, &sticker, 1e9f, -1e9f};
        for (int cy = std::max(0, at - kBetween); cy < std::min(field.rows, at + h + kBetween); ++cy)
          for (int cx = std::max(0, left - kBetween); cx < std::min(field.columns, left + w + kBetween); ++cx) {
            const std::size_t cell = static_cast<std::size_t>(cy * field.columns + cx);
            if (cx >= left && cx < left + w && cy >= at && cy < at + h) out[k].nearest = std::min(out[k].nearest, field.away[cell]), out[k].farthest = std::max(out[k].farthest, field.away[cell]);
            field.clear[cell] = 0;
          }
      }
      return out;
    }
  }
  return std::nullopt;
}

// A sticker's colour and cover over a square of `size` of its width.
std::array<float, 4> sampled(const LiverySticker& s, float u, float v, float texels) {
  const int n = std::clamp(static_cast<int>(std::ceil(texels)), 1, 8);
  std::array<float, 4> out{};
  for (int j = 0; j < n; ++j) {
    for (int i = 0; i < n; ++i) {
      const float x = u * static_cast<float>(s.width) + ((static_cast<float>(i) + 0.5f) / static_cast<float>(n) - 0.5f) * texels;
      const float y = v * static_cast<float>(s.height) + ((static_cast<float>(j) + 0.5f) / static_cast<float>(n) - 0.5f) * texels;
      if (x < 0 || y < 0 || x >= static_cast<float>(s.width) || y >= static_cast<float>(s.height)) continue;
      const std::uint32_t px = s.rgba[static_cast<std::size_t>(y) * s.width + static_cast<std::size_t>(x)];
      const float a = static_cast<float>(channel(px, 3)) / 255.0f;
      for (unsigned c = 0; c < 3; ++c) out[c] += a * static_cast<float>(channel(px, c));
      out[3] += a;
    }
  }
  if (out[3] > 0) for (unsigned c = 0; c < 3; ++c) out[c] /= out[3];
  out[3] /= static_cast<float>(n * n);
  return out;
}

// The small marks, in what the large stickers leave: blocks of them on the flanks, in rows and columns as a race car's suppliers stand, and a pair on either side of the bonnet, the boot and the tail.
// A block goes only where all of it lies on clear paint, so no mark is ever cut.
constexpr float kMarkGap = 0.14f;   // between two marks of a block, in heights of one

// The block's outline, as one sticker.
LiverySticker blockOf(const LiverySticker& mark, int columns, int rows) {
  const float gap = kMarkGap * static_cast<float>(mark.height);
  LiverySticker out;
  out.width = static_cast<std::uint32_t>(static_cast<float>(mark.width * static_cast<std::uint32_t>(columns)) + gap * static_cast<float>(columns - 1));
  out.height = static_cast<std::uint32_t>(static_cast<float>(mark.height * static_cast<std::uint32_t>(rows)) + gap * static_cast<float>(rows - 1));
  return out;
}

void placeMarks(std::vector<Placed>& placed, const Body& body, const std::vector<const LiverySticker*>& marks) {
  if (marks.empty()) return;
  constexpr float kMost = 7.5f, kLeast = 4.2f, kTopMost = 6.5f;   // a mark's width
  constexpr float kTurned = 0.62f, kMarkSill = 0.1f;   // a small mark lies well on a flank's rounder parts, and lower down
  constexpr float kBeside = 0.5f;   // left clear around a large sticker
  constexpr std::size_t kFlankMost = 9;
  constexpr std::array<std::array<int, 2>, 6> kShapes = {{{1, 3}, {2, 2}, {1, 2}, {3, 1}, {2, 1}, {1, 1}}};   // columns and rows
  const float length = body.box.high[2] - body.box.low[2], z0 = body.box.low[2];
  const std::size_t large = placed.size();
  const auto fieldFor = [&](View view, float from, float to) {
    Field field = fieldOf(view, body, z0 + from * length, z0 + to * length, kTurned, kMarkSill);
    for (std::size_t k = 0; k < large; ++k) {
      const Placed& p = placed[k];
      if (p.view != view) continue;
      const auto cell = [](float at, float zero) { return static_cast<int>(std::floor((at - zero) / kCell)); };
      for (int y = std::max(0, cell(p.down - kBeside, field.down0)); y <= std::min(field.rows - 1, cell(p.down + p.height + kBeside, field.down0)); ++y)
        for (int x = std::max(0, cell(p.across - kBeside, field.across0)); x <= std::min(field.columns - 1, cell(p.across + p.width + kBeside, field.across0)); ++x) field.clear[static_cast<std::size_t>(y * field.columns + x)] = 0;
    }
    return field;
  };
  const LiverySticker& first = *marks.front();
  for (const View view : {View::Left, View::Right}) {
    Field field = fieldFor(view, 0.02f, 0.98f);
    const std::size_t most = std::min(marks.size(), kFlankMost);
    for (std::size_t next = 0; next < most;) {
      // Of the shapes that fit, the one with the larger marks, and of more of them.
      std::optional<Placed> best;
      std::array<int, 2> shape{};
      Field after;
      float bestWorth = 0;
      for (const auto& [columns, rows] : kShapes) {
        const std::size_t held = static_cast<std::size_t>(columns * rows);
        if (next + held > most) continue;
        const LiverySticker block = blockOf(first, columns, rows);
        const float scale = static_cast<float>(block.width) / static_cast<float>(first.width);
        Field trial = field;
        const std::optional<Placed> at = place(trial, view, block, kMost * scale, kLeast * scale, false, false, 1, 4);
        if (!at) continue;
        const float worth = at->width / scale * std::pow(static_cast<float>(held), 0.35f);
        if (worth > bestWorth) bestWorth = worth, best = at, shape = {columns, rows}, after = std::move(trial);
      }
      if (!best) break;
      field = std::move(after);
      const auto [columns, rows] = shape;
      const float width = best->width * static_cast<float>(first.width) / static_cast<float>(blockOf(first, columns, rows).width), height = width * static_cast<float>(first.height) / static_cast<float>(first.width), gap = kMarkGap * height;
      for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column) {
          Placed mark = *best;
          mark.across += static_cast<float>(column) * (width + gap), mark.down += static_cast<float>(row) * (height + gap);
          mark.width = width, mark.height = height, mark.sticker = marks[next++];
          placed.push_back(mark);
        }
    }
  }
  struct Top { View view; float from, to; int pairs; };
  constexpr std::array<Top, 3> kTops = {{{View::Hood, 0.62f, 0.99f, 2}, {View::Roof, 0.0f, 0.25f, 2}, {View::Tail, 0.0f, 0.2f, 2}}};
  std::size_t next = 0;
  for (const Top& top : kTops) {
    Field field = fieldFor(top.view, top.from, top.to);
    for (int pair = 0; pair < top.pairs; ++pair) {
      const LiverySticker& mark = *marks[next % marks.size()];
      const auto both = placePair(field, top.view, mark, kTopMost, kLeast);
      if (!both) break;
      placed.insert(placed.end(), both->begin(), both->end());
      ++next;
    }
  }
}

std::vector<Placed> placeStickers(const Body& body, const CarLivery& livery) {
  std::vector<Placed> placed;
  if (livery.stickers.empty() && livery.marks.empty()) return placed;
  const float length = body.box.high[2] - body.box.low[2], z0 = body.box.low[2];
  const auto field = [&](View view, float from, float to) { return fieldOf(view, body, z0 + from * length, z0 + to * length); };
  struct Side { View view; float most, least; bool centred; Field field; };
  std::vector<Side> sides;
  const auto add = [&](View view, float from, float to, float most, float least, bool centred) { sides.push_back({view, most, least, centred, field(view, from, to)}); };
  add(View::Left, 0.02f, 0.98f, 17, 5, false);
  add(View::Right, 0.02f, 0.98f, 17, 5, false);
  add(View::Hood, 0.62f, 0.99f, 16, 6, true);
  add(View::Roof, 0.25f, 0.62f, 11, 5, true);
  add(View::Roof, 0.0f, 0.25f, 15, 5, true);
  add(View::Tail, 0.0f, 0.2f, 13, 4, true);
  // Each sponsor's sides in its order: the first gets the flanks' best place, the second the bonnet's, the third the boot's; then what is left. The fourth and the fifth are a team's figure as it runs forwards on either flank, before all else.
  constexpr std::array<std::array<std::size_t, 6>, 5> kOrder = {{{0, 1, 5, 6, 6, 6}, {2, 3, 6, 6, 6, 6}, {4, 0, 1, 6, 6, 6}, {1, 6, 6, 6, 6, 6}, {0, 6, 6, 6, 6, 6}}};
  constexpr float kFigure = 8;
  for (const std::size_t k : {3, 4, 0, 1, 2}) {
    if (k >= livery.stickers.size()) continue;
    if (livery.stickers[k] == nullptr || livery.stickers[k]->rgba.empty()) continue;
    for (const std::size_t s : kOrder[k]) {
      if (s >= sides.size()) break;
      Side& side = sides[s];
      if (auto p = place(side.field, side.view, *livery.stickers[k], k >= 3 ? kFigure : k == 0 || s > 1 ? side.most : side.most * 0.55f, k >= 3 ? kFigure * 0.45f : side.least, side.centred, s < 2)) placed.push_back(*p);
    }
  }
  placeMarks(placed, body, livery.marks);
  return placed;
}

// The paint around a hole of the picture, carried over it; 0 where there is none.
std::vector<float> paintAround(const LiverySheet& sheet, const std::vector<std::uint8_t>& hole) {
  const std::size_t w = sheet.width, h = sheet.height, n = w * h;
  // Each level halves the picture, keeps what is known, and gives it back to what is not.
  struct Level { std::size_t w, h; std::vector<float> value, weight; };
  std::vector<Level> levels(1);
  levels[0] = {w, h, std::vector<float>(n), std::vector<float>(n)};
  for (std::size_t i = 0; i < n; ++i) if (hole[i] == 0 && sheet.paint[i] >= kClearPaint) levels[0].value[i] = sheet.paint[i], levels[0].weight[i] = 1;
  while (levels.back().w > 1 && levels.back().h > 1 && levels.size() < 7) {
    const Level& fine = levels.back();
    Level coarse{fine.w / 2, fine.h / 2, {}, {}};
    coarse.value.resize(coarse.w * coarse.h);
    coarse.weight.resize(coarse.w * coarse.h);
    for (std::size_t y = 0; y < coarse.h; ++y)
      for (std::size_t x = 0; x < coarse.w; ++x) {
        float value = 0, weight = 0;
        for (std::size_t j = 0; j < 2; ++j)
          for (std::size_t i = 0; i < 2; ++i) {
            const std::size_t k = (2 * y + j) * fine.w + 2 * x + i;
            value += fine.value[k] * fine.weight[k];
            weight += fine.weight[k];
          }
        coarse.value[y * coarse.w + x] = weight > 0 ? value / weight : 0;
        coarse.weight[y * coarse.w + x] = std::min(1.0f, weight);
      }
    levels.push_back(std::move(coarse));
  }
  for (std::size_t l = levels.size() - 1; l-- > 0;) {
    const Level& coarse = levels[l + 1];
    Level& fine = levels[l];
    for (std::size_t y = 0; y < fine.h; ++y)
      for (std::size_t x = 0; x < fine.w; ++x) {
        const std::size_t i = y * fine.w + x;
        if (fine.weight[i] >= 1) continue;
        const float cx = std::clamp((static_cast<float>(x) + 0.5f) * 0.5f - 0.5f, 0.0f, static_cast<float>(coarse.w - 1)), cy = std::clamp((static_cast<float>(y) + 0.5f) * 0.5f - 0.5f, 0.0f, static_cast<float>(coarse.h - 1));
        const std::size_t x0 = static_cast<std::size_t>(cx), y0 = static_cast<std::size_t>(cy), x1 = std::min(x0 + 1, coarse.w - 1), y1 = std::min(y0 + 1, coarse.h - 1);
        const float fx = cx - static_cast<float>(x0), fy = cy - static_cast<float>(y0);
        float value = 0, weight = 0;
        const auto mix = [&](std::size_t gx, std::size_t gy, float share) { const std::size_t k = gy * coarse.w + gx; value += coarse.value[k] * coarse.weight[k] * share, weight += coarse.weight[k] * share; };
        mix(x0, y0, (1 - fx) * (1 - fy)), mix(x1, y0, fx * (1 - fy)), mix(x0, y1, (1 - fx) * fy), mix(x1, y1, fx * fy);
        if (weight <= 0) continue;
        fine.value[i] = fine.value[i] * fine.weight[i] + value / weight * (1 - fine.weight[i]);
        fine.weight[i] = 1;
      }
  }
  for (std::size_t i = 0; i < n; ++i) if (levels[0].weight[i] <= 0) levels[0].value[i] = 0;
  return std::move(levels[0].value);
}

// The small prints of the flanks that every design has (a maker's list of names): bright lines of lettering on the paint. Plates and whole pictures are taller, and stay; so do red and orange lamps.
void clearSmallPrints(LiverySheet& sheet, const std::vector<Texel>& texels, const Box& box) {
  constexpr float kFlankFacing = 0.8f, kEnds = 0.1f, kTallest = 2.6f, kLongest = 15.0f;
  constexpr unsigned kInk = 60;
  const std::size_t w = sheet.width, h = sheet.height, n = w * h;
  const float length = box.high[2] - box.low[2];
  std::vector<std::uint8_t> ink(n);
  for (std::size_t i = 0; i < n; ++i) {
    const Texel& t = texels[i];
    if (t.size <= 0 || std::abs(t.normal[0]) < kFlankFacing || (!sheet.kept.empty() && sheet.kept[i] != 0)) continue;
    const float l = (t.position[2] - box.low[2]) / length;
    if (l < kEnds || l > 1 - kEnds) continue;
    const unsigned r = channel(sheet.base[i], 0), g = channel(sheet.base[i], 1), b = channel(sheet.base[i], 2);
    const bool lamp = r > 110 && g * 3 < r * 2 && b * 2 < r;
    if (std::max({r, g, b}) > kInk && !lamp) ink[i] = 1;
  }
  // Letters stand a little apart: they join over a gap of a third of a unit or so.
  std::vector<std::uint8_t> joined = ink;
  for (std::size_t y = 0; y < h; ++y)
    for (std::size_t x = 0; x < w; ++x) {
      if (ink[y * w + x] == 0) continue;
      const int reach = std::clamp(static_cast<int>(std::lround(0.35f / texels[y * w + x].size)), 1, 8);
      for (int dy = -reach; dy <= reach; ++dy)
        for (int dx = -reach; dx <= reach; ++dx) {
          const std::ptrdiff_t gx = static_cast<std::ptrdiff_t>(x) + dx, gy = static_cast<std::ptrdiff_t>(y) + dy;
          if (gx < 0 || gy < 0 || gx >= static_cast<std::ptrdiff_t>(w) || gy >= static_cast<std::ptrdiff_t>(h)) continue;
          const std::size_t at = static_cast<std::size_t>(gy) * w + static_cast<std::size_t>(gx);
          if (texels[at].size > 0) joined[at] = 1;
        }
    }
  std::vector<std::uint8_t> hole(n), seen(n);
  std::vector<std::size_t> group;
  for (std::size_t start = 0; start < n; ++start) {
    if (joined[start] == 0 || seen[start] != 0) continue;
    group.assign(1, start);
    seen[start] = 1;
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    for (std::size_t k = 0; k < group.size(); ++k) {
      const std::size_t i = group[k], x = i % w;
      const float at[2] = {texels[i].position[2], texels[i].position[1]};
      for (int a = 0; a < 2; ++a) low[a] = std::min(low[a], at[a]), high[a] = std::max(high[a], at[a]);
      const auto go = [&](std::size_t to) { if (joined[to] != 0 && seen[to] == 0) seen[to] = 1, group.push_back(to); };
      if (x > 0) go(i - 1);
      if (x + 1 < w) go(i + 1);
      if (i >= w) go(i - w);
      if (i + w < n) go(i + w);
    }
    if (high[1] - low[1] > kTallest || high[0] - low[0] > kLongest) continue;
    for (const std::size_t i : group) hole[i] = 1;
  }
  const std::vector<float> around = paintAround(sheet, hole);
  for (std::size_t i = 0; i < n; ++i) {
    if (hole[i] == 0 || around[i] <= 0) continue;
    sheet.paint[i] = static_cast<std::uint8_t>(std::clamp(std::lround(around[i]), 0l, 255l));
    sheet.base[i] &= 0xFF000000u;
  }
}

// What is left of the prints where every design has one: a patch without paint most of whose edge lies in the prints that are gone, on the flanks or, if small, on the top or the tail. A gap between
// two panels or a vent has its edge in plain paint; engine covers, mirrors and lamps, which some designs paint, stay.
void clearPrintRests(LiverySheet& sheet, const std::vector<Texel>& texels, const Box& box) {
  constexpr float kShare = 0.5f, kSmallShare = 0.35f, kFacing = 0.7f, kWaist = 0.7f, kSmall = 5.5f, kBrightSmall = 9.0f, kLamp = 0.1f;
  constexpr std::size_t kBright = 70;
  const std::size_t w = sheet.width, n = w * sheet.height;
  if (sheet.printed.size() != n) return;
  // The side of the car a texel of a rest is on; 0 for none.
  const auto side = [&](std::size_t i) -> int {
    const Texel& t = texels[i];
    if (t.size <= 0 || sheet.paint[i] >= kClearPaint || (!sheet.kept.empty() && sheet.kept[i] != 0)) return 0;
    if (std::abs(t.normal[0]) > kFacing) return (box.high[1] - t.position[1]) < kWaist * (box.high[1] - box.low[1]) ? 1 : 0;
    return t.normal[1] < -kFacing ? 2 : t.normal[2] < -kFacing ? 3 : 0;
  };
  std::vector<std::uint8_t> hole(n), seen(n);
  std::vector<std::size_t> group;
  for (std::size_t start = 0; start < n; ++start) {
    if (seen[start] != 0) continue;
    const int on = side(start);
    if (on == 0) continue;
    group.assign(1, start);
    seen[start] = 1;
    std::size_t edge = 0, printed = 0, lamp = 0, light = 0, differs = 0;
    Vec low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    for (std::size_t k = 0; k < group.size(); ++k) {
      const std::size_t i = group[k], x = i % w;
      for (std::size_t a = 0; a < 3; ++a) low[a] = std::min(low[a], texels[i].position[a]), high[a] = std::max(high[a], texels[i].position[a]);
      const unsigned r = channel(sheet.base[i], 0), g = channel(sheet.base[i], 1), b = channel(sheet.base[i], 2);
      light += std::max({r, g, b});
      if (r > 90 && g * 3 < r * 2 && b * 2 < r) ++lamp;
      differs += sheet.printed[i] == 2 ? 1 : 0;
      const auto go = [&](std::size_t to) {
        if (side(to) != on) ++edge, printed += sheet.paint[to] >= kClearPaint && sheet.printed[to] != 0;
        else if (seen[to] == 0) seen[to] = 1, group.push_back(to);
      };
      if (x > 0) go(i - 1);
      if (x + 1 < w) go(i + 1);
      if (i >= w) go(i - w);
      if (i + w < n) go(i + w);
    }
    if (static_cast<float>(printed) <= static_cast<float>(edge) * (on == 1 ? kShare : kSmallShare)) continue;
    if (lamp * 2 > group.size() && differs * 10 < group.size()) continue;   // an indicator, alike in every design
    if (on != 1 && (std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]}) > (light > group.size() * kBright ? kBrightSmall : kSmall) || static_cast<float>(lamp) > static_cast<float>(group.size()) * kLamp)) continue;
    for (const std::size_t i : group) hole[i] = 1;
  }
  const std::vector<float> around = paintAround(sheet, hole);
  for (std::size_t i = 0; i < n; ++i) {
    if (hole[i] == 0 || around[i] <= 0) continue;
    sheet.paint[i] = static_cast<std::uint8_t>(std::clamp(std::lround(around[i]), 0l, 255l));
    sheet.base[i] &= 0xFF000000u;
  }
}

// The letters and the pictures of a design may be in its paint: where the finished picture changes from texel to texel no sticker goes, so that it covers none of them.
void blockDrawing(const LiverySheet& sheet, std::vector<std::uint8_t>& bare) {
  constexpr int kDiffers = 40;
  constexpr std::size_t kApart = 2;
  const std::size_t w = sheet.width, h = sheet.height;
  const auto differ = [&](std::size_t a, std::size_t b) {
    int most = 0;
    for (unsigned c = 0; c < 3; ++c) most = std::max(most, std::abs(static_cast<int>(channel(sheet.own[a], c)) - static_cast<int>(channel(sheet.own[b], c))));
    if (most > kDiffers) bare[a] = bare[b] = 1;
  };
  for (std::size_t y = 0; y < h; ++y)
    for (std::size_t x = 0; x < w; ++x) {
      if (x + kApart < w) differ(y * w + x, y * w + x + kApart);
      if (y + kApart < h) differ(y * w + x, (y + kApart) * w + x);
    }
}

// Whether a picture only lies over the paint: a game car's body is drawn several times, the paint first and its shading, lamps and prints over it, blended by their alpha.
bool overlay(const LiverySheet& sheet) { return std::none_of(sheet.paint.begin(), sheet.paint.end(), [](std::uint8_t p) { return p != 0; }); }

// What the overlays show at a texel over black paint, laid one over the other.
Paint overlaid(const std::vector<LiverySheet>& sheets, const std::vector<std::size_t>& over, const std::vector<std::vector<Texel>>& texels, std::size_t i) {
  Paint out{};
  for (const std::size_t s : over) {
    if (texels[s][i].size <= 0) continue;
    const std::uint32_t px = sheets[s].base[i];
    const float a = static_cast<float>(channel(px, 3)) / 255.0f;
    for (unsigned c = 0; c < 3; ++c) out[c] += (static_cast<float>(channel(px, c)) - out[c]) * a;
  }
  return out;
}

// The prints of a game car's flanks, bonnet, roof and boot lie in its overlays, a few colours in each. A print is a group of bright texels away from the shell's edges; it goes from all the overlays
// at once, which take what is next to it. The lamps, and the long lines of the sills and the gaps, stay: the answer is where they and
// the gaps are.
std::vector<std::uint8_t> clearOverlayPrints(std::vector<LiverySheet>& sheets, const std::vector<std::vector<Texel>>& texels, const Box& box, bool keep) {
  constexpr float kFlankFacing = 0.8f, kTopFacing = 0.7f, kEnds = 0.02f, kTopEnds = 0.06f, kTallest = 5.5f, kLongest = 20.0f, kLine = 0.5f, kLineLength = 4.0f;
  constexpr float kInk = 60;
  constexpr std::size_t kPicture = 200;
  std::vector<std::size_t> over;
  for (std::size_t s = 0; s < sheets.size(); ++s) if (overlay(sheets[s])) over.push_back(s);
  if (over.empty() || over.size() == sheets.size()) return {};
  const std::size_t w = sheets[over[0]].width, h = sheets[over[0]].height, n = w * h;
  for (const LiverySheet& sheet : sheets) if (sheet.width != w || sheet.height != h) return {};
  const float length = box.high[2] - box.low[2];
  // Where a texel lies: 1 a flank, 2 the top, 0 neither.
  std::vector<Texel> at(n);
  for (const std::vector<Texel>& layer : texels) for (std::size_t i = 0; i < n; ++i) if (at[i].size <= 0) at[i] = layer[i];
  std::vector<std::uint8_t> where(n), ink(n);
  std::vector<Paint> looks(n);
  for (std::size_t i = 0; i < n; ++i) {
    const Texel& t = at[i];
    if (t.size <= 0) continue;
    const float l = (t.position[2] - box.low[2]) / length;
    if (std::abs(t.normal[0]) > kFlankFacing && l > kEnds && l < 1 - kEnds) where[i] = 1;
    else if (t.normal[1] < -kTopFacing && l > kTopEnds && l < 1 - kTopEnds) where[i] = 2;
    if (where[i] == 0) continue;
    looks[i] = overlaid(sheets, over, texels, i);
    if (std::max({looks[i][0], looks[i][1], looks[i][2]}) > kInk) ink[i] = 1;
  }
  std::vector<std::uint8_t> hole(n), seen(n);
  std::vector<std::size_t> group;
  for (std::size_t start = 0; start < n; ++start) {
    if (ink[start] == 0 || seen[start] != 0) continue;
    group.assign(1, start);
    seen[start] = 1;
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    std::size_t lamps = 0;
    for (std::size_t k = 0; k < group.size(); ++k) {
      const std::size_t i = group[k];
      const float place[2] = {at[i].position[2], at[i].position[where[i] == 1 ? 1 : 0]};
      for (int a = 0; a < 2; ++a) low[a] = std::min(low[a], place[a]), high[a] = std::max(high[a], place[a]);
      const auto& [r, g, b] = looks[i];
      if (r > 110 && g * 3 < r * 2 && b * 2 < r) ++lamps;
      const std::ptrdiff_t x = static_cast<std::ptrdiff_t>(i % w), y = static_cast<std::ptrdiff_t>(i / w);
      for (std::ptrdiff_t dy = -2; dy <= 2; ++dy)
        for (std::ptrdiff_t dx = -2; dx <= 2; ++dx) {
          if (x + dx < 0 || y + dy < 0 || x + dx >= static_cast<std::ptrdiff_t>(w) || y + dy >= static_cast<std::ptrdiff_t>(h)) continue;
          const std::size_t to = static_cast<std::size_t>((y + dy) * static_cast<std::ptrdiff_t>(w) + x + dx);
          if (ink[to] != 0 && seen[to] == 0 && where[to] == where[start]) seen[to] = 1, group.push_back(to);
        }
    }
    const float along = high[0] - low[0], across = high[1] - low[1];
    const bool top = where[start] == 2;
    if (!top && (across > kTallest || along > kLongest || lamps * 2 > group.size())) continue;
    if (std::min(along, across) < kLine && std::max(along, across) > kLineLength) continue;
    for (const std::size_t i : group) hole[i] = 1;
    if (!top || group.size() < kPicture) continue;
    // A picture on the bonnet has dark parts of its own: its whole rectangle goes.
    std::size_t left = w, right = 0, first = h, last = 0;
    for (const std::size_t i : group) left = std::min(left, i % w), right = std::max(right, i % w), first = std::min(first, i / w), last = std::max(last, i / w);
    for (std::size_t y = first; y <= last; ++y) for (std::size_t x = left; x <= right; ++x) if (where[y * w + x] == 2) hole[y * w + x] = 1;
  }
  // The soft rim of the letters goes with them.
  for (int round = 0; round < 2; ++round) {
    const std::vector<std::uint8_t> before = hole;
    for (std::size_t i = 0; i < n; ++i) {
      if (before[i] != 0 || where[i] == 0) continue;
      const std::size_t x = i % w;
      if ((x > 0 && before[i - 1] != 0) || (x + 1 < w && before[i + 1] != 0) || (i >= w && before[i - w] != 0) || (i + w < n && before[i + w] != 0)) hole[i] = 1;
    }
  }
  if (keep) hole.assign(n, 0);
  // Each round fills the holes' rim from its neighbours.
  std::vector<std::uint8_t> open = hole;
  for (;;) {
    std::vector<std::pair<std::size_t, std::size_t>> filled;
    for (std::size_t i = 0; i < n; ++i) {
      if (open[i] == 0) continue;
      const std::size_t x = i % w;
      const auto from = [&](std::size_t to) { return open[to] == 0 && at[to].size > 0; };
      if (x > 0 && from(i - 1)) filled.push_back({i, i - 1});
      else if (x + 1 < w && from(i + 1)) filled.push_back({i, i + 1});
      else if (i >= w && from(i - w)) filled.push_back({i, i - w});
      else if (i + w < n && from(i + w)) filled.push_back({i, i + w});
    }
    if (filled.empty()) break;
    for (const std::size_t s : over) for (const auto& [to, from] : filled) sheets[s].base[to] = sheets[s].base[from];
    for (const auto& [to, from] : filled) open[to] = 0;
  }
  // What a texel's overlays still show: something bright, or black that hides the paint (a vent), or a line darker than what is around it (a gap between two panels; the body's shading darkens evenly).
  constexpr float kHidden = 0.15f, kGap = 0.6f;
  constexpr std::ptrdiff_t kAround = 2;
  std::vector<float> through(n, 1.0f);
  for (const std::size_t s : over) for (std::size_t i = 0; i < n; ++i) if (texels[s][i].size > 0) through[i] *= 1 - static_cast<float>(channel(sheets[s].base[i], 3)) / 255.0f;
  std::vector<std::uint8_t> shown(n);
  for (std::size_t i = 0; i < n; ++i) {
    if (at[i].size <= 0) continue;
    const Paint look = overlaid(sheets, over, texels, i);
    float most = 0;
    const std::ptrdiff_t x = static_cast<std::ptrdiff_t>(i % w), y = static_cast<std::ptrdiff_t>(i / w);
    for (std::ptrdiff_t gy = std::max<std::ptrdiff_t>(0, y - kAround); gy <= std::min(static_cast<std::ptrdiff_t>(h) - 1, y + kAround); ++gy)
      for (std::ptrdiff_t gx = std::max<std::ptrdiff_t>(0, x - kAround); gx <= std::min(static_cast<std::ptrdiff_t>(w) - 1, x + kAround); ++gx)
        if (const std::size_t to = static_cast<std::size_t>(gy) * w + static_cast<std::size_t>(gx); at[to].size > 0) most = std::max(most, through[to]);
    shown[i] = (hole[i] == 0 && std::max({look[0], look[1], look[2]}) > kInk) || through[i] < kHidden || through[i] < most * kGap ? 1 : 0;
  }
  return shown;
}

}  // namespace

std::span<const std::string_view> liverySchemes() { return kSchemes; }

std::int32_t liveryDesign(std::int32_t scheme) {
  const std::int32_t design = scheme - kFirstDesign;
  return design >= 0 && design < kLiveryDesigns ? design : -1;
}

namespace {
// A design whose maker's colour has a grey in it takes a little less paint everywhere, over that grey: brought to the full paint over black, to compare with the others.
void takeFullPaint(LiverySheet& sheet) {
  constexpr std::size_t kLight = 128, kAlmost = 250;
  std::array<std::size_t, 256> count{}, floor{};
  for (const std::uint8_t p : sheet.paint) ++count[p];
  std::size_t all = 0, top = 255;
  for (std::size_t p = kLight; p < 256; ++p) all += count[p];
  if (all == 0) return;
  for (std::size_t over = count[top]; over * 100 < all; over += count[--top]) {}
  if (top >= kAlmost) return;
  const auto light = [](std::uint32_t px) { return std::max({channel(px, 0), channel(px, 1), channel(px, 2)}); };
  std::size_t full = 0, grey = 0;
  for (std::size_t i = 0; i < sheet.paint.size(); ++i) if (sheet.paint[i] >= top) ++full, ++floor[light(sheet.base[i])];
  for (std::size_t under = floor[0]; under * 2 < full; under += floor[++grey]) {}
  for (std::size_t i = 0; i < sheet.paint.size(); ++i) {
    const std::size_t p = std::min<std::size_t>(sheet.paint[i], top);
    if (p == 0) continue;
    std::uint32_t px = sheet.base[i] & 0xFF000000u;
    for (unsigned c = 0; c < 3; ++c) px |= static_cast<std::uint32_t>(std::max<std::int64_t>(0, static_cast<std::int64_t>(channel(sheet.base[i], c)) - static_cast<std::int64_t>(grey * p / top))) << (8 * c);
    sheet.base[i] = px;
    sheet.paint[i] = static_cast<std::uint8_t>(p * 255 / top);
  }
}

}  // namespace

void markNumber(LiverySheet& sheet, const std::array<float, 2>& centre, const std::array<float, 2>& right, const std::array<float, 2>& down) {
  const std::size_t w = sheet.width, h = sheet.height, n = w * h;
  if (sheet.base.size() != n || sheet.paint.size() != n) return;
  sheet.kept.resize(n);
  const float fw = static_cast<float>(w), fh = static_cast<float>(h), rx = right[0] * fw, ry = right[1] * fh, dx = down[0] * fw, dy = down[1] * fh, area = rx * dy - ry * dx;
  if (area == 0) return;
  // The place, and the middle of it, which the digits fill, in a window of the picture.
  const float reachX = std::abs(rx) + std::abs(dx), reachY = std::abs(ry) + std::abs(dy);
  const auto inside = [](float at, std::size_t size) { return static_cast<std::size_t>(std::clamp(at, 0.0f, static_cast<float>(size))); };
  const std::size_t left = inside(centre[0] * fw - reachX - 2, w), top = inside(centre[1] * fh - reachY - 2, h), right_ = inside(centre[0] * fw + reachX + 3, w), bottom = inside(centre[1] * fh + reachY + 3, h);
  if (left >= right_ || top >= bottom) return;
  const std::size_t ww = right_ - left, wh = bottom - top, wn = ww * wh;
  std::vector<std::uint8_t> place(wn), middle(wn);
  const auto texel = [&](std::size_t i) { return (top + i / ww) * w + left + i % ww; };
  std::size_t middles = 0;
  for (std::size_t i = 0; i < wn; ++i) {
    const float ax = static_cast<float>(left + i % ww) + 0.5f - centre[0] * fw, ay = static_cast<float>(top + i / ww) + 0.5f - centre[1] * fh;
    const float across = std::abs((ax * dy - ay * dx) / area), along = std::abs((ay * rx - ax * ry) / area);
    place[i] = across <= 1 && along <= 1 ? 1 : 0;
    middle[i] = across <= 0.70f && along <= 0.62f ? 1 : 0;
    middles += middle[i];
  }
  // The plate is the even ground that the digits stand on: of the colours without paint in the middle, the one that joins up round the most of it.
  constexpr std::uint8_t kBare = 60, kSoft = 100;
  constexpr float kAlike = 48, kFilled = 0.7f, kBetter = 0.02f;
  std::map<std::uint32_t, std::pair<std::size_t, std::array<float, 3>>> colours;
  for (std::size_t i = 0; i < wn; ++i) {
    if (middle[i] == 0 || sheet.paint[texel(i)] >= kBare) continue;
    const std::uint32_t px = sheet.base[texel(i)];
    auto& [count, sum] = colours[channel(px, 0) / 32u * 64u + channel(px, 1) / 32u * 8u + channel(px, 2) / 32u];
    ++count;
    for (unsigned c = 0; c < 3; ++c) sum[c] += static_cast<float>(channel(px, c));
  }
  std::vector<std::pair<std::size_t, std::array<float, 3>>> most;
  for (const auto& [key, colour] : colours) most.push_back(colour);
  std::stable_sort(most.begin(), most.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  most.resize(std::min<std::size_t>(most.size(), 3));
  // Calls `go` with the four neighbours that lie in the window.
  const auto beside = [&](std::size_t i, const auto& go) {
    if (i % ww > 0) go(i - 1);
    if (i % ww + 1 < ww) go(i + 1);
    if (i >= ww) go(i - ww);
    if (i + ww < wn) go(i + ww);
  };
  std::vector<std::uint8_t> best;
  float filled = 0;
  std::vector<std::size_t> group, largest;
  for (const auto& [count, sum] : most) {
    std::vector<std::uint8_t> like(wn);
    for (std::size_t i = 0; i < wn; ++i) {
      if (place[i] == 0 || sheet.paint[texel(i)] > kSoft) continue;
      like[i] = 1;
      for (unsigned c = 0; c < 3; ++c) if (std::abs(static_cast<float>(channel(sheet.base[texel(i)], c)) - sum[c] / static_cast<float>(count)) > kAlike) like[i] = 0;
    }
    std::size_t held_ = 0;
    largest.clear();
    for (std::size_t start = 0; start < wn; ++start) {
      if (like[start] != 1) continue;
      group.assign(1, start);
      like[start] = 2;
      std::size_t held = 0;
      for (std::size_t k = 0; k < group.size(); ++k) {
        held += middle[group[k]];
        beside(group[k], [&](std::size_t to) { if (like[to] == 1) like[to] = 2, group.push_back(to); });
      }
      if (held > held_) held_ = held, largest = group;
    }
    // With the digits, which it surrounds, and without the thin lines that run into it.
    std::vector<std::uint8_t> open(wn);   // 1 the ground, 2 what is reached from outside
    for (const std::size_t i : largest) open[i] = 1;
    group.clear();
    for (std::size_t i = 0; i < wn; ++i) if (open[i] == 0 && (i % ww == 0 || i % ww + 1 == ww || i < ww || i + ww >= wn)) open[i] = 2, group.push_back(i);
    for (std::size_t k = 0; k < group.size(); ++k) beside(group[k], [&](std::size_t to) { if (open[to] == 0) open[to] = 2, group.push_back(to); });
    std::vector<std::uint8_t> plate(wn);
    for (std::size_t i = 0; i < wn; ++i) plate[i] = open[i] != 2 ? 1 : 0;
    for (const std::uint8_t spreads : {std::uint8_t{0}, std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{1}}) {
      const std::vector<std::uint8_t> before = plate;
      for (std::size_t i = 0; i < wn; ++i) if (before[i] == spreads) beside(i, [&](std::size_t to) { plate[to] = spreads; });
    }
    std::size_t held = 0;
    for (std::size_t i = 0; i < wn; ++i) held += plate[i] != 0 && middle[i] != 0 ? 1 : 0;
    const float share = static_cast<float>(held) / static_cast<float>(std::max<std::size_t>(middles, 1));
    if (share > filled + kBetter) filled = share, best = std::move(plate);
  }
  for (std::size_t i = 0; i < wn; ++i) {
    std::uint8_t& kept = sheet.kept[texel(i)];
    if (filled < kFilled) {
      if (place[i] != 0) kept = kUnplated;
    } else if (best[i] != 0) {
      kept = kPlate;
    } else if (place[i] != 0 && kept == 0) {
      kept = kRound;
    }
  }
}

LiverySheet withNumbers(LiverySheet clean, const LiverySheet& own) {
  if (own.kept.size() != clean.base.size() || own.base.size() != clean.base.size()) return clean;
  clean.kept = own.kept;
  clean.clean = true;
  for (std::size_t i = 0; i < clean.base.size(); ++i) if (own.kept[i] == kPlate || own.kept[i] == kUnplated) clean.base[i] = own.base[i], clean.paint[i] = own.paint[i];
  return clean;
}

LiverySheet withoutPrints(std::span<const LiverySheet> printed) {
  if (printed.empty()) return {};
  std::vector<LiverySheet> designs(printed.begin(), printed.end());
  for (LiverySheet& design : designs) takeFullPaint(design);
  LiverySheet out = designs[0];
  const std::size_t w = out.width, h = out.height, n = w * h;
  std::vector<const LiverySheet*> same;
  for (const LiverySheet& d : designs) if (d.width == out.width && d.height == out.height && d.base.size() == n && d.paint.size() == n) same.push_back(&d);
  if (same.size() < 2) return out;
  // The clean body is the most paint that any design has at a texel. A design tells nothing where it has a print, nor in the print's soft rim: there it has less than another, or another colour.
  constexpr int kLess = 12, kColour = 24;
  const int rim = std::max(2, static_cast<int>(w / 170));
  const auto kept = [&](std::size_t i) { return !out.kept.empty() && (out.kept[i] == kPlate || out.kept[i] == kUnplated); };
  // The texels up to `reach` away from the marked ones.
  const auto grown = [&](const std::vector<std::uint8_t>& marked, int reach) {
    std::vector<std::uint8_t> now = marked;
    for (const std::ptrdiff_t step : {std::ptrdiff_t{1}, static_cast<std::ptrdiff_t>(w)})
      for (int round = 0; round < reach; ++round) {
        const std::vector<std::uint8_t> before = now;
        for (std::size_t y = 1; y + 1 < h; ++y)
          for (std::size_t x = 1; x + 1 < w; ++x) {
            const std::ptrdiff_t i = static_cast<std::ptrdiff_t>(y * w + x);
            now[static_cast<std::size_t>(i)] = before[static_cast<std::size_t>(i)] | before[static_cast<std::size_t>(i - step)] | before[static_cast<std::size_t>(i + step)];
          }
      }
    return now;
  };
  std::vector<std::uint8_t> most(n), least(n, 255), differs(n);
  const auto light = [](std::uint32_t px) { return std::max({channel(px, 0), channel(px, 1), channel(px, 2)}); };
  for (std::size_t i = 0; i < n; ++i) for (const LiverySheet* d : same) most[i] = std::max(most[i], d->paint[i]), least[i] = std::min(least[i], static_cast<std::uint8_t>(light(d->base[i])));
  std::vector<std::vector<std::uint8_t>> told;   // by design: 1 where it has no print
  for (const LiverySheet* d : same) {
    std::vector<std::uint8_t> print(n);
    for (std::size_t i = 0; i < n; ++i) print[i] = !kept(i) && (int{most[i]} - int{d->paint[i]} > kLess || static_cast<int>(light(d->base[i])) - int{least[i]} > kColour) ? 1 : 0;
    for (std::size_t i = 0; i < n; ++i) differs[i] |= print[i];
    print = grown(print, rim);
    for (std::uint8_t& one : print) one ^= 1;
    told.push_back(std::move(print));
  }
  // Two prints of other colours, but equally light, over each other are prints too.
  for (std::size_t i = 0; i < n; ++i) {
    if (kept(i) || most[i] >= kClearPaint) continue;
    for (unsigned c = 0; c < 3; ++c) {
      unsigned low = 255, high = 0;
      for (const LiverySheet* d : same) low = std::min(low, channel(d->base[i], c)), high = std::max(high, channel(d->base[i], c));
      if (static_cast<int>(high - low) > kColour) differs[i] = 1;
    }
  }
  std::vector<std::uint8_t> wide = grown(differs, rim), unknown(n), crossed(n);
  // Where the print of one design crosses a print or a stripe of another's, no design has paint: with its rim it is not known either.
  for (std::size_t i = 0; i < n; ++i) crossed[i] = differs[i] != 0 && most[i] < kClearPaint ? 1 : 0;
  crossed = grown(crossed, rim);
  // Round a number's plate the other designs have theirs, of nearly the same size: their edges tell nothing of the body.
  std::vector<std::uint8_t> edge(n);
  if (!out.kept.empty()) {
    for (std::size_t i = 0; i < n; ++i) edge[i] = out.kept[i] == kPlate ? 1 : 0;
    edge = grown(edge, rim / 2 + 1);
    for (std::size_t i = 0; i < n; ++i) if (kept(i)) edge[i] = 0;
  }
  for (std::size_t i = 0; i < n; ++i) {
    if ((wide[i] == 0 && edge[i] == 0) || kept(i)) continue;
    const LiverySheet* clean = nullptr;
    for (std::size_t d = 0; d < same.size(); ++d) if (told[d][i] != 0 && (clean == nullptr || same[d]->paint[i] > clean->paint[i])) clean = same[d];
    if (clean == nullptr || crossed[i] != 0) {
      unknown[i] = 1;
      continue;
    }
    out.base[i] = (clean->base[i] & 0x00FFFFFFu) | (out.base[i] & 0xFF000000u);
    out.paint[i] = clean->paint[i];
  }
  // What lies under a print of every design is not known: the paint around it goes on, that of the gaps left out.
  constexpr float kGap = 0.85f;
  std::vector<std::uint8_t> hole = unknown;
  for (std::size_t i = 0; i < n; ++i) if (kept(i) || edge[i] != 0) hole[i] = 1;
  std::vector<float> around = paintAround(out, hole);
  for (std::size_t i = 0; i < n; ++i) if (edge[i] != 0 && static_cast<float>(out.paint[i]) < around[i] * kGap) unknown[i] = 1;
  std::vector<std::uint8_t> dark = std::move(hole);
  for (std::size_t i = 0; i < n; ++i) if (static_cast<float>(out.paint[i]) < around[i] * kGap) dark[i] = 1;
  around = paintAround(out, dark);
  // What is lit and without paint in every design alike is a lamp, which the rim of a print beside it reaches: it stays as it is.
  constexpr std::uint8_t kLit = 24;
  std::vector<std::uint8_t> lamp(n);
  const auto alike = [&](std::size_t i) { return unknown[i] != 0 && edge[i] == 0 && differs[i] == 0 && most[i] < kClearPaint; };
  std::vector<std::size_t> front, next;
  // (Not a thin line: one that all the designs share is still a print.)
  std::vector<std::uint8_t> other(n);
  for (std::size_t i = 0; i < n; ++i) other[i] = alike(i) && least[i] >= kLit ? 0 : 1;
  const std::vector<std::uint8_t> thin = grown(other, rim / 2);
  for (std::size_t i = 0; i < n; ++i) if (thin[i] == 0) lamp[i] = 1, front.push_back(i);
  for (std::size_t k = 0; k < front.size(); ++k) {
    const std::size_t i = front[k], x = i % w;
    const auto go = [&](std::size_t to) { if (lamp[to] == 0 && other[to] == 0) lamp[to] = 1, front.push_back(to); };
    if (x > 0) go(i - 1);
    if (x + 1 < w) go(i + 1);
    if (i >= w) go(i - w);
    if (i + w < n) go(i + w);
  }
  for (std::size_t reach = 0; reach < w / 64 && !front.empty(); ++reach) {   // with its dark rim
    next.clear();
    for (const std::size_t i : front) {
      const std::size_t x = i % w;
      const auto go = [&](std::size_t to) { if (lamp[to] == 0 && alike(to)) lamp[to] = 1, next.push_back(to); };
      if (x > 0) go(i - 1);
      if (x + 1 < w) go(i + 1);
      if (i >= w) go(i - w);
      if (i + w < n) go(i + w);
    }
    front.swap(next);
  }
  for (std::size_t i = 0; i < n; ++i) if (lamp[i] != 0) unknown[i] = 0, out.paint[i] = most[i], out.base[i] = same[0]->base[i];
  // What is dark in every design alike is a gap between two panels, a vent, a cap, and stays; but a small patch that lies among the prints is where those of all the designs cross.
  constexpr float kAmong = 0.7f;
  const std::size_t small = w / 9;
  std::vector<std::uint8_t> seen(n);
  std::vector<std::size_t> group;
  const auto isDark = [&](std::size_t i) { return !kept(i) && edge[i] == 0 && around[i] > 0 && static_cast<float>(unknown[i] != 0 ? most[i] : out.paint[i]) < around[i] * kGap && (unknown[i] == 0 || (differs[i] == 0 && least[i] < 24)); };
  for (std::size_t start = 0; start < n; ++start) {
    if (seen[start] != 0 || wide[start] == 0 || !isDark(start)) continue;
    group.assign(1, start);
    seen[start] = 1;
    std::size_t among = 0, left = w, right = 0, top = h, bottom = 0;
    for (std::size_t k = 0; k < group.size(); ++k) {
      const std::size_t i = group[k], x = i % w, y = i / w;
      left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
      among += wide[i];
      const auto go = [&](std::size_t to) { if (seen[to] == 0 && isDark(to)) seen[to] = 1, group.push_back(to); };
      if (x > 0) go(i - 1);
      if (x + 1 < w) go(i + 1);
      if (i >= w) go(i - w);
      if (i + w < n) go(i + w);
    }
    const bool rest = static_cast<float>(among) > static_cast<float>(group.size()) * kAmong && right - left < small && bottom - top < small;
    for (const std::size_t i : group) {
      if (rest) unknown[i] = 1;
      else if (unknown[i] != 0) unknown[i] = 0, out.paint[i] = most[i], out.base[i] = same[0]->base[i];
    }
  }
  for (std::size_t i = 0; i < n; ++i) {
    if (unknown[i] == 0 || around[i] <= 0) continue;
    out.paint[i] = static_cast<std::uint8_t>(std::clamp(std::lround(around[i]), 0l, 255l));
    out.base[i] &= 0xFF000000u;
  }
  out.printed = std::move(wide);
  for (std::size_t i = 0; i < n; ++i) if (differs[i] != 0) out.printed[i] = 2;
  return out;
}

std::vector<std::vector<std::uint32_t>> paintLivery(std::span<const LiverySheet> printed, std::span<const LiveryTriangle> triangles, std::span<const LiveryFacet> others, const CarLivery& livery, std::optional<std::vector<StickerPlace>>* places) {
  std::vector<LiverySheet> sheets(printed.begin(), printed.end());
  std::vector<std::vector<Texel>> texels(sheets.size());
  for (std::size_t s = 0; s < sheets.size(); ++s) texels[s].resize(std::size_t{sheets[s].width} * sheets[s].height);
  const bool design = liveryDesign(livery.scheme) >= 0;
  Box box;
  // The farther levels of detail share the pictures: their few large triangles lie off the body and are turned otherwise, so they are laid first and the body as it is seen near by goes over them.
  for (const bool nearest : {false, true}) {
    for (const LiveryTriangle& t : triangles) {
      if (t.sheet >= sheets.size() || t.nearest != nearest) continue;
      for (const Vec& p : t.position) for (std::size_t k = 0; k < 3; ++k) box.low[k] = std::min(box.low[k], p[k]), box.high[k] = std::max(box.high[k], p[k]);
      layTriangle(t, sheets[t.sheet], texels[t.sheet]);
    }
  }
  const std::vector<std::uint8_t> shown = clearOverlayPrints(sheets, texels, box, design);
  if (!design) for (std::size_t s = 0; s < sheets.size(); ++s) if (!overlay(sheets[s]) && !sheets[s].clean) clearPrintRests(sheets[s], texels[s], box), clearSmallPrints(sheets[s], texels[s], box);
  std::vector<Placed> placed;
  if (places != nullptr && places->has_value()) {
    placed = **places;
  } else if (!triangles.empty()) {
    Body body{triangles, others, {}, {}, {}, box};
    for (std::size_t s = 0; s < sheets.size(); ++s) {
      const LiverySheet& sheet = sheets[s];
      body.sheets.push_back(&sheet);
      body.texels.push_back(&texels[s]);
      std::vector<std::uint8_t> bare;
      if (!overlay(sheet)) {
        bare.resize(texels[s].size());
        for (std::size_t i = 0; i < bare.size(); ++i) bare[i] = sheet.paint[i] < (texels[s][i].normal[1] < -0.7f ? kClearTop : kClearPaint) || (!sheet.kept.empty() && sheet.kept[i] != 0) || (i < shown.size() && shown[i] != 0) ? 1 : 0;
      }
      if (!sheet.own.empty() && !bare.empty()) blockDrawing(sheet, bare);
      body.bare.push_back(std::move(bare));
    }
    placed = placeStickers(body, livery);
    if (places != nullptr) *places = placed;
  }
  const float half = std::max(box.high[0], -box.low[0]), length = box.high[2] - box.low[2];
  // The sills: the wheels' arches and the skirts end there; the roof is the top.
  const float height = box.high[1] - box.low[1];

  SideField sides(box);
  for (const LiveryTriangle& t : triangles) if (t.nearest && t.sheet < sheets.size()) sides.add(t);
  sides.finish();

  std::vector<std::vector<std::uint32_t>> painted;
  for (std::size_t s = 0; s < sheets.size(); ++s) {
    const LiverySheet& sheet = sheets[s];
    growRim(sheet, texels[s]);
    std::vector<std::uint32_t> out = sheet.own.empty() ? sheet.base : sheet.own;
    for (std::size_t i = 0; i < out.size(); ++i) {
      const float share = static_cast<float>(sheet.paint[i]) / 255.0f;
      if (sheet.paint[i] == 0) continue;
      const Texel& t = texels[s][i];
      Paint colour;
      float covered = 0;   // by stickers
      for (std::size_t c = 0; c < 3; ++c) colour[c] = livery.colours[0][c];
      if (t.size > 0) {
        Spot spot;
        spot.x = t.position[0], spot.z = t.position[2];
        spot.h = (box.high[1] - t.position[1]) / height;
        spot.l = (t.position[2] - box.low[2]) / length;
        spot.side = std::clamp((sides.at(t.position, t.normal) - 0.45f) * 12.0f, 0.0f, 1.0f);
        spot.unit = t.size;
        const std::array<float, 2> shares = schemeAt(livery.scheme, spot, half, length, height);
        for (std::size_t k = 0; k < 2; ++k) for (std::size_t c = 0; c < 3; ++c) colour[c] += (static_cast<float>(livery.colours[k + 1][c]) - colour[c]) * shares[k];
        if (sheet.kept.empty() || sheet.kept[i] == 0 || sheet.kept[i] == kRound) {
          constexpr float kNear = 0.6f;   // (the farther levels of detail lie a little off)
          for (const Placed& p : placed) {
            const Sighted at = seenFrom(p.view, t.position, t.normal);
            if (!facing(p.view, t.normal) || at.away < p.nearest - kNear || at.away > p.farthest + kNear) continue;   // another side of the car, or a piece before or behind the one it lies on
            const float u = (at.across - p.across) / p.width, v = (at.down - p.down) / p.height;
            if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
            const std::array<float, 4> ink = sampled(*p.sticker, u, v, t.size / p.width * static_cast<float>(p.sticker->width));
            for (std::size_t c = 0; c < 3; ++c) colour[c] += (ink[c] - colour[c]) * ink[3];
            covered += (1 - covered) * ink[3];
          }
        }
      }
      if (!sheet.own.empty()) {   // the design as it is, the stickers over it
        if (covered <= 0) continue;
        const float under = (1 - covered) * share;
        std::uint32_t px = out[i] & 0xFF000000u;
        for (unsigned c = 0; c < 3; ++c) {
          const float painted = static_cast<float>(channel(sheet.base[i], c)) + share * colour[c] - under * static_cast<float>(livery.colours[0][c]);   // the sticker's part of the paint
          px |= static_cast<std::uint32_t>(std::clamp(std::lround(painted + (1 - covered) * static_cast<float>(static_cast<int>(channel(sheet.own[i], c)) - static_cast<int>(channel(sheet.base[i], c)))), 0l, 255l)) << (8 * c);
        }
        out[i] = px;
        continue;
      }
      std::uint32_t px = out[i] & 0xFF000000u;
      for (unsigned c = 0; c < 3; ++c) px |= static_cast<std::uint32_t>(std::clamp(std::lround(static_cast<float>(channel(out[i], c)) + share * colour[c]), 0l, 255l)) << (8 * c);
      out[i] = px;
    }
    painted.push_back(std::move(out));
  }
  return painted;
}

}  // namespace kamata::assets
