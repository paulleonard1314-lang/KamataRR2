// RR2 project: the light trails of a mod car (assets/mod_trails.h), over bodies made here: the fans at its own lamps, the head lamps' records left alone, a bar from side to side, and the centre brake lamp.
#include <algorithm>
#include <cmath>
#include <vector>

#include "assets/mod_trails.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace geo = kamata::assets::geometry;
using Records = std::vector<geo::TrailRecord>;

constexpr std::uint8_t kPaint = 6, kTail = 11;

// A plate facing the rear.
struct Plate {
  float left, right, top, bottom, z;
  std::uint8_t type = kTail;
};

std::vector<geo::CarPart> bodyOf(const std::vector<Plate>& plates) {
  geo::CarPart part;
  for (const Plate& plate : plates) {
    const auto vertex = static_cast<std::uint32_t>(part.mesh.vertices.size());
    const auto index = static_cast<std::uint32_t>(part.mesh.indices.size());
    for (const float x : {plate.left, plate.right})
      for (const float y : {plate.top, plate.bottom}) part.mesh.vertices.push_back({{x, y, plate.z}, {}, {}, {}});
    for (const std::uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) part.mesh.indices.push_back(vertex + k);
    geo::CarRange range;
    range.draw.firstIndex = index;
    range.draw.indexCount = 6;
    range.blockType = plate.type;
    part.mesh.ranges.push_back(range);
  }
  return {part};
}

// The base's: a head lamp's ribbon, a tail lamp's on each side (the bright end second on the side above 0, as the game has them) and the centre lamp's.
Records baseOf(bool centre) {
  Records out = {{0, {7.7f, -3.9f, 53.9f}, {7.7f, -3.4f, 54.3f}, {128, 128, 128}, {0, 0, 0}},
                 {1, {11.1f, -6.6f, -9.8f}, {9.9f, -6.2f, -10.8f}, {0, 0, 0}, {104, 0, 0}},
                 {1, {-9.9f, -6.2f, -10.8f}, {-11.1f, -6.6f, -9.8f}, {104, 0, 0}, {0, 0, 0}}};
  if (centre) out.push_back({2, {0.0f, -13.5f, 5.8f}, {1.8f, -13.8f, 5.9f}, {104, 0, 0}, {0, 0, 0}});
  return out;
}

int countOf(const Records& records, std::uint8_t channel) {
  return static_cast<int>(std::count_if(records.begin(), records.end(), [&](const geo::TrailRecord& r) { return r.channel == channel; }));
}

bool fanAt(const Records& records, std::uint8_t channel, float x, float y) {
  return std::count_if(records.begin(), records.end(), [&](const geo::TrailRecord& r) {
           return r.channel == channel && std::fabs(r.a[0] - x) < 1e-3f && std::fabs(r.a[1] - y) < 1e-3f && r.colourA[0] == 104 && r.colourB[0] == 0;
         }) == 3;
}

void twoLampsASide() {
  const Records made = kamata::assets::modTrails(baseOf(true), bodyOf({{-11, -9, -7, -5, -12}, {-7, -5, -7, -5, -12.5f}, {5, 7, -7, -5, -12.5f}, {9, 11, -7, -5, -12}, {-12, 12, -9, 0, -11, kPaint}}));
  CHECK(countOf(made, 0) == 1 && made[0].a[2] == 53.9f);   // the head lamps' stay at the front
  CHECK(countOf(made, 1) == 12 && fanAt(made, 1, -10, -6) && fanAt(made, 1, -6, -6) && fanAt(made, 1, 6, -6) && fanAt(made, 1, 10, -6));
  CHECK(countOf(made, 2) == 0);   // no centre lamp on this body: none of the base's floats over it
  for (const geo::TrailRecord& r : made) CHECK(r.channel == 0 || (r.a[2] < -12.0f && r.a[2] > -13.0f));   // behind the glow
}

void barAndCentre() {
  const Records bar = kamata::assets::modTrails(baseOf(false), bodyOf({{-10, 10, -7, -5, -12}}));
  CHECK(countOf(bar, 1) == 6 && fanAt(bar, 1, -5, -6) && fanAt(bar, 1, 5, -6));
  const std::vector<geo::CarPart> body = bodyOf({{-11, -9, -7, -5, -12}, {9, 11, -7, -5, -12}, {-1, 1, -14, -13, 4}});
  const Records centre = kamata::assets::modTrails(baseOf(true), body);
  CHECK(countOf(centre, 1) == 6 && countOf(centre, 2) == 3 && fanAt(centre, 2, 0, -13.5f));
  CHECK(countOf(kamata::assets::modTrails(baseOf(false), body), 2) == 0);   // a base with no centre lamp has no level for one
}

void noLampKeepsTheBase() {
  CHECK(kamata::assets::modTrails(baseOf(true), bodyOf({{-12, 12, -9, 0, -11, kPaint}})).size() == 4);
  CHECK(kamata::assets::modTrails(baseOf(true), {}).size() == 4);
}

}  // namespace

int main() {
  twoLampsASide();
  barAndCentre();
  noLampKeepsTheBase();
  if (g_failures != 0) {
    std::printf("mod trails: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("mod trails: all checks passed\n");
  return 0;
}
