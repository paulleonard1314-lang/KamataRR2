#include "assets/menu/rr2_course_art.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

#include "assets/rr2_tours.h"

namespace kamata::assets {
namespace {

// The places of the game's own course pictures (sprites 0x29 to 0x2F, `0x277860`) and of the roads over them (0x22 to 0x28).
constexpr std::int16_t kPhotoX = 197, kPhotoY = 56, kPhotoWidth = 444, kPhotoHeight = 300;
constexpr std::int16_t kRoadX = 0xE0, kRoadY = 0x46, kRoadSize = 0x100;
constexpr std::int32_t kRoadFine = 2;            // the road's picture is this many times its cell
constexpr float kRoadHalfWidth = 4.5f;           // of the line, in the screen's points, as the game's roads
constexpr std::size_t kPhotoHeader = 8, kPalette = 256 * 3;

std::vector<std::optional<std::uint32_t>> g_photos, g_roads;

std::vector<std::uint8_t> bytesOf(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// photo.bin: "KPH1", the width and the height (halfwords), 256 colours of red, green and blue, then a byte a texel.
std::optional<RgbaSheet> photoOf(const std::filesystem::path& file) {
  const std::vector<std::uint8_t> b = bytesOf(file);
  if (b.empty()) return std::nullopt;
  const auto half = [&](std::size_t at) { return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8); };
  RgbaSheet sheet;
  if (b.size() >= kPhotoHeader && std::memcmp(b.data(), "KPH1", 4) == 0) sheet.width = half(4), sheet.height = half(6);
  const std::size_t texels = std::size_t{sheet.width} * sheet.height;
  if (texels == 0 || b.size() != kPhotoHeader + kPalette + texels) {
    std::fprintf(stderr, "menus: %s is not a course's picture\n", file.string().c_str());
    return std::nullopt;
  }
  sheet.rgba.resize(texels * 4);
  for (std::size_t i = 0; i < texels; ++i) {
    std::memcpy(&sheet.rgba[i * 4], &b[kPhotoHeader + std::size_t{b[kPhotoHeader + kPalette + i]} * 3], 3);
    sheet.rgba[i * 4 + 3] = 0xFF;
  }
  return sheet;
}

// The course's road as a white line on nothing, its edge a texel soft.
RgbaSheet roadOf(const Rr2TourCourse& course) {
  constexpr std::int32_t kSize = kRoadSize * kRoadFine;
  constexpr float kHalf = kRoadHalfWidth * kRoadFine, kReach = static_cast<float>(kSize) / 2 - kHalf - 2;
  RgbaSheet sheet;
  sheet.width = sheet.height = static_cast<std::uint32_t>(kSize);
  sheet.rgba.assign(std::size_t{4} * kSize * kSize, 0xFF);
  for (std::size_t i = 3; i < sheet.rgba.size(); i += 4) sheet.rgba[i] = 0;
  const auto texel = [&](std::size_t i) {
    const std::array<float, 2>& p = course.outline[i % course.outline.size()];
    return std::array<float, 2>{p[0] * kReach + kSize / 2.0f, p[1] * kReach + kSize / 2.0f};
  };
  for (std::size_t i = 0; i < course.outline.size(); ++i) {
    const std::array<float, 2> a = texel(i), b = texel(i + 1);
    const float dx = b[0] - a[0], dy = b[1] - a[1], length = dx * dx + dy * dy;
    const auto low = [&](std::size_t k) { return std::max(0, static_cast<std::int32_t>(std::min(a[k], b[k]) - kHalf - 1)); };
    const auto high = [&](std::size_t k) { return std::min(kSize - 1, static_cast<std::int32_t>(std::max(a[k], b[k]) + kHalf + 1)); };
    for (std::int32_t y = low(1); y <= high(1); ++y) {
      for (std::int32_t x = low(0); x <= high(0); ++x) {
        const float px = static_cast<float>(x) + 0.5f - a[0], py = static_cast<float>(y) + 0.5f - a[1];
        const float along = length > 0 ? std::clamp((px * dx + py * dy) / length, 0.0f, 1.0f) : 0.0f;
        const float cover = std::clamp(kHalf + 0.5f - std::hypot(px - along * dx, py - along * dy), 0.0f, 1.0f);
        std::uint8_t& alpha = sheet.rgba[(static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) * 4 + 3];
        alpha = std::max(alpha, static_cast<std::uint8_t>(cover * 255.0f));
      }
    }
  }
  return sheet;
}

std::uint32_t addSprite(MenuArt& art, RgbaSheet sheet, std::int16_t x, std::int16_t y, std::int16_t width, std::int16_t height) {
  MenuSprite sprite;
  sprite.record.x = x, sprite.record.y = y, sprite.record.width = width, sprite.record.height = height;
  sprite.smooth = true;
  sprite.pictures.push_back({-1, static_cast<std::int32_t>(art.sheets.size())});
  art.sheets.push_back(std::move(sheet));
  art.sprites.push_back(std::move(sprite));
  return static_cast<std::uint32_t>(art.sprites.size() - 1);
}

}  // namespace

bool hasRr2CourseCard(std::size_t course) {
  std::error_code none;
  return course < rr2TourCourses().size() && std::filesystem::exists(rr2CourseFile(course, "card.bin"), none);
}

core::Outcome<CourseCardScene> readRr2CourseCard(std::size_t course) {
  const std::vector<std::uint8_t> pack = bytesOf(rr2CourseFile(course, "card.bin"));
  return parseCourseCardScene(pack);
}

void addRr2CourseSprites(MenuArt& art) {
  const std::vector<Rr2TourCourse>& courses = rr2TourCourses();
  g_photos.assign(courses.size(), std::nullopt);
  g_roads.assign(courses.size(), std::nullopt);
  std::vector<std::pair<std::filesystem::path, std::uint32_t>> read;   // a reversed course may share its picture with the course
  for (std::size_t i = 0; i < courses.size(); ++i) {
    const std::filesystem::path file = rr2CourseFile(i, "photo.bin", true);
    const auto known = std::find_if(read.begin(), read.end(), [&](const auto& r) { return r.first == file; });
    if (known != read.end()) {
      g_photos[i] = known->second;
    } else if (auto photo = photoOf(file)) {
      g_photos[i] = addSprite(art, std::move(*photo), kPhotoX, kPhotoY, kPhotoWidth, kPhotoHeight);
      read.emplace_back(file, *g_photos[i]);
    }
    if (courses[i].outline.size() > 2) g_roads[i] = addSprite(art, roadOf(courses[i]), kRoadX, kRoadY, kRoadSize, kRoadSize);
  }
}

std::optional<std::uint32_t> rr2CoursePhotoSprite(std::size_t course) { return course < g_photos.size() ? g_photos[course] : std::nullopt; }
std::optional<std::uint32_t> rr2CourseRoadSprite(std::size_t course) { return course < g_roads.size() ? g_roads[course] : std::nullopt; }

}  // namespace kamata::assets
