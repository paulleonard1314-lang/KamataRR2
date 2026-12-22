#include "assets/hud/kmh_label.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

#include "assets/hud/hud_art.h"

namespace kamata::assets {

namespace {

struct Label {
  std::int32_t kind, right, down;
  std::int16_t width, height;
  std::string_view pixels;
};
constexpr Label kLabels[] = {
#include "assets/hud/kmh_labels.inc"
};
static_assert(std::all_of(std::begin(kLabels), std::end(kLabels), [](const Label& l) { return l.pixels.size() == static_cast<std::size_t>(l.width) * static_cast<std::size_t>(l.height); }));

constexpr std::int32_t kUnitSprite = 7;   // of the eight of a kind
constexpr std::uint8_t kSolid = 200;      // the alpha of a pixel inside a letter

// The brightest colour of the sprite's letters.
std::array<std::uint8_t, 3> inkOf(const HudSheet& sheet, const HudArtSprite& sprite) {
  std::array<std::uint8_t, 3> ink{};
  int best = -1;
  for (std::uint32_t y = 0; y < static_cast<std::uint32_t>(sprite.height); ++y) {
    for (std::uint32_t x = 0; x < static_cast<std::uint32_t>(sprite.width); ++x) {
      const std::size_t at = 4 * (static_cast<std::size_t>(static_cast<std::uint32_t>(sprite.v) + y) * sheet.width + static_cast<std::uint32_t>(sprite.u) + x);
      if (at + 3 >= sheet.rgba.size() || sheet.rgba[at + 3] < kSolid) continue;
      const int light = sheet.rgba[at] + sheet.rgba[at + 1] + sheet.rgba[at + 2];
      if (light <= best) continue;
      best = light;
      std::copy_n(sheet.rgba.begin() + static_cast<std::ptrdiff_t>(at), 3, ink.begin());
    }
  }
  return ink;
}

HudSheet pictureOf(const Label& label, const std::array<std::uint8_t, 3>& ink) {
  HudSheet sheet;
  sheet.width = static_cast<std::uint32_t>(label.width);
  sheet.height = static_cast<std::uint32_t>(label.height);
  for (const char c : label.pixels) {
    sheet.rgba.insert(sheet.rgba.end(), ink.begin(), ink.end());
    sheet.rgba.push_back(static_cast<std::uint8_t>((c <= '9' ? c - '0' : c - 'A' + 10) * 17));
  }
  return sheet;
}

}  // namespace

void showKmh(HudArt& art) {
  art.kmh = true;
  const std::size_t index = static_cast<std::size_t>(art.kind * 8 + kUnitSprite);
  if (art.kind < 0 || index >= art.sprites.size() || art.sprites[index].sheet < 0) return;
  HudArtSprite& sprite = art.sprites[index];
  const Label& label = *std::prev(std::upper_bound(std::begin(kLabels), std::end(kLabels), art.kind, [](std::int32_t kind, const Label& l) { return kind < l.kind; }));
  const auto day = inkOf(art.sheets[static_cast<std::size_t>(sprite.sheet)], sprite);
  const auto night = sprite.litSheet < 0 ? day : inkOf(art.sheets[static_cast<std::size_t>(sprite.litSheet)], sprite);
  sprite.x = static_cast<std::int16_t>(sprite.x + sprite.width + label.right - label.width);
  sprite.y = static_cast<std::int16_t>(sprite.y + sprite.height + label.down - label.height);
  sprite.u = sprite.v = 0;
  sprite.width = label.width;
  sprite.height = label.height;
  sprite.sheet = static_cast<std::int32_t>(art.sheets.size());
  sprite.litSheet = sprite.sheet + 1;
  art.sheets.push_back(pictureOf(label, day));
  art.sheets.push_back(pictureOf(label, night));
}

}  // namespace kamata::assets
