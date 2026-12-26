#pragma once
// OURS, not the game's: the online room. Two PCs, one race over the internet: one player makes the room and gives the other its code (room_code.h); the other types it, and the two are connected, PC to PC, with no server between
// them. In the room each sees the other's card (room_cards.h), the maker chooses the race, and in the race the controllers cross (lockstep.h).
//
// The maker's address in the code is the router's: opened by the router itself when it does that (UPnP), or else the one a public server sees the room's socket at (stun.h). When neither lets the guest's datagrams through (a
// provider that shares its addresses), the guest is shown a code of their own (`replyCode`) for the maker to type: with both addresses known the two PCs send at once, and each router takes the other's for an answer.
//
// One object, one lock: the menus and the race call it on the thread that draws, the link's thread calls `poll` and `receive`.
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "online/address.h"
#include "online/lockstep.h"
#include "online/room_cards.h"
#include "online/room_code.h"
#include "online/stun.h"

namespace kamata::online {

inline constexpr std::uint16_t kRoomPort = 47905;   // the socket's when it is free: the guest also asks for it on the home network

enum class RoomState : std::uint8_t {
  Closed,
  Opening,     // the maker's: learning its address
  Waiting,     // the maker's: the code is shown
  Joining,     // the guest's: asking the code's address
  Connected,
};

// Why the room closed, or was not entered.
enum class RoomNotice : std::uint8_t {
  None,
  NoNetwork,       // no socket, or no address at all
  OtherLeft,
  ConnectionLost,
  RoomFull,
  OtherVersion,    // the other PC's program or mods are not alike
  RacesParted,     // the two races did not stay alike
};

using Milliseconds = std::int64_t;

struct LinkReport {
  std::optional<Address> local;        // the PC's own address on its network, with the socket's port
  std::vector<Address> stunServers;
  std::optional<Address> mapped;       // the address the router opened for the room
  bool mappingDone = false;            // the router was asked, whatever it said
  bool failed = false;                 // no socket
};

class Room {
 public:
  void useLink(Link* link);   // the program's; null: no network (the tests of the menus)
  bool usable() const;

  // --- the menus' ---
  void make(std::uint32_t draw);              // makes a room (`draw`: any number, for the code's own bits and the datagrams' names)
  bool join(std::string_view code, std::uint32_t draw);   // false: not a code
  bool reply(std::string_view code);          // the maker types the guest's code; false: not a code
  void leave(RoomNotice notice = RoomNotice::None);   // closes the room, telling the other

  RoomState state() const;
  bool maker() const;
  int player() const { return maker() ? 0 : 1; }
  RoomNotice notice() const;                  // of the last room that closed
  void clearNotice();
  std::string code() const;                   // the room's, once known; empty
  std::string replyCode() const;              // the guest's own, once asking alone has not been enough; empty
  Milliseconds waited() const;                // since the state began
  std::int32_t roundTrip() const;             // milliseconds

  PlayerCard mine() const;
  void show(const PlayerCard& card);
  std::optional<PlayerCard> other() const;    // none until it has come
  RaceCard race() const;                      // the maker's: one's own, or the last that came
  void setRace(const RaceCard& race);         // the maker's
  std::uint8_t delayFor() const;              // the ticks the connection needs now

  // --- the race's ---
  void beginRace(std::uint16_t race, std::uint32_t delay, const Sample& idle);
  void offer(std::uint32_t tick, const Sample& sample);
  std::optional<SamplePair> samples(std::uint32_t tick);
  void raceWas(std::uint32_t tick, std::uint32_t hash);
  bool parted() const;
  void setResult(const MatchResult& result);
  MatchResult result() const;                 // of the last race run; a new room has none

  // --- the link's thread ---
  void report(const LinkReport& report);
  void receive(const Address& from, std::span<const std::uint8_t> bytes);
  void poll(Milliseconds now);

 private:
  enum class Packet : std::uint8_t { Hello = 1, Welcome, Cards, Race, Bye, Full };

  void open(RoomState state, std::uint32_t draw);
  void enter(RoomState state);
  void close(RoomNotice notice);              // from within: the link stays open until the menus' thread closes it
  void send(const Address& to, Packet kind, std::span<const std::uint8_t> body = {});
  void sendCards();
  void sendRace();
  void askStun();
  void settleCode();
  void connect(const Address& peer);
  void takeCards(std::span<const std::uint8_t> body);
  void take(Packet kind, const Address& from, std::uint32_t name, std::span<const std::uint8_t> body);
  bool alive() const { return state_ != RoomState::Closed; }

  mutable std::mutex lock_;
  Link* link_ = nullptr;
  bool linkOpen_ = false;
  RoomState state_ = RoomState::Closed;
  RoomNotice notice_ = RoomNotice::None;
  bool maker_ = false;
  Milliseconds now_ = 0, since_ = 0;
  bool fresh_ = false;                  // the link has not had a turn since the room began

  RoomCode code_;                       // the room's
  bool codeKnown_ = false;
  std::uint32_t key_ = 0;               // `roomKey(code_)`
  std::uint32_t name_ = 0, otherName_ = 0;   // this PC's and the other's for the datagrams, drawn at `open`
  LinkReport report_;
  StunId stunId_{};
  std::optional<Address> seenAt_;       // what the servers say
  std::vector<Address> knock_;          // the maker's: the addresses of the guest's codes typed
  Address peer_;
  Milliseconds stunAt_ = 0, helloAt_ = 0, cardsAt_ = 0, raceAt_ = 0, heardAt_ = 0;

  Cards mine_, theirs_;
  bool theirsKnown_ = false;
  std::uint16_t mineNumber_ = 1, mineTaken_ = 0, theirsNumber_ = 0;
  std::uint32_t echo_ = 0;              // the other's last stamp, and when it came
  Milliseconds echoAt_ = 0;
  std::int32_t roundTrip_ = 0;
  bool roundTripKnown_ = false;
  std::int32_t jitter_ = 0;
  Lockstep lockstep_;
  MatchResult result_;
  bool raceOwed_ = false;               // a packet of the race's came that no packet of ours has answered
};

// The program's one room.
Room& room();

}  // namespace kamata::online
