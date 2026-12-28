#pragma once
// OURS, not the game's: the online room. Up to eight PCs, one race over the internet: one player makes the room and gives the others its code (room_code.h); they type it, and each is connected to the maker's PC, with no server
// between them. In the room each sees the others' cards (room_cards.h), the maker chooses the race, and in the race the controllers cross (lockstep.h). The maker's PC is the star's middle: a guest sends to it alone, and it hands
// each guest what the others sent. A guest who goes leaves the room and its race to the rest; when the maker goes, the room is over.
//
// The maker's address in the code is the router's: opened by the router itself when it does that (UPnP), or else the one a public server sees the room's socket at (stun.h). When neither lets a guest's datagrams through (a
// provider that shares its addresses, a PC's firewall), the guest is shown a code of their own (`replyCode`) for the maker to type: the maker then knocks at the guest's address, and the guest answers to wherever the knock came
// from. Until then the guest does not go on writing to the maker's router: one that refuses what nobody asked for keeps the port for the refused, and the maker's own knock would leave by another.
//
// One object, one lock: the menus and the race call it on the thread that draws, the link's thread calls `poll` and `receive`.
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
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
  Waiting,     // the maker's: the code is shown, nobody has come
  Joining,     // the guest's: asking the code's address
  Connected,   // there is another player
};

// Why the room closed, or was not entered.
enum class RoomNotice : std::uint8_t {
  None,
  NoNetwork,       // no socket, or no address at all
  OtherLeft,       // at a guest's the maker; at the maker's a guest, and the room goes on
  ConnectionLost,
  RoomFull,
  OtherVersion,    // the other PC's program or mods are not alike
  RacesParted,     // the two races did not stay alike
};

using Milliseconds = std::int64_t;

struct LinkReport {
  std::optional<Address> local;        // the PC's own address on its network, with the socket's port
  std::vector<Address> stunServers;
  std::optional<Address> mapped;       // the address the router opened for this PC
  std::vector<std::uint32_t> homes;    // the broadcast addresses of the PC's networks: the system sends the general one to a single network, which may be a virtual one
  bool mappingDone = false;            // the router was asked, whatever it said
  bool failed = false;                 // no socket
  bool walled = false;                 // the system's firewall lets nobody in who was not written to
};

// What this PC has learnt of its own way to the internet.
struct RoomPath {
  bool seen = false;       // a public server answered
  bool opened = false;     // the router opened the port
  bool strict = false;     // the router (or the provider's) shows each PC written to another port: the address in a code is not the one the other needs
  bool walled = false;     // `LinkReport::walled`
};

class Room {
 public:
  void useLink(Link* link);   // the program's; null: no network (the tests of the menus)
  bool usable() const;

  // --- the menus' ---
  void make(std::uint32_t draw);              // makes a room (`draw`: any number, for the code's own bits and the datagrams' names)
  bool join(std::string_view code, std::uint32_t draw);   // false: not a code
  bool reply(std::string_view code);          // the maker types the guest's code; false: not a code
  void leave(RoomNotice notice = RoomNotice::None);   // closes the room, telling the others

  RoomState state() const;
  bool maker() const;
  RoomNotice notice() const;                  // of the last room that closed
  void clearNotice();
  std::string code() const;                   // the room's, once known; empty
  std::string replyCode() const;              // the guest's own, once asking alone has not been enough; empty
  Milliseconds waited() const;                // since the state began
  RoomPath path() const;
  bool knocking() const;                      // the maker's: a guest's code was typed, and they are not in yet
  std::int32_t roundTrip() const;             // milliseconds; the maker's: the longest of the guests'

  // The seats: 0 the maker's, the guests' as they came.
  int seat() const;                           // this PC's
  SeatMask present() const;                   // who is in the room now, this PC's player with them; the maker's word, as it last came
  PlayerCard mine() const;
  void show(const PlayerCard& card);
  std::optional<PlayerCard> card(int seat) const;   // the seat's last, also of a player who has just gone; none until it has come
  RaceCard race() const;                      // the maker's: one's own, or the last that came
  void setRace(const RaceCard& race);         // the maker's
  void startRace(RaceCard race);              // the maker's: the next race, of those of its `seats` who are present; 0: of everybody
  bool raceOpen() const;                      // somebody who is present is still in the last race
  std::uint8_t delayFor() const;              // the ticks the connections need now

  // --- the race's ---
  // The race runs from the card that started it on. `idle`: the controller of the first ticks, before the first that crossed.
  void offer(std::uint32_t tick, const Sample& sample);
  std::optional<TickSamples> samples(std::uint32_t tick, const Sample& idle);
  void raceWas(std::uint32_t tick, std::uint32_t hash);
  void endRace();                             // this PC runs no more of it
  void setResult(const MatchResult& result);
  MatchResult result() const;                 // of the last race run; a new room has none

  // --- the link's thread ---
  void report(const LinkReport& report);
  void receive(const Address& from, std::span<const std::uint8_t> bytes);
  void poll(Milliseconds now);

 private:
  enum class Packet : std::uint8_t { Hello = 1, Welcome, Cards, Race, Bye, Out, Knock };

  // The other end of a connection: a guest's PC at the maker's, the maker's at a guest's.
  struct Peer {
    std::uint32_t name = 0;             // its own for the datagrams; 0: none
    Address address;
    Milliseconds heardAt = 0, cardsAt = 0, raceAt = 0;
    bool cardsDue = false, raceOwed = false;   // a card has changed; a packet of the race's came that no packet of ours has answered
    std::array<std::uint16_t, kMostPlayers> taken{};   // the numbers of the cards it says it has, by seat
    std::uint16_t theirs = 0;           // the maker's: the number the guest's own card came with
    std::uint32_t echo = 0;             // its last stamp, and when it came
    Milliseconds echoAt = 0;
    std::int32_t roundTrip = 0, jitter = 0;
    bool roundTripKnown = false;
  };
  struct Seat {
    PlayerCard card;
    std::uint16_t number = 0;           // of the card: it goes up with every change; 0: none has come
  };

  void open(RoomState state, std::uint32_t draw);
  void enter(RoomState state);
  void close(RoomNotice notice);              // from within: the link stays open until the menus' thread closes it
  void send(const Address& to, Packet kind, std::span<const std::uint8_t> body = {}, bool onlyNear = false);   // `onlyNear`: `Link::sendNear`
  void sendOut(const Address& to, RoomNotice why);
  void sendCards(int to);
  void sendRace(int to);
  void askStun();
  void takeSeen(const Address& server, const Address& seen);
  void ask();                                 // a guest's: to be let in
  void knock();                               // the maker's: at the guests whose codes were typed
  std::optional<Address> opened() const;      // the port the router opened, when the internet can reach it
  bool sameHome() const;                      // a guest's: the maker's router is this PC's own
  void settleReply();
  void settleCode();
  void takeCards(int from, std::span<const std::uint8_t> body);
  void takeEcho(Peer& peer, std::uint32_t stamp, std::uint32_t echo, std::int32_t held);
  void takeCard(int seat, std::uint16_t number, std::span<const std::uint8_t> bytes);
  void take(Packet kind, const Address& from, std::uint32_t name, std::span<const std::uint8_t> body);
  void welcome(const Address& from, std::uint32_t name);
  void drop(int seat, RoomNotice why);        // the maker's: a guest is out
  void changed(int seat);                     // a card has: it is due at every peer
  void beginRace();                           // the lockstep of the race card's
  bool raceOpenHeld() const;
  int peerOf(std::uint32_t name) const;       // the peer's seat, or -1
  Peer& peer(int seat) { return peers_[static_cast<std::size_t>(seat)]; }
  const Peer& peer(int seat) const { return peers_[static_cast<std::size_t>(seat)]; }
  Seat& seatOf(int seat) { return seats_[static_cast<std::size_t>(seat)]; }
  const Seat& seatOf(int seat) const { return seats_[static_cast<std::size_t>(seat)]; }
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
  std::uint32_t name_ = 0;              // this PC's for the datagrams, drawn at `open`
  LinkReport report_;
  StunId stunId_{};
  std::optional<Address> seenAt_;       // what the servers say
  std::vector<std::pair<Address, Address>> seen_;   // by server: what each says
  struct Knocked {
    RoomCode code;
    Milliseconds since = 0;
  };
  std::vector<Knocked> knock_;          // the maker's: the guests' codes typed
  std::optional<Address> makerAt_;      // a guest's: where the maker's knock came from
  std::string reply_;                   // a guest's own code: once shown it stays
  std::uint32_t swept_ = 0;             // the addresses of the home network asked so far
  Milliseconds stunAt_ = 0, helloAt_ = 0;

  int mine_ = 0;                        // this PC's seat
  SeatMask present_ = 0;
  std::array<Seat, kMostPlayers> seats_;
  std::array<Peer, kMostPlayers> peers_;   // the maker's: by the guest's seat; a guest's: [0]
  std::array<std::pair<std::uint32_t, RoomNotice>, kMostPlayers> gone_{};   // the maker's: the names of the last guests that were dropped, and why
  RaceCard race_;
  Lockstep lockstep_;
  std::uint32_t complete_ = 0;          // the maker's: `Lockstep::complete` when the guests were last sent to
  MatchResult result_;
};

// The program's one room.
Room& room();

}  // namespace kamata::online
