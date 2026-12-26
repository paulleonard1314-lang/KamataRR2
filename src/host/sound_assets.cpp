#include "host/sound_assets.h"

#include <atomic>
#include <cstdio>
#include <string>
#include <utility>

#include "assets/file_system.h"
#include "assets/mod_car.h"
#include "assets/r5_pack.h"
#include "assets/sound/reverb_modes.h"
#include "assets/sound/sound_bank.h"
#include "audio/song_feed.h"
#include "host/archive_stream_reader.h"

namespace kamata::host {

void MixerStreams::add(std::uint32_t key, std::vector<std::uint8_t> bytes) { entries_[key] = std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes)); }

std::size_t MixerStreams::heldBytes() const {
  std::size_t total = 0;
  for (const auto& entry : entries_) total += entry.second->size();
  return total;
}

std::unique_ptr<audio::StreamFeed> MixerStreams::open(std::uint32_t key, std::uint32_t channels) const {
  const auto found = entries_.find(key);
  const assets::ModTrack* const track = key < kPackageClipKeyBase ? assets::modTrackOfEntry(key) : nullptr;
  if (track != nullptr) {   // RR2 project: a mod track, read now when it is not held
    auto bytes = found != entries_.end() ? found->second : std::make_shared<const std::vector<std::uint8_t>>(assets::readModTrack(*track));
    if (bytes->empty()) return nullptr;
    if (track->song) return channels == 2 ? audio::openSongFeed(std::move(bytes), track->gain) : nullptr;
    return audio::openDecodedStream(std::move(bytes), channels);
  }
  if (found != entries_.end()) return audio::openDecodedStream(found->second, channels);   // the feed shares the bytes: nothing is copied on the thread that renders
  if (reader_ == nullptr || key >= kClipKeyBase) return nullptr;                             // a clip's key is held or it is not there; an archive entry's is read from the disc
  if (isPackageClipKey(key)) {                                                               // a range of the bound package, read from the disc likewise
    if (!hasPackage_) return nullptr;
    return audio::openStreamedRange(reader_, packageEntry_, packageClipPlace(key), packageClipBytes(key), channels);
  }
  return audio::openStreamedEntry(reader_, streamKeyToEntry(key), channels);
}

core::Outcome<assets::ReverbModes> loadReverbModes(assets::GameFiles& game) {
  using Result = core::Outcome<assets::ReverbModes>;
  const assets::SoundRelease& release = game.release().sound;
  auto driver = assets::readWholeFile(game.files(), release.driverFile);
  if (!driver.ok()) return Result::failure("the sound driver's reverb modes: " + driver.error);
  auto modes = assets::readReverbModes(driver.value, release);
  if (!modes.ok()) return Result::failure("the sound driver's reverb modes: " + modes.error);
  return modes;
}

core::Outcome<SoundAssets> loadSoundAssets(assets::GameFiles& game, const SoundWants& wants) {
  using Result = core::Outcome<SoundAssets>;
  SoundAssets out;
  if (wants.reverbModes) {
    auto modes = loadReverbModes(game);
    if (!modes.ok()) return Result::failure(modes.error);
    out.reverbModes = std::move(modes.value);
  }
  for (const std::uint32_t entry : wants.banks) {
    const std::string name = "sound bank " + std::to_string(entry) + ": ";
    if (entry >= assets::kModSoundBankFirst) {   // RR2 project: a mod car's engine sound (mods/engines), decoded at the mods' load
      const assets::ModEngineSound* sound = assets::modEngineSound(static_cast<std::int32_t>(entry - assets::kModSoundBankFirst));
      if (sound == nullptr) return Result::failure(name + "no mod engine sound has this number");
      out.banks.add(entry, sound->samples);
      continue;
    }
    auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return Result::failure(name + bytes.error);
    auto bank = assets::readSoundBankEntry(bytes.value);
    if (!bank.ok()) return Result::failure(name + bank.error);
    if (bank.value.shape != assets::SoundBankEntryShape::Samples) return Result::failure(name + "the entry has no samples");
    out.banks.add(entry, std::move(bank.value.samples));
  }
  for (const std::uint32_t entry : wants.modTracks) {   // RR2 project: the race's mod track, held whole (read here, on the loader's thread)
    if (const assets::ModTrack* track = assets::modTrackOfEntry(entry); track != nullptr) {
      auto bytes = assets::readModTrack(*track);
      assets::measureSong(*track, bytes);
      if (!bytes.empty()) out.streams.add(entry, std::move(bytes));
    }
  }
  if (game.source()) {   // the music: read from the disc as it plays, by a game of the reader's own, opened here on the loader's thread and handed over with the assets
    auto reader = std::make_shared<ArchiveStreamReader>(*game.source());
    reader->prepare();
    out.streams.streamFrom(std::move(reader));
    if (wants.clipPackage != kNoClipPackage) out.streams.streamPackageFrom(wants.clipPackage);
  } else {
    static std::atomic_flag said;   // a game made from files has no disc to read the music from: said once
    if (!said.test_and_set()) std::fprintf(stderr, "sound: the game was not opened from a disc path, so its music streams cannot be read; the music stays silent\n");
  }
  std::map<std::uint32_t, std::vector<std::uint8_t>> packs;   // an entry that holds several clips is read once
  for (std::size_t clip = 0; clip < wants.clips.size(); ++clip) {
    const ClipPlace& place = wants.clips[clip];
    const std::string name = "sound clip " + std::to_string(clip) + " (entry " + std::to_string(place.entry) + "): ";
    auto found = packs.find(place.entry);
    if (found == packs.end()) {
      auto bytes = game.archive().readUnpacked(place.entry);
      if (!bytes.ok()) return Result::failure(name + bytes.error);
      found = packs.emplace(place.entry, std::move(bytes.value)).first;
    }
    if (place.section == kWholeClipEntry) {
      out.streams.add(streamKeyOfClip(static_cast<std::uint32_t>(clip)), found->second);
      continue;
    }
    const auto section = assets::r5PackSection(found->second, place.section);
    if (!section.ok()) return Result::failure(name + "section " + std::to_string(place.section) + ": " + section.error);
    out.streams.add(streamKeyOfClip(static_cast<std::uint32_t>(clip)), std::vector<std::uint8_t>(section.value.begin(), section.value.end()));
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::host
