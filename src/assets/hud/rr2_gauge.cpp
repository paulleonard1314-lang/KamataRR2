#include "assets/hud/rr2_gauge.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "assets/hud/hud_art.h"
#include "assets/mod_car.h"

namespace kamata::assets {

namespace {

constexpr std::uint32_t kLargest = 2048;   // a picture's side
constexpr std::size_t kNumbers = 41;       // before the bars' lines

// Reads the file's bytes in order; `ok` turns false at the first read past the end.
struct Bytes {
  std::span<const unsigned char> left;
  bool ok = true;

  std::span<const unsigned char> take(std::size_t count) {
    if (count > left.size()) {
      ok = false;
      return {};
    }
    const auto out = left.first(count);
    left = left.subspan(count);
    return out;
  }
  std::uint32_t word() {
    const auto b = take(4);
    return ok ? static_cast<std::uint32_t>(b[0]) | static_cast<std::uint32_t>(b[1]) << 8 | static_cast<std::uint32_t>(b[2]) << 16 | static_cast<std::uint32_t>(b[3]) << 24 : 0;
  }
  std::uint32_t half() {
    const auto b = take(2);
    return ok ? static_cast<std::uint32_t>(b[0]) | static_cast<std::uint32_t>(b[1]) << 8 : 0;
  }
};

// A picture: runs of pixels, each a count and the one that repeats, or with the count's top bit set that many different ones.
std::optional<HudSheet> sheetOf(Bytes& in) {
  HudSheet sheet;
  sheet.width = in.word();
  sheet.height = in.word();
  Bytes runs{in.take(in.word())};
  if (!in.ok || sheet.width == 0 || sheet.height == 0 || sheet.width > kLargest || sheet.height > kLargest) return std::nullopt;
  const std::size_t size = static_cast<std::size_t>(sheet.width) * sheet.height * 4;
  sheet.rgba.reserve(size);
  while (sheet.rgba.size() < size) {
    const std::uint32_t head = runs.half(), count = head & 0x7FFF;
    const bool loose = (head & 0x8000) != 0;
    const auto pixels = runs.take(loose ? count * 4 : 4);
    if (!runs.ok || count == 0 || sheet.rgba.size() + static_cast<std::size_t>(count) * 4 > size) return std::nullopt;
    for (std::uint32_t k = 0; k < (loose ? 1u : count); ++k) sheet.rgba.insert(sheet.rgba.end(), pixels.begin(), pixels.end());
  }
  return sheet;
}

// The file's numbers, in the order make.py's `words` writes them.
Rr2Gauge gaugeOf(std::span<const float> numbers) {
  Rr2Gauge g;
  std::size_t at = 0;
  const auto one = [&] { return numbers[at++]; };
  const auto place = [&] {
    const float x = one();
    return Rr2Gauge::Place{x, one()};
  };
  g.lamp = place();
  g.digits = place();
  for (auto& p : g.shift) p = place();
  g.gearCell = one();
  for (auto& p : g.gears) p = place();
  g.unit = place();
  g.redline = one();
  g.hasBoost = one() != 0.0f;
  g.boostPivot = place();
  g.boostHub = place();
  g.boostFrom = one();
  g.boostTo = one();
  g.pivot = place();
  g.hub = place();
  g.first = one();
  g.each = one();
  g.slow = one() != 0.0f;
  g.top = one();
  while (at + 4 <= numbers.size()) {
    const auto outer = place();
    g.edges.push_back({outer, place()});
  }
  return g;
}

// A pack's body: its name without the paint ("fiera_0_s": "fiera_0").
std::string bodyOf(const ModCarPack& car) {
  std::string body = car.name;
  if (body.size() > 2 && body[body.size() - 2] == '_' && std::string_view("srzx").find(body.back()) != std::string_view::npos) body.resize(body.size() - 2);
  return body;
}

}  // namespace

float Rr2Gauge::reading(float revs) const {
  const float over = std::min(revs, top) / 1000.0f - 1.0f;
  return first + each * (slow && over < 0.0f ? over * 0.5f : over);
}

void loadRr2Gauge(HudArt& art, const ModCarPack* car) {
  if (car == nullptr) return;
  std::ifstream file(car->folder.parent_path().parent_path() / "rr2_gauges" / (bodyOf(*car) + ".krg"), std::ios::binary);   // the pack is mods/cars/<name>
  if (!file) return;
  const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  Bytes in{{reinterpret_cast<const unsigned char*>(text.data()), text.size()}};
  if (const auto magic = in.take(4); !in.ok || std::memcmp(magic.data(), "KRG1", 4) != 0) return;
  const std::size_t count = in.word();
  const auto raw = in.take(count > 0xFFFF ? text.size() + 1 : count * sizeof(float));
  if (!in.ok || count < kNumbers || (count - kNumbers) % 4 != 0) return;
  std::vector<float> numbers(count);
  std::memcpy(numbers.data(), raw.data(), raw.size());
  if (!std::all_of(numbers.begin(), numbers.end(), [](float v) { return std::isfinite(v); })) return;
  Rr2Gauge gauge = gaugeOf(numbers);
  const std::size_t pictures = gauge.edges.empty() ? 3 : 5;
  if (in.word() != pictures) return;
  std::vector<HudSheet> sheets;
  for (std::size_t k = 0; k < pictures; ++k) {
    auto sheet = sheetOf(in);
    if (!sheet) return;
    sheets.push_back(std::move(*sheet));
  }
  // A gauge with bars may end with one picture more, after a mark of its own: a game from before it stops at the pictures counted above and lights the lamp.
  std::optional<HudSheet> warning;
  if (!gauge.edges.empty() && !in.left.empty()) {
    const auto mark = in.take(4);
    if (in.ok && std::memcmp(mark.data(), "WARN", 4) == 0) warning = sheetOf(in);
  }
  const auto first = static_cast<std::int32_t>(art.sheets.size());
  gauge.face = {first, first + 1};
  gauge.pieces = first + 2;
  if (!gauge.edges.empty()) gauge.bars = {first + 3, first + 4};
  art.sheets.insert(art.sheets.end(), std::make_move_iterator(sheets.begin()), std::make_move_iterator(sheets.end()));
  if (warning) {
    gauge.warning = static_cast<std::int32_t>(art.sheets.size());
    art.sheets.push_back(std::move(*warning));
  }
  art.rr2 = std::move(gauge);
}

}  // namespace kamata::assets
