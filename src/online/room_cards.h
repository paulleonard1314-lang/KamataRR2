#pragma once
// What the players of a room show each other: each has a card, and the one who made the room has the race's too. A card is sent until the other PC says it has it, and again whenever it changes (`Room`), so both always have the
// other's last one, whatever is lost on the way.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/live_pad_setups.h"
#include "online/lockstep.h"

namespace kamata::online {

inline constexpr std::size_t kMostCardBytes = 900;      // a card and the packet's head fit one datagram

// The upgrades of a race: as many points for everybody, whatever their career has. A point is one level of one of the workshop's parts (`assets::team::TuningLevels`).
inline constexpr std::int32_t kUpgradePoints = 3;
using Upgrades = std::array<std::uint8_t, 4>;
constexpr std::int32_t spentPoints(const Upgrades& upgrades) {
  std::int32_t spent = 0;
  for (const std::uint8_t levels : upgrades) spent += levels;
  return spent;
}

struct PlayerCard {
  std::string name;            // the team's, of the save
  std::string car;             // a mod car's name as the menus write it
  std::int32_t row = 0;        // the car's in the menus' car table
  std::uint32_t game = 0;      // what the PCs must have alike: the program and the mods (host/online_match.h)
  bool ready = false;
  bool lookBackCar = false;    // the player's look back shows their car
  std::uint16_t loaded = 0;    // the last race this PC has loaded
  std::uint16_t left = 0;      // the last race this player is through with: its results are closed, or it was left
  std::vector<std::uint8_t> entry;   // for the race `entryRace`: the player's car as the race takes it (`host::encodeEntry`)
  std::uint16_t entryRace = 0;
  std::array<std::uint8_t, core::kPadSetupRecordBytes> pads{};   // the player's own controls

  Upgrades upgrades{};         // where the player's points are; a race takes them with `entry`

  bool operator==(const PlayerCard&) const = default;
};

enum class MatchKind : std::uint8_t { Versus, Coop };

// The race of the room, which the one who made it chooses.
struct RaceCard {
  MatchKind kind = MatchKind::Versus;
  std::int32_t course = 0;       // the game's courses: course + 7 * reversed; an RR2 course: `kRr2Course` plus its place in the list
  std::int32_t timeOfDay = 0;
  std::int32_t laps = 3;
  std::int32_t rivals = 0;       // 0: none; 1 to 3: which of the VS menu's three groups of computer cars
  std::int32_t music = 0;
  bool extraChaseCamera = false;
  bool upgrades = true;          // the players have their upgrades
  std::uint16_t race = 0;        // the last race started; 0: none
  std::uint16_t seed = 0;
  std::uint8_t delay = 0;        // the ticks between a controller and its tick (`Lockstep`)
  SeatMask seats = 0;            // who is in it: one who comes later waits for the next

  bool operator==(const RaceCard&) const = default;
};
inline constexpr std::int32_t kRr2Course = 14;

// The computer's cars of a race of `players`. Against each other: the VS menu's group of four, or none. As one team: two teams of as many cars as the players have, or as near to it as the grid has room for.
inline constexpr std::int32_t kMostRivalCars = 14;   // (with eight players the pool's 22 cars)
constexpr std::int32_t rivalCarsOf(MatchKind kind, std::int32_t rivals, std::int32_t players) {
  if (rivals <= 0) return 0;
  return kind == MatchKind::Versus ? 4 : 2 * players < kMostRivalCars ? 2 * players : kMostRivalCars;
}

inline constexpr std::int32_t kFirstComputer = kMostPlayers;

// How the room's last race ended, as this PC ran it (the same on all).
struct MatchResult {
  std::uint16_t race = 0;            // 0: none
  bool finished = false;             // false: it was left
  std::vector<std::int32_t> order;   // the cars as they stood: a player's by the seat, the k-th of the computer's as `kFirstComputer` + k
};

std::vector<std::uint8_t> encodeCard(const PlayerCard& card);
std::optional<PlayerCard> decodeCard(std::span<const std::uint8_t> bytes);   // none: not a card
inline constexpr std::size_t kRaceCardBytes = 28;
std::vector<std::uint8_t> encodeRace(const RaceCard& race);
std::optional<RaceCard> decodeRace(std::span<const std::uint8_t> bytes);     // none: not a race's

}  // namespace kamata::online
