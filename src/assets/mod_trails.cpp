#include "assets/mod_trails.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace kamata::assets {

namespace {

constexpr std::uint8_t kTailType = 11;
constexpr std::uint8_t kTailChannel = 1, kCentreChannel = 2;
// Lengths in the meshes' units (1/16 m).
constexpr float kLampGap = 0.5f;        // two pieces of glow farther apart than this across the car are two lamps
constexpr float kCentreReach = 1.5f;    // a lamp whose middle is this near to the car's is the centre one
constexpr float kCentreWidth = 8.0f;    // unless it is wider: then it is a bar from side to side, half of it each side's lamp
constexpr float kLeastReach = 0.8f, kMostReach = 3.0f;   // from a lamp's middle to a ribbon's end: the game's cars have 1.2 to 3
constexpr float kEndRise = 0.4f, kUnder = 0.4f;          // the ends lie a little above the middle, the third ribbon's under it (y is down)
constexpr float kBehind = 0.2f;         // the ribbons start this far behind the glow, clear of the lens
constexpr std::size_t kLampsPerSide = 2;

struct Triangle {
  std::array<std::array<float, 3>, 3> p{};
  float area = 0.0f;   // as seen from behind
  float left = 0.0f, right = 0.0f;
};

struct Lamp {
  std::vector<Triangle> triangles;
  float left = 0.0f, right = 0.0f, area = 0.0f;
  float middle() const { return (left + right) * 0.5f; }
};

std::vector<Triangle> tailTriangles(const geometry::CarMesh& mesh) {
  std::vector<Triangle> out;
  for (const geometry::CarRange& range : mesh.ranges) {
    if (range.blockType != kTailType) continue;
    const std::size_t end = std::min<std::size_t>(std::size_t{range.draw.firstIndex} + range.draw.indexCount, mesh.indices.size());
    for (std::size_t i = range.draw.firstIndex; i + 3 <= end; i += 3) {
      Triangle t;
      for (std::size_t k = 0; k < 3; ++k) {
        const float* position = mesh.vertices[mesh.indices[i + k]].position;
        t.p[k] = {position[0], position[1], position[2]};
      }
      t.area = std::fabs((t.p[1][0] - t.p[0][0]) * (t.p[2][1] - t.p[0][1]) - (t.p[2][0] - t.p[0][0]) * (t.p[1][1] - t.p[0][1])) * 0.5f;
      t.left = std::min({t.p[0][0], t.p[1][0], t.p[2][0]});
      t.right = std::max({t.p[0][0], t.p[1][0], t.p[2][0]});
      if (t.area > 0.0f) out.push_back(t);
    }
  }
  std::sort(out.begin(), out.end(), [](const Triangle& one, const Triangle& other) { return one.left < other.left; });
  return out;
}

// The triangles in lamps: pieces that overlap or nearly touch across the car are one.
std::vector<Lamp> lampsOf(const std::vector<Triangle>& triangles) {
  std::vector<Lamp> lamps;
  for (const Triangle& t : triangles) {
    if (lamps.empty() || t.left > lamps.back().right + kLampGap) {
      lamps.emplace_back();
      lamps.back().left = t.left;
      lamps.back().right = t.right;
    }
    lamps.back().right = std::max(lamps.back().right, t.right);
    lamps.back().area += t.area;
    lamps.back().triangles.push_back(t);
  }
  return lamps;
}

// A bar from side to side as the two lamps of its halves (each keeps all the triangles: they are only asked for heights and depths).
void splitBars(std::vector<Lamp>& lamps) {
  std::vector<Lamp> out;
  for (const Lamp& lamp : lamps) {
    if (std::fabs(lamp.middle()) >= kCentreReach || lamp.right - lamp.left <= kCentreWidth) {
      out.push_back(lamp);
      continue;
    }
    Lamp half = lamp;
    half.area *= 0.5f;
    half.right = 0.0f;
    out.push_back(half);
    half.left = 0.0f;
    half.right = lamp.right;
    out.push_back(half);
  }
  lamps = std::move(out);
}

// The glow's height at `x`, weighted by area, and its rearmost reach there (the rear is towards -z).
void surfaceAt(const Lamp& lamp, float x, float& y, float& z) {
  float weight = 0.0f, height = 0.0f, rear = 1e30f;
  for (const Triangle& t : lamp.triangles) {
    if (t.left > x + kLampGap || t.right < x - kLampGap) continue;
    weight += t.area;
    height += t.area * (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3.0f;
    rear = std::min({rear, t.p[0][2], t.p[1][2], t.p[2][2]});
  }
  if (weight <= 0.0f) return;   // (between two pieces: the caller's)
  y = height / weight;
  z = rear;
}

void addFan(std::vector<geometry::TrailRecord>& out, const Lamp& lamp, std::uint8_t channel, const std::array<std::uint8_t, 3>& bright) {
  const float x = lamp.middle();
  float y = 0.0f, z = 1e30f;
  for (const Triangle& t : lamp.triangles) {
    y += (t.p[0][1] + t.p[1][1] + t.p[2][1]) / (3.0f * static_cast<float>(lamp.triangles.size()));
    z = std::min({z, t.p[0][2], t.p[1][2], t.p[2][2]});
  }
  surfaceAt(lamp, x, y, z);
  const float reach = std::clamp((lamp.right - lamp.left) * 0.5f, kLeastReach, kMostReach);
  const std::array<float, 3> middle = {x, y, z - kBehind};
  const auto add = [&](const std::array<float, 3>& end) { out.push_back({channel, middle, end, bright, {0, 0, 0}}); };
  add({x, y + kUnder, z - kBehind});
  for (const float side : {-1.0f, 1.0f}) {
    float endY = y, endZ = z;
    surfaceAt(lamp, x + side * reach, endY, endZ);
    add({x + side * reach, y - kEndRise, endZ - kBehind});
  }
}

// The colour of the bright end of the base's ribbons of a channel; none when the base has no such ribbon.
std::optional<std::array<std::uint8_t, 3>> brightOf(const std::vector<geometry::TrailRecord>& trails, std::uint8_t channel) {
  std::optional<std::array<std::uint8_t, 3>> best;
  for (const geometry::TrailRecord& record : trails) {
    if (record.channel != channel) continue;
    for (const auto& colour : {record.colourA, record.colourB}) {
      if (!best || *std::max_element(colour.begin(), colour.end()) > *std::max_element(best->begin(), best->end())) best = colour;
    }
  }
  return best;
}

}  // namespace

std::vector<geometry::TrailRecord> modTrails(const std::vector<geometry::TrailRecord>& baseTrails, const std::vector<geometry::CarPart>& body) {
  if (body.empty()) return baseTrails;
  std::vector<Lamp> lamps = lampsOf(tailTriangles(body[0].mesh));
  const auto tail = brightOf(baseTrails, kTailChannel);
  if (lamps.empty() || !tail) return baseTrails;
  splitBars(lamps);
  std::sort(lamps.begin(), lamps.end(), [](const Lamp& one, const Lamp& other) { return one.area != other.area ? one.area > other.area : one.left < other.left; });   // (the largest first)
  std::vector<geometry::TrailRecord> out;
  for (const geometry::TrailRecord& record : baseTrails) {
    if (record.channel != kTailChannel && record.channel != kCentreChannel) out.push_back(record);
  }
  const auto centre = brightOf(baseTrails, kCentreChannel);
  std::array<std::size_t, 2> made{};
  bool centreMade = false;
  for (const Lamp& lamp : lamps) {
    if (std::fabs(lamp.middle()) < kCentreReach) {
      if (centre && !centreMade) addFan(out, lamp, kCentreChannel, *centre);
      centreMade = true;
      continue;
    }
    std::size_t& count = made[lamp.middle() > 0.0f ? 1 : 0];
    if (count++ < kLampsPerSide) addFan(out, lamp, kTailChannel, *tail);
  }
  return out;
}

}  // namespace kamata::assets
