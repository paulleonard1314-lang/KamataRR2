#pragma once
// RR2 project: a player's own song (mods/custom_music): an MP3, Ogg Vorbis, FLAC or WAV file, read as stereo frames as it plays, and what its tags say of it.
// Nothing here trusts the file: one that is not such a song, or is broken, is refused or ends early.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// The songs the folder scan looks at, by the file's extension in any case.
bool isSongFile(const std::filesystem::path& file);

// A song decoded from its bytes, a piece at a time, at its own rate.
class SongReader {
 public:
  virtual ~SongReader() = default;
  virtual std::uint32_t rate() const = 0;
  // The next frames, left and right in turn, into `out` (two values a frame; a mono song is the same on both sides). How many frames were read: 0 at the end, or where the file is broken.
  virtual std::size_t read(std::span<std::int16_t> out) = 0;
};

// The reader of the song in `bytes`, which must outlive it; the kind is told by the bytes, not by a name. Null when they are no song it knows.
std::unique_ptr<SongReader> openSong(std::span<const std::uint8_t> bytes);

struct SongTags {
  std::string title, artist;   // UTF-8; empty: not said
};

// Reads the song's tags and tries its first frames, without reading the whole file where that can be helped. Fails, saying why, for a file that would not play.
core::Outcome<SongTags> inspectSong(const std::filesystem::path& file);

// The file's bytes; empty when it cannot be read or is past the size a song may have.
std::vector<std::uint8_t> readSongFile(const std::filesystem::path& file);

// The text as the game's fonts can draw it: accents are dropped from their letters, and what has no plain letter goes. Empty when most of it went (a title in another script), for the caller to name the song otherwise.
std::string songMenuText(std::string_view utf8);

// The song's title and artist for the menus: the tags', else the file's name (`Artist - Title`), else `Custom track`.
SongTags songNames(const SongTags& tags, const std::filesystem::path& file);

// How loud to play a song, as a factor, for it to sound about as loud as the game's own music. It decodes up to the song's first minutes: not for the thread that plays.
float songGain(std::span<const std::uint8_t> bytes);

}  // namespace kamata::assets
