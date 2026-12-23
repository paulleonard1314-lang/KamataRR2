// RR2 project: the team's number on a mod car's plates (assets/car_number.h): the read of a plate's line, the digits shown, and what is painted on a made-up picture.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/car_number.h"
#include "check.h"

using namespace kamata;

int g_failures = 0;

namespace {

constexpr std::uint32_t kSize = 128;
constexpr std::uint32_t kPaper = 0x80E0E0E0u, kOutside = 0x40302010u, kInk = 0x80101010u;

// A plate of 80 x 80 texels in the middle, its number 40 high.
std::vector<std::uint32_t> picture() {
  std::vector<std::uint32_t> px(std::size_t{kSize} * kSize, kOutside);
  for (std::uint32_t y = 24; y < 104; ++y) for (std::uint32_t x = 24; x < 104; ++x) px[std::size_t{y} * kSize + x] = kPaper;
  return px;
}

assets::CarNumberPlate plate(const std::string& painted) {
  const auto read = assets::parseCarNumberPlate("car 0 " + painted + " 0.5 0.5  0.3125 0  0 0.3125");
  CHECK(read.has_value());
  return read ? read->second : assets::CarNumberPlate{};
}

std::size_t dark(const std::vector<std::uint32_t>& px) {
  std::size_t n = 0;
  for (const std::uint32_t p : px) if (p != kOutside && (p & 0xFF) < 0x80) ++n;
  return n;
}

void testLines() {
  const auto read = assets::parseCarNumberPlate("bisonte_0_s 1,4 79  0.25 0.5  0 0.04  -0.05 0\r");
  CHECK(read.has_value());
  if (read) {
    CHECK(read->first == "bisonte_0_s");
    CHECK((read->second.pictures == std::vector<std::size_t>{1, 4}));
    CHECK(read->second.painted == "79");
    CHECK(read->second.centre[0] == 0.25f && read->second.right[1] == 0.04f && read->second.down[0] == -0.05f);
  }
  for (const char* bad : {"", "car", "car 1 79 0.5 0.5 0.1 0", "car x 79 0.5 0.5 0.1 0 0 0.1", "car 1, 7a 0.5 0.5 0.1 0 0 0.1", "car 1 123 0.5 0.5 0.1 0 0 0.1", "car 1 79 0.5 0.5 0.1 0 0.1 0", "car 1 79 5 0.5 0.1 0 0 0.1"})
    CHECK(!assets::parseCarNumberPlate(bad).has_value());
}

void testDigits() {
  CHECK(assets::carNumberDigits(64) == "64");
  CHECK(assets::carNumberDigits(5) == "05");
  CHECK(assets::carNumberDigits(100) == "00");
}

void testPaint() {
  // A number painted by the function itself is the plate's own; a second one must leave nothing of it.
  std::vector<std::uint32_t> first = picture();
  for (std::uint32_t y = 44; y < 84; ++y) for (std::uint32_t x = 40; x < 88; ++x) first[std::size_t{y} * kSize + x] = kInk;   // some ink for it to take
  assets::paintCarNumber(first, kSize, kSize, plate("88"), "88");
  std::vector<std::uint32_t> second = first;
  assets::paintCarNumber(second, kSize, kSize, plate("88"), "11");
  CHECK(dark(first) > 600);
  CHECK(dark(second) > 300 && dark(second) < dark(first));
  std::vector<std::uint32_t> third = second;
  assets::paintCarNumber(third, kSize, kSize, plate("11"), "88");
  std::size_t differ = 0;
  for (std::size_t i = 0; i < third.size(); ++i) {
    if (((third[i] ^ first[i]) & 0xFF) > 0x20) ++differ;
    CHECK((third[i] >> 24) == (picture()[i] >> 24));   // the alpha stays
    if (picture()[i] == kOutside) CHECK(third[i] == kOutside);
  }
  CHECK(differ < 40);
  // The outside of a picture is not touched, whatever the plate says.
  std::vector<std::uint32_t> edge = first;
  assets::CarNumberPlate off = plate("88");
  off.centre[0] = off.centre[1] = 1.0f;
  assets::paintCarNumber(edge, kSize, kSize, off, "64");
  std::vector<std::uint32_t> wrong(10);
  assets::paintCarNumber(wrong, kSize, kSize, plate("88"), "64");
}

}  // namespace

int main() {
  testLines();
  testDigits();
  testPaint();
  return g_failures == 0 ? 0 : 1;
}
