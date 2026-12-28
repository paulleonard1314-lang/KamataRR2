#pragma once
#include <cstdint>
#include <string>

namespace kamata::assets {

// RR2 project: a driver of the team career's race, as the list of the drivers near the player's shows them (render/hud/hud_near_drivers.h).
enum class HudRivalry : std::uint8_t { None, Tense, Rival, Nemesis };
struct HudDriver {
  std::string name;      // in capitals: the HUD's fonts have no others
  std::string rivalry;   // the word of `heat`, empty for none
  HudRivalry heat = HudRivalry::None;
  bool mate = false;     // the player's team's second car
  bool otherClass = false;   // not of the player's class
};

}  // namespace kamata::assets
