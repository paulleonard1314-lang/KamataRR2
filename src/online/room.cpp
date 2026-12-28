#include "online/room.h"

#include <algorithm>
#include <random>

#include "core/byte_io.h"

namespace kamata::online {

namespace {

constexpr std::uint8_t kMarkFirst = 'R', kMarkSecond = '5', kProtocol = 4;
constexpr std::size_t kHeadBytes = 12;
constexpr Milliseconds kHelloEvery = 250, kStunEvery = 500, kStunKeep = 20000, kCardsEvery = 100, kRaceEvery = 15;
constexpr Milliseconds kSilenceLimit = 10000;
constexpr Milliseconds kOpeningLimit = 5000, kReplyAfter = 3000, kReplyLimit = 6000;   // (the last two: a guest's code is shown once its address is known, or then)
constexpr Milliseconds kAskFor = 2000;                        // a guest writes to a port that no router is known to have opened, and then only as far as its own
constexpr Milliseconds kKnockFor = 5000, kKnockRest = 32000, kKnockLimit = 300000;   // the rest: longer than the half minute for which a router remembers whom it refused
constexpr std::uint32_t kSweepStep = 16, kSweepEnd = 255;     // addresses of the home network a turn
constexpr int kByes = 4;
constexpr std::int32_t kTickThousandths = 16683;   // a tick, in microseconds
constexpr std::int32_t kLeastDelay = 2, kMostDelay = 15, kSpareTicks = 2;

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
  const Cards kept = mine_;
  maker_ = state == RoomState::Opening;
  notice_ = RoomNotice::None;
  codeKnown_ = !maker_;
  name_ = draw * 0x9E3779B1u | 1u;
  otherName_ = 0;
  report_ = {};
  seenAt_.reset();
  seen_.clear();
  knock_.clear();
  makerAt_.reset();
  reply_.clear();
  swept_ = 0;
  peer_ = {};
  for (std::size_t i = 0; i < stunId_.size(); ++i) stunId_[i] = static_cast<std::uint8_t>((name_ >> (8 * (i % 4))) + 37 * i);
  fresh_ = true;
  mine_ = kept;
  mine_.player.ready = false;
  mine_.player.loaded = mine_.player.left = mine_.player.entryRace = 0;
  mine_.player.entry.clear();
  if (maker_) {
    if (!mine_.race) mine_.race = RaceCard{};
    mine_.race->race = 0;
  } else {
    mine_.race.reset();
  }
  theirs_ = {};
  theirsKnown_ = false;
  result_ = {};
  mineNumber_ = 1;
  mineTaken_ = theirsNumber_ = 0;
  echo_ = 0;
  roundTrip_ = jitter_ = 0;
  roundTripKnown_ = false;
  lockstep_ = {};
  linkOpen_ = true;
  enter(state);
}

void Room::enter(RoomState state) {
  state_ = state;
  since_ = heardAt_ = now_;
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
      for (int i = 0; i < kByes; ++i) send(peer_, Packet::Bye);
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
  return roundTrip_;
}

PlayerCard Room::mine() const {
  const std::lock_guard held(lock_);
  return mine_.player;
}

void Room::show(const PlayerCard& card) {
  const std::lock_guard held(lock_);
  if (mine_.player == card) return;
  mine_.player = card;
  ++mineNumber_;
  cardsAt_ = now_ - kCardsEvery;
}

std::optional<PlayerCard> Room::other() const {
  const std::lock_guard held(lock_);
  if (state_ != RoomState::Connected || !theirsKnown_) return std::nullopt;
  return theirs_.player;
}

RaceCard Room::race() const {
  const std::lock_guard held(lock_);
  const std::optional<RaceCard>& card = maker_ ? mine_.race : theirs_.race;
  return card.value_or(RaceCard{});
}

void Room::setRace(const RaceCard& race) {
  const std::lock_guard held(lock_);
  if (alive() && !maker_) return;
  if (mine_.race == race) return;
  mine_.race = race;
  ++mineNumber_;
  cardsAt_ = now_ - kCardsEvery;
}

std::uint8_t Room::delayFor() const {
  const std::lock_guard held(lock_);
  const std::int32_t oneWay = (roundTrip_ / 2 + 2 * jitter_) * 1000;
  return static_cast<std::uint8_t>(std::clamp((oneWay + kTickThousandths - 1) / kTickThousandths + kSpareTicks, kLeastDelay, kMostDelay));
}

// --- the race

void Room::beginRace(std::uint16_t race, std::uint32_t delay, const Sample& idle) {
  const std::lock_guard held(lock_);
  lockstep_.begin(race, delay, idle, maker_ ? 0 : 1);
}

void Room::offer(std::uint32_t tick, const Sample& sample) {
  const std::lock_guard held(lock_);
  if (lockstep_.offer(tick, sample) && state_ == RoomState::Connected) sendRace();
}

std::optional<SamplePair> Room::samples(std::uint32_t tick) {
  const std::lock_guard held(lock_);
  return lockstep_.samples(tick);
}

void Room::raceWas(std::uint32_t tick, std::uint32_t hash) {
  const std::lock_guard held(lock_);
  lockstep_.raceWas(tick, hash);
}

bool Room::parted() const {
  const std::lock_guard held(lock_);
  return lockstep_.parted();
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

void Room::sendCards() {
  cardsAt_ = now_;
  core::ByteWriter w;
  w.u32(static_cast<std::uint32_t>(now_) | 1u);
  w.u32(echo_);
  w.u16(static_cast<std::uint16_t>(std::clamp<Milliseconds>(now_ - echoAt_, 0, 0xFFFF)));
  w.u16(mineNumber_);
  w.u16(theirsNumber_);
  if (mineTaken_ != mineNumber_) w.raw(encodeCards(mine_));
  send(peer_, Packet::Cards, w.bytes());
}

void Room::sendRace() {
  raceAt_ = now_;
  raceOwed_ = false;
  send(peer_, Packet::Race, lockstep_.packet());
}

void Room::connect(const Address& peer) {
  peer_ = peer;
  knock_.clear();
  notice_ = RoomNotice::None;
  enter(RoomState::Connected);
  cardsAt_ = now_ - kCardsEvery;
}

void Room::takeCards(std::span<const std::uint8_t> body) {
  core::ByteReader r(body);
  const std::uint32_t stamp = r.u32(), echo = r.u32();
  const std::int32_t held = r.u16();
  const std::uint16_t number = r.u16(), taken = r.u16();
  if (!r.ok()) return;
  if (r.remaining() != 0 && number != theirsNumber_) {
    const std::optional<Cards> cards = decodeCards(r.raw(r.remaining()));
    // (a datagram that was overtaken holds an older card: the numbers go round, so the nearer way tells)
    if (cards && (!theirsKnown_ || static_cast<std::int16_t>(number - theirsNumber_) > 0)) {
      theirs_ = *cards;
      theirsNumber_ = number;
      theirsKnown_ = true;
    }
  }
  if (taken == mineNumber_) mineTaken_ = taken;
  echo_ = stamp;
  echoAt_ = now_;
  if (echo == 0) return;
  const std::int32_t trip = std::max(0, static_cast<std::int32_t>(static_cast<std::uint32_t>(now_) - echo) - held);
  if (!roundTripKnown_) roundTrip_ = trip;
  roundTripKnown_ = true;
  jitter_ = (jitter_ * 7 + std::abs(trip - roundTrip_) + 4) / 8;
  roundTrip_ = (roundTrip_ * 7 + trip + 4) / 8;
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
    if (state_ != RoomState::Waiting || kind != Packet::Hello) return;
    notice_ = RoomNotice::OtherVersion;
    return send(from, Packet::Full);   // (a guest of this version or a later one goes by the version alone)
  }
  take(kind, from, name, bytes.subspan(kHeadBytes));
}

void Room::take(Packet kind, const Address& from, std::uint32_t name, std::span<const std::uint8_t> body) {
  if (kind == Packet::Hello) {
    if (!maker_) return;   // (another guest's call to the whole home network comes to guests too)
    if (state_ == RoomState::Connected && name != otherName_) return send(from, Packet::Full);
    if (state_ != RoomState::Connected) {
      otherName_ = name;
      connect(from);
    }
    core::ByteWriter w;
    w.u32(name);
    return send(from, Packet::Welcome, w.bytes());
  }
  if (kind == Packet::Knock) {   // the maker's firewall and router are open for us now, at the address the knock came from, whatever the code says
    if (state_ != RoomState::Joining) return;
    makerAt_ = from;
    return send(from, Packet::Hello);
  }
  if (state_ == RoomState::Joining) {
    core::ByteReader r(body);
    if (kind == Packet::Full) return close(RoomNotice::RoomFull);
    if (kind != Packet::Welcome || r.u32() != name_) return;
    otherName_ = name;
    return connect(from);
  }
  if (state_ != RoomState::Connected || name != otherName_) return;
  heardAt_ = now_;
  peer_ = from;   // (a router may give the other a new port on the way)
  if (kind == Packet::Bye) return close(RoomNotice::OtherLeft);
  if (kind == Packet::Cards) return takeCards(body);
  if (kind == Packet::Race) {
    lockstep_.take(body);
    raceOwed_ = true;
  }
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
    since_ = heardAt_ = now;
    stunAt_ = helloAt_ = cardsAt_ = raceAt_ = now - kStunKeep;
  }
  if (!alive()) return;
  if (report_.failed) return close(RoomNotice::NoNetwork);
  if (state_ != RoomState::Connected) askStun();
  if (state_ == RoomState::Opening) settleCode();
  if ((state_ == RoomState::Waiting || state_ == RoomState::Joining) && now_ - helloAt_ >= kHelloEvery) {
    helloAt_ = now_;
    if (state_ == RoomState::Waiting) knock();
    else ask();
  }
  if (state_ == RoomState::Joining) settleReply();
  if (state_ != RoomState::Connected) return;
  if (now_ - heardAt_ >= kSilenceLimit) return close(RoomNotice::ConnectionLost);
  if (now_ - cardsAt_ >= kCardsEvery) sendCards();
  if ((lockstep_.unsent() || raceOwed_) && now_ - raceAt_ >= kRaceEvery) sendRace();
}

}  // namespace kamata::online
