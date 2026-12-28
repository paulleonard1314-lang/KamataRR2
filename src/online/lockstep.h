#pragma once
// How the PCs of an online race stay in one race: all of them run the whole simulation, and the only thing that crosses is each player's controller, tick by tick. A player's controller of the moment is that of a tick a few ahead (the
// delay, chosen from the time the network takes), so that it has reached the other PCs by the time that tick is run; a tick for which a controller has not come is not run, and the race waits for it.
//
// The PCs stand in a star: every guest speaks with the maker of the room only, and the maker's PC hands each guest the controllers of all the others. Every datagram carries the samples its reader has not said it has, so a lost one
// is mended by the next.
//
// A player who leaves the race ends their controller's stream at a tick (`endMine`), and the maker ends it for one whose PC is no longer heard (`cut`). As every guest has every stream from the maker, the last tick of a stream is the
// same at every PC, and from the next one on the race knows that the player is gone.
//
// The samples are bytes here (the simulation's `encodePadSample`): this library knows nothing of the race. A player is a seat of the room, 0 the maker's.
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace kamata::core {
class ByteReader;
class ByteWriter;
}  // namespace kamata::core

namespace kamata::online {

inline constexpr int kMostPlayers = 8;   // of a room, its maker included
inline constexpr std::size_t kSampleBytes = 20;
using Sample = std::array<std::uint8_t, kSampleBytes>;
using SeatMask = std::uint8_t;           // a bit for each seat
constexpr bool hasSeat(SeatMask mask, int seat) { return seat >= 0 && seat < kMostPlayers && (mask >> seat & 1) != 0; }
std::vector<int> seatsOf(SeatMask mask);   // the seats of a mask, from the first: the players of its race in their order
constexpr SeatMask maskOf(int seat) { return static_cast<SeatMask>(1u << seat); }

// The controllers of one tick, by seat. A seat that is `gone` has none.
struct TickSamples {
  std::array<Sample, kMostPlayers> samples{};
  SeatMask gone = 0;
};

inline constexpr std::uint32_t kMostSamplesSent = 48;    // of one player in one datagram
inline constexpr std::size_t kMostSampleBytesSent = 1000;   // of all of them: a datagram is not to be cut on its way
inline constexpr std::uint32_t kHashEvery = 30;          // the ticks between two comparisons of the races

class Lockstep {
 public:
  // The race `race` of the seats `players` begins, at the PC of seat `mine`. The first `delay` ticks have the idle controller that `samples` is given.
  void begin(std::uint16_t race, std::uint32_t delay, SeatMask players, int mine);
  std::uint16_t race() const { return race_; }
  SeatMask players() const { return players_; }
  bool running() const { return race_ != 0 && offered_ && !streamOf(mine_).ended; }   // this PC is in the race

  // The local controller while tick `tick` is next: its sample is that of tick `tick + delay`. Taken once a tick; true when it was taken.
  bool offer(std::uint32_t tick, const Sample& sample);
  // Every player's sample of `tick`, or none: one has not come.
  std::optional<TickSamples> samples(std::uint32_t tick, const Sample& idle);

  void endMine();              // this PC runs no more of the race
  void cut(int seat);          // the maker's: the player's PC has gone
  bool whole() const;          // every stream has ended: nothing of the race is still to cross

  // What the race was after `tick` (`kHashEvery`): the guests' go to the maker, whose PC compares them.
  void raceWas(std::uint32_t tick, std::uint32_t hash);
  SeatMask parted() const { return parted_; }   // the maker's: the seats whose race was not like the others'

  // The seat a datagram of this PC's goes to: a guest's, or the maker's 0.
  bool unsent(int to) const;          // samples or an end that it has not said it has
  std::vector<std::uint8_t> packet(int to);
  // A datagram of seat `from`'s. False: the bytes are not one. One of another race is left alone (true). `fed`: it carried samples, and its sender waits to hear that they are here.
  bool take(int from, std::span<const std::uint8_t> bytes, bool* fed = nullptr);
  // The first tick for which some player's sample is not here: the maker sends when it moves on.
  std::uint32_t complete() const;

 private:
  static constexpr std::uint32_t kNever = 0xFFFFFFFFu;
  // A player's controller, from the first tick that somebody still needs.
  struct Stream {
    std::uint32_t first = 0;
    std::deque<Sample> kept;
    bool ended = false;            // `next()` is the first tick without the player
    std::uint32_t next() const { return first + static_cast<std::uint32_t>(kept.size()); }
  };
  struct Reader {   // what the PC of a seat has of each stream
    std::array<std::uint32_t, kMostPlayers> has{};
    std::array<bool, kMostPlayers> knowsEnd{};
  };

  struct Hashes {   // what the race was after a tick at the PCs that have said it
    std::uint32_t tick = 0;
    SeatMask said = 0;
    std::array<std::uint32_t, kMostPlayers> hash{};
  };

  bool maker() const { return mine_ == 0; }
  bool sends(int to, int stream) const;
  bool unsent(int to, int stream) const;
  Stream& streamOf(int seat) { return streams_[static_cast<std::size_t>(seat)]; }
  const Stream& streamOf(int seat) const { return streams_[static_cast<std::size_t>(seat)]; }
  void writeStream(core::ByteWriter& w, int to, int seat, std::size_t room) const;
  bool readStream(core::ByteReader& r, int from);
  void forget();
  void compare(int seat, std::uint32_t tick, std::uint32_t hash);

  std::uint16_t race_ = 0;
  int mine_ = 0;
  SeatMask players_ = 0;
  std::uint32_t delay_ = 0;
  bool offered_ = false;
  std::uint32_t ran_ = 0;                          // the ticks before it have been run here
  std::array<Stream, kMostPlayers> streams_;
  std::array<Reader, kMostPlayers> readers_;       // the maker's: every guest's; a guest's: [0]
  std::uint32_t hashTick_ = 0, hash_ = 0;          // the last of ours (tick 0: none)
  std::deque<Hashes> hashes_;                      // the maker's
  SeatMask cut_ = 0, parted_ = 0;
};

}  // namespace kamata::online
