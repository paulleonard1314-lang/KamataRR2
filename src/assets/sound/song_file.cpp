#include "assets/sound/song_file.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <optional>

namespace kamata::assets {
namespace {

constexpr std::uint64_t kMaxSongBytes = 1024ull * 1024 * 1024;
constexpr std::size_t kTryBytes = 256 * 1024;       // of the sound, for the first frames of a song (an Ogg's headers lie in it too)
constexpr std::size_t kMaxTagBytes = 4096;          // a longer title is none
constexpr std::size_t kMaxCommentBytes = 64u << 20; // a FLAC's block of comments
constexpr std::size_t kMaxNameLetters = 60;

using Bytes = std::vector<std::uint8_t>;

// The file read by place. A read past its end gives what there is.
class FileBytes {
 public:
  explicit FileBytes(const std::filesystem::path& file) : in_(file, std::ios::binary) {
    std::error_code error;
    size_ = std::filesystem::file_size(file, error);
    if (error) size_ = 0;
  }
  std::uint64_t size() const { return in_ ? size_ : 0; }
  Bytes at(std::uint64_t offset, std::uint64_t count) {
    if (offset >= size_) return {};
    Bytes out(static_cast<std::size_t>(std::min(count, size_ - offset)));
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(offset));
    in_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<std::size_t>(std::max<std::streamsize>(in_.gcount(), 0)));
    return out;
  }

 private:
  std::ifstream in_;
  std::uint64_t size_ = 0;
};

std::uint32_t big(std::span<const std::uint8_t> b, std::size_t at, std::size_t count, unsigned bits = 8) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < count; ++i) value = (value << bits) | b[at + i];
  return value;
}
std::uint32_t little32(std::span<const std::uint8_t> b, std::size_t at) { return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (static_cast<std::uint32_t>(b[at + 3]) << 24); }
bool marked(std::span<const std::uint8_t> b, std::size_t at, std::string_view mark) {
  return b.size() >= at + mark.size() && std::equal(mark.begin(), mark.end(), b.begin() + static_cast<std::ptrdiff_t>(at), [](char c, std::uint8_t v) { return static_cast<std::uint8_t>(c) == v; });
}

void addUtf8(std::string& out, std::uint32_t c) {
  if (c < 0x80) {
    out.push_back(static_cast<char>(c));
  } else if (c < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (c >> 6)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else if (c < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (c >> 12)));
    out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | ((c >> 18) & 7)));
    out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  }
}

std::string latin1(std::span<const std::uint8_t> b) {
  std::string out;
  for (const std::uint8_t c : b) {
    if (c == 0) break;
    addUtf8(out, c);
  }
  return out;
}

std::string utf16(std::span<const std::uint8_t> b, bool bigEnd) {
  std::string out;
  for (std::size_t i = 0; i + 1 < b.size(); i += 2) {
    const auto unit = [&](std::size_t at) { return static_cast<std::uint32_t>(bigEnd ? b[at] << 8 | b[at + 1] : b[at + 1] << 8 | b[at]); };
    std::uint32_t c = unit(i);
    if (c == 0) break;
    if (c == 0xFEFF) continue;
    if (c >= 0xD800 && c < 0xDC00 && i + 3 < b.size()) {
      c = 0x10000 + ((c - 0xD800) << 10) + ((unit(i + 2) - 0xDC00) & 0x3FF);
      i += 2;
    }
    addUtf8(out, c);
  }
  return out;
}

std::string upTo0(std::span<const std::uint8_t> b) { return std::string(b.begin(), std::find(b.begin(), b.end(), std::uint8_t{0})); }

// The text of an ID3v2 frame: a byte that says the letters' kind, then the letters.
std::string id3Text(std::span<const std::uint8_t> b) {
  if (b.empty()) return {};
  const auto text = b.subspan(1);
  switch (b[0]) {
    case 1: return utf16(text, text.size() >= 2 && text[0] == 0xFE && text[1] == 0xFF);
    case 2: return utf16(text, true);
    case 3: return upTo0(text);
    default: return latin1(text);
  }
}

// The ID3v2 tag at the file's start: its title and artist, and where it ends. (The frames' own flags, compression and such, are not read: a title in one is not found.)
std::uint64_t readId3v2(FileBytes& file, SongTags& tags) {
  const Bytes head = file.at(0, 10);
  if (head.size() < 10 || !marked(head, 0, "ID3")) return 0;
  const unsigned version = head[3];
  const std::uint64_t end = 10 + static_cast<std::uint64_t>(big(head, 6, 4, 7));
  const std::size_t frameHead = version == 2 ? 6 : 10;
  std::uint64_t at = 10;
  if (version >= 3 && (head[5] & 0x40) != 0) {   // an extended header, whose size counts itself from version 4 on
    const Bytes size = file.at(at, 4);
    if (size.size() == 4) at += version == 3 ? 4 + static_cast<std::uint64_t>(big(size, 0, 4)) : big(size, 0, 4, 7);
  }
  while (at + frameHead < end) {
    const Bytes frame = file.at(at, frameHead);
    if (frame.size() < frameHead || frame[0] == 0) break;
    const std::uint64_t size = version == 2 ? big(frame, 3, 3) : big(frame, 4, 4, version == 3 ? 8 : 7);
    std::string* const to = marked(frame, 0, std::string_view(version == 2 ? "TT2" : "TIT2")) ? &tags.title : marked(frame, 0, std::string_view(version == 2 ? "TP1" : "TPE1")) ? &tags.artist : nullptr;
    if (to != nullptr && size <= kMaxTagBytes) *to = id3Text(file.at(at + frameHead, std::min(size, end - at - frameHead)));
    at += frameHead + size;
  }
  return end;
}

void readId3v1(FileBytes& file, SongTags& tags) {
  if (file.size() < 128) return;
  const Bytes tag = file.at(file.size() - 128, 128);
  if (!marked(tag, 0, "TAG") || tag.size() < 63) return;
  if (tags.title.empty()) tags.title = latin1(std::span(tag).subspan(3, 30));
  if (tags.artist.empty()) tags.artist = latin1(std::span(tag).subspan(33, 30));
}

// A block of Vorbis comments (an Ogg's or a FLAC's): the maker's name, then `KEY=text` lines, each with its length.
void readComments(std::span<const std::uint8_t> b, SongTags& tags) {
  std::uint64_t at = 0;
  const auto next = [&]() -> std::optional<std::uint32_t> {
    if (at + 4 > b.size()) return std::nullopt;
    at += 4;
    return little32(b, static_cast<std::size_t>(at - 4));
  };
  const auto maker = next();
  if (!maker) return;
  at += *maker;
  const auto count = next();
  for (std::uint32_t i = 0; count && i < *count; ++i) {
    const auto length = next();
    if (!length || at + *length > b.size()) return;
    const auto line = b.subspan(static_cast<std::size_t>(at), *length);
    at += *length;
    const auto isKey = [&](std::string_view key) {
      return line.size() > key.size() && line[key.size()] == '=' && std::equal(key.begin(), key.end(), line.begin(), [](char k, std::uint8_t c) { return std::toupper(c) == k; });
    };
    if (line.size() > kMaxTagBytes) continue;
    if (tags.title.empty() && isKey("TITLE")) tags.title = upTo0(line.subspan(6));
    if (tags.artist.empty() && isKey("ARTIST")) tags.artist = upTo0(line.subspan(7));
  }
}

// A FLAC's blocks: the comments, and where the sound begins.
std::uint64_t readFlacBlocks(FileBytes& file, SongTags& tags) {
  constexpr std::uint8_t kComments = 4, kLast = 0x80;
  std::uint64_t at = 4;
  for (;;) {
    const Bytes head = file.at(at, 4);
    if (head.size() < 4) return at;
    const std::uint32_t size = big(head, 1, 3);
    if ((head[0] & 0x7F) == kComments) readComments(file.at(at + 4, std::min<std::uint64_t>(size, kMaxCommentBytes)), tags);
    at += 4 + static_cast<std::uint64_t>(size);
    if ((head[0] & kLast) != 0) return at;
  }
}

// An Ogg's second packet is its comments. The packet is put together from the pages' pieces (255 bytes a piece while it goes on).
void readOggComments(std::span<const std::uint8_t> b, SongTags& tags) {
  Bytes packet;
  std::size_t at = 0, number = 0;
  while (marked(b, at, "OggS") && b.size() >= at + 27) {
    const std::size_t pieces = b[at + 26];
    std::size_t data = at + 27 + pieces;
    if (data > b.size()) return;
    for (std::size_t p = 0; p < pieces; ++p) {
      const std::size_t length = b[at + 27 + p], here = std::min(length, b.size() - std::min(data, b.size()));
      if (number == 1) packet.insert(packet.end(), b.begin() + static_cast<std::ptrdiff_t>(std::min(data, b.size())), b.begin() + static_cast<std::ptrdiff_t>(std::min(data, b.size()) + here));
      data += length;
      if (length < 255 && number++ == 1) {
        if (marked(packet, 0, "\x03vorbis")) readComments(std::span<const std::uint8_t>(packet).subspan(7), tags);
        return;
      }
    }
    at = data;
  }
  if (marked(packet, 0, "\x03vorbis")) readComments(std::span<const std::uint8_t>(packet).subspan(7), tags);   // (cut off by a picture: the lines before it)
}

// A WAV's chunks: the list of facts, and where the sound begins.
std::uint64_t readWavChunks(FileBytes& file, SongTags& tags) {
  std::uint64_t at = 12, sound = 0;
  for (;;) {
    const Bytes head = file.at(at, 8);
    if (head.size() < 8) return sound;
    const std::uint32_t size = little32(head, 4);
    if (marked(head, 0, "data")) sound = at + 8;
    if (marked(head, 0, "LIST") && size <= 1024 * 1024) {
      const Bytes list = file.at(at + 8, size);
      for (std::size_t p = 4; marked(list, 0, "INFO") && p + 8 <= list.size();) {
        const std::uint32_t length = little32(list, p + 4);
        const auto text = std::span<const std::uint8_t>(list).subspan(p + 8, std::min<std::size_t>(length, list.size() - p - 8));
        if (marked(list, p, "INAM")) tags.title = latin1(text);
        if (marked(list, p, "IART")) tags.artist = latin1(text);
        if (length > list.size()) break;
        p += 8 + length + (length & 1);
      }
    }
    at += 8 + static_cast<std::uint64_t>(size) + (size & 1);
  }
}

bool playsAtAll(std::span<const std::uint8_t> bytes) {
  const auto song = openSong(bytes);
  std::array<std::int16_t, 2048> frames;
  return song != nullptr && song->read(frames) > 0;
}

std::string lowerExtension(const std::filesystem::path& file) {
  std::string out;
  for (const char8_t c : file.extension().u8string()) out.push_back(static_cast<char>(c < 0x80 ? std::tolower(static_cast<int>(c)) : c));
  return out;
}

// The letters U+00C0 to U+017F without their accents; '?' for none.
constexpr std::string_view kPlainLetters =
    "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
    "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
static_assert(kPlainLetters.size() == 0x180 - 0xC0);

std::string trimmedText(std::string text) {
  while (!text.empty() && text.back() == ' ') text.pop_back();
  text.erase(0, std::min(text.find_first_not_of(' '), text.size()));
  return text;
}

}  // namespace

bool isSongFile(const std::filesystem::path& file) {
  const std::string kind = lowerExtension(file);
  return kind == ".mp3" || kind == ".ogg" || kind == ".flac" || kind == ".wav";
}

std::vector<std::uint8_t> readSongFile(const std::filesystem::path& file) {
  FileBytes in(file);
  return in.size() > kMaxSongBytes ? Bytes{} : in.at(0, in.size());
}

core::Outcome<SongTags> inspectSong(const std::filesystem::path& path) {
  using Result = core::Outcome<SongTags>;
  FileBytes file(path);
  if (file.size() == 0) return Result::failure("it is empty or cannot be read");
  if (file.size() > kMaxSongBytes) return Result::failure("it is past 1 GB");
  SongTags tags;
  const Bytes mark = file.at(0, 4);
  Bytes first;
  if (marked(mark, 0, "fLaC")) {
    first = file.at(0, readFlacBlocks(file, tags) + kTryBytes);
  } else if (marked(mark, 0, "OggS")) {
    first = file.at(0, kTryBytes);
    readOggComments(first, tags);
  } else if (marked(mark, 0, "RIFF") || marked(mark, 0, "RF64")) {
    first = file.at(0, readWavChunks(file, tags) + kTryBytes);
  } else {
    first = file.at(readId3v2(file, tags), kTryBytes);
    readId3v1(file, tags);
  }
  if (!playsAtAll(first)) {   // (a big picture in an Ogg's comments: the whole of it, then)
    first = file.at(0, file.size());
    if (!playsAtAll(first)) return Result::failure("it is not an MP3, Ogg Vorbis, FLAC or WAV song, or it is broken");
  }
  return Result::success(std::move(tags));
}

std::string songMenuText(std::string_view text) {
  std::string out;
  std::size_t letters = 0, kept = 0;
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<std::uint8_t>(text[i]);
    const std::size_t length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
    std::uint32_t c = lead < 0x80 ? lead : lead & (0xFFu >> (length + 1));
    std::size_t read = 1;
    for (; read < length && i + read < text.size() && (static_cast<std::uint8_t>(text[i + read]) & 0xC0) == 0x80; ++read) c = c << 6 | (static_cast<std::uint8_t>(text[i + read]) & 0x3Fu);
    if (read < length || (lead >= 0x80 && lead < 0xC0)) c = 0xFFFD;   // broken: no letter
    i += read;
    if (c >= 0x300 && c < 0x370) continue;   // an accent on its own, after its letter
    char plain = 0;
    if (c == '\t' || c == '\n' || c == '\r' || c == 0xA0) plain = ' ';
    else if (c >= 0x20 && c < 0x7F) plain = static_cast<char>(c);
    else if (c >= 0xC0 && c < 0x180) plain = kPlainLetters[c - 0xC0];
    else if (c == 0x2018 || c == 0x2019 || c == 0xB4) plain = '\'';
    else if (c == 0x201C || c == 0x201D) plain = '"';
    else if (c >= 0x2010 && c <= 0x2015) plain = '-';
    if (plain == ' ') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
      continue;
    }
    ++letters;
    if (plain == 0) continue;
    ++kept;
    if (out.size() < kMaxNameLetters) out.push_back(plain);
  }
  return kept * 2 > letters ? trimmedText(out) : std::string();
}

SongTags songNames(const SongTags& tags, const std::filesystem::path& file) {
  SongTags out{songMenuText(tags.title), songMenuText(tags.artist)};
  if (!out.title.empty()) return out;
  const std::u8string stem = file.stem().u8string();
  const std::string name(stem.begin(), stem.end());
  const std::size_t dash = name.find(" - ");
  if (dash != std::string::npos) {
    if (out.artist.empty()) out.artist = songMenuText(std::string_view(name).substr(0, dash));
    out.title = songMenuText(std::string_view(name).substr(dash + 3));
  } else {
    out.title = songMenuText(name);
  }
  if (out.title.empty()) out.title = "Custom track";
  return out;
}

float songGain(std::span<const std::uint8_t> bytes) {
  constexpr double kGameLevel = 0.193;   // the game's music, measured the same way over four of the RR2 tracks (root mean square, 1 the loudest)
  constexpr double kPassHz = 100.0;     // the deepest bass counts little, as it does to the ear
  constexpr double kMaxGain = 2.0, kMinGain = 0.1, kQuiet = 0.003, kPeak = 0.98;
  constexpr std::uint64_t kSeconds = 240;
  const auto song = openSong(bytes);
  if (song == nullptr) return 1.0f;
  const double keep = std::exp(-2.0 * 3.14159265358979 * kPassHz / song->rate());
  const std::size_t blockFrames = song->rate() * 2 / 5;   // 0.4 seconds
  std::vector<double> blocks;
  std::array<std::int16_t, 4096> piece;
  std::array<double, 2> last{}, passed{};
  double sum = 0, peak = 0;
  std::size_t inBlock = 0;
  for (std::uint64_t frames = 0; frames < kSeconds * song->rate();) {
    const std::size_t got = song->read(piece);
    if (got == 0) break;
    frames += got;
    for (std::size_t f = 0; f < got; ++f) {
      for (std::size_t side = 0; side < 2; ++side) {
        const double x = piece[f * 2 + side] / 32768.0;
        passed[side] = keep * (passed[side] + x - last[side]);
        last[side] = x;
        sum += passed[side] * passed[side] / 2;
        peak = std::max(peak, std::fabs(x));
      }
      if (++inBlock == blockFrames) {
        blocks.push_back(sum / static_cast<double>(blockFrames));
        sum = 0;
        inBlock = 0;
      }
    }
  }
  // The silences and the quiet passages do not count: the blocks within 10 dB of the mean of those that are heard.
  const auto meanAbove = [&blocks](double floor) {
    double total = 0;
    std::size_t count = 0;
    for (const double b : blocks)
      if (b > floor) total += b, ++count;
    return count == 0 ? 0.0 : total / static_cast<double>(count);
  };
  const double heard = meanAbove(kQuiet * kQuiet), level = std::sqrt(meanAbove(std::max(heard / 10, kQuiet * kQuiet)));
  if (level <= 0) return 1.0f;
  return static_cast<float>(std::clamp(std::min(kGameLevel / level, std::max(kPeak / std::max(peak, 1e-3), kMinGain)), kMinGain, kMaxGain));
}

}  // namespace kamata::assets
