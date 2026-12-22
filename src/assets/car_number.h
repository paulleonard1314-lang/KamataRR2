#pragma once
// The team's number on a mod car (RR2 project). RR2 paints one fixed number on each livery; the game's own cars carry the number their entry names (assets/texture/car_paint.h: the player's
// the team's CAR NUMBER, a rival's its class table's), so a mod car's plates are repainted with it at load, on a copy of the pack's pictures. The packs (car.kmc) stay as they are.
//
// `mods/number_plates.txt` says where the plates are, a line each:
//   <pack> <picture>[,<picture>...] <the painted number> <centre x y> <right x y> <down x y>
// in fractions of the picture, so that a pack with larger pictures needs no new line. `down` is the painted number's height from top to bottom and `right` the same length along its text, so a plate
// may stand at any angle. Lines that start with ';' or '#' are comments.
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace kamata::assets {

struct CarNumberPlate {
  std::vector<std::size_t> pictures;
  std::string painted;   // the digits RR2 painted there, which are cleared first
  float centre[2]{}, right[2]{}, down[2]{};
};

// The plate of one line and the pack it is on; none for a line that is not a plate.
std::optional<std::pair<std::string, CarNumberPlate>> parseCarNumberPlate(std::string_view line);
// The plates of a file by pack; empty when there is no file. A line that cannot be read is reported on stderr and left out.
std::map<std::string, std::vector<CarNumberPlate>> readCarNumberPlates(const std::filesystem::path& file);

// The digits the game's cars show of a number: the two lowest, with a leading zero.
std::string carNumberDigits(std::uint32_t number);

// Clears the plate's painted digits from a picture (red in the low byte) and writes `digits` in their place, in the plate's own ink. Alpha is kept.
void paintCarNumber(std::span<std::uint32_t> rgba, std::uint32_t width, std::uint32_t height, const CarNumberPlate& plate, std::string_view digits);

}  // namespace kamata::assets
