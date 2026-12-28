// The online room (src/online): the code, the server's answer, rooms of two to eight PCs that find each other over a network that loses, delays and turns round datagrams, and routers that let in only who was written to; the cards and the lockstep.
#include <algorithm>
#include <cstdint>
#include <memory>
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
  void post(Pc& from, const Address& to, std::span<const std::uint8_t> what) {
    ++sent;
    bytes += what.size() + 28;   // (and the datagram's own head)
    widest = std::max(widest, what.size());
    if (&from == pcs_[0]) makers += what.size() + 28;
    from.wrote(to);
    for (Pc* pc : pcs_)
      if (pc != &from && pc->outer == to && static_cast<int>(random_() % 100) >= loss_) mail_.push_back({now + latency_ + static_cast<int>(random_() % static_cast<unsigned>(spread_ + 1)), from.outer, pc, {what.begin(), what.end()}});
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
  std::uint64_t sent = 0, bytes = 0, makers = 0;   // (`makers`: the first PC's bytes)
  std::size_t widest = 0;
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
  for (std::size_t i = 4; i < 8; ++i) s[i] = static_cast<std::uint8_t>(tick * i + static_cast<std::uint32_t>(player));   // two sticks that never rest
  return s;
}

bool same(const TickSamples& a, const TickSamples& b) { return a.gone == b.gone && a.samples == b.samples; }

struct RaceRun {
  std::vector<std::vector<TickSamples>> ran;   // of each PC, by tick
  std::uint32_t stalls = 0;
  std::uint32_t longestWait = 0;               // milliseconds without a tick at the first PC
  bool whole = false;                          // every PC that stayed ran every tick
};
struct Leaver {
  int pc = -1;
  std::uint32_t tick = 0;
  enum class How { Retires, Leaves, Vanishes } how = How::Retires;
};

// The maker starts a race and every PC runs `ticks` of it, a tick each 15 ms when its samples are there. `odd`: the PC whose race is another from the tick `oddFrom` on.
RaceRun race(Net& net, const std::vector<Net::Pc*>& pcs, std::uint32_t ticks, Leaver leaver = {}, int odd = -1, std::uint32_t oddFrom = 0) {
  RaceRun out;
  const Sample idle{9};
  std::vector<std::uint32_t> at(pcs.size(), 0);
  std::vector<bool> through(pcs.size(), false);
  out.ran.resize(pcs.size());
  Net::Pc& maker = *pcs[0];
  maker.room.startRace(maker.room.race());
  const std::uint16_t number = maker.room.race().race;
  std::uint32_t waited = 0;
  for (int turn = 0; turn < 60000; ++turn) {
    bool all = true;
    for (std::size_t p = 0; p < pcs.size(); ++p) {
      Room& room = pcs[p]->room;
      if (through[p]) continue;
      if (at[p] >= ticks) {
        PlayerCard card = room.mine();
        card.left = number;
        room.show(card);
        room.endRace();
        through[p] = true;
        continue;
      }
      all = false;
      if (turn < 3 * static_cast<int>(p) || room.race().race != number) continue;   // some are slower to load
      if (leaver.pc == static_cast<int>(p) && at[p] == leaver.tick) {
        through[p] = true;
        if (leaver.how == Leaver::How::Vanishes) pcs[p]->open_ = false;
        else if (leaver.how == Leaver::How::Leaves) room.leave();
        else {
          PlayerCard card = room.mine();
          card.left = number;
          room.show(card);
          room.endRace();
        }
        continue;
      }
      room.offer(at[p], sampleOf(at[p] + room.race().delay, static_cast<int>(p)));
      const auto samples = room.samples(at[p], idle);
      if (p == 0) out.longestWait = std::max(out.longestWait, waited = samples ? 0 : waited + 15);
      if (!samples) {
        ++out.stalls;
        if (room.state() != RoomState::Connected && room.state() != RoomState::Waiting) through[p] = true;
        continue;
      }
      out.ran[p].push_back(*samples);
      ++at[p];
      if (at[p] % kHashEvery == 0) room.raceWas(at[p], at[p] * 31 + (static_cast<int>(p) == odd && at[p] >= oddFrom ? 1 : 0));
    }
    if (all && std::all_of(through.begin(), through.end(), [](bool t) { return t; })) break;
    net.run(15);
  }
  out.whole = true;
  for (std::size_t p = 0; p < pcs.size(); ++p)
    if (static_cast<int>(p) != leaver.pc && static_cast<int>(p) != odd && at[p] != ticks) out.whole = false;
  return out;
}

// Whether the PCs ran the race over the same samples, and those the ones each player gave; a leaver's until one tick, which no PC takes for another.
bool alike(const RaceRun& run, std::uint32_t delay, int leaver = -1) {
  const std::vector<TickSamples>& first = run.ran[0];
  for (std::size_t p = 0; p < run.ran.size(); ++p)
    for (std::size_t t = 0; t < std::min(first.size(), run.ran[p].size()); ++t)
      if (!same(run.ran[p][t], first[t])) return false;
  bool gone = false;
  for (std::uint32_t t = delay; t < first.size(); ++t)
    for (std::size_t p = 0; p < run.ran.size(); ++p) {
      const bool away = hasSeat(first[t].gone, static_cast<int>(p));
      if (static_cast<int>(p) == leaver) {
        if (gone && !away) return false;
        gone = away;
      } else if (away) {
        return false;
      }
      if (!away && first[t].samples[p] != sampleOf(t, static_cast<int>(p))) return false;
    }
  return leaver < 0 || gone;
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
  Net::Pc a, b;
  place(a, b, false);
  net.add(a);
  net.add(b);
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
  CHECK(a.room.seat() == 0 && b.room.seat() == 1 && a.room.present() == 3 && b.room.present() == 3);
  CHECK(a.room.card(1) && a.room.card(1)->name == "TEAM B" && a.room.card(1)->entry.empty());   // (a room begins with no race's words)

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
  CHECK(b.room.race() == chosen && a.room.card(1)->ready && a.room.card(1)->entry.size() == 300);
  CHECK(80 <= a.room.roundTrip() && a.room.roundTrip() <= 150);
  CHECK(4 <= a.room.delayFor() && a.room.delayFor() <= 9);

  const RaceRun long_ = race(net, {&a, &b}, 3000);
  CHECK(long_.whole && alike(long_, a.room.race().delay));
  net.run(300);
  CHECK(!a.room.raceOpen() && !b.room.raceOpen());
  const RaceRun second = race(net, {&a, &b}, 600);
  CHECK(second.whole && alike(second, a.room.race().delay));
  net.run(500);
  const std::uint64_t before = net.sent;
  net.run(1000);
  CHECK(net.sent - before < 60);   // no race left to mend: the cards, the knocking and the question only
  (void)race(net, {&a, &b}, 600, {}, 1, 300);
  CHECK(b.room.state() == RoomState::Closed && b.room.notice() == RoomNotice::RacesParted);
  CHECK(a.room.state() == RoomState::Waiting && a.room.notice() == RoomNotice::RacesParted && a.room.present() == 1);

  // The room is still there for another try, and for one whose game is not alike.
  b.room.leave();
  CHECK(b.room.join(code, 77));
  net.run(2000);
  CHECK(b.room.state() == RoomState::Connected && a.room.notice() == RoomNotice::None);
  card = b.room.mine();
  card.game = 5;
  b.room.show(card);
  net.run(500);
  card = a.room.mine();
  card.game = 6;
  a.room.show(card);
  net.run(1000);
  CHECK(b.room.state() == RoomState::Closed && b.room.notice() == RoomNotice::OtherVersion && a.room.state() == RoomState::Waiting);
}

// A whole room: a maker and seven guests over a bad network, one too many, and races that lose a player in each way.
void fullRoom() {
  Net net(8, 25, 25);
  std::vector<std::unique_ptr<Net::Pc>> held;
  std::vector<Net::Pc*> pcs;
  for (std::uint32_t i = 0; i < 9; ++i) {
    held.push_back(std::make_unique<Net::Pc>());
    held.back()->inner = {0xC0A80002 + i, 47905};
    held.back()->outer = {0xCB007101 + 256 * i, static_cast<std::uint16_t>(50001 + i)};
    net.add(*held.back());
    pcs.push_back(held.back().get());
  }
  Net::Pc& maker = *pcs[0];
  maker.room.make(3);
  net.run(5200);
  const auto enter = [&](std::size_t p, std::uint32_t draw) {
    PlayerCard card;
    card.name = "TEAM " + std::to_string(p);
    pcs[p]->room.show(card);
    CHECK(pcs[p]->room.join(maker.room.code(), draw));
    net.run(1500);
  };
  for (std::size_t p = 1; p < 8; ++p) enter(p, static_cast<std::uint32_t>(100 + p));
  for (std::size_t p = 0; p < 8; ++p) {
    CHECK(pcs[p]->room.state() == RoomState::Connected && pcs[p]->room.seat() == static_cast<int>(p) && pcs[p]->room.present() == 0xFF);
    for (int seat = 1; seat < 8; ++seat) CHECK(pcs[p]->room.card(seat) && pcs[p]->room.card(seat)->name == "TEAM " + std::to_string(seat));
  }
  enter(8, 200);
  CHECK(pcs[8]->room.state() == RoomState::Closed && pcs[8]->room.notice() == RoomNotice::RoomFull);
  pcs.pop_back();

  const std::uint64_t before = net.makers;
  const std::int64_t from = net.now;
  const RaceRun all = race(net, pcs, 2400);
  CHECK(all.whole && alike(all, maker.room.race().delay));
  std::printf("  eight players: delay %u, %u waits, %lld kbit/s from the maker\n", static_cast<unsigned>(maker.room.race().delay), all.stalls, static_cast<long long>(static_cast<std::int64_t>(net.makers - before) * 8 / (net.now - from)));
  CHECK((net.makers - before) * 8 / static_cast<std::uint64_t>(net.now - from) < 3500);
  CHECK(net.widest <= 1200);

  // One retires, and is in the room for the next race.
  net.run(500);
  const RaceRun retires = race(net, pcs, 1200, {.pc = 3, .tick = 400, .how = Leaver::How::Retires});
  CHECK(retires.whole && alike(retires, maker.room.race().delay, 3) && retires.longestWait < 500);
  net.run(500);
  CHECK(!maker.room.raceOpen() && maker.room.present() == 0xFF);

  // The maker's own player retires: the others race on over the maker's PC.
  const RaceRun hosts = race(net, pcs, 900, {.pc = 0, .tick = 300, .how = Leaver::How::Retires});
  CHECK(hosts.whole);
  for (std::size_t p = 2; p < 8; ++p)
    for (std::size_t t = 0; t < hosts.ran[1].size(); ++t) CHECK(same(hosts.ran[p][t], hosts.ran[1][t]));
  CHECK(hosts.ran[1].back().gone == 1);
  net.run(500);

  // One leaves the room, one's PC goes dark: the race goes on.
  const RaceRun leaves = race(net, pcs, 1200, {.pc = 5, .tick = 500, .how = Leaver::How::Leaves});
  CHECK(leaves.whole && alike(leaves, maker.room.race().delay, 5) && leaves.longestWait < 500);
  CHECK(maker.room.present() == 0xDF);
  net.run(500);
  std::vector<Net::Pc*> left = pcs;   // (the seat 5 is free: the race is of the others)
  enter(5, 300);
  CHECK(maker.room.present() == 0xFF && pcs[5]->room.seat() == 5);
  const RaceRun dark = race(net, left, 1200, {.pc = 2, .tick = 500, .how = Leaver::How::Vanishes});
  CHECK(dark.whole && alike(dark, maker.room.race().delay, 2) && dark.longestWait > 3000 && dark.longestWait < 6500);
  CHECK(maker.room.present() == 0xFB && pcs[7]->room.present() == 0xFB);

  // One whose race is not like the others' is let go; one who comes during a race waits for the next.
  net.run(500);
  std::vector<Net::Pc*> six;
  for (const std::size_t p : {0, 1, 3, 4, 5, 6, 7}) six.push_back(pcs[p]);
  maker.room.startRace(maker.room.race());
  net.run(300);
  CHECK(maker.room.race().seats == 0xFB && maker.room.raceOpen());
  pcs[2]->open_ = true;
  pcs[2]->room.leave();
  pcs[2]->room.join(maker.room.code(), 400);
  net.run(1500);
  CHECK(pcs[2]->room.state() == RoomState::Connected && pcs[2]->room.seat() == 2 && !hasSeat(pcs[2]->room.race().seats, 2) && pcs[2]->room.raceOpen());

  maker.room.leave();
  net.run(500);
  for (std::size_t p = 1; p < 8; ++p) CHECK(pcs[p]->room.state() == RoomState::Closed && pcs[p]->room.notice() == RoomNotice::OtherLeft);
}

void partedOne() {
  Net net(3, 20, 10);
  Net::Pc a, b, c;
  place(a, b, false);
  c.outer = {0xCB007303, 50003};
  for (Net::Pc* pc : {&a, &b, &c}) net.add(*pc);
  a.room.make(11);
  net.run(5200);
  b.room.join(a.room.code(), 5);
  net.run(1000);
  c.room.join(a.room.code(), 6);
  net.run(1000);
  CHECK(a.room.present() == 7);
  const RaceRun run = race(net, {&a, &b, &c}, 900, {}, 1, 300);
  CHECK(run.ran[0].size() == 900 && run.ran[2].size() == 900 && run.ran[0].back().gone == 2);
  CHECK(b.room.notice() == RoomNotice::RacesParted && a.room.state() == RoomState::Connected && a.room.present() == 5);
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
  CHECK(a.room.state() == RoomState::Waiting && b.room.state() == RoomState::Closed);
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
      bytes[2] = 2;
      bytes[3] = static_cast<std::uint8_t>(random() % 8);
    }
    a.room.receive({5, 5}, bytes);
    (void)decodeCard(bytes);
    (void)decodeRace(bytes);
    for (const int mine : {0, 1}) {
      Lockstep l;
      l.begin(1, 3, 7, mine);
      std::vector<std::uint8_t> packet = bytes;
      if (packet.size() > 2) {
        packet[0] = 1;
        packet[1] = 0;
      }
      (void)l.take(1 - mine, packet);
      (void)l.packet(1 - mine);
    }
  }
  CHECK(a.room.state() == RoomState::Waiting);
  PlayerCard card;
  card.name = "A";
  card.lookBackCar = true;
  card.upgrades = {2, 0, 0, 1};
  CHECK(spentPoints(card.upgrades) == kUpgradePoints);
  const auto bytes = encodeCard(card);
  CHECK(decodeCard(bytes) == card && bytes.size() < kMostCardBytes);
  for (std::size_t n = 0; n < bytes.size(); ++n) CHECK(!decodeCard(std::span(bytes).first(n)));
  RaceCard race;
  race.laps = 7;
  race.seats = 0x85;
  const auto words = encodeRace(race);
  RaceCard bare = race;   // without upgrades
  bare.upgrades = false;
  CHECK(decodeRace(encodeRace(bare)) == bare);
  CHECK(decodeRace(words) == race && words.size() == kRaceCardBytes);
  for (std::size_t n = 0; n < words.size(); ++n) CHECK(!decodeRace(std::span(words).first(n)));
}

}  // namespace

int main() {
  codes();
  stun();
  openRouters();
  fullRoom();
  partedOne();
  strictRouters();
  ways();
  damaged();
  if (g_failures == 0) std::printf("online room: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
