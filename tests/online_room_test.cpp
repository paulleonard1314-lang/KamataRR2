// The online room (src/online): the code, the server's answer, two rooms that find each other over a network that loses, delays and turns round datagrams, and routers that let in only who was written to; the cards and the lockstep.
#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "online/room.h"

int g_failures = 0;

using namespace kamata::online;

namespace {

// A network of a clock, routers and rooms. Each PC sits behind a router that gives its socket one outer address; a strict router lets a datagram in only from an address its PC has written to.
class Net {
 public:
  struct Pc final : Link {
    Net* net = nullptr;
    Room room;
    Address inner, outer;
    bool strict = false, open_ = false;
    std::vector<Address> wroteTo;
    void open(bool) override { open_ = true; }
    void close() override { open_ = false; }
    void send(const Address& to, std::span<const std::uint8_t> bytes) override { net->post(*this, to, bytes); }
    void sendNear(const Address& to, std::span<const std::uint8_t>) override { wrote(to); }
    void wrote(const Address& to) {
      if (std::find(wroteTo.begin(), wroteTo.end(), to) == wroteTo.end()) wroteTo.push_back(to);
    }
  };
  struct Mail {
    std::int64_t due;
    Address from;
    Pc* to;
    std::vector<std::uint8_t> bytes;
  };

  Net(int loss, int latency, int spread) : loss_(loss), latency_(latency), spread_(spread) {}

  void add(Pc& pc) {
    pc.net = this;
    pc.room.useLink(&pc);
    pcs_.push_back(&pc);
  }
  void post(Pc& from, const Address& to, std::span<const std::uint8_t> bytes) {
    ++sent;
    if (std::find(from.wroteTo.begin(), from.wroteTo.end(), to) == from.wroteTo.end()) from.wroteTo.push_back(to);
    for (Pc* pc : pcs_)
      if (pc != &from && pc->outer == to && static_cast<int>(random_() % 100) >= loss_) mail_.push_back({now + latency_ + static_cast<int>(random_() % static_cast<unsigned>(spread_ + 1)), from.outer, pc, {bytes.begin(), bytes.end()}});
  }
  void step() {
    now += 5;
    for (std::size_t i = 0; i < mail_.size();) {
      if (mail_[i].due > now) {
        ++i;
        continue;
      }
      const Mail m = std::move(mail_[i]);
      mail_.erase(mail_.begin() + static_cast<std::ptrdiff_t>(i));
      const bool allowed = !m.to->strict || std::find(m.to->wroteTo.begin(), m.to->wroteTo.end(), m.from) != m.to->wroteTo.end();
      if (m.to->open_ && allowed && !cut) m.to->room.receive(m.from, m.bytes);
    }
    for (Pc* pc : pcs_)
      if (pc->open_) {
        pc->room.report({.local = pc->inner, .stunServers = {}, .mapped = pc->strict ? std::nullopt : std::optional<Address>(pc->outer), .homes = {}, .mappingDone = true, .failed = false, .walled = false});
        pc->room.poll(now);
      }
  }
  void run(std::int64_t ms) {
    for (const std::int64_t end = now + ms; now < end;) step();
  }

  std::int64_t now = 1000000;
  std::uint64_t sent = 0;
  bool cut = false;

 private:
  int loss_, latency_, spread_;
  std::mt19937 random_{7};
  std::vector<Pc*> pcs_;
  std::vector<Mail> mail_;
};

void codes() {
  std::mt19937_64 random(3);
  for (int i = 0; i < 2000; ++i) {
    const RoomCode code{{static_cast<std::uint32_t>(random()) | 1u, static_cast<std::uint16_t>(random() | 1)}, static_cast<std::uint8_t>(random() & 63)};
    const std::string text = codeText(code);
    CHECK(text.size() == 14 && text[4] == '-' && text[9] == '-');
    CHECK(readCode(text) == code);
    std::string low;
    for (const char c : text) low += c == '-' ? ' ' : c == '0' ? 'o' : c == '1' ? 'l' : static_cast<char>(c >= 'A' ? c + 32 : c);
    CHECK(readCode(low) == code);
  }
  // One wrong letter is caught by the check in all but about one of 64.
  int passed = 0, tried = 0;
  for (int i = 0; i < 500; ++i) {
    std::string text = codeText(RoomCode{{0xC0000201u + static_cast<std::uint32_t>(i), 47905}, 9});
    for (std::size_t at = 0; at < text.size(); ++at) {
      if (text[at] == '-') continue;
      std::string wrong = text;
      wrong[at] = kCodeAlphabet[(kCodeAlphabet.find(wrong[at]) + 1 + random() % 31) % 32];
      ++tried;
      passed += readCode(wrong).has_value() ? 1 : 0;
    }
  }
  CHECK(passed * 30 < tried);
  CHECK(!readCode("") && !readCode("7K2M-Q04T") && !readCode("7K2M-Q04T-9XW!"));
  CHECK(isPrivateIp(0x0A000001) && isPrivateIp(0xC0A80101) && isPrivateIp(0x64400001) && isPrivateIp(0xAC1F0001) && !isPrivateIp(0xAC200001) && !isPrivateIp(0x08080808));
}

void stun() {
  StunId id{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  const auto question = stunRequest(id);
  CHECK(question.size() == 20 && question[1] == 1);
  std::vector<std::uint8_t> answer = question;
  answer[0] = 1;
  answer[3] = 12;
  // 192.0.2.1:32853, as RFC 5769 has it hidden
  for (const int b : {0x00, 0x20, 0x00, 0x08, 0x00, 0x01, 0xA1, 0x47, 0xE1, 0x12, 0xA6, 0x43}) answer.push_back(static_cast<std::uint8_t>(b));
  const auto seen = stunAnswer(answer, id);
  CHECK(seen && seen->ip == 0xC0000201u && seen->port == 32853);
  id[0] = 9;
  CHECK(!stunAnswer(answer, id));
  for (std::size_t n = 0; n < answer.size(); ++n) (void)stunAnswer(std::span(answer).first(n), StunId{});
}

Sample sampleOf(std::uint32_t tick, int player) {
  Sample s{};
  s[0] = static_cast<std::uint8_t>(tick);
  s[1] = static_cast<std::uint8_t>(tick >> 8);
  s[2] = static_cast<std::uint8_t>(player + 1);
  return s;
}

// Runs a race of `ticks` on both PCs, a tick each 15 ms when its samples are there; true when both ran every tick over the same samples. `partAt`: the tick from which the second's race is another.
bool race(Net& net, Net::Pc& a, Net::Pc& b, std::uint16_t number, std::uint32_t ticks, std::uint32_t delay, std::uint32_t* stalls, std::uint32_t partAt = ~0u) {
  Net::Pc* pcs[2] = {&a, &b};
  std::uint32_t at[2] = {0, 0};
  std::vector<SamplePair> ran[2];
  a.room.beginRace(number, delay, Sample{});
  net.run(40);   // the second is slower to load
  b.room.beginRace(number, delay, Sample{});
  for (int turn = 0; turn < 40000 && (at[0] < ticks || at[1] < ticks); ++turn) {
    for (int p = 0; p < 2; ++p) {
      if (at[p] >= ticks) continue;
      pcs[p]->room.offer(at[p], sampleOf(at[p] + delay, p));
      const auto pair = pcs[p]->room.samples(at[p]);
      if (!pair) {
        if (stalls != nullptr) ++*stalls;
        continue;
      }
      ran[p].push_back(*pair);
      ++at[p];
      if (at[p] % kHashEvery == 0) pcs[p]->room.raceWas(at[p], at[p] * 31 + (p == 1 && at[p] >= partAt ? 1 : 0));
    }
    net.run(15);
  }
  if (at[0] != ticks || at[1] != ticks || ran[0] != ran[1]) return false;
  for (std::uint32_t t = delay; t < ticks; ++t)
    if (ran[0][t][0] != sampleOf(t, 0) || ran[0][t][1] != sampleOf(t, 1)) return false;
  return true;
}

void place(Net::Pc& a, Net::Pc& b, bool strict) {
  a.inner = {0xC0A80002, 47905};
  b.inner = {0xC0A80102, 47905};
  a.outer = {0xCB007101, 50001};
  b.outer = {0xCB007202, 50002};
  a.strict = b.strict = strict;
}

void openRouters() {
  Net net(15, 40, 30);
  Net::Pc a, b, c;
  place(a, b, false);
  c.outer = {0xCB007303, 50003};
  net.add(a);
  net.add(b);
  net.add(c);
  a.room.make(11);
  CHECK(a.room.state() == RoomState::Opening && a.room.code().empty());
  net.run(5200);
  CHECK(a.room.state() == RoomState::Waiting);
  const std::string code = a.room.code();
  CHECK(readCode(code) && readCode(code)->address == a.outer);
  PlayerCard card;
  card.name = "TEAM B";
  card.car = "FIERA";
  card.entry.assign(300, 7);
  b.room.show(card);
  CHECK(!b.room.join("AAAA", 5));
  CHECK(b.room.join(code, 5));
  net.run(3000);
  CHECK(a.room.state() == RoomState::Connected && b.room.state() == RoomState::Connected);
  CHECK(a.room.player() == 0 && b.room.player() == 1);
  CHECK(a.room.other() && a.room.other()->name == "TEAM B" && a.room.other()->entry.empty());   // (a room begins with no race's words)
  CHECK(c.room.join(code, 6));
  net.run(2000);
  CHECK(c.room.state() == RoomState::Closed && c.room.notice() == RoomNotice::RoomFull);
  CHECK(a.room.state() == RoomState::Connected);

  RaceCard chosen;
  chosen.course = 17;
  chosen.kind = MatchKind::Coop;
  for (int laps = 1; laps < 40; ++laps) {
    chosen.laps = laps;
    a.room.setRace(chosen);
    net.run(20);
  }
  card.ready = true;
  b.room.show(card);
  net.run(1500);
  CHECK(b.room.race() == chosen && a.room.other()->ready && a.room.other()->entry.size() == 300);
  CHECK(80 <= a.room.roundTrip() && a.room.roundTrip() <= 150);
  const std::uint8_t delay = a.room.delayFor();
  CHECK(4 <= delay && delay <= 9);

  std::uint32_t stalls = 0;
  CHECK(race(net, a, b, 1, 3000, delay, &stalls));
  CHECK(!a.room.parted() && !b.room.parted());
  CHECK(race(net, a, b, 2, 600, delay, nullptr));
  net.run(500);
  const std::uint64_t before = net.sent;
  net.run(1000);
  CHECK(net.sent - before < 40);   // no race left to mend: the cards only
  CHECK(race(net, a, b, 3, 600, delay, nullptr, 300));
  CHECK(a.room.parted() && b.room.parted());

  b.room.leave();
  net.run(500);
  CHECK(a.room.state() == RoomState::Closed && a.room.notice() == RoomNotice::OtherLeft);
  CHECK(!a.room.other());
}

void strictRouters() {
  Net net(5, 30, 10);
  Net::Pc a, b;
  place(a, b, true);
  net.add(a);
  net.add(b);
  // No server to ask here: each learns its outer address as if told (the inner one stands for it).
  a.inner = a.outer;
  b.inner = b.outer;
  a.room.make(11);
  net.run(5200);
  CHECK(b.room.join(a.room.code(), 5));
  net.run(5000);
  CHECK(b.room.state() == RoomState::Joining && b.room.replyCode().empty());
  net.run(2000);
  CHECK(b.room.state() == RoomState::Joining && a.room.state() == RoomState::Waiting);
  const std::string reply = b.room.replyCode();
  CHECK(!reply.empty());
  CHECK(!a.room.reply("7K2M"));
  CHECK(a.room.reply(reply));
  net.run(1500);
  CHECK(a.room.state() == RoomState::Connected && b.room.state() == RoomState::Connected);
  net.cut = true;
  net.run(11000);
  CHECK(a.room.notice() == RoomNotice::ConnectionLost && b.room.notice() == RoomNotice::ConnectionLost);
  // A new room after the lost one begins with a clock of its own.
  net.cut = false;
  a.room.leave();
  net.run(60000);
  a.room.make(12);
  net.run(100);
  CHECK(a.room.state() == RoomState::Opening);
}

// One room and what it sends, with a hand in the place of the network: what the servers, the router and the other PC say.
struct Wire final : Link {
  struct Sent {
    Address to;
    std::vector<std::uint8_t> bytes;
    bool whole;
  };
  Room room;
  std::vector<Sent> sent;
  std::int64_t now = 1000;
  Wire() { room.useLink(this); }
  void open(bool) override {}
  void close() override {}
  void send(const Address& to, std::span<const std::uint8_t> bytes) override { sent.push_back({to, {bytes.begin(), bytes.end()}, true}); }
  void sendNear(const Address& to, std::span<const std::uint8_t> bytes) override { sent.push_back({to, {bytes.begin(), bytes.end()}, false}); }
  void run(std::int64_t ms) {
    for (const std::int64_t end = now + ms; now < end; now += 10) room.poll(now);
  }
  // The answer of `server` to the last question sent to it.
  void seenAt(const Address& server, const Address& seen) {
    for (std::size_t i = sent.size(); i-- > 0;) {
      if (sent[i].to != server) continue;
      std::vector<std::uint8_t> answer = sent[i].bytes;
      answer[0] = 1;
      answer[3] = 12;
      const std::uint32_t port = seen.port;
      for (const std::uint32_t b : {0u, 1u, 0u, 8u, 0u, 1u, port >> 8, port & 255, seen.ip >> 24, seen.ip >> 16 & 255, seen.ip >> 8 & 255, seen.ip & 255}) answer.push_back(static_cast<std::uint8_t>(b));
      return room.receive(server, answer);
    }
    CHECK(false);
  }
  std::size_t count(const Address& to, bool whole) const {
    return static_cast<std::size_t>(std::count_if(sent.begin(), sent.end(), [&](const Sent& s) { return s.to == to && s.whole == whole; }));
  }
};

constexpr Address kServerA{0x09090101, 19302}, kServerB{0x09090202, 3478}, kMakers{0xCB007102, 47905}, kGuests{0xC6336402, 47905};

LinkReport reportOf(const Address& local, std::optional<Address> mapped = {}) {
  return {.local = local, .stunServers = {kServerA, kServerB}, .mapped = mapped, .homes = {0xC0A801FF}, .mappingDone = true, .failed = false, .walled = false};
}

// Which code each shows, and how a guest writes to the maker, by what lies between them.
void ways() {
  constexpr Address kGuestAtHome{0xC0A8010B, 47905}, kMakerAtHome{0xC0A8010A, 47905}, kOther{0xCB007102, 5000};
  {   // the maker's router opened the port: the code says so, and the guest goes on asking there
    Wire maker, guest;
    maker.room.make(77);
    maker.room.report(reportOf(kMakerAtHome, kMakers));
    maker.run(50);
    maker.seenAt(kServerA, kMakers);
    maker.run(50);
    CHECK(readCode(maker.room.code())->opened() && readCode(maker.room.code())->address == kMakers && maker.room.path().opened);
    CHECK(guest.room.join(maker.room.code(), 5));
    guest.room.report(reportOf({0xC0A80714, 47905}));
    guest.run(9000);
    CHECK(guest.count(kMakers, false) == 0 && guest.count(kMakers, true) > 30 && guest.count({0xC0A801FF, kRoomPort}, true) > 30);
  }
  const std::string code = codeText(RoomCode{kMakers, 3});
  {   // it did not: the guest stops before the maker's router, shows its code, which then stays, and answers a knock from any address
    Wire guest;
    CHECK(guest.room.join(code, 5));
    guest.room.report(reportOf({0xC0A80714, 47905}));
    guest.run(100);
    guest.seenAt(kServerA, kGuests);
    CHECK(!guest.room.path().strict);
    guest.seenAt(kServerB, {kGuests.ip, 5000});
    CHECK(guest.room.path().strict && guest.room.replyCode().empty());
    guest.run(3000);
    const std::string shown = guest.room.replyCode();
    CHECK(readCode(shown)->address == kGuests && !readCode(shown)->opened());
    const std::size_t asked = guest.count(kMakers, true);
    guest.room.report(reportOf({0xC0A80714, 47905}, Address{kGuests.ip, 30000}));
    guest.run(6000);
    CHECK(guest.count(kMakers, true) == asked && guest.count(kMakers, false) > 20 && guest.room.replyCode() == shown);
    CHECK(guest.count({0xC0A80701, kRoomPort}, true) == 0);   // (its home is not the maker's)
    // The knock: a hello of the maker's kind, made from the guest's own.
    std::vector<std::uint8_t> knock;
    for (const Wire::Sent& s : guest.sent)
      if (s.to == kMakers) knock = s.bytes;
    knock[3] = 7;
    knock[8] ^= 0x55;
    guest.room.receive(kOther, knock);
    CHECK(guest.count(kOther, true) == 1);
    guest.run(1000);
    CHECK(guest.count(kOther, true) > 3 && guest.room.state() == RoomState::Joining);
    // Another version of the game answers: the player is told.
    knock[2] ^= 0x40;
    guest.room.receive(kOther, knock);
    CHECK(guest.room.state() == RoomState::Closed && guest.room.notice() == RoomNotice::OtherVersion);
  }
  {   // the guest's own router opened a port: its code leads there
    Wire guest;
    CHECK(guest.room.join(code, 5));
    guest.room.report(reportOf({0xC0A80714, 47905}, Address{kGuests.ip, 30000}));
    guest.run(100);
    guest.seenAt(kServerA, kGuests);
    guest.run(3000);
    CHECK((readCode(guest.room.replyCode())->address == Address{kGuests.ip, 30000}) && readCode(guest.room.replyCode())->opened());
  }
  {   // both in one home: the code is of the home, and the whole of it is asked
    Wire guest;
    CHECK(guest.room.join(code, 5));
    guest.room.report(reportOf(kGuestAtHome));
    guest.run(100);
    guest.seenAt(kServerA, {kMakers.ip, 41000});
    guest.run(8000);
    CHECK(readCode(guest.room.replyCode())->address == kGuestAtHome && guest.count(kMakerAtHome, true) > 0 && guest.count(kGuestAtHome, true) == 0);
  }
  {   // the maker knocks for a while and rests, but not at home; a guest of another version is told of on both sides
    Wire maker;
    maker.room.make(77);
    maker.room.report(reportOf(kMakerAtHome));
    maker.run(50);
    maker.seenAt(kServerA, kMakers);
    maker.run(50);
    CHECK(!readCode(maker.room.code())->opened() && !maker.room.knocking());
    CHECK(maker.room.reply(codeText(RoomCode{kGuests, 1})) && maker.room.reply(codeText(RoomCode{kGuestAtHome, 1})) && maker.room.knocking());
    maker.run(30000);
    CHECK(maker.count(kGuests, true) >= 18 && maker.count(kGuests, true) <= 22 && maker.count(kGuestAtHome, true) > 100);
    maker.run(10000);
    CHECK(maker.count(kGuests, true) > 30);
    std::vector<std::uint8_t> hello;
    for (const Wire::Sent& s : maker.sent)
      if (s.to == kGuests) hello = s.bytes;
    hello[2] = 1;
    hello[3] = 1;
    hello[8] ^= 0x55;
    maker.room.receive(kGuests, hello);
    CHECK(maker.room.notice() == RoomNotice::OtherVersion && maker.room.state() == RoomState::Waiting && maker.sent.back().bytes[3] == 6);
    maker.run(300000);
    CHECK(!maker.room.knocking());
  }
}

void damaged() {
  Net net(0, 1, 0);
  Net::Pc a;
  place(a, a, false);
  net.add(a);
  a.room.make(1);
  net.run(5200);
  std::mt19937 random(5);
  for (int i = 0; i < 20000; ++i) {
    std::vector<std::uint8_t> bytes(random() % 200);
    for (auto& b : bytes) b = static_cast<std::uint8_t>(random());
    if (bytes.size() > 4) {
      bytes[0] = 'R';
      bytes[1] = '5';
      bytes[2] = 1;
      bytes[3] = static_cast<std::uint8_t>(random() % 8);
    }
    a.room.receive({5, 5}, bytes);
    (void)decodeCards(bytes);
    Lockstep l;
    l.begin(1, 3, Sample{}, 0);
    (void)l.take(bytes);
  }
  CHECK(a.room.state() == RoomState::Waiting);
  Cards cards;
  cards.player.name = "A";
  cards.player.lookBackCar = true;
  cards.race = RaceCard{};
  cards.race->laps = 7;
  const auto bytes = encodeCards(cards);
  CHECK(decodeCards(bytes) == cards && bytes.size() < kMostCardBytes);
  for (std::size_t n = 0; n < bytes.size(); ++n) CHECK(!decodeCards(std::span(bytes).first(n)));
}

}  // namespace

int main() {
  codes();
  stun();
  openRouters();
  strictRouters();
  ways();
  damaged();
  if (g_failures == 0) std::printf("online room: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
