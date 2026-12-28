#include "online/room.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <random>
#include <utility>

#include "core/byte_io.h"

namespace kamata::online {

namespace {

constexpr std::uint8_t kMarkFirst = 'R', kMarkSecond = '5', kProtocol = 3;
constexpr std::size_t kHeadBytes = 12;
constexpr Milliseconds kHelloEvery = 250, kStunEvery = 500, kStunKeep = 20000, kCardsEvery = 100, kRaceEvery = 15, kRaceEveryOfMany = 30;
constexpr Milliseconds kOpeningLimit = 5000, kReplyAfter = 3000, kReplyLimit = 6000;   // (the last two: a guest's code is shown once its address is known, or then)
constexpr Milliseconds kAskFor = 2000;                        // a guest writes to a port that no router is known to have opened, and then only as far as its own
constexpr Milliseconds kKnockFor = 5000, kKnockRest = 32000, kKnockLimit = 300000;   // the rest: longer than the half minute for which a router remembers whom it refused
constexpr std::uint32_t kSweepStep = 16, kSweepEnd = 255;     // addresses of the home network a turn
constexpr Milliseconds kSilenceLimit = 10000, kRaceSilenceLimit = 5000;   // a race waits for whoever is silent
constexpr int kByes = 4;
constexpr std::int32_t kTickThousandths = 16683;   // a tick, in microseconds
constexpr std::int32_t kLeastDelay = 2, kMostDelay = 15, kSpareTicks = 2, kHandedOn = 8;   // (the last: the milliseconds a guest's controller is at the maker's before it goes on to another)
constexpr int kFewGuests = 3;

std::uint32_t drawn(std::uint32_t draw) {
  if (draw != 0) return draw;
  std::random_device device;
  return static_cast<std::uint32_t>(device()) | 1u;
}

}  // namespace

Room& room() {
  static Room theRoom;
  return theRoom;
}

void Room::useLink(Link* link) {
  const std::lock_guard held(lock_);
  link_ = link;
}

bool Room::usable() const {
  const std::lock_guard held(lock_);
  return link_ != nullptr;
}

// --- making, joining and leaving

void Room::open(RoomState state, std::uint32_t draw) {
  PlayerCard kept = seatOf(mine_).card;
  maker_ = state == RoomState::Opening;
  notice_ = RoomNotice::None;
  codeKnown_ = !maker_;
  name_ = draw * 0x9E3779B1u | 1u;
  report_ = {};
  seenAt_.reset();
  seen_.clear();
  knock_.clear();
  makerAt_.reset();
  reply_.clear();
  swept_ = 0;
  for (std::size_t i = 0; i < stunId_.size(); ++i) stunId_[i] = static_cast<std::uint8_t>((name_ >> (8 * (i % 4))) + 37 * i);
  fresh_ = true;
  kept.ready = false;
  kept.loaded = kept.left = kept.entryRace = 0;
  kept.entry.clear();
  seats_ = {};
  peers_ = {};
  gone_ = {};
  mine_ = 0;   // (a guest's: until the maker says which)
  present_ = maker_ ? maskOf(0) : SeatMask{0};
  seatOf(mine_) = {.card = kept, .number = 1};
  if (maker_) race_.race = 0;
  else race_ = {};
  race_.seats = 0;
  result_ = {};
  lockstep_ = {};
  complete_ = 0;
  linkOpen_ = true;
  enter(state);
}

void Room::enter(RoomState state) {
  state_ = state;
  since_ = now_;
}

void Room::make(std::uint32_t draw) {
  leave();
  Link* link = nullptr;
  {
    const std::lock_guard held(lock_);
    if (link_ == nullptr) {
      notice_ = RoomNotice::NoNetwork;
      return;
    }
    const std::uint32_t d = drawn(draw);
    code_ = {};
    code_.draw = static_cast<std::uint8_t>((d >> 7) & (kOpenedBit - 1u));
    open(RoomState::Opening, d);
    link = link_;
  }
  link->open(true);
}

bool Room::join(std::string_view text, std::uint32_t draw) {
  const std::optional<RoomCode> code = readCode(text);
  if (!code) return false;
  leave();
  Link* link = nullptr;
  {
    const std::lock_guard held(lock_);
    if (link_ == nullptr) {
      notice_ = RoomNotice::NoNetwork;
      return true;
    }
    code_ = *code;
    key_ = roomKey(code_);
    open(RoomState::Joining, drawn(draw));
    link = link_;
  }
  link->open(false);
  return true;
}

bool Room::reply(std::string_view text) {
  const std::optional<RoomCode> code = readCode(text);
  if (!code) return false;
  const std::lock_guard held(lock_);
  std::erase_if(knock_, [&](const Knocked& k) { return k.code.address == code->address; });
  knock_.push_back({*code, now_});
  return true;
}

void Room::leave(RoomNotice notice) {
  Link* link = nullptr;
  {
    const std::lock_guard held(lock_);
    if (state_ == RoomState::Connected)
      for (const Peer& p : peers_)
        for (int i = 0; p.name != 0 && i < kByes; ++i) send(p.address, Packet::Bye);
    if (alive()) {
      state_ = RoomState::Closed;
      notice_ = notice;
    }
    if (linkOpen_) link = link_;
    linkOpen_ = false;
  }
  if (link != nullptr) link->close();   // outside the lock: its thread may be waiting for it
}

void Room::close(RoomNotice notice) {
  state_ = RoomState::Closed;
  notice_ = notice;
}

// --- what the menus read

RoomState Room::state() const {
  const std::lock_guard held(lock_);
  return state_;
}

bool Room::maker() const {
  const std::lock_guard held(lock_);
  return maker_;
}

RoomNotice Room::notice() const {
  const std::lock_guard held(lock_);
  return notice_;
}

void Room::clearNotice() {
  const std::lock_guard held(lock_);
  notice_ = RoomNotice::None;
}

std::string Room::code() const {
  const std::lock_guard held(lock_);
  return codeKnown_ ? codeText(code_) : std::string();
}

std::string Room::replyCode() const {
  const std::lock_guard held(lock_);
  return state_ == RoomState::Joining ? reply_ : std::string();
}

RoomPath Room::path() const {
  const std::lock_guard held(lock_);
  const bool strict = std::any_of(seen_.begin(), seen_.end(), [&](const auto& s) { return s.second.ip != seen_.front().second.ip || s.second.port != seen_.front().second.port; });
  return {.seen = seenAt_.has_value(), .opened = opened().has_value(), .strict = strict, .walled = report_.walled};
}

bool Room::knocking() const {
  const std::lock_guard held(lock_);
  return !knock_.empty();
}

Milliseconds Room::waited() const {
  const std::lock_guard held(lock_);
  return now_ - since_;
}

std::int32_t Room::roundTrip() const {
  const std::lock_guard held(lock_);
  std::int32_t longest = 0;
  for (const Peer& p : peers_) longest = std::max(longest, p.roundTrip);
  return longest;
}

int Room::seat() const {
  const std::lock_guard held(lock_);
  return mine_;
}

SeatMask Room::present() const {
  const std::lock_guard held(lock_);
  return present_;
}

PlayerCard Room::mine() const {
  const std::lock_guard held(lock_);
  return seatOf(mine_).card;
}

void Room::show(const PlayerCard& card) {
  const std::lock_guard held(lock_);
  if (seatOf(mine_).card == card) return;
  seatOf(mine_).card = card;
  changed(mine_);
  for (int guest = 1; maker_ && card.game != 0 && guest < kMostPlayers; ++guest)
    if (const std::uint32_t theirs = seatOf(guest).card.game; hasSeat(present_, guest) && theirs != 0 && theirs != card.game) drop(guest, RoomNotice::OtherVersion);
}

std::optional<PlayerCard> Room::card(int seat) const {
  const std::lock_guard held(lock_);
  if (seat < 0 || seat >= kMostPlayers || seatOf(seat).number == 0) return std::nullopt;
  return seatOf(seat).card;
}

RaceCard Room::race() const {
  const std::lock_guard held(lock_);
  return race_;
}

void Room::setRace(const RaceCard& race) {
  const std::lock_guard held(lock_);
  if ((alive() && !maker_) || race_ == race) return;
  race_ = race;
  for (Peer& p : peers_) p.cardsDue = true;
}

void Room::startRace(RaceCard race) {
  race.delay = delayFor();
  const std::lock_guard held(lock_);
  if (!alive() || !maker_) return;
  race.race = static_cast<std::uint16_t>(race_.race == 0xFFFF ? 1 : race_.race + 1);
  race.seats = race.seats != 0 ? static_cast<SeatMask>(race.seats & present_) : present_;
  race_ = race;
  for (Peer& p : peers_) p.cardsDue = true;
  beginRace();
}

void Room::beginRace() {
  lockstep_ = {};
  complete_ = 0;
  if (race_.race != 0 && hasSeat(race_.seats, mine_)) lockstep_.begin(race_.race, race_.delay, race_.seats, mine_);
}

bool Room::raceOpenHeld() const {
  for (int seat = 0; race_.race != 0 && seat < kMostPlayers; ++seat)
    if (hasSeat(race_.seats, seat) && hasSeat(present_, seat) && seatOf(seat).card.left != race_.race) return true;
  return false;
}

bool Room::raceOpen() const {
  const std::lock_guard held(lock_);
  return raceOpenHeld();
}

// A controller's way to the farthest PC: from one guest to the maker and on to another, the two with the longest ways.
std::uint8_t Room::delayFor() const {
  const std::lock_guard held(lock_);
  std::int32_t longest = 0, second = 0, jitter = 0;
  for (const Peer& p : peers_) {
    if (p.name == 0) continue;
    second = std::max(second, std::min(longest, p.roundTrip));
    longest = std::max(longest, p.roundTrip);
    jitter = std::max(jitter, p.jitter);
  }
  const bool handed = std::count_if(peers_.begin(), peers_.end(), [](const Peer& p) { return p.name != 0; }) > 1;
  const std::int32_t way = ((longest + second) / 2 + (handed ? kHandedOn : 0) + 2 * jitter) * 1000;
  return static_cast<std::uint8_t>(std::clamp((way + kTickThousandths - 1) / kTickThousandths + kSpareTicks, kLeastDelay, kMostDelay));
}

// --- the race

void Room::offer(std::uint32_t tick, const Sample& sample) {
  const std::lock_guard held(lock_);
  if (!lockstep_.offer(tick, sample) || state_ != RoomState::Connected) return;
  if (!maker_) return sendRace(0);
  const bool few = std::popcount(present_) <= kFewGuests + 1, moved = lockstep_.complete() != complete_;
  complete_ = lockstep_.complete();
  for (int guest = 1; guest < kMostPlayers && (few || moved); ++guest)
    if (hasSeat(present_, guest)) sendRace(guest);
}

std::optional<TickSamples> Room::samples(std::uint32_t tick, const Sample& idle) {
  const std::lock_guard held(lock_);
  return lockstep_.samples(tick, idle);
}

void Room::raceWas(std::uint32_t tick, std::uint32_t hash) {
  const std::lock_guard held(lock_);
  lockstep_.raceWas(tick, hash);
}

void Room::endRace() {
  const std::lock_guard held(lock_);
  lockstep_.endMine();
}

void Room::setResult(const MatchResult& result) {
  const std::lock_guard held(lock_);
  result_ = result;
}

MatchResult Room::result() const {
  const std::lock_guard held(lock_);
  return result_;
}

// --- the datagrams

void Room::send(const Address& to, Packet kind, std::span<const std::uint8_t> body, bool onlyNear) {
  if (link_ == nullptr || !linkOpen_ || !to.known()) return;
  core::ByteWriter w;
  w.u8(kMarkFirst);
  w.u8(kMarkSecond);
  w.u8(kProtocol);
  w.u8(static_cast<std::uint8_t>(kind));
  w.u32(key_);
  w.u32(name_);
  w.raw(body);
  if (onlyNear) link_->sendNear(to, w.bytes());
  else link_->send(to, w.bytes());
}

void Room::sendOut(const Address& to, RoomNotice why) {
  const std::uint8_t reason = static_cast<std::uint8_t>(why);
  send(to, Packet::Out, {&reason, 1});
}

// What this PC knows, and the cards the other end has not: the maker's goes with who is present and the race, a card a datagram.
void Room::sendCards(int to) {
  Peer& p = peer(to);
  p.cardsAt = now_;
  p.cardsDue = false;
  core::ByteWriter w;
  w.u32(static_cast<std::uint32_t>(now_) | 1u);
  w.u32(p.echo);
  w.u16(static_cast<std::uint16_t>(std::clamp<Milliseconds>(now_ - p.echoAt, 0, 0xFFFF)));
  if (!maker_) {
    for (const Seat& seat : seats_) w.u16(seat.number);
    if (p.taken[static_cast<std::size_t>(mine_)] != seatOf(mine_).number) w.raw(encodeCard(seatOf(mine_).card));
    return send(p.address, Packet::Cards, w.bytes());
  }
  w.u8(static_cast<std::uint8_t>(to));
  w.u8(present_);
  w.raw(encodeRace(race_));
  w.u16(p.theirs);
  bool said = false;
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (seat == to || seatOf(seat).number == 0 || p.taken[static_cast<std::size_t>(seat)] == seatOf(seat).number) continue;
    core::ByteWriter one;
    one.raw(w.bytes());
    one.u8(static_cast<std::uint8_t>(seat));
    one.u16(seatOf(seat).number);
    one.raw(encodeCard(seatOf(seat).card));
    send(p.address, Packet::Cards, one.bytes());
    said = true;
  }
  if (!said) send(p.address, Packet::Cards, w.bytes());
}

void Room::sendRace(int to) {
  Peer& p = peer(to);
  p.raceAt = now_;
  p.raceOwed = false;
  send(p.address, Packet::Race, lockstep_.packet(to));
}

void Room::changed(int seat) {
  Seat& s = seatOf(seat);
  if (++s.number == 0) s.number = 1;
  for (Peer& p : peers_) p.cardsDue = true;
}

int Room::peerOf(std::uint32_t name) const {
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (name != 0 && peer(seat).name == name) return seat;
  return -1;
}

void Room::takeEcho(Peer& p, std::uint32_t stamp, std::uint32_t echo, std::int32_t held) {
  p.echo = stamp;
  p.echoAt = now_;
  if (echo == 0) return;
  const std::int32_t trip = std::max(0, static_cast<std::int32_t>(static_cast<std::uint32_t>(now_) - echo) - held);
  if (!p.roundTripKnown) p.roundTrip = trip;
  p.roundTripKnown = true;
  p.jitter = (p.jitter * 7 + std::abs(trip - p.roundTrip) + 4) / 8;
  p.roundTrip = (p.roundTrip * 7 + trip + 4) / 8;
}

void Room::takeCard(int seat, std::uint16_t number, std::span<const std::uint8_t> bytes) {
  // (a datagram that was overtaken holds an older card: the numbers go round, so the nearer way tells)
  std::uint16_t& had = maker_ ? peer(seat).theirs : seatOf(seat).number;
  if (number == 0 || (had != 0 && static_cast<std::int16_t>(number - had) <= 0)) return;
  const std::optional<PlayerCard> card = decodeCard(bytes);
  if (!card) return;
  had = number;
  seatOf(seat).card = *card;
  if (!maker_) return;
  changed(seat);
  const std::uint32_t ours = seatOf(0).card.game;
  if (ours != 0 && card->game != 0 && card->game != ours) drop(seat, RoomNotice::OtherVersion);
}

void Room::takeCards(int from, std::span<const std::uint8_t> body) {
  Peer& p = peer(from);
  core::ByteReader r(body);
  const std::uint32_t stamp = r.u32(), echo = r.u32();
  const std::int32_t held = r.u16();
  const bool newest = p.echo == 0 || static_cast<std::int32_t>(stamp - p.echo) >= 0;
  if (maker_) {
    std::array<std::uint16_t, kMostPlayers> numbers{};
    for (std::uint16_t& number : numbers) number = r.u16();
    if (!r.ok()) return;
    if (newest) {
      p.taken = numbers;
      takeEcho(p, stamp, echo, held);
    }
    if (r.remaining() != 0) takeCard(from, numbers[static_cast<std::size_t>(from)], r.raw(r.remaining()));
    return;
  }
  const int seat = r.u8();
  const SeatMask present = r.u8();
  const std::optional<RaceCard> race = decodeRace(r.raw(kRaceCardBytes));
  const std::uint16_t mineTaken = r.u16();
  if (!r.ok() || !race || seat != mine_) return;
  if (newest) {
    takeEcho(p, stamp, echo, held);
    p.taken[static_cast<std::size_t>(mine_)] = mineTaken;
    present_ = present;
    const bool begins = race->race != race_.race;
    race_ = *race;
    if (begins) beginRace();
  }
  if (r.remaining() == 0) return;
  const int of = r.u8();
  const std::uint16_t number = r.u16();
  if (r.ok() && of < kMostPlayers && of != mine_) takeCard(of, number, r.raw(r.remaining()));
}

void Room::receive(const Address& from, std::span<const std::uint8_t> bytes) {
  const std::lock_guard held(lock_);
  if (!alive()) return;
  if (const std::optional<Address> seen = stunAnswer(bytes, stunId_)) return takeSeen(from, *seen);
  core::ByteReader r(bytes);
  if (r.u8() != kMarkFirst || r.u8() != kMarkSecond) return;
  const std::uint8_t protocol = r.u8();
  const auto kind = static_cast<Packet>(r.u8());
  const std::uint32_t key = r.u32(), name = r.u32();
  if (!r.ok() || !codeKnown_ || key != key_ || name == name_) return;
  if (protocol != kProtocol) {   // another version of the game, whose datagrams begin alike
    if (state_ == RoomState::Joining) return close(RoomNotice::OtherVersion);
    if (!maker_ || kind != Packet::Hello) return;
    notice_ = RoomNotice::OtherVersion;
    return sendOut(from, RoomNotice::OtherVersion);
  }
  take(kind, from, name, bytes.subspan(kHeadBytes));
}

// A guest asks to be let in (or asks again: the answer was lost).
void Room::welcome(const Address& from, std::uint32_t name) {
  int seat = peerOf(name);
  for (int free = 1; seat < 0 && free < kMostPlayers; ++free)   // (the seat of one who left the race that is on stays theirs until it ends)
    if (!hasSeat(present_, free) && !(raceOpenHeld() && hasSeat(race_.seats, free))) seat = free;
  if (seat < 0) return sendOut(from, RoomNotice::RoomFull);
  if (peer(seat).name != name) {
    peer(seat) = {.name = name, .address = from, .heardAt = now_, .cardsDue = true};
    seatOf(seat).card = {};
    changed(seat);
    present_ |= maskOf(seat);
    std::erase_if(knock_, [&](const Knocked& known) { return known.code.address.ip == from.ip; });
    notice_ = RoomNotice::None;
    if (state_ != RoomState::Connected) enter(RoomState::Connected);
  }
  core::ByteWriter w;
  w.u32(name);
  w.u8(static_cast<std::uint8_t>(seat));
  send(from, Packet::Welcome, w.bytes());
}

void Room::drop(int seat, RoomNotice why) {
  if (seat <= 0 || !hasSeat(present_, seat)) return;
  if (why == RoomNotice::OtherVersion || why == RoomNotice::RacesParted)
    for (int i = 0; i < kByes; ++i) sendOut(peer(seat).address, why);
  gone_[static_cast<std::size_t>(seat)] = {peer(seat).name, why};
  peer(seat) = {};
  present_ &= static_cast<SeatMask>(~maskOf(seat));
  lockstep_.cut(seat);
  notice_ = why;
  for (Peer& p : peers_) p.cardsDue = p.raceOwed = true;
  if (present_ == maskOf(0)) enter(RoomState::Waiting);
}

void Room::take(Packet kind, const Address& from, std::uint32_t name, std::span<const std::uint8_t> body) {
  if (kind == Packet::Hello) {
    if (maker_) welcome(from, name);   // (another guest's call to the whole home network comes to guests too)
    return;
  }
  if (kind == Packet::Knock) {   // the maker's firewall and router are open for us now, at the address the knock came from, whatever the code says
    if (state_ != RoomState::Joining) return;
    makerAt_ = from;
    return send(from, Packet::Hello);
  }
  core::ByteReader r(body);
  if (state_ == RoomState::Joining) {
    if (kind == Packet::Out) return close(static_cast<RoomNotice>(std::min<std::uint8_t>(r.u8(), static_cast<std::uint8_t>(RoomNotice::RacesParted))));
    if (kind != Packet::Welcome || r.u32() != name_) return;
    const int seat = r.u8();
    if (!r.ok() || seat <= 0 || seat >= kMostPlayers) return;
    std::swap(seatOf(seat), seatOf(0));   // this PC's own card
    mine_ = seat;
    present_ = maskOf(0) | maskOf(seat);
    peer(0) = {.name = name, .address = from, .heardAt = now_, .cardsDue = true};
    return enter(RoomState::Connected);
  }
  const int sender = peerOf(name);
  if (state_ != RoomState::Connected || sender < 0) {
    // One who was dropped and has not heard it.
    for (const auto& [dropped, why] : gone_)
      if (maker_ && kind != Packet::Bye && dropped == name) sendOut(from, why);
    return;
  }
  Peer& p = peer(sender);
  p.heardAt = now_;
  p.address = from;   // (a router may give the other a new port on the way)
  if (kind == Packet::Bye) return maker_ ? drop(sender, RoomNotice::OtherLeft) : close(RoomNotice::OtherLeft);
  if (kind == Packet::Out && !maker_) return close(static_cast<RoomNotice>(std::min<std::uint8_t>(r.u8(), static_cast<std::uint8_t>(RoomNotice::RacesParted))));
  if (kind == Packet::Cards) return takeCards(sender, body);
  if (kind != Packet::Race) return;
  bool fed = false;
  lockstep_.take(sender, body, &fed);
  p.raceOwed = p.raceOwed || fed;
  if (!maker_) return;
  for (int guest = 1; guest < kMostPlayers; ++guest)
    if (hasSeat(lockstep_.parted(), guest) && hasSeat(lockstep_.players(), guest)) drop(guest, RoomNotice::RacesParted);
  if (lockstep_.complete() == complete_) return;
  complete_ = lockstep_.complete();   // a tick has every controller now: on to the guests with it
  for (int guest = 1; guest < kMostPlayers; ++guest)
    if (hasSeat(present_, guest) && lockstep_.unsent(guest)) sendRace(guest);
}

// --- the thread's turn

void Room::report(const LinkReport& report) {
  const std::lock_guard held(lock_);
  report_ = report;
}

void Room::askStun() {
  if (now_ - stunAt_ < (seenAt_ ? kStunKeep : kStunEvery)) return;
  stunAt_ = now_;
  const std::vector<std::uint8_t> question = stunRequest(stunId_);
  if (link_ == nullptr) return;
  for (const Address& server : report_.stunServers) link_->send(server, question);
}

void Room::takeSeen(const Address& server, const Address& seen) {
  const auto at = std::find_if(seen_.begin(), seen_.end(), [&](const auto& s) { return s.first == server; });
  if (at != seen_.end()) at->second = seen;
  else if (std::find(report_.stunServers.begin(), report_.stunServers.end(), server) != report_.stunServers.end()) seen_.push_back({server, seen});
  else return;
  seenAt_ = seen_.front().second;
}

std::optional<Address> Room::opened() const {
  const bool reached = report_.mapped && !isPrivateIp(report_.mapped->ip) && (!seenAt_ || seenAt_->ip == report_.mapped->ip);
  return reached ? report_.mapped : std::nullopt;
}

bool Room::sameHome() const { return seenAt_ && report_.local && seenAt_->ip == code_.address.ip && isPrivateIp(report_.local->ip); }

// The maker's address, once all that is to be learnt of it has been, or enough has been waited for.
void Room::settleCode() {
  const bool late = now_ - since_ >= kOpeningLimit;
  if (!late && !(report_.mappingDone && seenAt_)) return;
  const std::optional<Address> at = opened() ? opened() : seenAt_ ? seenAt_ : report_.local;
  if (!at || !at->known()) return close(RoomNotice::NoNetwork);
  code_.address = *at;
  if (opened()) code_.draw |= kOpenedBit;
  key_ = roomKey(code_);
  codeKnown_ = true;
  enter(RoomState::Waiting);
}

// The guest's code: at home its address there (few routers lead their own outer address back in), else the port its router opened, else the one the servers see.
void Room::settleReply() {
  const Milliseconds asked = now_ - since_;
  if (!reply_.empty() || asked < kReplyAfter || (asked < kReplyLimit && !(report_.mappingDone && seenAt_))) return;
  const bool home = sameHome();
  const std::optional<Address> own = home ? report_.local : opened() ? opened() : seenAt_ ? seenAt_ : report_.local;
  if (own && own->known()) reply_ = codeText(RoomCode{*own, static_cast<std::uint8_t>((name_ >> 9 & (kOpenedBit - 1u)) | (!home && opened() ? kOpenedBit : 0u))});
}

void Room::ask() {
  if (makerAt_) send(*makerAt_, Packet::Hello);
  const bool whole = code_.opened() || isPrivateIp(code_.address.ip) || now_ - since_ < kAskFor;
  send(code_.address, Packet::Hello, {}, !whole);
  // The same home: a router may not lead its own address back in.
  std::vector<std::uint32_t> homes = report_.homes;
  homes.push_back(kBroadcastIp);
  for (const std::uint32_t ip : homes) {
    send({ip, kRoomPort}, Packet::Hello);
    if (code_.address.port != kRoomPort) send({ip, code_.address.port}, Packet::Hello);
  }
  // A firewall on this PC lets the maker's knock in only from an address that was written to, and the maker's here is not known: the network's are few. (A home's: the last number of the four.)
  if (whole || !sameHome()) return;
  for (std::uint32_t i = 0; i < kSweepStep; ++i) {
    swept_ = swept_ % (kSweepEnd - 1) + 1;
    const std::uint32_t ip = (report_.local->ip & ~0xFFu) | swept_;
    if (ip != report_.local->ip) send({ip, kRoomPort}, Packet::Hello);
  }
}

void Room::knock() {
  std::erase_if(knock_, [&](const Knocked& k) { return now_ - k.since >= kKnockLimit; });
  for (const Knocked& k : knock_)
    if (k.code.opened() || isPrivateIp(k.code.address.ip) || (now_ - k.since) % (kKnockFor + kKnockRest) < kKnockFor) send(k.code.address, Packet::Knock);
}

void Room::poll(Milliseconds now) {
  const std::lock_guard held(lock_);
  now_ = now;
  if (fresh_) {   // the link's clock may have run on since the last room
    fresh_ = false;
    since_ = now;
    stunAt_ = helloAt_ = now - kStunKeep;
  }
  if (!alive()) return;
  if (report_.failed) return close(RoomNotice::NoNetwork);
  if (maker_ || state_ != RoomState::Connected) askStun();   // (the maker's router is kept open for the next guest)
  if (state_ == RoomState::Opening) settleCode();
  if ((maker_ ? codeKnown_ : state_ == RoomState::Joining) && now_ - helloAt_ >= kHelloEvery) {
    helloAt_ = now_;
    if (maker_) knock();
    else ask();
  }
  if (state_ == RoomState::Joining) settleReply();
  if (state_ != RoomState::Connected) return;
  const Milliseconds raceEvery = maker_ && std::popcount(present_) > kFewGuests + 1 ? kRaceEveryOfMany : kRaceEvery;   // (with many guests each whole tick goes out at once anyway)
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    Peer& p = peer(seat);
    if (p.name == 0) continue;
    if (now_ - p.heardAt >= (maker_ && lockstep_.running() ? kRaceSilenceLimit : kSilenceLimit)) {
      if (!maker_) return close(RoomNotice::ConnectionLost);
      drop(seat, RoomNotice::ConnectionLost);
      continue;
    }
    if (now_ - p.cardsAt >= (p.cardsDue ? kRaceEvery : kCardsEvery)) sendCards(seat);
    if ((lockstep_.unsent(seat) || p.raceOwed) && now_ - p.raceAt >= raceEvery) sendRace(seat);
  }
}

}  // namespace kamata::online
