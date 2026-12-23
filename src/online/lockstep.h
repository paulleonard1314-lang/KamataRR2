#pragma once
// How the two PCs of an online race stay in one race: both run the whole simulation, and the only thing that crosses is each player's controller, tick by tick. A player's controller of the moment is that of a tick a few ahead (the
// delay, chosen from the time the network takes), so that it has reached the other PC by the time that tick is run; a tick whose far controller has not come is not run, and the race waits for it. Every datagram carries all the
// samples the other has not said it has, so a lost one is mended by the next.
//
// The samples are bytes here (the simulation's `encodePadSample`): this library knows nothing of the race.
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace kamata::online {

inline constexpr std::size_t kSampleBytes = 20;
using Sample = std::array<std::uint8_t, kSampleBytes>;
using SamplePair = std::array<Sample, 2>;   // [0] the player's who made the room, [1] the other's

inline constexpr std::uint32_t kMostSamplesSent = 48;    // in one datagram
inline constexpr std::uint32_t kHashEvery = 30;          // the ticks between two comparisons of the races

class Lockstep {
 public:
  // The race `race` begins: the first `delay` ticks have the sample `idle` for both players.
  void begin(std::uint16_t race, std::uint32_t delay, const Sample& idle, int player);
  std::uint16_t race() const { return race_; }

  // The local controller while tick `tick` is next: its sample is that of tick `tick + delay`. Taken once a tick; true when it was taken.
  bool offer(std::uint32_t tick, const Sample& sample);
  // Both players' samples of `tick`, or none: the far one has not come.
  std::optional<SamplePair> samples(std::uint32_t tick);

  // What the race was after `tick` (`kHashEvery`): compared with the other PC's.
  void raceWas(std::uint32_t tick, std::uint32_t hash);
  bool parted() const { return parted_; }   // the two races were not alike

  bool unsent() const { return !local_.empty(); }   // samples the other has not said it has
  std::vector<std::uint8_t> packet() const;
  // False: the bytes are not a packet. A packet of another race is left alone (true).
  bool take(std::span<const std::uint8_t> bytes);

 private:
  void compare();

  std::uint16_t race_ = 0;
  int player_ = 0;
  std::uint32_t delay_ = 0;
  std::uint32_t localFirst_ = 0;    // the tick of `local_`'s first sample: the first the other does not have
  std::deque<Sample> local_;        // sent until the other has them
  std::uint32_t ranFirst_ = 0;      // the tick of `localRan_`'s and `remote_`'s first sample
  std::deque<Sample> localRan_, remote_;
  std::uint32_t remoteNext_ = 0;    // the first tick whose far sample has not come
  std::uint32_t hashTick_ = 0, hash_ = 0;            // the last of ours (tick 0: none)
  std::deque<std::pair<std::uint32_t, std::uint32_t>> ours_;
  std::uint32_t theirTick_ = 0, theirHash_ = 0;
  bool parted_ = false;
};

}  // namespace kamata::online
