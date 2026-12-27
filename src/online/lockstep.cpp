#include "online/lockstep.h"

#include <algorithm>

#include "core/byte_io.h"

namespace kamata::online {

namespace {

constexpr std::size_t kHashesKept = 64;
constexpr std::uint8_t kEnds = 0x80;            // of a stream's count: the player is gone after these samples
constexpr std::size_t kMostChanges = 1 + 2 * kSampleBytes;   // the bytes of a sample at most

// A sample is written as what changed since the one before it: a hand moves few of its bytes from one tick to the next.
void writeSample(core::ByteWriter& w, const Sample& sample, const Sample& before) {
  std::uint8_t changes = 0;
  for (std::size_t i = 0; i < kSampleBytes; ++i) changes = static_cast<std::uint8_t>(changes + (sample[i] != before[i] ? 1 : 0));
  w.u8(changes);
  for (std::size_t i = 0; i < kSampleBytes; ++i) {
    if (sample[i] == before[i]) continue;
    w.u8(static_cast<std::uint8_t>(i));
    w.u8(sample[i]);
  }
}

bool readSample(core::ByteReader& r, Sample& sample) {   // `sample`: the one before it
  const std::size_t changes = r.u8();
  if (!r.ok() || changes > kSampleBytes) return false;
  for (std::size_t k = 0; k < changes; ++k) {
    const std::size_t at = r.u8();
    const std::uint8_t value = r.u8();
    if (!r.ok() || at >= kSampleBytes) return false;
    sample[at] = value;
  }
  return true;
}

}  // namespace

std::vector<int> seatsOf(SeatMask mask) {
  std::vector<int> seats;
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (hasSeat(mask, seat)) seats.push_back(seat);
  return seats;
}

void Lockstep::begin(std::uint16_t race, std::uint32_t delay, SeatMask players, int mine) {
  *this = Lockstep{};
  race_ = race;
  delay_ = delay;
  players_ = players;
  mine_ = mine;
  for (Stream& stream : streams_) stream.first = delay;
  for (Reader& reader : readers_) reader.has.fill(delay);
}

bool Lockstep::offer(std::uint32_t tick, const Sample& sample) {
  Stream& mine = streamOf(mine_);
  if (race_ == 0 || !hasSeat(players_, mine_) || mine.ended || tick + delay_ != mine.next()) return false;
  offered_ = true;
  mine.kept.push_back(sample);
  return true;
}

std::optional<TickSamples> Lockstep::samples(std::uint32_t tick, const Sample& idle) {
  if (race_ == 0 || tick < ran_) return std::nullopt;
  TickSamples out;
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (!hasSeat(players_, seat)) continue;
    const Stream& stream = streamOf(seat);
    Sample& sample = out.samples[static_cast<std::size_t>(seat)];
    if (tick < delay_) sample = idle;
    else if (tick >= stream.first && tick < stream.next()) sample = stream.kept[tick - stream.first];
    else if (tick >= stream.next() && stream.ended) out.gone |= maskOf(seat);
    else return std::nullopt;
  }
  ran_ = tick;
  forget();
  return out;
}

void Lockstep::endMine() {
  if (race_ == 0) return;
  streamOf(mine_).ended = true;
  ran_ = kNever;   // nobody here needs the others' any more
  forget();
}

void Lockstep::cut(int seat) {
  if (race_ == 0 || !hasSeat(players_, seat)) return;
  streamOf(seat).ended = true;
  cut_ |= maskOf(seat);
}

bool Lockstep::whole() const {
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (hasSeat(players_, seat) && !streamOf(seat).ended) return false;
  return true;
}

bool Lockstep::sends(int to, int stream) const {
  if (!hasSeat(players_, stream) || !hasSeat(players_, to) || hasSeat(cut_, to) || stream == to) return false;
  return maker() || stream == mine_;
}

std::uint32_t Lockstep::complete() const {
  std::uint32_t next = kNever;
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (hasSeat(players_, seat) && !streamOf(seat).ended) next = std::min(next, streamOf(seat).next());
  return next;
}

// The samples that this PC has run and that every reader of the stream has.
void Lockstep::forget() {
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (!hasSeat(players_, seat)) continue;
    Stream& stream = streamOf(seat);
    std::uint32_t needed = std::min(ran_, stream.next());
    for (int to = 0; to < kMostPlayers; ++to) {
      if ((maker() ? to != 0 : to == 0) && sends(to, seat)) needed = std::min(needed, readers_[static_cast<std::size_t>(to)].has[static_cast<std::size_t>(seat)]);
    }
    while (stream.first < needed && !stream.kept.empty()) {
      stream.kept.pop_front();
      ++stream.first;
    }
  }
}

void Lockstep::raceWas(std::uint32_t tick, std::uint32_t hash) {
  hashTick_ = tick;
  hash_ = hash;
  if (maker()) compare(0, tick, hash);
}

// The maker's own race is the one the others' are held against; once it has left the race, the first seat's that is still in it.
void Lockstep::compare(int seat, std::uint32_t tick, std::uint32_t hash) {
  if (tick == 0) return;
  auto known = std::find_if(hashes_.begin(), hashes_.end(), [&](const Hashes& h) { return h.tick == tick; });
  if (known == hashes_.end()) {
    if (!hashes_.empty() && tick < hashes_.front().tick) return;
    known = hashes_.insert(hashes_.end(), Hashes{.tick = tick});
    if (hashes_.size() > kHashesKept) {
      hashes_.pop_front();
      known = hashes_.end() - 1;
    }
  }
  known->said |= maskOf(seat);
  known->hash[static_cast<std::size_t>(seat)] = hash;
  if (!hasSeat(known->said, 0) && ran_ != kNever) return;
  int measure = 0;
  while (!hasSeat(known->said, measure)) ++measure;
  for (int other = measure + 1; other < kMostPlayers; ++other)
    if (hasSeat(known->said, other) && known->hash[static_cast<std::size_t>(other)] != known->hash[static_cast<std::size_t>(measure)]) parted_ |= maskOf(other);
}

bool Lockstep::unsent(int to, int stream) const {
  const Reader& reader = readers_[static_cast<std::size_t>(to)];
  const auto at = static_cast<std::size_t>(stream);
  return sends(to, stream) && (reader.has[at] < streamOf(stream).next() || (streamOf(stream).ended && !reader.knowsEnd[at]));
}

bool Lockstep::unsent(int to) const {
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (unsent(to, seat)) return true;
  return false;
}

void Lockstep::writeStream(core::ByteWriter& w, int to, int seat, std::size_t room) const {
  const Stream& stream = streamOf(seat);
  const std::uint32_t from = std::max(readers_[static_cast<std::size_t>(to)].has[static_cast<std::size_t>(seat)], stream.first);
  core::ByteWriter samples;
  Sample before{};
  std::uint32_t count = 0;
  for (std::uint32_t tick = from; tick < stream.next() && count < kMostSamplesSent && samples.bytes().size() + kMostChanges <= room; ++tick, ++count) {
    const Sample& sample = stream.kept[tick - stream.first];
    writeSample(samples, sample, before);
    before = sample;
  }
  const bool ends = stream.ended && from + count == stream.next();
  w.u8(static_cast<std::uint8_t>(seat));
  w.u32(from);
  w.u8(static_cast<std::uint8_t>(count | (ends ? kEnds : 0)));
  w.raw(samples.bytes());
}

std::vector<std::uint8_t> Lockstep::packet(int to) {
  core::ByteWriter w;
  w.u16(race_);
  w.u32(hashTick_);
  w.u32(hash_);
  // What this PC has of the streams it is sent.
  std::uint8_t taken = 0, sent = 0;
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (hasSeat(players_, seat) && (maker() ? seat == to : seat != mine_)) taken |= maskOf(seat);
    if (unsent(to, seat)) sent |= maskOf(seat);
  }
  w.u8(taken);
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (!hasSeat(taken, seat)) continue;
    w.u32(streamOf(seat).next());
    w.u8(streamOf(seat).ended ? 1 : 0);
  }
  w.u8(sent);
  std::size_t left = kMostSampleBytesSent;
  int streams = 0;
  for (int seat = 0; seat < kMostPlayers; ++seat) streams += hasSeat(sent, seat) ? 1 : 0;
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (!hasSeat(sent, seat)) continue;
    const std::size_t before = w.bytes().size();
    writeStream(w, to, seat, left / static_cast<std::size_t>(streams--));
    left -= std::min(left, w.bytes().size() - before);
  }
  return w.release();
}

bool Lockstep::readStream(core::ByteReader& r, int from) {
  const int seat = r.u8();
  const std::uint32_t first = r.u32();
  const std::uint8_t head = r.u8();
  const std::uint32_t count = head & ~kEnds;
  if (!r.ok() || seat >= kMostPlayers || count > kMostSamplesSent) return false;
  const bool wanted = hasSeat(players_, seat) && seat != mine_ && (maker() ? seat == from : from == 0) && !streamOf(seat).ended;
  Stream& stream = streamOf(seat);
  Sample sample{};
  for (std::uint32_t i = 0; i < count; ++i) {
    if (!readSample(r, sample)) return false;
    if (!wanted || first + i != stream.next()) continue;   // one we have, or a gap that the next packet mends
    stream.kept.push_back(sample);
  }
  if (wanted && (head & kEnds) != 0 && first + count == stream.next()) stream.ended = true;
  return true;
}

bool Lockstep::take(int from, std::span<const std::uint8_t> bytes, bool* fed) {
  core::ByteReader r(bytes);
  const std::uint16_t race = r.u16();
  if (!r.ok() || from < 0 || from >= kMostPlayers) return false;
  if (race != race_ || race_ == 0 || !hasSeat(players_, from) || hasSeat(cut_, from)) return true;
  const std::uint32_t hashTick = r.u32(), hash = r.u32();
  if (maker() && r.ok()) compare(from, hashTick, hash);
  Reader& reader = readers_[static_cast<std::size_t>(from)];
  const std::uint8_t taken = r.u8();
  for (int seat = 0; seat < kMostPlayers; ++seat) {
    if (!hasSeat(taken, seat)) continue;
    const std::uint32_t has = r.u32();
    const bool knowsEnd = r.u8() != 0;
    const auto at = static_cast<std::size_t>(seat);
    if (!r.ok()) return false;
    if (has > reader.has[at] && has <= streamOf(seat).next()) reader.has[at] = has;
    reader.knowsEnd[at] = reader.knowsEnd[at] || knowsEnd;
  }
  const std::uint8_t sent = r.u8();
  for (int seat = 0; seat < kMostPlayers; ++seat)
    if (hasSeat(sent, seat) && !readStream(r, from)) return false;
  if (!r.ok() || r.remaining() != 0) return false;
  forget();
  if (fed != nullptr) *fed = sent != 0;
  return true;
}

}  // namespace kamata::online
