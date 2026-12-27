#pragma once
// RR2 project (ours, not the game's): the computer-driven cars of a team career's race fight. In every other race `SimData::roles` is empty and the cars drive as the game's.
//
// Three kinds of driver:
//  - A hunter is the player's rival or a nemesis. It closes on the player's car from far back, attacks close behind in waves, and holds on beside it. The first hunter, the race's rival, also waits when it leads by more than
//    a few lengths, so that it stays in the fight and can be passed again.
//  - The mate is the team's hired driver. It keeps up with the player as well as the skill allows, lets the player by, and holds up a hunter that is right behind it.
//  - Everyone else is the field. Each driver has better and worse stretches of road (`formOf`). One that is on a better stretch than the car right ahead goes for the pass; one that is not leaves two cars that
//    fight ahead of it to themselves, so that the cars do not run in a train. Two teams with a rivalry (`feuds`) look for each other and take turns at the attack. The EXTRA cars pull away from the STANDARD ones.
//
// What each does comes down to a number its engine's force is times (in place of the push of close_rival.h for the hunters and the mate) and to where across the road it aims. All of it follows from the race's state and its seed:
// the same race is the same race again.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::size_t kMostHunters = 3, kMostFighters = 24;

constexpr std::array<std::int8_t, kMostFighters> noFeuds() {
  std::array<std::int8_t, kMostFighters> none{};
  none.fill(-1);
  return none;
}

// Who has a part, as computer cars from 0 in the race's order; -1: nobody.
struct RaceRoles {
  struct Hunter {
    std::int32_t car = -1;
    float grit = 0.0f;   // the most its engine gains, as a share
  };
  std::array<Hunter, kMostHunters> hunters{};   // the first is the race's rival
  std::int32_t mate = -1;
  float skill = 0.0f;                           // the mate's: 0 to 1
  // The field's.
  bool field = false;                           // whether the others fight among themselves
  std::array<std::int8_t, kMostFighters> feuds = noFeuds();   // the computer car each one has a rivalry with, both ways; -1: none
  std::int32_t extras = 0;                      // the first computer cars, in EXTRA cars
  bool extrasPull = false;                      // and whether they are to leave the others behind: where the player is not one of them
};

inline constexpr float kTrackKeysPerMetre = 100.0f;

namespace race_roles_detail {
// `from` at `start` to `to` at `end`, held outside them.
inline float between(float value, float start, float end, float from, float to) { return from + (to - from) * std::clamp((value - start) / (end - start), 0.0f, 1.0f); }

// What an engine is times for a car that should close on another at `wanted` metres a second and closes at `closing`: at most `most` more, at most `least` less.
inline constexpr float kPerMetreASecond = 0.12f;
inline float towards(float wanted, float closing, float least, float most) { return 1.0f + std::clamp((wanted - closing) * kPerMetreASecond, -least, most); }
}  // namespace race_roles_detail

// A car as another one sees it. `behind`: metres of road up to the other, under 0 when it is past it; `closing`: how much faster it is, in metres a second.
struct Chase {
  float behind, closing;
};

// ---- A hunter ----
inline constexpr float kAttackReach = 40.0f, kFarBehind = 200.0f;     // metres behind the player: the attack starts; the chase is at its fastest
inline constexpr float kAttackSpeed = 4.0f, kChaseSpeed = 10.0f;      // metres a second it wants to close at there
inline constexpr float kWaveLength = 900.0f, kWaveAttack = 600.0f;    // metres of road: a wave, and its part with the attack; in the rest of it the hunter sits behind the player
inline constexpr float kLeadHeld = 10.0f, kLeadLost = 90.0f;          // metres ahead of the player: it holds its place; it waits the most
inline constexpr float kGiveRoomSpeed = 3.0f, kGiveRoomLeast = 0.3f;  // the other hunters attack in the first one's rest, and drop back out of its way at this many metres a second with this much less force
inline constexpr float kFarShare = 1.6f;                              // of the grit, for one far behind, where it is not seen
inline constexpr float kHoldShare = 0.17f;                             // of the grit, for a hunter that leads: it can be passed
inline constexpr float kWaitSpeed = 8.0f, kWaitLeast = 0.45f;         // metres a second it lets the player come back at, and the most force it gives up for it

// `road`: metres it has driven along the course; `first`: whether it is the race's rival.
inline float hunterDrive(const Chase& player, float road, float grit, bool first) {
  using namespace race_roles_detail;
  if (player.behind <= -kLeadHeld) return first ? towards(-between(-player.behind, kLeadHeld, kLeadLost, 0.0f, kWaitSpeed), player.closing, kWaitLeast, 0.0f) : 1.0f;
  if (player.behind <= 0.0f) return towards(0.0f, player.closing, 0.0f, grit * kHoldShare);
  if (player.behind > kAttackReach) return towards(between(player.behind, kAttackReach, kFarBehind, kAttackSpeed, kChaseSpeed), player.closing, 0.0f, grit * between(player.behind, kAttackReach, kFarBehind, 1.0f, kFarShare));
  const float turn = first ? road : road + (kWaveLength - kWaveAttack);
  const float wave = turn - kWaveLength * static_cast<float>(static_cast<std::int32_t>(turn / kWaveLength));
  if (first) return towards(wave < kWaveAttack ? kAttackSpeed : 0.0f, player.closing, 0.0f, grit);
  return wave < kWaveLength - kWaveAttack ? towards(kAttackSpeed, player.closing, 0.0f, grit) : towards(-kGiveRoomSpeed, player.closing, kGiveRoomLeast, 0.0f);
}

// ---- The mate ----
inline constexpr float kMateNear = 30.0f, kMateFar = 200.0f, kMateSpeed = 8.0f;   // metres behind the player: it follows; it hurries the most, and at how many metres a second it then wants to close
inline constexpr float kMateGainLeast = 0.18f, kMateGainMost = 0.40f;             // the most force it gains, with the least skill and with the most
inline constexpr float kMateOwnLeast = 0.10f, kMateOwnMost = 0.18f;               // the same where it drives a race of its own, ahead of the player
inline constexpr float kMateYieldReach = 25.0f, kMateYields = 0.12f;              // the player is this close behind: it gives up a little force and leaves the line
inline constexpr float kHoldReach = 30.0f, kHoldLeast = 0.25f, kHoldMost = 0.85f; // a hunter is this close behind the mate: how much of the hunter's grit that costs, by the mate's skill

inline float mateDrive(const Chase& player, float skill) {
  using namespace race_roles_detail;
  if (player.behind > 0.0f) return towards(between(player.behind, kMateNear, kMateFar, 0.0f, kMateSpeed), player.closing, 0.0f, kMateGainLeast + (kMateGainMost - kMateGainLeast) * skill);
  return player.behind > -kMateYieldReach ? 1.0f - kMateYields : 1.0f + kMateOwnLeast + (kMateOwnMost - kMateOwnLeast) * skill;
}

// Whether the mate is in a hunter's way. `behind`: metres from the hunter up to the mate.
inline bool mateHolds(float behind) { return behind > 0.0f && behind < kHoldReach; }
inline float heldGrit(float grit, float skill) { return grit * (1.0f - (kHoldLeast + (kHoldMost - kHoldLeast) * skill)); }

// Where the mate goes, as a fraction of the road on its side (lane.h `nodeFraction`), when the player comes up behind at `lateral`: the other side.
inline float yieldAim(float playersLateral) { return playersLateral < 0.0f ? 0.6f : -0.6f; }

// ---- The field ----
inline constexpr float kFormStretch = 700.0f;                          // metres of road that a driver's form lasts
inline constexpr float kFormMost = 0.09f;                              // what it does to the engine, either way
inline constexpr float kPassReach = 35.0f, kPassForce = 0.18f;         // metres behind another car where a driver on the better form goes for the pass, and the force it finds for it
inline constexpr float kPassAside = 22.0f, kPassLeastRoom = 5.0f;      // metres behind where it pulls out, and the room across the road beside the other car that it asks for

// How good a stretch the computer car `car` is on, -1 to 1, evenly spread, from the race's seed.
inline float formOf(std::uint32_t car, float road, std::uint32_t seed) {
  const std::uint32_t stretch = static_cast<std::uint32_t>(static_cast<std::int32_t>(road / kFormStretch) + 1);
  std::uint32_t h = seed * 0x9E3779B1u ^ car * 0x85EBCA77u ^ stretch * 0xC2B2AE3Du;
  h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
  h = (h ^ (h >> 12)) * 0x297A2D39u;
  h ^= h >> 15;
  constexpr float kHalf = 32767.5f;
  return static_cast<float>(h & 0xFFFFu) / kHalf - 1.0f;
}

inline constexpr float kRoomReach = 60.0f, kRoomSpeed = 4.0f, kRoomLeast = 0.35f;   // metres behind two cars together that a driver who does not go for the pass keeps, how fast it drops back at the most, and the most force it gives up for it
inline constexpr float kFeudReach = 300.0f, kFeudSpeed = 6.0f, kFeudMost = 0.35f;   // two rivals this close look for each other: the one behind closes at up to this, with at most this much more force
inline constexpr float kSpread = 0.05f;                                             // what the class's first car gains and its last one loses, so that the fights stand apart along the road
inline constexpr float kExtraForce = 0.19f;                                         // what an EXTRA car gains over the class table

inline constexpr float kFieldEven = 0.025f;                                         // what every driver of the field gives up, so that with its fights the class is as fast as the table's

inline float fieldDrive(float form, bool passing) { return 1.0f - kFieldEven + form * kFormMost + (passing ? kPassForce : 0.0f); }

// The place `k` of the `count` cars of a class, by the class table, from the fastest: 1 for the first to -1 for the last.
inline float spreadOf(std::int32_t k, std::int32_t count) { return count < 2 ? 0.0f : 1.0f - 2.0f * static_cast<float>(k) / static_cast<float>(count - 1); }

// A driver behind two others that run together, the nearer of which it does not go for. `behind` and `closing` are of the car ahead.
inline float roomDrive(const Chase& ahead) {
  using namespace race_roles_detail;
  return towards(-between(ahead.behind, 8.0f, kRoomReach, kRoomSpeed, 0.0f), ahead.closing, kRoomLeast, 0.0f);
}

// The part of a rivalry in a driver's force; `rival` is the other one. With `attacks` false the driver behind sits there for the stretch.
inline float feudDrive(const Chase& rival, bool attacks) {
  using namespace race_roles_detail;
  if (rival.behind > kFeudReach || rival.behind < -kFeudReach) return 1.0f;
  if (rival.behind > 0.0f) return towards(attacks || rival.behind > kPassReach ? kFeudSpeed : 0.0f, rival.closing, 0.0f, kFeudMost);
  return 1.0f;
}

// Where a car that pulls out aims, metres across the road: the middle of the wider side beside the other car; `other` itself where neither side has the room.
inline float passAim(float other, float lower, float upper) {
  const float left = other - lower, right = upper - other;
  if (std::max(left, right) < kPassLeastRoom) return other;
  return left > right ? lower + left * 0.5f : upper - right * 0.5f;
}

}  // namespace kamata::sim
