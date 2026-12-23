// RR2 project: the brake discs' glow the reader of a mod car's pack adds to its wheels (assets/mod_car.cpp, `addBrakeGlow`), on a made-up pack: a square disc, a square one turned about the
// axle, a round one before a wider back plate, a far wheel without its disc, and a wheel with none at all.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "check.h"

using namespace kamata;

int g_failures = 0;

namespace {

struct Bytes {
  std::string data;
  template <typename T> void put(T value) { data.append(reinterpret_cast<const char*>(&value), sizeof(T)); }
};

struct Point { float x, y, z; };
struct Piece { std::vector<Point> points; std::uint32_t kind; };   // three points a triangle

Piece square(float x, float reach, float turn, std::uint32_t kind) {
  std::vector<Point> corner;
  for (int i = 0; i < 4; ++i) corner.push_back({x, reach * std::sin(turn + 1.5707963f * static_cast<float>(i)), reach * std::cos(turn + 1.5707963f * static_cast<float>(i))});
  return {{corner[0], corner[1], corner[2], corner[0], corner[2], corner[3]}, kind};
}

Piece disc(float x, float radius, std::uint32_t kind) {
  Piece piece{{}, kind};
  constexpr int kSides = 12;
  const auto at = [&](int i) { const float a = 6.2831853f * static_cast<float>(i) / kSides; return Point{x, radius * std::sin(a), radius * std::cos(a)}; };
  for (int i = 0; i < kSides; ++i) piece.points.insert(piece.points.end(), {Point{x, 0, 0}, at(i), at(i + 1)});
  return piece;
}

void putWheel(Bytes& out, std::uint16_t index, const std::vector<Piece>& pieces) {
  std::uint32_t count = 0;
  for (const Piece& piece : pieces) count += static_cast<std::uint32_t>(piece.points.size());
  out.put<std::uint8_t>(1); out.put<std::uint8_t>(1); out.put<std::uint16_t>(index);
  out.put(count); out.put(count); out.put(static_cast<std::uint32_t>(pieces.size()));
  for (const Piece& piece : pieces) for (const Point& p : piece.points) for (const float f : {p.x, p.y, p.z, -1.0f, 0.0f, 0.0f, 0.5f, 0.5f}) out.put(f);
  for (std::uint32_t i = 0; i < count; ++i) out.put(i);
  std::uint32_t first = 0;
  for (const Piece& piece : pieces) {
    out.put(first); out.put(static_cast<std::uint32_t>(piece.points.size())); out.put<std::int32_t>(0); out.put(piece.kind);
    first += static_cast<std::uint32_t>(piece.points.size());
  }
}

const assets::ModCarPart* wheelOf(const assets::ModCarPack& pack, std::uint16_t index) {
  for (const assets::ModCarPart& part : pack.parts) if (part.wheelSet && part.index == index) return &part;
  return nullptr;
}

// The glow of a wheel: its place among the ranges, its plane and half its side.
struct Glow { std::size_t place = 0; float x = 0, half = 0; int count = 0; };
Glow glowOf(const assets::ModCarPack& pack, std::uint16_t index) {
  Glow glow;
  const assets::ModCarPart* wheel = wheelOf(pack, index);
  CHECK(wheel != nullptr);
  if (wheel == nullptr) return glow;
  for (std::size_t i = 0; i < wheel->ranges.size(); ++i) {
    const assets::ModCarPart::Range& range = wheel->ranges[i];
    if (range.kind != assets::kModBrakeGlowKind) continue;
    CHECK(range.count == 6 && range.first + range.count <= wheel->indices.size() && range.texture == 1);
    const assets::geometry::CarVertex& v = wheel->vertices[wheel->indices[range.first]];
    glow = {i, v.position[0], std::fabs(v.position[1]), glow.count + 1};
  }
  return glow;
}

bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

void testGlow() {
  Bytes out;
  out.data = "KMC7";
  out.put<std::uint32_t>(0);                               // the base model
  for (int i = 0; i < 16; ++i) out.put(1.0f);              // the anchors, the sides and the reaches
  out.put<std::uint32_t>(0);                               // no hinge
  out.put<std::uint32_t>(1);                               // a picture of one texel
  out.put<std::uint32_t>(1); out.put<std::uint32_t>(1); out.put<std::uint32_t>(0); out.put<std::uint32_t>(0xFFFFFFFFu);
  out.put<std::uint32_t>(6);
  const Piece tyre = square(-1.7f, 7.0f, 0.785398f, 7), cap = square(-1.5f, 0.9f, 0.785398f, 1);
  putWheel(out, 0, {tyre, square(-0.4f, 3.45f, 0.785398f, 7), cap});
  putWheel(out, 1, {square(0.4f, 3.45f, 0.3f, 7), cap});
  putWheel(out, 2, {disc(-0.7f, 4.0f, 7), disc(-1.1f, 2.48f, 7), cap});
  putWheel(out, 3, {tyre, cap});
  putWheel(out, 8, {tyre, cap});
  putWheel(out, 12, {square(-0.4f, 3.45f, 0.785398f, 7)});
  const std::filesystem::path file = std::filesystem::temp_directory_path() / "kamata_brake_glow_test.kmc";
  std::ofstream(file, std::ios::binary).write(out.data.data(), static_cast<std::streamsize>(out.data.size()));
  const auto read = assets::readModCarPack(file);
  std::filesystem::remove(file);
  CHECK(read.ok());
  if (!read.ok()) return;
  const assets::ModCarPack& pack = read.value;
  const float half = 3.45f / std::sqrt(2.0f);
  const Glow first = glowOf(pack, 0), turned = glowOf(pack, 1), round = glowOf(pack, 2), farWheel = glowOf(pack, 8);
  CHECK(first.count == 1 && first.place == 2 && near(first.x, -0.45f) && near(first.half, half));   // right after the disc, just outside it
  CHECK(turned.count == 1 && near(turned.x, 0.45f) && near(turned.half, half));
  CHECK(round.count == 1 && round.place == 2 && near(round.x, -1.15f) && near(round.half, 2.48f));   // the disc, not the back plate
  CHECK(glowOf(pack, 3).count == 0);
  CHECK(farWheel.count == 1 && near(farWheel.x, -0.45f) && near(farWheel.half, half));   // the near wheel's
  CHECK(glowOf(pack, 12).count == 0);                                                      // RRV's farthest wheels have none
  CHECK(pack.pictures.size() == 2);
  const assets::ModCarPicture& picture = pack.pictures[1];
  const auto alpha = [&](float reach) { return picture.rgba[picture.height / 2 * picture.width + static_cast<std::size_t>((1.0f + reach) * 0.5f * static_cast<float>(picture.width))] >> 24; };
  CHECK(alpha(0.0f) == 0 && alpha(0.5f) == 0 && alpha(0.8f) == 255 && alpha(0.99f) == 0);
}

}  // namespace

int main() {
  testGlow();
  return g_failures == 0 ? 0 : 1;
}
