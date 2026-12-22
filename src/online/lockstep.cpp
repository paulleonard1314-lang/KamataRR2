#include "online/lockstep.h"

#include <algorithm>

#include "core/byte_io.h"

namespace kamata::online {

namespace {
constexpr std::size_t kHashesKept = 64;
}

void Lockstep::begin(std::uint16_t race, std::uint32_t delay, const Sample& idle, int player) {
  *this = Lockstep{};
  race_ = race;
  delay_ = delay;
  player_ = player;
  localFirst_ = remoteNext_ = delay;
  localRan_.assign(delay, idle);
  remote_.assign(delay, idle);
}

bool Lockstep::offer(std::uint32_t tick, const Sample& sample) {
  const std::uint32_t next = localFirst_ + static_cast<std::uint32_t>(local_.size());
  if (tick + delay_ != next) return false;
  local_.push_back(sample);
  localRan_.push_back(sample);
  return true;
}

std::optional<SamplePair> Lockstep::samples(std::uint32_t tick) {
  if (tick < ranFirst_) return std::nullopt;
  while (ranFirst_ < tick && !remote_.empty() && !localRan_.empty()) {   // the ticks before have been run
    remote_.pop_front();
    localRan_.pop_front();
    ++ranFirst_;
  }
  if (ranFirst_ != tick || remote_.empty() || localRan_.empty()) return std::nullopt;
  SamplePair pair;
  pair[static_cast<std::size_t>(player_)] = localRan_.front();
  pair[static_cast<std::size_t>(1 - player_)] = remote_.front();
  return pair;
}

void Lockstep::raceWas(std::uint32_t tick, std::uint32_t hash) {
  hashTick_ = tick;
  hash_ = hash;
  ours_.emplace_back(tick, hash);
  if (ours_.size() > kHashesKept) ours_.pop_front();
  compare();
}

void Lockstep::compare() {
  if (theirTick_ == 0) return;
  for (const auto& [tick, hash] : ours_)
    if (tick == theirTick_ && hash != theirHash_) parted_ = true;
}

std::vector<std::uint8_t> Lockstep::packet() const {
  core::ByteWriter w;
  const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(local_.size(), kMostSamplesSent));
  w.u16(race_);
  w.u32(remoteNext_);
  w.u32(hashTick_);
  w.u32(hash_);
  w.u32(localFirst_);
  w.u8(static_cast<std::uint8_t>(count));
  for (std::uint32_t i = 0; i < count; ++i) w.raw(local_[i]);
  return w.release();
}

bool Lockstep::take(std::span<const std::uint8_t> bytes) {
  core::ByteReader r(bytes);
  const std::uint16_t race = r.u16();
  const std::uint32_t has = r.u32(), hashTick = r.u32(), hash = r.u32(), first = r.u32();
  const std::uint32_t count = r.u8();
  const auto samples = r.raw(count * kSampleBytes);
  if (!r.ok() || r.remaining() != 0 || count > kMostSamplesSent) return false;
  if (race != race_ || race_ == 0) return true;
  while (localFirst_ < has && !local_.empty()) {
    local_.pop_front();
    ++localFirst_;
  }
  if (hashTick > theirTick_) {
    theirTick_ = hashTick;
    theirHash_ = hash;
    compare();
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    if (first + i != remoteNext_) continue;   // one we have, or a gap that the next packet mends
    Sample sample;
    std::copy_n(samples.begin() + i * kSampleBytes, kSampleBytes, sample.begin());
    remote_.push_back(sample);
    ++remoteNext_;
  }
  return true;
}

}  // namespace kamata::online
