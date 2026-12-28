#pragma once
// The race HUD's layout, first stage (docs/behaviour/hud.md 7): the HUD record to the calls the original's `0x2538F0` (the player's HUD) and `0x2524E0` (the tachometer's
// sprites) make, in their order. Pure: plain data in, a list of `HudDraw` out, no pictures and no API. What it reads of the art (`LayoutArt`) is the width of the speed digit's sprite, which
// places the second and third digit (`speedDigitSprite` names the sprite; the caller looks the width up in the executable's sprite table), the signs' and the message's strings and the fade's curve.
//
// Laid out: one player, every one of the game's 27 kinds (the needle kinds, the palette-sweep kinds 6 to 11, 19 and 22 to 26 whose pointer call the second stage draws as the sweep sprite, kind 0x13's revs digits and
// kind 0x14's gear reel: formats/HUD.md 7), the Grand Prix, the duel and Battle Royal (the rivals' markers), time attack, free run, the 99 Trial
// and Pac-Man, and the two-player race (K6 M4: kind 0x1B, one player's HUD with the frame's rules and the timer panel, `player * 0xE0` rows down). Refused with a message: a kind outside 0 to 0x1A in a one-player race.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/hud/hud_art.h"
#include "core/outcome.h"
#include "render/hud/hud_fade.h"
#include "render/hud/hud_draw.h"
#include "view/view_facts.h"

namespace kamata::render::hud {

// The sprite of the speed digits of a kind (the sixth sprite of its tachometer's eight).
constexpr std::int32_t speedDigitSprite(std::int32_t kind) { return kind * 8 + 6; }

// RR2 project: a driver of the list of those near the player's (hud_near_drivers.h): the surname, and the rivalry's word with its width in the name font.
struct NearDriverArt {
  std::string name;
  std::string rivalry;
  std::int32_t rivalryWidth = 0;
  assets::HudRivalry heat = assets::HudRivalry::None;
  bool mate = false;
  bool otherClass = false;
};

// What the layout takes of the art: the width of the speed digit's sprite, and the sign's text and number (the executable's string and the first entry of its rank table).
struct LayoutArt {
  std::int32_t speedDigitWidth = 0;
  std::int32_t rankLimit = 0;
  assets::HudSignTexts signs;   // the signs' strings
  std::string messageText;      // the message line's string (WRONG WAY)
  std::string timeUpText;       // the TIME UP banner's string
  std::int32_t rivalWidth = 0;  // the rival's name's width in the name font (the sum of its advances: the lap and gain signs centre it)
  FadeTable fade{};             // the fade's curve (the executable's table)
  assets::HudCountdown countdown;   // the start countdown's floats and string
  std::array<std::int32_t, assets::kRevBandWords> revBands{};   // the two-player tachometer's red zones by the car's class and variant (the executable's table at `0x32B6B8` and its two last words)
  bool externalGauge = false;   // RR2 project: the tachometer is an RR2 car's, drawn apart (rr2_gauge_layer.h)
  bool kmh = false;             // RR2 project: the speed's digits in km/h, not the original's mph
  std::string className;        // RR2 project: the player's class, for the list's own row; empty: the race is of one
  std::vector<NearDriverArt> drivers;   // RR2 project: the race's computer cars' drivers, none in a race without the list
};

// The calls that draw the first player's HUD for the tick. `carCount` is the field's size (`ViewFacts::carCount`), `art` what the layout takes of the art.
core::Outcome<std::vector<HudDraw>> layoutHud(const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art);

// The same calls with the anchor of each one's element (`anchors` is as long as `draws`): what the layer needs to build the HUD for a screen wider than the original's.
struct HudLayout {
  std::vector<HudDraw> draws;
  std::vector<Anchor> anchors;
};
core::Outcome<HudLayout> layoutHudAnchored(const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art);

}  // namespace kamata::render::hud
