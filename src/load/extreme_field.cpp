#include "load/extreme_field.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "core/byte_io.h"
#include "load/specification_load.h"

namespace kamata::load {
namespace {

// A record of the class table (load/grid_order.cpp): the pace, then the five words of the look.
constexpr std::size_t kRecordBytes = 0x114, kLook = 0xF4, kLookBytes = 0x14;
constexpr std::size_t kModelWord = 0, kNumberWord = 4;
constexpr std::size_t kGameRivals = static_cast<std::size_t>(sim::kGameRaceCars) - 1;   // the records after them are no car of a race
constexpr std::int32_t kGroups = 7;
constexpr std::int32_t kLastTwoTableModel = 11;   // the game's six cars, in STANDARD (even) and EXTRA (odd)
constexpr std::int32_t kStandardClass = 0;
constexpr std::array<std::int32_t, 2> kExtraClasses = {1, 3};

using Look = std::array<std::int32_t, kLookBytes / 4>;

Look lookOf(const std::vector<std::uint8_t>& table, std::size_t record) {
  core::ByteReader reader(std::span<const std::uint8_t>(table).subspan(record * kRecordBytes + kLook, kLookBytes));
  Look look{};
  for (std::int32_t& word : look) word = static_cast<std::int32_t>(reader.u32());
  return look;
}

}  // namespace

core::Status fillExtremeField(const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, std::vector<std::uint8_t>& classTable) {
  const std::size_t cars = static_cast<std::size_t>(selection.computerCars);
  if (cars > sim::kClassSpecCount) return core::failed(std::to_string(cars) + " computer cars are more than the pool's");
  if (classTable.size() < kGameRivals * kRecordBytes + 4) return core::failed("the class table holds fewer cars than the game's grid");

  // The looks: the race's own, then those of other courses' tables, of cars of the same sort, whose numbers no car has yet.
  std::vector<Look> looks;
  for (std::size_t car = 0; car < kGameRivals; ++car) looks.push_back(lookOf(classTable, car));
  const bool extra = looks[0][kModelWord] % 2 != 0;
  std::vector<std::int32_t> classes = {selection.classWord};
  if (extra) classes.insert(classes.end(), kExtraClasses.begin(), kExtraClasses.end());
  else classes.push_back(kStandardClass);
  for (const std::int32_t classWord : classes) {
    for (std::int32_t step = 1; step <= kGroups && looks.size() < cars; ++step) {
      const auto number = classTableEntry(image, {selection.mode, selection.difficulty, classWord, (selection.group + step) % kGroups});
      if (!number.ok()) return core::failed(number.error);
      if (!number.value) continue;
      const auto table = readEntry(*number.value);
      if (!table.ok() || table.value.size() < kGameRivals * kRecordBytes + 4) continue;   // a class that never races on that course may have no table there
      for (std::size_t car = 0; car < kGameRivals && looks.size() < cars; ++car) {
        const Look look = lookOf(table.value, car);
        const std::int32_t model = look[kModelWord];
        const bool taken = std::any_of(looks.begin(), looks.end(), [&](const Look& other) { return other[kNumberWord] == look[kNumberWord]; });
        if (!taken && look[kNumberWord] > 0 && model >= 0 && model <= kLastTwoTableModel && (model % 2 != 0) == extra) looks.push_back(look);
      }
    }
  }
  for (std::size_t car = 0; looks.size() < cars; ++car) looks.push_back(looks[car]);

  // A record's data starts after its first word and runs over the next record's (load/specification_load.cpp); the table's first word is its count.
  constexpr std::size_t kData = 4;
  std::vector<std::uint8_t> filled(cars * kRecordBytes + kData);
  std::copy_n(classTable.begin(), kData, filled.begin());
  for (std::size_t car = 0; car < cars; ++car) {
    const std::size_t to = car * kRecordBytes, pace = car * kGameRivals / cars * kRecordBytes;
    std::copy_n(classTable.begin() + static_cast<std::ptrdiff_t>(pace + kData), kRecordBytes, filled.begin() + static_cast<std::ptrdiff_t>(to + kData));
    core::ByteWriter words;
    for (const std::int32_t word : looks[car]) words.u32(static_cast<std::uint32_t>(word));
    const std::vector<std::uint8_t> look = words.release();
    std::copy(look.begin(), look.end(), filled.begin() + static_cast<std::ptrdiff_t>(to + kLook));
  }
  classTable = std::move(filled);
  return core::done();
}

}  // namespace kamata::load
