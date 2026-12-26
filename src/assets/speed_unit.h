#pragma once
// RR2 project: the unit of the speed on the screen, km/h or mph (RRV's own), chosen in the menus' OPTIONS and kept in mods/speed_unit.txt. The game without the mods folder has no choice and shows mph.
#include <cstdint>
#include <filesystem>
#include <string>

namespace kamata::assets {

// Reads the choice under `modsFolder` (km/h when none was made) and offers it from now on.
void loadSpeedUnit(const std::filesystem::path& modsFolder);
bool speedUnitOffered();
bool speedInKmh();
// The other unit from the next race on, written at once.
void switchSpeedUnit();

// The menus' information line on the choice, and its id among their texts (assets/team_career.h has 0x5000 on).
inline constexpr std::uint32_t kSpeedUnitText = 0x4FFF;
const std::string& speedUnitText();

}  // namespace kamata::assets
