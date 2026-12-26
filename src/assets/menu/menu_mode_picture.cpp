#include "assets/menu/menu_mode_picture.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/indexed_readback.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

// The pack's first group is its section 3 (sections 0 to 2 are the three small tables); a group's first word is not a pointer, its next 60 are offsets from the section's start [observed @ 0x24C838 state 0xC].
constexpr std::uint32_t kFirstGroupSection = 3;
constexpr std::size_t kPointersAt = 4;
constexpr std::size_t kPixels = std::size_t{kModePictureWidth} * kModePictureHeight;
constexpr std::size_t kPaletteBytes = std::size_t{kModePicturePaletteWords} * 4;

// `0x274428`'s loop: a pair is (value, count) and writes the value count + 1 times, until the output is full (the last run may overrun the output: the game's buffer is larger; the surplus is dropped).
bool expand(std::span<const std::uint8_t> stream, std::size_t& at, std::uint8_t* out, std::size_t size) {
  std::size_t written = 0;
  while (written < size) {
    if (at + 2 > stream.size()) return false;
    const std::uint8_t value = stream[at];
    const std::size_t run = std::size_t{stream[at + 1]} + 1;
    at += 2;
    for (std::size_t i = 0; i < run && written < size; ++i) out[written++] = value;
  }
  return true;
}

// The two streams at `stream`'s start, pixels then palette; `what` names the picture in a failure.
core::Outcome<ModePicture> pictureOf(std::span<const std::uint8_t> stream, const std::string& what) {
  using Result = core::Outcome<ModePicture>;
  ModePicture picture;
  picture.indices.resize(kPixels);
  std::size_t at = 0;
  if (!expand(stream, at, picture.indices.data(), kPixels)) return Result::failure("the picture stream of " + what + " ends before its pixels do");
  std::array<std::uint8_t, kPaletteBytes> bytes{};
  if (!expand(stream, at, bytes.data(), kPaletteBytes)) return Result::failure("the palette stream of " + what + " ends early");
  for (std::size_t i = 0; i < kModePicturePaletteWords; ++i) {
    picture.palette[i] = std::uint32_t{bytes[4 * i]} | std::uint32_t{bytes[4 * i + 1]} << 8 | std::uint32_t{bytes[4 * i + 2]} << 16 | std::uint32_t{bytes[4 * i + 3]} << 24;
  }
  return Result::success(std::move(picture));
}

// Our own files' bytes: "KMA1", 60 offsets from the file's start, then each frame's streams.
constexpr std::array<std::uint8_t, 4> kOwnMagic = {'K', 'M', 'A', '1'};
std::array<std::vector<std::uint8_t>, kOwnModePictures>& ownFiles() {
  static std::array<std::vector<std::uint8_t>, kOwnModePictures> files;
  return files;
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> readModePicturePack(GameFiles& game) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  const std::uint32_t entry = game.release().menu.fontMeshEntry;
  auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
  return Result::success(std::move(bytes.value));
}

core::Outcome<ModePicture> decodeModePicture(std::span<const std::uint8_t> pack, std::uint32_t item, std::uint32_t frame) {
  using Result = core::Outcome<ModePicture>;
  if (item >= kModePictureItems || frame >= kModePictureFrames) return Result::failure("the mode picture " + std::to_string(item) + " at frame " + std::to_string(frame) + " is outside the " + std::to_string(kModePictureItems) + " by " + std::to_string(kModePictureFrames) + " the loader holds");
  // The game reads the pointers and the streams from the loaded file, not from the section (a short group's pointers it does not use run on into the next section): the bounds here are the pack's.
  const auto section = r5PackSection(pack, kFirstGroupSection + item);
  if (!section.ok()) return Result::failure(section.error);
  const std::size_t start = static_cast<std::size_t>(section.value.data() - pack.data());
  if (start + kPointersAt + std::size_t{4} * (frame + 1) > pack.size()) return Result::failure("the pointer of item " + std::to_string(item) + " frame " + std::to_string(frame) + " lies outside the pack");
  core::ByteReader reader(pack.subspan(start + kPointersAt + std::size_t{4} * frame));
  const std::uint32_t offset = reader.u32();
  if (!reader.ok() || start + offset >= pack.size()) return Result::failure("the pointer of item " + std::to_string(item) + " frame " + std::to_string(frame) + " lies outside the pack");
  return pictureOf(pack.subspan(start + offset), "item " + std::to_string(item) + " frame " + std::to_string(frame));
}

void readOwnModePicture(OwnModePicture which, const std::filesystem::path& file) {
  std::vector<std::uint8_t>& kept = ownFiles()[static_cast<std::size_t>(which)];
  std::ifstream in(file, std::ios::binary);
  kept.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  bool whole = kept.size() > kOwnMagic.size() && std::equal(kOwnMagic.begin(), kOwnMagic.end(), kept.begin());
  for (std::uint32_t frame = 0; whole && frame < kModePictureFrames; ++frame) whole = decodeOwnModePicture(kModePictureItems + static_cast<std::uint32_t>(which), frame).ok();
  if (!whole) kept.clear();
}

std::int32_t ownModePictureItem(OwnModePicture which) {
  return ownFiles()[static_cast<std::size_t>(which)].empty() ? -1 : static_cast<std::int32_t>(kModePictureItems + static_cast<std::uint32_t>(which));
}

core::Outcome<ModePicture> decodeOwnModePicture(std::uint32_t item, std::uint32_t frame) {
  using Result = core::Outcome<ModePicture>;
  const std::string what = "our mode picture " + std::to_string(item) + " frame " + std::to_string(frame);
  if (item < kModePictureItems || item - kModePictureItems >= kOwnModePictures || frame >= kModePictureFrames) return Result::failure(what + " does not exist");
  const std::span<const std::uint8_t> file = ownFiles()[item - kModePictureItems];
  const std::size_t pointer = kOwnMagic.size() + std::size_t{4} * frame;
  if (pointer + 4 > file.size()) return Result::failure(what + " has no file");
  core::ByteReader reader(file.subspan(pointer));
  const std::uint32_t offset = reader.u32();
  if (!reader.ok() || offset >= file.size()) return Result::failure(what + " lies outside its file");
  return pictureOf(file.subspan(offset), what);
}

RgbaSheet modePictureSheet(const ModePicture& picture, bool swapRedGreen) {
  RgbaSheet sheet;
  sheet.width = kModePictureWidth;
  sheet.height = kModePictureHeight;
  std::array<std::uint32_t, kModePicturePaletteWords> colours{};
  for (std::size_t i = 0; i < colours.size(); ++i) {
    std::uint32_t word = picture.palette[gs::paletteSlot(static_cast<std::uint32_t>(i))];   // the palette is sent as a 16 by 16 picture and the chip reads entry i from the slot with bits 3 and 4 exchanged
    if (swapRedGreen) word = (word & 0xFFFF0000u) | ((word & 0xFFu) << 8) | ((word >> 8) & 0xFFu);
    colours[i] = expandGameColour(word);
  }
  sheet.rgba.reserve(picture.indices.size() * 4);
  for (const std::uint8_t index : picture.indices) {
    const std::uint32_t c = colours[index];
    sheet.rgba.insert(sheet.rgba.end(), {static_cast<std::uint8_t>(c & 0xFF), static_cast<std::uint8_t>((c >> 8) & 0xFF), static_cast<std::uint8_t>((c >> 16) & 0xFF), static_cast<std::uint8_t>(c >> 24)});
  }
  return sheet;
}

}  // namespace kamata::assets
