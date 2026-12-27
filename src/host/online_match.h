#pragma once
// OURS: the race of an online room (src/online/room.h) as the host starts it. Every PC makes the same start from the same words: the maker's race card and the players' entries, each of which its own PC wrote in its player's card.
// Nothing of this PC's own save or settings may enter the race any other way, or the races would part.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "career/record.h"
#include "core/live_pad_setups.h"
#include "core/outcome.h"
#include "host/menu_race_start.h"
#include "host/race_start.h"
#include "online/room_cards.h"

namespace kamata::host {

// What the PCs must have alike to run one race: the program, the mod cars as they drive, the mod courses. Read from the files on a thread of its own, begun by the first call; none until it is done.
std::optional<std::uint32_t> onlineGame();

// A player's car as the race takes it, in bytes. A mod car goes by its pack's name.
std::vector<std::uint8_t> encodeEntry(const load::PlayerMenu& entry, std::int32_t row, const online::Upgrades& upgrades);
std::optional<load::PlayerMenu> decodeEntry(std::span<const std::uint8_t> bytes);   // none: not an entry, or a car this PC does not have

// This PC's card in the room, kept as the save and the menus have it (its name, its car, its controls), a tick at a time; once the room starts a race the card is that race's entry until the race is left.
void showOnlineCard(const career::Record& record, const MenuCarRows& cars, const core::LivePadSetups& pads, bool lookBackCar);   // `lookBackCar`: this PC's `RaceLoads::lookBackCar`

struct OnlineStart {
  RaceStart start;
  std::vector<std::uint8_t> pads;   // the players' controls, a record each, in the race's order
};
// The race the room's cards say, every player's entry being of it.
core::Outcome<OnlineStart> onlineRaceStart();

}  // namespace kamata::host
