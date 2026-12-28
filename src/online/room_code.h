#pragma once
// The room's code: what the player who makes a room reads out and the other types. It is the address the room is reached at, so no server of ours stands between the two: 32 bits of address, 16 of port, one that says that the router itself opened the port, 5 drawn when the room is made
// (a code of an earlier room at the same address does not open this one) and 6 that check the others, 60 bits in twelve letters and digits, in threes of four. The alphabet leaves out I, L, O and U, and a typed I, L or O is read as
// the digit it looks like.
#include <optional>
#include <string>
#include <string_view>

#include "online/address.h"

namespace kamata::online {

inline constexpr std::string_view kCodeAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
inline constexpr std::size_t kCodeLetters = 12;

inline constexpr std::uint8_t kOpenedBit = 32;   // of `draw`: the router leads the address to the PC, whoever writes to it

struct RoomCode {
  Address address;
  std::uint8_t draw = 0;   // 0 to 63, `kOpenedBit` with it

  bool opened() const { return (draw & kOpenedBit) != 0; }
  bool operator==(const RoomCode&) const = default;
};

std::string codeText(const RoomCode& code);                       // "7K2M-Q04T-9XWB"
std::string codeText(std::string_view letters);                   // the letters typed so far, with the dashes
std::optional<char> codeLetter(char typed);                       // the alphabet's letter of a typed character, or none
std::optional<RoomCode> readCode(std::string_view text);          // none: not twelve letters, or the check does not hold
std::uint32_t roomKey(const RoomCode& code);                      // what every datagram of the room carries

}  // namespace kamata::online
