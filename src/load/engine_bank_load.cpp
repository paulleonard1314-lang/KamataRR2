#include "load/engine_bank_load.h"

#include <string>
#include <utility>
#include <vector>

#include "assets/mod_car.h"
#include "assets/r5_pack.h"
#include "assets/sound/engine_table.h"
#include "assets/sound/sound_table.h"
#include "core/race_mode.h"

namespace kamata::load {
namespace {

// The US release's facts, as D57 keeps the loader's addresses: the two tables of rows (45 rows of ten words each, a model's three classes together).
constexpr std::uint32_t kPlayersRows = 0x311270, kOthersRows = 0x311978, kRowBytes = 0x28;
constexpr std::uint32_t kEngineSection = 2;  // the third section of a bank's table entry
// 0x2A01F0 gives 0x295490 the offset 0x1E when the car it loads for is the second (its third argument is the car's number, left in a2 by 0x299540: the instruction at 0x299684 and 0x299690), else 0.
constexpr std::uint32_t kSecondPlayerOffset = 0x1E;
// 0x299620: the sound loader gives the third car on a Battle Royal's engine (a model of the first six and the first class) when hub +8 is 4. Hub +8 is the difficulty option, a signed byte
// that its writers (the options screen at 0x285A70 and the dispatcher at 0x24F2CC) keep at 2 minus the choice, so the word is not 4 in a race a menu starts; the Battle Royal itself is the
// class word 4 (sim::isBattleRoyal). The test is ported as the original makes it, on the word it reads (k6-modes.md 2).
constexpr std::int32_t kDifficultyWordOfBattleRoyal = 4;

sim::EngineSoundTables::Rows readRows(assets::ImageReader& reader, std::uint32_t at) {
  sim::EngineSoundTables::Rows rows{};
  for (std::size_t model = 0; model < sim::kEngineModels; ++model) {
    for (std::size_t carClass = 0; carClass < sim::kEngineClasses; ++carClass) {
      const std::uint32_t row = at + static_cast<std::uint32_t>(model * sim::kEngineClasses + carClass) * kRowBytes;
      sim::EngineSoundRow& out = rows[model][carClass];
      out.engine = reader.s32(row);
      out.bank = reader.s32(row + 4);
      for (std::size_t n = 0; n < sim::kEngineRowParameters; ++n) out.parameters[n] = reader.s32(row + 8 + 4 * static_cast<std::uint32_t>(n));
    }
  }
  return rows;
}

sim::EngineCurve curveOf(const assets::EngineCurve& in) {
  sim::EngineCurve curve;
  static_assert(assets::kEngineCurvePoints == sim::kEngineCurvePoints);
  curve.revs = in.revs;
  curve.values = in.values;
  return curve;
}

sim::EngineLayer layerOf(const assets::EngineRecord& record) {
  sim::EngineLayer layer;
  layer.tone = record.slot;
  layer.curves.pitchNote = record.pitchNote;
  layer.curves.pitchSpan = record.pitchSpan;
  layer.curves.pitch = curveOf(record.pitch);
  layer.curves.volume = curveOf(record.volume);
  layer.followsSpeed = record.followsSpeed;
  layer.startChance = record.startChance;
  layer.width = record.width;
  layer.lowAt = record.lowAt;
  layer.highAt = record.highAt;
  layer.mixWeight = record.mixWeight;
  layer.fadeWeight = record.fadeWeight;
  return layer;
}

// The two sets of 16 parts of a bank's engine table, the first group's records first.
core::Outcome<sim::EngineBank> bankOf(const assets::EngineTable& table, std::uint32_t firstGroup) {
  using Result = core::Outcome<sim::EngineBank>;
  if (table.records.size() != sim::kEngineSets * sim::kEngineParts) return Result::failure("an engine table of " + std::to_string(table.records.size()) + " records, not two sets of " + std::to_string(sim::kEngineParts));
  sim::EngineBank bank;
  bank.firstGroup = static_cast<std::int32_t>(firstGroup);
  for (std::size_t set = 0; set < sim::kEngineSets; ++set)
    for (std::size_t part = 0; part < sim::kEngineParts; ++part) bank.layers[set][part] = layerOf(table.records[set * sim::kEngineParts + part]);
  return Result::success(std::move(bank));
}


// RR2 project: the engine numbers a mod car's own sound takes (the game's run to 91, with none from 45 to 89: measured on the tables at 0x311270 and 0x311978), and the sound groups its samples
// stand in (past the game's largest sound number, 0x3FF, inside the table of groups).
constexpr std::int32_t kModEngineFirst = 45, kModEngineLast = 89;
constexpr std::uint32_t kModGroupFirst = 0x400;
constexpr std::uint16_t kModBasePitch = 0x3C00;   // the base pitch every group gets (sound_load.cpp)
// The marks of a mod layer (the most common of RR5's engine records: measured on the bank of the Fiaro's Standard engine): it starts at once, comes to its level in 2 ticks, follows the
// clutch fully and the call's fade by 80 of 255.
constexpr std::int16_t kModStartChance = 255, kModWidth = 2;
constexpr std::uint16_t kModMixWeight = 255, kModFadeWeight = 80;

struct ModEngineMade {
  std::int32_t sound = -1;
  float redline = 0;
  std::int32_t number = -1;
};

// The template of a mod engine's groups: the first tone of the base engine's bank, as makeBankGroups makes it (its priority, voices, reverb, envelope and level).
core::Outcome<sim::SoundGroup> templateGroupOf(std::uint32_t bank, const EntryReader& readEntry) {
  using Result = core::Outcome<sim::SoundGroup>;
  const auto pack = readEntry(bank + 1);
  if (!pack.ok()) return Result::failure(pack.error);
  const auto source = assets::readSoundBankTable(pack.value);
  if (!source.ok()) return Result::failure(source.error);
  for (const assets::SoundProgram& program : source.value.header.programs) {
    if (program.tones.empty()) continue;
    const assets::SoundTone& t = program.tones.front();
    const assets::SoundRecord record = source.value.table.records.empty() ? assets::SoundRecord{} : source.value.table.records.front();
    sim::SoundGroup group{};
    group.priority = t.priority;
    group.waitLimit = record.attributes;
    group.kind = record.kind;
    group.startKind = t.reverb ? 1 : 0;
    group.pitchSpread = 0;
    group.basePitch = kModBasePitch;
    group.volume = t.volume;
    group.envelope = t.envelope;
    return Result::success(group);
  }
  return Result::failure("the bank has no tone");
}

std::int16_t clampedRevs(double revs) { return static_cast<std::int16_t>(revs < 0 ? 0 : revs > 32767 ? 32767 : revs + 0.5); }

// The bank of a mod engine sound for a car whose engine's red line is `redline`: its groups from `firstGroup` (one a sample), its layers with the revs of that engine.
sim::EngineBank modBankOf(const assets::ModEngineSound& sound, float redline, std::int32_t firstGroup) {
  sim::EngineBank bank;
  bank.firstGroup = firstGroup;
  const double revsPerMille = static_cast<double>(sound.redRev) * static_cast<double>(redline) / static_cast<double>(sound.maxRev) / 1000.0;
  for (const assets::ModEngineLayer& m : sound.layers) {
    sim::EngineLayer& layer = bank.layers[static_cast<std::size_t>(m.set)][static_cast<std::size_t>(m.part)];
    layer.tone = m.tone;
    layer.curves.pitchNote = m.pitchNote;
    layer.curves.pitchSpan = m.pitchSpan;
    for (std::size_t i = 0; i < sim::kEngineCurvePoints; ++i) {
      layer.curves.pitch.revs[i] = clampedRevs(m.pitchRevs[i] * revsPerMille);
      layer.curves.pitch.values[i] = m.pitchValues[i];
      layer.curves.volume.revs[i] = clampedRevs(m.volumeRevs[i] * revsPerMille);
      layer.curves.volume.values[i] = m.volumeValues[i];
    }
    layer.followsSpeed = 0;
    layer.startChance = kModStartChance;
    layer.width = kModWidth;
    layer.lowAt = 0;
    layer.highAt = 0;
    layer.mixWeight = kModMixWeight;
    layer.fadeWeight = kModFadeWeight;
  }
  return bank;
}

}  // namespace

EngineCarSound loadedCarSound(std::size_t car, const EngineCarSound& sound, const SoundLoadRequest& request) {
  EngineCarSound row = sound;
  if (!sound.active) return row;
  if (car >= 2 && request.mode == core::RaceMode::Duel && request.difficulty == kDifficultyWordOfBattleRoyal) {
    if (row.model >= 6) row.model = static_cast<std::uint8_t>(row.model - 6);
    row.carClass = 0;
  }
  if (row.model > sim::kEngineModels - 1) row.model = sim::kEngineModels - 1;
  if (row.carClass > sim::kEngineClasses - 1) row.carClass = sim::kEngineClasses - 1;
  return row;
}

core::Outcome<sim::EngineSoundTables> readEngineSoundTables(const assets::ExecutableImage& image) {
  assets::ImageReader reader(image);
  sim::EngineSoundTables tables;
  tables.players = readRows(reader, kPlayersRows);
  tables.others = readRows(reader, kOthersRows);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::EngineSoundTables>::failure(status.error);
  return core::Outcome<sim::EngineSoundTables>::success(tables);
}

core::Status loadEngineBanks(const assets::ExecutableImage& image, const SoundLoadRequest& request, const EntryReader& readEntry, sim::SoundData& data) {
  const auto rows = readEngineSoundTables(image);
  if (!rows.ok()) return core::failed("the rows of the cars' engines: " + rows.error);
  data.engineSounds = rows.value;
  data.engineBanks.clear();
  data.engineBankOf = sim::noEngineBanks();
  std::vector<ModEngineMade> modMade;
  std::uint32_t nextModGroup = kModGroupFirst;
  for (std::size_t car = 0; car < sim::kEngineCars; ++car) {
    const EngineCarSound pick = loadedCarSound(car, request.engineCars[car], request);
    data.carSounds[car] = {pick.active ? std::uint8_t{1} : std::uint8_t{0}, pick.model, pick.carClass};
    if (!pick.active) continue;
    const sim::EngineSoundRow& row = sim::engineSoundRow(data.engineSounds, static_cast<std::int32_t>(car), pick.model, pick.carClass);
    const std::string who = "car " + std::to_string(car) + " (model " + std::to_string(pick.model) + ", class " + std::to_string(pick.carClass) + ")";
    // RR2 project: a mod car with its own engine sound: an engine number of its own (one for each sound and red line), its bank made from the sound's layers and its groups from the base
    // engine's first tone. A car whose base row has no bank, or past the numbers there are, keeps the base engine's sound.
    if (const assets::ModCarPack* mod = assets::modCar(request.engineCars[car].modCar); mod != nullptr && request.engineCars[car].simRedline > 0.0f && row.bank >= 0 && row.engine >= 0) {
      if (const assets::ModEngineSound* sound = assets::modEngineSound(mod->engineSound); sound != nullptr) {
        std::int32_t number = -1;
        for (const ModEngineMade& m : modMade)
          if (m.sound == mod->engineSound && m.redline == request.engineCars[car].simRedline) number = m.number;
        if (number < 0 && kModEngineFirst + static_cast<std::int32_t>(modMade.size()) <= kModEngineLast &&
            nextModGroup + sound->samples.size() <= data.groups.size()) {
          const auto group = templateGroupOf(static_cast<std::uint32_t>(row.bank), readEntry);
          if (!group.ok()) return core::failed(who + ": the template of its engine sound (bank " + std::to_string(row.bank) + "): " + group.error);
          number = kModEngineFirst + static_cast<std::int32_t>(modMade.size());
          const std::uint32_t first = nextModGroup;
          for (std::size_t t = 0; t < sound->samples.size(); ++t) {
            sim::SoundGroup g = group.value;
            g.sample = {static_cast<std::uint16_t>(assets::kModSoundBankFirst + static_cast<std::uint32_t>(mod->engineSound)), static_cast<std::uint16_t>(t)};
            g.baseNote = 60 << 8;   // the sample plays at its own rate at the note 60 (the converter's)
            data.groups[first + t] = g;
          }
          nextModGroup += static_cast<std::uint32_t>(sound->samples.size());
          data.engineBankOf[static_cast<std::size_t>(number)] = static_cast<std::int16_t>(data.engineBanks.size());
          data.engineBanks.push_back(modBankOf(*sound, request.engineCars[car].simRedline, static_cast<std::int32_t>(first)));
          modMade.push_back({mod->engineSound, request.engineCars[car].simRedline, number});
        }
        if (number >= 0) {
          data.engineSounds.carOverride[car] = 1;
          data.engineSounds.carRows[car] = row;
          data.engineSounds.carRows[car].engine = number;
          data.engineSounds.carBaseEngine[car] = row.engine;
          continue;
        }
      }
    }
    if (row.engine < 0 || static_cast<std::size_t>(row.engine) >= sim::kEngineNumbers) return core::failed(who + " has a row with the engine " + std::to_string(row.engine) + ", which the game's table does not hold");
    if (data.engineBankOf[static_cast<std::size_t>(row.engine)] != -1) continue;
    if (row.bank < 0) return core::failed(who + " has a row with the bank " + std::to_string(row.bank));
    const std::uint32_t bank = static_cast<std::uint32_t>(row.bank);
    const auto pack = readEntry(bank + 1);
    if (!pack.ok()) return core::failed("the table of the engine bank " + std::to_string(bank) + ": " + pack.error);
    const auto source = assets::readSoundBankTable(pack.value);
    if (!source.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + source.error);
    const std::uint32_t offset = car == 1 ? kSecondPlayerOffset : 0;
    if (const core::Status made = makeBankGroups(bank, source.value, data.groups, offset); !made.ok()) return made;
    const auto section = assets::r5PackSection(pack.value, kEngineSection);
    if (!section.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + section.error);
    const auto table = assets::readEngineTable(section.value);
    if (!table.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + table.error);
    auto made = bankOf(table.value, source.value.table.firstSound + offset);
    if (!made.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + made.error);
    data.engineBankOf[static_cast<std::size_t>(row.engine)] = static_cast<std::int16_t>(data.engineBanks.size());
    data.engineBanks.push_back(std::move(made.value));
  }
  return core::done();
}

}  // namespace kamata::load
