#include "online/room_cards.h"

#include <algorithm>

#include "core/byte_io.h"

namespace kamata::online {

namespace {
constexpr std::size_t kMostNameBytes = 40, kMostEntryBytes = 600;
}

std::vector<std::uint8_t> encodeCard(const PlayerCard& p) {
  core::ByteWriter w;
  w.string16(p.name.substr(0, kMostNameBytes));
  w.string16(p.car.substr(0, kMostNameBytes));
  w.u32(static_cast<std::uint32_t>(p.row));
  w.u32(p.game);
  w.u8(static_cast<std::uint8_t>((p.ready ? 1 : 0) | (p.lookBackCar ? 2 : 0)));
  w.u16(p.loaded);
  w.u16(p.left);
  w.u16(p.entryRace);
  w.u16(static_cast<std::uint16_t>(p.entry.size()));
  w.raw(p.entry);
  w.raw(p.pads);
  w.raw(p.upgrades);
  return w.release();
}

std::optional<PlayerCard> decodeCard(std::span<const std::uint8_t> bytes) {
  core::ByteReader in(bytes);
  PlayerCard p;
  p.name = in.string16();
  p.car = in.string16();
  p.row = static_cast<std::int32_t>(in.u32());
  p.game = in.u32();
  const std::uint8_t flags = in.u8();
  p.ready = (flags & 1) != 0;
  p.lookBackCar = (flags & 2) != 0;
  p.loaded = in.u16();
  p.left = in.u16();
  p.entryRace = in.u16();
  const std::size_t entry = in.u16();
  if (entry > kMostEntryBytes || p.name.size() > kMostNameBytes || p.car.size() > kMostNameBytes) return std::nullopt;
  const auto entryBytes = in.raw(entry);
  p.entry.assign(entryBytes.begin(), entryBytes.end());
  const auto pads = in.raw(p.pads.size());
  std::copy(pads.begin(), pads.end(), p.pads.begin());
  const auto upgrades = in.raw(p.upgrades.size());
  std::copy(upgrades.begin(), upgrades.end(), p.upgrades.begin());
  // The names are drawn with the game's letters: only printable ASCII.
  for (std::string* text : {&p.name, &p.car})
    for (char& c : *text)
      if (c < ' ' || c > '~') c = ' ';
  if (!in.ok() || in.remaining() != 0) return std::nullopt;
  return p;
}

std::vector<std::uint8_t> encodeRace(const RaceCard& r) {
  core::ByteWriter w;
  w.u8(static_cast<std::uint8_t>(r.kind));
  for (const std::int32_t v : {r.course, r.timeOfDay, r.laps, r.rivals, r.music}) w.u32(static_cast<std::uint32_t>(v));
  w.u8(static_cast<std::uint8_t>((r.extraChaseCamera ? 1 : 0) | (r.upgrades ? 2 : 0)));
  w.u16(r.race);
  w.u16(r.seed);
  w.u8(r.delay);
  w.u8(r.seats);
  return w.release();
}

std::optional<RaceCard> decodeRace(std::span<const std::uint8_t> bytes) {
  if (bytes.size() != kRaceCardBytes) return std::nullopt;
  core::ByteReader in(bytes);
  RaceCard r;
  r.kind = in.u8() == 1 ? MatchKind::Coop : MatchKind::Versus;
  for (std::int32_t* v : {&r.course, &r.timeOfDay, &r.laps, &r.rivals, &r.music}) *v = static_cast<std::int32_t>(in.u32());
  const std::uint8_t flags = in.u8();
  r.extraChaseCamera = (flags & 1) != 0;
  r.upgrades = (flags & 2) != 0;
  r.race = in.u16();
  r.seed = in.u16();
  r.delay = in.u8();
  r.seats = in.u8();
  return in.ok() ? std::optional<RaceCard>(r) : std::nullopt;
}

}  // namespace kamata::online
