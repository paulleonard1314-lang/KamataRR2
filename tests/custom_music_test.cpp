// RR2 project: the player's own songs (mods/custom_music): the folder's scan, the names from the tags and from the files, the files that are no songs, and a song played as a stream of the mixer.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "assets/sound/song_file.h"
#include "audio/song_feed.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

void put(Bytes& to, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i) to.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
void put(Bytes& to, const std::string& text) { to.insert(to.end(), text.begin(), text.end()); }

// A mono WAV of a 1000 Hz tone, with its title and artist when given.
Bytes toneWav(std::uint32_t rate, double seconds, double level, const std::string& title = {}, const std::string& artist = {}) {
  const auto frames = static_cast<std::uint32_t>(rate * seconds);
  Bytes facts;
  for (const auto& [mark, text] : {std::pair{std::string("INAM"), title}, std::pair{std::string("IART"), artist}}) {
    if (text.empty()) continue;
    put(facts, mark);
    put(facts, static_cast<std::uint32_t>(text.size()), 4);
    put(facts, text);
    if (text.size() % 2 != 0) facts.push_back(0);
  }
  Bytes out;
  put(out, "RIFF");
  put(out, static_cast<std::uint32_t>(4 + 24 + (facts.empty() ? 0 : 12 + facts.size()) + 8 + frames * 2), 4);
  put(out, "WAVEfmt ");
  put(out, 16, 4);
  put(out, 1, 2);
  put(out, 1, 2);
  put(out, rate, 4);
  put(out, rate * 2, 4);
  put(out, 2, 2);
  put(out, 16, 2);
  if (!facts.empty()) {
    put(out, "LIST");
    put(out, static_cast<std::uint32_t>(4 + facts.size()), 4);
    put(out, "INFO");
    out.insert(out.end(), facts.begin(), facts.end());
  }
  put(out, "data");
  put(out, frames * 2, 4);
  for (std::uint32_t f = 0; f < frames; ++f) put(out, static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(level * 32767 * std::sin(2 * 3.14159265358979 * 1000 * f / rate)))), 2);
  return out;
}

void write(const fs::path& file, const Bytes& bytes) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

void names() {
  CHECK(assets::songMenuText("  Cora\xC3\xA7\xC3\xA3o \xE2\x80\x94 S\xC3\xA3o  Paulo ") == "Coracao - Sao Paulo");
  CHECK(assets::songMenuText("e\xCC\x81t\xC3\xA9") == "ete");
  CHECK(assets::songMenuText("\xE3\x83\xAA\xE3\x83\x83\xE3\x82\xB8 R").empty());   // another script
  CHECK(assets::songMenuText("\xE3\x83").empty() && assets::songMenuText("\xFF\xFE\xF0").empty());   // broken letters
  CHECK(assets::songMenuText(std::string(500, 'a')).size() == 60);
  const auto named = assets::songNames({}, fs::path("Some One - My Song.mp3"));
  CHECK(named.artist == "Some One" && named.title == "My Song");
  CHECK(assets::songNames({"Tagged", "Band"}, fs::path("01.mp3")).title == "Tagged");
  CHECK(assets::songNames({"\xE3\x83\xAA", ""}, fs::path("Ridge.mp3")).title == "Ridge");
  CHECK(assets::songNames({}, fs::path(u8"\u30EA.mp3")).title == "Custom track");
}

void folder(const fs::path& mods) {
  fs::create_directories(mods / "music");
  write(mods / "music" / "own.kms", Bytes(0x800, 0));
  std::ofstream(mods / "music.txt") << "own.kms = OWN\n";
  assets::makeSongFolder(mods);
  const fs::path songs = mods / assets::kSongFolder;
  CHECK(fs::exists(songs / "README.txt"));
  write(songs / "b.wav", toneWav(44100, 0.5, 0.5, "Second", "Two"));
  write(songs / "Album" / "One - First.WAV", toneWav(22050, 0.5, 0.5));
  write(songs / "empty.mp3", {});
  write(songs / "text.mp3", Bytes(5000, 'x'));
  write(songs / "cut.wav", {'R', 'I', 'F', 'F'});
  write(songs / "fake.flac", {'f', 'L', 'a', 'C', 0, 0xFF, 0xFF, 0xFF});
  write(songs / "fake.ogg", {'O', 'g', 'g', 'S', 0, 2});
  write(songs / "cover.jpg", Bytes(100, 1));
  assets::configureModCars(mods);
  const auto& tracks = assets::modTracks();
  CHECK(tracks.size() == 3 && assets::modSongCount() == 2);
  if (tracks.size() != 3) return;
  CHECK(!tracks[0].song && tracks[0].title == "OWN");
  CHECK(tracks[1].song && tracks[1].title == "First" && tracks[1].artist == "One");
  CHECK(tracks[2].song && tracks[2].title == "Second" && tracks[2].artist == "Two");
  assets::measureSong(tracks[2], assets::readModTrack(tracks[2]));
  CHECK(tracks[2].gain->load() > 0);

  for (int i = 0; i < 200; ++i) write(songs / "Many" / (std::to_string(i) + ".wav"), toneWav(8000, 0.01, 0.5));
  assets::configureModCars(mods);
  CHECK(assets::modTracks().size() == assets::kMaxModTracks);
}

// A tone keeps its pitch, its length and its loudness whatever its file's rate, and ends.
void played(std::uint32_t rate) {
  const auto bytes = std::make_shared<const Bytes>(toneWav(rate, 1.0, 0.5));
  const auto gain = std::make_shared<std::atomic<float>>(1.0f);
  const auto feed = kamata::audio::openSongFeed(bytes, gain);
  CHECK(feed != nullptr && feed->channels() == 2);
  if (feed == nullptr) return;
  std::vector<std::int16_t> left;
  for (;;) {
    const auto piece = feed->next(16);
    CHECK(piece.ok() && piece.value.frames[0] == piece.value.frames[1] && piece.value.flags[0].size() * 28 == piece.value.frames[0].size());
    if (!piece.ok() || piece.value.frames[0].empty()) break;
    left.insert(left.end(), piece.value.frames[0].begin(), piece.value.frames[0].end());
    if (left.size() > 100000) break;
  }
  CHECK(left.size() >= 44100 - 28 && left.size() <= 44100 + 56);
  int crossings = 0, peak = 0;
  for (std::size_t i = 4410; i < 4410 * 9; ++i) {
    crossings += left[i - 1] < 0 && left[i] >= 0 ? 1 : 0;
    peak = std::max(peak, std::abs(static_cast<int>(left[i])));
  }
  CHECK(crossings >= 799 && crossings <= 801);
  CHECK(peak > 16100 && peak < 16600);
}

void loudness() {
  const float quiet = assets::songGain(toneWav(44100, 2, 0.2)), loud = assets::songGain(toneWav(44100, 2, 0.8));
  CHECK(std::fabs(quiet / loud - 4) < 0.05f);
  CHECK(assets::songGain(Bytes{1, 2, 3}) == 1.0f && assets::songGain(toneWav(44100, 2, 0)) == 1.0f);
}

}  // namespace

int main() {
  const fs::path mods = fs::temp_directory_path() / ("kamata_custom_music_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  names();
  folder(mods);
  for (const std::uint32_t rate : {44100u, 48000u, 32000u, 96000u, 11025u}) played(rate);
  loudness();
  std::error_code error;
  fs::remove_all(mods, error);
  if (g_failures == 0) std::printf("custom music: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
