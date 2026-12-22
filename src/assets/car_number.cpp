#include "assets/car_number.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "assets/car_number_glyphs.h"

namespace kamata::assets {
namespace {

// Lengths here are in heights of the number.
constexpr float kDigitGap = 0.045f;
constexpr float kClearReach = 0.09f;      // how far past the painted digits' shape the plate is cleared (their soft edge)
constexpr float kMarchLimit = 0.45f;      // how far past the text's ends clean plate is looked for
constexpr float kInkShare = 0.6f;         // a texel darker than this share of the plate's brightness is no plate
constexpr int kGlyphRows = 128;
constexpr int kSamples = 4;               // a texel's samples a side

struct Glyph {
  float width = 0;
  int columns = 0;
  std::vector<std::uint8_t> inside;   // kGlyphRows x columns
};

// The outlines filled by the nonzero rule, at the cells' centres.
Glyph rasterised(const NumberGlyph& outline) {
  Glyph glyph;
  glyph.width = static_cast<float>(outline.width) / 1000.0f;
  glyph.columns = static_cast<int>(std::ceil(glyph.width * kGlyphRows));
  glyph.inside.resize(static_cast<std::size_t>(glyph.columns) * kGlyphRows);
  for (int row = 0; row < kGlyphRows; ++row) {
    const float y = (static_cast<float>(row) + 0.5f) * 1000.0f / kGlyphRows;
    std::vector<std::pair<float, int>> crossings;
    for (const std::span<const NumberPoint> contour : outline.contours) {
      for (std::size_t i = 0; i < contour.size(); ++i) {
        const NumberPoint a = contour[i], b = contour[(i + 1) % contour.size()];
        const bool below = static_cast<float>(a.y) <= y;
        if (below == (static_cast<float>(b.y) <= y)) continue;
        const float t = (y - static_cast<float>(a.y)) / static_cast<float>(b.y - a.y);
        crossings.push_back({static_cast<float>(a.x) + t * static_cast<float>(b.x - a.x), below ? 1 : -1});
      }
    }
    for (int column = 0; column < glyph.columns; ++column) {
      const float x = (static_cast<float>(column) + 0.5f) * 1000.0f / kGlyphRows;
      int winding = 0;
      for (const auto& [at, way] : crossings) if (at <= x) winding += way;
      glyph.inside[static_cast<std::size_t>(row * glyph.columns + column)] = winding != 0 ? 1 : 0;
    }
  }
  return glyph;
}

const std::array<Glyph, 10>& glyphs() {
  static const std::array<Glyph, 10> made = [] {
    std::array<Glyph, 10> all;
    for (std::size_t d = 0; d < all.size(); ++d) all[d] = rasterised(kNumberGlyphs[d]);
    return all;
  }();
  return made;
}

// A line of digits centred on the origin, x to the right and y down.
class DigitLine {
 public:
  explicit DigitLine(std::string_view digits) {
    float width = 0;
    for (const char c : digits) {
      if (c < '0' || c > '9') continue;
      const Glyph& glyph = glyphs()[static_cast<std::size_t>(c - '0')];
      if (!placed_.empty()) width += kDigitGap;
      placed_.push_back({width, &glyph});
      width += glyph.width;
    }
    half_ = width * 0.5f;
  }
  float half() const { return half_; }
  bool inside(float x, float y) const {
    x += half_;
    const int row = static_cast<int>(std::floor((y + 0.5f) * kGlyphRows));
    if (row < 0 || row >= kGlyphRows) return false;
    for (const Placed& p : placed_) {
      const int column = static_cast<int>(std::floor((x - p.at) * kGlyphRows));
      if (column >= 0 && column < p.glyph->columns && p.glyph->inside[static_cast<std::size_t>(row * p.glyph->columns + column)] != 0) return true;
    }
    return false;
  }
  bool near(float x, float y, float reach) const {
    if (std::abs(x) > half_ + reach || std::abs(y) > 0.5f + reach) return false;
    if (inside(x, y)) return true;
    constexpr int kWays = 16;
    for (int way = 0; way < kWays; ++way) {
      const float angle = static_cast<float>(way) * 6.2831853f / kWays;
      const float dx = std::cos(angle) * reach, dy = std::sin(angle) * reach;
      if (inside(x + dx, y + dy) || inside(x + dx * 0.5f, y + dy * 0.5f)) return true;
    }
    return false;
  }

 private:
  struct Placed { float at; const Glyph* glyph; };
  std::vector<Placed> placed_;
  float half_ = 0;
};

using Colour = std::array<float, 3>;
Colour colourOf(std::uint32_t px) { return {static_cast<float>(px & 0xFF), static_cast<float>((px >> 8) & 0xFF), static_cast<float>((px >> 16) & 0xFF)}; }
float brightness(const Colour& c) { return std::max({c[0], c[1], c[2]}); }
std::uint32_t withColour(std::uint32_t px, const Colour& c) {
  std::uint32_t out = px & 0xFF000000u;
  for (unsigned k = 0; k < 3; ++k) out |= static_cast<std::uint32_t>(std::clamp(std::lround(c[k]), 0l, 255l)) << (8 * k);
  return out;
}

}  // namespace

std::optional<std::pair<std::string, CarNumberPlate>> parseCarNumberPlate(std::string_view line) {
  std::istringstream words{std::string(line)};
  std::string pack, pictures;
  CarNumberPlate plate;
  if (!(words >> pack >> pictures >> plate.painted)) return std::nullopt;
  for (float* pair : {plate.centre, plate.right, plate.down}) if (!(words >> pair[0] >> pair[1])) return std::nullopt;
  std::istringstream list(pictures);
  for (std::string word; std::getline(list, word, ',');) {
    if (word.empty() || word.size() > 3 || word.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    plate.pictures.push_back(static_cast<std::size_t>(std::stoul(word)));
  }
  const bool digits = plate.painted.size() <= 2 && plate.painted.find_first_not_of("0123456789") == std::string::npos;
  const float area = plate.right[0] * plate.down[1] - plate.right[1] * plate.down[0];
  if (plate.pictures.empty() || !digits || !std::isfinite(area) || std::abs(area) < 1e-6f) return std::nullopt;
  for (const float* pair : {plate.centre, plate.right, plate.down}) for (int k = 0; k < 2; ++k) if (!(std::abs(pair[k]) <= 1.0f)) return std::nullopt;
  return std::pair{std::move(pack), std::move(plate)};
}

std::map<std::string, std::vector<CarNumberPlate>> readCarNumberPlates(const std::filesystem::path& file) {
  std::map<std::string, std::vector<CarNumberPlate>> plates;
  std::ifstream in(file);
  std::string line;
  for (int number = 1; std::getline(in, line); ++number) {
    const std::size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos || line[first] == ';' || line[first] == '#') continue;
    if (auto plate = parseCarNumberPlate(line)) plates[plate->first].push_back(std::move(plate->second));
    else std::fprintf(stderr, "kamata: %s, line %d: not a number plate; left out\n", file.string().c_str(), number);
  }
  return plates;
}

std::string carNumberDigits(std::uint32_t number) {
  return {static_cast<char>('0' + number / 10 % 10), static_cast<char>('0' + number % 10)};
}

void paintCarNumber(std::span<std::uint32_t> rgba, std::uint32_t width, std::uint32_t height, const CarNumberPlate& plate, std::string_view digits) {
  if (width == 0 || height == 0 || rgba.size() != std::size_t{width} * height) return;
  const float w = static_cast<float>(width), h = static_cast<float>(height);
  const float cx = plate.centre[0] * w, cy = plate.centre[1] * h;
  const float rx = plate.right[0] * w, ry = plate.right[1] * h, dx = plate.down[0] * w, dy = plate.down[1] * h;
  const float area = rx * dy - ry * dx;
  if (std::abs(area) < 1.0f) return;
  const DigitLine painted(plate.painted), wanted(digits);
  // From a point of the picture to the number's frame.
  const auto across = [&](float x, float y) { return ((x - cx) * dy - (y - cy) * dx) / area; };
  const auto along = [&](float x, float y) { return ((y - cy) * rx - (x - cx) * ry) / area; };
  const float halfWidth = std::max(painted.half(), wanted.half()) + kClearReach, halfHeight = 0.5f + kClearReach;
  const float reachX = std::abs(rx) * halfWidth + std::abs(dx) * halfHeight, reachY = std::abs(ry) * halfWidth + std::abs(dy) * halfHeight;
  const int x0 = std::max(0, static_cast<int>(std::floor(cx - reachX))), x1 = std::min(static_cast<int>(width) - 1, static_cast<int>(std::ceil(cx + reachX)));
  const int y0 = std::max(0, static_cast<int>(std::floor(cy - reachY))), y1 = std::min(static_cast<int>(height) - 1, static_cast<int>(std::ceil(cy + reachY)));
  if (x0 > x1 || y0 > y1) return;
  const std::vector<std::uint32_t> before(rgba.begin(), rgba.end());
  const auto at = [&](int x, int y) { return colourOf(before[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)]); };

  // The plate's own ink and paper: the texels well inside the painted digits, and the brighter of those round them.
  Colour ink{}, paper{};
  float inks = 0;
  std::vector<Colour> papers;
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) {
      const float u = across(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f), v = along(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
      if (std::abs(u) > painted.half() + kClearReach || std::abs(v) > halfHeight) continue;
      constexpr float kDeep = 0.05f;
      if (painted.inside(u, v) && painted.inside(u - kDeep, v) && painted.inside(u + kDeep, v) && painted.inside(u, v - kDeep) && painted.inside(u, v + kDeep)) {
        const Colour c = at(x, y);
        for (std::size_t k = 0; k < 3; ++k) ink[k] += c[k];
        ++inks;
      } else {
        papers.push_back(at(x, y));
      }
    }
  }
  if (inks == 0 || papers.empty()) return;
  for (float& c : ink) c /= inks;
  const std::size_t bright = papers.size() * 7 / 10;
  std::nth_element(papers.begin(), papers.begin() + static_cast<std::ptrdiff_t>(bright), papers.end(), [](const Colour& a, const Colour& b) { return brightness(a) < brightness(b); });
  paper = papers[bright];
  const float least = brightness(paper) * kInkShare;

  // Clear: each texel of the painted digits takes the plate's colour from its own line of text, between the nearest clean texels on both sides, so the plate's shading and the lines across it stay.
  const float step = 1.0f / std::max(1.0f, std::hypot(rx, ry));
  const auto cleanBeside = [&](float u, float v, float way, float& distance) -> std::optional<Colour> {
    for (distance = step; std::abs(u + way * distance) < painted.half() + kMarchLimit; distance += step) {
      const float s = u + way * distance;
      if (painted.near(s, v, kClearReach)) continue;
      const int x = static_cast<int>(std::floor(cx + s * rx + v * dx)), y = static_cast<int>(std::floor(cy + s * ry + v * dy));
      if (x < 0 || y < 0 || x >= static_cast<int>(width) || y >= static_cast<int>(height)) return std::nullopt;
      const Colour c = at(x, y);
      if (brightness(c) < least) return std::nullopt;   // the plate's edge, or a line drawn over it
      return c;
    }
    return std::nullopt;
  };
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) {
      std::uint32_t& px = rgba[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)];
      const float u = across(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f), v = along(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
      Colour c = colourOf(px);
      if (painted.near(u, v, kClearReach)) {
        float left = 0, right = 0;
        const auto a = cleanBeside(u, v, -1.0f, left), b = cleanBeside(u, v, 1.0f, right);
        if (a && b) for (std::size_t k = 0; k < 3; ++k) c[k] = ((*a)[k] * right + (*b)[k] * left) / (left + right);
        else c = a ? *a : b ? *b : paper;
      }
      int covered = 0;
      for (int j = 0; j < kSamples; ++j) {
        for (int i = 0; i < kSamples; ++i) {
          const float sx = static_cast<float>(x) + (static_cast<float>(i) + 0.5f) / kSamples, sy = static_cast<float>(y) + (static_cast<float>(j) + 0.5f) / kSamples;
          if (wanted.inside(across(sx, sy), along(sx, sy))) ++covered;
        }
      }
      const float share = static_cast<float>(covered) / (kSamples * kSamples);
      for (std::size_t k = 0; k < 3; ++k) c[k] += (ink[k] - c[k]) * share;
      px = withColour(px, c);
    }
  }
}

}  // namespace kamata::assets
