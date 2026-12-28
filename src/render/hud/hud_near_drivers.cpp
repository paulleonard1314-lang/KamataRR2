#include "render/hud/hud_near_drivers.h"

#include <array>
#include <cstddef>

#include "assets/hud/hud_files.h"
#include "render/hud/hud_layout_parts.h"

namespace kamata::render::hud {
namespace {
using namespace detail;

// The rows, in the 640 x 448 screen: the lap rows' step, a wider one between the drivers ahead and those behind (the player's place) and before the second car's own row. The list is under the total time's panel,
// or under the countdown's in a race that has one, and ends above the signs' panel.
constexpr std::int32_t kStep = 0x14, kGroupGap = 8, kTop = 0xB0, kTopUnderCountdown = 0xD0;
constexpr std::int32_t kBandWidth = 206;   // a row without a rivalry
// Across a row: the place's two digits, the name, the time.
constexpr std::int32_t kPlaceX = 2, kPlaceStep = 0x10, kNameX = 39, kGapX = 151, kRivalryX = 214, kRivalryMargin = 6;
constexpr std::int32_t kDigitsDown = 3, kNameDown = 2;   // from the band's top (the lap rows' digits are three rows down)

// Columns of the glyph strip.
constexpr std::int32_t kGlyphMinute = 0xA, kGlyphSecond = 0xB, kGlyphDash = 0xC;
constexpr std::array<std::int32_t, 4> kEarlyMarkX = {0, 0xF, 0x1A, 0x2A}, kLateMarkX = {0, 0x10, 0x1F, 0x2A};   // `1"23` and `12"3`: the mark is narrower than a digit, as in the lap times

constexpr std::uint32_t kGreen = 0xEC;
constexpr ColourRef kGrey = immediate(0x80404040u);         // a driver of the other class
constexpr ColourRef kBarYellow = kLabelColour;               // the player's own row
constexpr ColourRef kBarRed = immediate(0x80000078u);   // the lap rows' bar, (240, 0, 0) over 255
constexpr ColourRef kBarGreen = table(kGreen);

// The time between two cars, always in three digits: `1"23`, from ten seconds `12"3`, from a minute `1'05`; dashes while it is not known.
void gapTime(DrawList& out, std::int32_t x, std::int32_t y, std::int32_t gap, ColourRef colour) {
  constexpr std::int32_t kTenSeconds = 10000, kMinute = 60000, kLongest = 10 * kMinute - 1;
  std::array<std::int32_t, 4> glyph = {kGlyphDash, kGlyphSecond, kGlyphDash, kGlyphDash};
  const bool late = gap >= kTenSeconds && gap < kMinute;
  if (gap >= kMinute) {
    const std::int32_t shown = gap < kLongest ? gap : kLongest, seconds = (shown / 1000) % 60;
    glyph = {shown / kMinute, kGlyphMinute, seconds / 10, seconds % 10};
  } else if (late) {
    glyph = {gap / kTenSeconds, (gap / 1000) % 10, kGlyphSecond, (gap / 100) % 10};
  } else if (gap >= 0) {
    glyph = {gap / 1000, kGlyphSecond, (gap / 100) % 10, (gap / 10) % 10};
  }
  const auto& across = late ? kLateMarkX : kEarlyMarkX;
  for (std::size_t k = 0; k < glyph.size(); ++k) sprite(out, kTimeGlyphs, x + across[k], y, glyph[k], 0, colour);
}

void row(DrawList& out, const view::HudNearFacts& car, const NearDriverArt& driver, std::int32_t y) {
  const ColourRef text = driver.mate ? table(kGreen) : driver.otherClass ? kGrey : kTextColour;
  if (car.place >= 10) sprite(out, kTimeGlyphs, kPlaceX, y + kDigitsDown, car.place / 10, 0, kLabelColour);
  sprite(out, kTimeGlyphs, kPlaceX + kPlaceStep, y + kDigitsDown, car.place % 10, 0, kLabelColour);
  out.push_back(draw::Text{assets::kNameFont, kNameX, y + kNameDown, driver.name, text});
  gapTime(out, kGapX, y + kDigitsDown, car.gap, text);
  std::int32_t width = kBandWidth;
  if (!driver.rivalry.empty()) {
    out.push_back(draw::Text{assets::kNameFont, kRivalryX, y + kNameDown, driver.rivalry, driver.heat == assets::HudRivalry::Tense ? kLabelColour : kHighlightColour});
    width = kRivalryX + driver.rivalryWidth + kRivalryMargin;
  }
  out.push_back(draw::Band{0, y, width, driver.mate ? kBarGreen : kBarRed});
}

// The player's: the class, and the place among its cars.
void ownRow(DrawList& out, const view::HudClassFacts& own, const std::string& className, std::int32_t y) {
  out.push_back(draw::Text{assets::kNameFont, kNameX, y + kNameDown, className, kLabelColour});
  out.push_back(draw::Text{assets::kNameFont, kGapX, y + kNameDown, std::to_string(own.place) + "/" + std::to_string(own.cars), kLabelColour});
  out.push_back(draw::Band{0, y, kBandWidth, kBarYellow});
}

}  // namespace

void layoutNearDrivers(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  if (art.drivers.empty()) return;
  std::int32_t y = hud.countdown == -1 ? kTop : kTopUnderCountdown;
  for (int slot = 0; slot < view::kNearDrivers; ++slot, y += kStep) {   // every place of the list has its row, so that none moves when another is empty
    if (slot == view::kNearAhead || slot == view::kNearMate) y += kGroupGap;
    if (slot == view::kNearAhead && !art.className.empty()) {
      if (hud.ownClass.cars > 0) ownRow(out, hud.ownClass, art.className, y);
      y += kStep + kGroupGap;
    }
    const view::HudNearFacts& at = hud.nearby[static_cast<std::size_t>(slot)];
    if (at.driver < 0 || static_cast<std::size_t>(at.driver) >= art.drivers.size()) continue;
    row(out, at, art.drivers[static_cast<std::size_t>(at.driver)], y);
  }
}

}  // namespace kamata::render::hud
