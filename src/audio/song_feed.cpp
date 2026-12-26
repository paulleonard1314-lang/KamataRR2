#include "audio/song_feed.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "assets/sound/sample_block.h"
#include "assets/sound/song_file.h"

namespace kamata::audio {
namespace {

constexpr std::uint32_t kStreamRate = 44100;   // what the game's stream pitch plays as real time (command.h `kStreamPitch`)
constexpr float kUnknownGain = 0.6f;           // most songs are mastered louder than the game's music
constexpr float kGainStep = 1.0f / kStreamRate;   // a frame: the whole way in a second

// A change of rate by a windowed sinc: each frame out is a weighted sum of the frames in around its place. The weights are kept for `kPhases` places between two frames and the nearest is taken.
class Resampler {
 public:
  explicit Resampler(std::uint32_t rate) : step_(static_cast<double>(rate) / kStreamRate) {
    const double cut = std::min(1.0, 1.0 / step_);   // a faster song is also cut below the new rate's half
    half_ = static_cast<std::size_t>(std::ceil(kLobes / cut));
    weights_.resize((kPhases + 1) * 2 * half_);
    for (std::size_t phase = 0; phase <= kPhases; ++phase) {
      float* const row = &weights_[phase * 2 * half_];
      double total = 0;
      for (std::size_t i = 0; i < 2 * half_; ++i) {
        const double x = static_cast<double>(i) - static_cast<double>(half_ - 1) - static_cast<double>(phase) / kPhases;
        const double window = std::fabs(x) >= static_cast<double>(half_) ? 0.0 : 0.5 + 0.5 * std::cos(kPi * x / static_cast<double>(half_));
        const double angle = kPi * x * cut;
        row[i] = static_cast<float>((std::fabs(angle) < 1e-9 ? 1.0 : std::sin(angle) / angle) * window);
        total += row[i];
      }
      for (std::size_t i = 0; i < 2 * half_; ++i) row[i] = static_cast<float>(row[i] / total);
    }
    held_.assign((half_ - 1) * 2, 0);   // silence before the first frame
  }

  // One frame out, left and right; false past the song's end.
  template <class Read>
  bool next(Read&& read, std::array<float, 2>& out) {
    while (at_ >= 1) {   // the frames gone by
      at_ -= 1;
      ++first_;
    }
    while (!ended_ && (first_ + 2 * half_) * 2 > held_.size()) {
      held_.erase(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(std::min(first_ * 2, held_.size())));
      first_ = 0;
      const std::size_t before = held_.size();
      held_.resize(before + kReadFrames * 2);
      const std::size_t got = read(std::span(held_).subspan(before));
      held_.resize(before + got * 2);
      ended_ = got == 0;
    }
    if ((first_ + half_ - 1) * 2 >= held_.size()) return false;   // its own place is past the last frame
    const float* const row = &weights_[static_cast<std::size_t>(at_ * kPhases + 0.5) * 2 * half_];
    const std::size_t frames = std::min(2 * half_, held_.size() / 2 - first_);
    out = {};
    for (std::size_t i = 0; i < frames; ++i)
      for (std::size_t side = 0; side < 2; ++side) out[side] += row[i] * static_cast<float>(held_[(first_ + i) * 2 + side]);
    at_ += step_;
    return true;
  }

 private:
  static constexpr double kPi = 3.14159265358979, kLobes = 12;
  static constexpr std::size_t kPhases = 512, kReadFrames = 1024;

  double step_, at_ = 0;   // the place of the next frame out, from the frame in the window's middle
  std::size_t half_ = 0, first_ = 0;
  std::vector<float> weights_;
  std::vector<std::int16_t> held_;   // the frames in, from the window's first (`first_`) on
  bool ended_ = false;
};

class SongFeed final : public StreamFeed {
 public:
  SongFeed(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::unique_ptr<assets::SongReader> song, std::shared_ptr<const std::atomic<float>> gain)
      : bytes_(std::move(bytes)), song_(std::move(song)), gain_(std::move(gain)), level_(wantedLevel()), resampler_(song_->rate()) {}

  std::uint32_t channels() const override { return 2; }

  core::Outcome<assets::StreamPcm> next(std::size_t blocks) override {
    const std::size_t frames = blocks * assets::kSampleBlockFrames;
    assets::StreamPcm pcm;
    pcm.frames.assign(2, {});
    pcm.flags.assign(2, {});
    for (auto& side : pcm.frames) side.reserve(frames);
    const float wanted = wantedLevel();
    std::array<float, 2> frame;
    while (pcm.frames[0].size() < frames && resampler_.next([this](std::span<std::int16_t> to) { return song_->read(to); }, frame)) {
      level_ += std::clamp(wanted - level_, -kGainStep, kGainStep);
      for (std::size_t side = 0; side < 2; ++side) pcm.frames[side].push_back(static_cast<std::int16_t>(std::lround(std::clamp(frame[side] * level_, -32768.0f, 32767.0f))));
    }
    const std::size_t made = (pcm.frames[0].size() + assets::kSampleBlockFrames - 1) / assets::kSampleBlockFrames;   // whole blocks: silence after the last frame
    for (std::size_t side = 0; side < 2; ++side) {
      pcm.frames[side].resize(made * assets::kSampleBlockFrames, 0);
      pcm.flags[side].assign(made, 0);
    }
    return core::Outcome<assets::StreamPcm>::success(std::move(pcm));
  }

 private:
  float wantedLevel() const {
    const float known = gain_ != nullptr ? gain_->load(std::memory_order_relaxed) : 0.0f;
    return known > 0 ? known : kUnknownGain;
  }

  std::shared_ptr<const std::vector<std::uint8_t>> bytes_;   // (the reader reads in place)
  std::unique_ptr<assets::SongReader> song_;
  std::shared_ptr<const std::atomic<float>> gain_;
  float level_;
  Resampler resampler_;
};

}  // namespace

std::unique_ptr<StreamFeed> openSongFeed(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::shared_ptr<const std::atomic<float>> gain) {
  if (!bytes) return nullptr;
  auto song = assets::openSong(*bytes);
  if (song == nullptr) return nullptr;
  return std::make_unique<SongFeed>(std::move(bytes), std::move(song), std::move(gain));
}

}  // namespace kamata::audio
