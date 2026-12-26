// The decoders of a player's songs (song_file.h). They are outside code in one file each (third_party/dr_libs, third_party/stb_vorbis), compiled into this file alone with their names kept to it (libchdr brings a
// dr_flac of its own) and its warnings off.
#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <vector>

#include "assets/sound/song_file.h"

#define DRMP3_API static
#define DRMP3_PRIVATE static
#define DR_MP3_NO_STDIO
#define DR_MP3_IMPLEMENTATION
#include "dr_libs/dr_mp3.h"
#define DRFLAC_API static
#define DRFLAC_PRIVATE static
#define DR_FLAC_NO_STDIO
#define DR_FLAC_IMPLEMENTATION
#include "dr_libs/dr_flac.h"
#define DRWAV_API static
#define DRWAV_PRIVATE static
#define DR_WAV_NO_STDIO
#define DR_WAV_IMPLEMENTATION
#include "dr_libs/dr_wav.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis/stb_vorbis.c"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kMaxChannels = 8, kMinRate = 4000, kMaxRate = 384000;
constexpr std::size_t kPieceFrames = 1024;

bool plays(std::uint32_t channels, std::uint32_t rate) { return channels >= 1 && channels <= kMaxChannels && rate >= kMinRate && rate <= kMaxRate; }

// The frames of a decoder that gives every channel in turn: the first two are the sides.
template <class Decode>
std::size_t readSides(std::span<std::int16_t> out, std::uint32_t channels, Decode decode) {
  std::array<std::int16_t, kPieceFrames * kMaxChannels> piece;
  std::size_t done = 0;
  while (done < out.size() / 2) {
    const std::size_t got = static_cast<std::size_t>(decode(std::min(kPieceFrames, out.size() / 2 - done), piece.data()));
    if (got == 0) break;
    for (std::size_t f = 0; f < got; ++f) {
      out[(done + f) * 2] = piece[f * channels];
      out[(done + f) * 2 + 1] = piece[f * channels + (channels > 1 ? 1 : 0)];
    }
    done += got;
  }
  return done;
}

class Mp3Song final : public SongReader {
 public:
  ~Mp3Song() override {
    if (open_) drmp3_uninit(&mp3_);
  }
  bool begin(std::span<const std::uint8_t> bytes) {
    open_ = drmp3_init_memory(&mp3_, bytes.data(), bytes.size(), nullptr) != 0;
    return open_ && plays(mp3_.channels, mp3_.sampleRate);
  }
  std::uint32_t rate() const override { return mp3_.sampleRate; }
  std::size_t read(std::span<std::int16_t> out) override {
    return readSides(out, mp3_.channels, [this](std::size_t frames, std::int16_t* to) { return drmp3_read_pcm_frames_s16(&mp3_, frames, to); });
  }

 private:
  drmp3 mp3_{};
  bool open_ = false;
};

class FlacSong final : public SongReader {
 public:
  ~FlacSong() override { drflac_close(flac_); }
  bool begin(std::span<const std::uint8_t> bytes) {
    flac_ = drflac_open_memory(bytes.data(), bytes.size(), nullptr);
    return flac_ != nullptr && plays(flac_->channels, flac_->sampleRate);
  }
  std::uint32_t rate() const override { return flac_->sampleRate; }
  std::size_t read(std::span<std::int16_t> out) override {
    return readSides(out, flac_->channels, [this](std::size_t frames, std::int16_t* to) { return drflac_read_pcm_frames_s16(flac_, frames, to); });
  }

 private:
  drflac* flac_ = nullptr;
};

class WavSong final : public SongReader {
 public:
  ~WavSong() override {
    if (open_) drwav_uninit(&wav_);
  }
  bool begin(std::span<const std::uint8_t> bytes) {
    open_ = drwav_init_memory(&wav_, bytes.data(), bytes.size(), nullptr) != 0;
    return open_ && plays(wav_.channels, wav_.sampleRate);
  }
  std::uint32_t rate() const override { return wav_.sampleRate; }
  std::size_t read(std::span<std::int16_t> out) override {
    return readSides(out, wav_.channels, [this](std::size_t frames, std::int16_t* to) { return drwav_read_pcm_frames_s16(&wav_, frames, to); });
  }

 private:
  drwav wav_{};
  bool open_ = false;
};

class VorbisSong final : public SongReader {
 public:
  ~VorbisSong() override {
    if (vorbis_ != nullptr) stb_vorbis_close(vorbis_);
  }
  bool begin(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > INT_MAX) return false;
    vorbis_ = stb_vorbis_open_memory(bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr);
    if (vorbis_ == nullptr) return false;
    const stb_vorbis_info info = stb_vorbis_get_info(vorbis_);
    rate_ = info.sample_rate;
    channels_ = static_cast<std::uint32_t>(info.channels);
    return plays(channels_, rate_);
  }
  std::uint32_t rate() const override { return rate_; }
  std::size_t read(std::span<std::int16_t> out) override {
    return readSides(out, channels_, [this](std::size_t frames, std::int16_t* to) {
      const int channels = static_cast<int>(channels_);
      return static_cast<std::size_t>(std::max(stb_vorbis_get_samples_short_interleaved(vorbis_, channels, to, static_cast<int>(frames) * channels), 0));
    });
  }

 private:
  stb_vorbis* vorbis_ = nullptr;
  std::uint32_t rate_ = 0, channels_ = 0;
};

template <class Song>
std::unique_ptr<SongReader> begun(std::span<const std::uint8_t> bytes) {
  auto song = std::make_unique<Song>();
  if (!song->begin(bytes)) return nullptr;
  return song;
}

}  // namespace

std::unique_ptr<SongReader> openSong(std::span<const std::uint8_t> bytes) {
  const auto starts = [bytes](const char* mark) { return bytes.size() >= 4 && std::memcmp(bytes.data(), mark, 4) == 0; };
  if (starts("fLaC")) return begun<FlacSong>(bytes);
  if (starts("OggS")) return begun<VorbisSong>(bytes);
  if (starts("RIFF") || starts("RF64")) return begun<WavSong>(bytes);
  if (bytes.empty()) return nullptr;
  return begun<Mp3Song>(bytes);   // (an MP3 has no mark of its own: its decoder looks for frames that follow one another)
}

}  // namespace kamata::assets
