#include "online/room_code.h"

#include <cstdint>

namespace kamata::online {

namespace {

constexpr std::uint64_t kCheckBits = 6, kDrawBits = 6, kPortBits = 16;

std::uint64_t mixed(std::uint64_t v) {
  v ^= v >> 33;
  v *= 0xFF51AFD7ED558CCDull;
  v ^= v >> 33;
  v *= 0xC4CEB9FE1A85EC53ull;
  return v ^ (v >> 33);
}

std::uint64_t bodyOf(const RoomCode& code) {
  return (static_cast<std::uint64_t>(code.address.ip) << (kPortBits + kDrawBits)) | (static_cast<std::uint64_t>(code.address.port) << kDrawBits) | (code.draw & 63u);
}

// The body's bits are stirred so that two rooms of one PC do not have codes that begin alike: an exclusive or by what the low half makes of itself, which undoes itself.
constexpr std::uint64_t kHighMask = (1ull << 38) - 1;   // the 38 bits above the lowest 16 of the 54
std::uint64_t stirred(std::uint64_t body) {
  const std::uint64_t low = body & 0xFFFFu;
  return (((body >> 16) ^ (mixed(low + 1) & kHighMask)) << 16) | low;
}

std::uint64_t checkOf(std::uint64_t body) { return mixed(body ^ 0x4B414D4154414Eull) & ((1u << kCheckBits) - 1); }

}  // namespace

std::string codeText(std::string_view letters) {
  std::string text;
  for (std::size_t i = 0; i < letters.size(); ++i) {
    if (i != 0 && i % 4 == 0) text += '-';
    text += letters[i];
  }
  return text;
}

std::string codeText(const RoomCode& code) {
  const std::uint64_t body = bodyOf(code);
  const std::uint64_t all = (stirred(body) << kCheckBits) | checkOf(body);
  std::string letters;
  for (std::size_t i = 0; i < kCodeLetters; ++i) letters += kCodeAlphabet[(all >> (5 * (kCodeLetters - 1 - i))) & 31u];
  return codeText(letters);
}

std::optional<char> codeLetter(char typed) {
  char c = typed >= 'a' && typed <= 'z' ? static_cast<char>(typed - 'a' + 'A') : typed;
  if (c == 'O') c = '0';
  if (c == 'I' || c == 'L') c = '1';
  if (kCodeAlphabet.find(c) == std::string_view::npos) return std::nullopt;
  return c;
}

std::optional<RoomCode> readCode(std::string_view text) {
  std::uint64_t all = 0;
  std::size_t count = 0;
  for (const char typed : text) {
    if (typed == '-' || typed == ' ') continue;
    const std::optional<char> letter = codeLetter(typed);
    if (!letter || ++count > kCodeLetters) return std::nullopt;
    all = (all << 5) | static_cast<std::uint64_t>(kCodeAlphabet.find(*letter));
  }
  if (count != kCodeLetters) return std::nullopt;
  const std::uint64_t body = stirred(all >> kCheckBits);
  if (checkOf(body) != (all & ((1u << kCheckBits) - 1))) return std::nullopt;
  RoomCode code;
  code.draw = static_cast<std::uint8_t>(body & 63u);
  code.address.port = static_cast<std::uint16_t>(body >> kDrawBits);
  code.address.ip = static_cast<std::uint32_t>(body >> (kPortBits + kDrawBits));
  if (!code.address.known()) return std::nullopt;
  return code;
}

std::uint32_t roomKey(const RoomCode& code) { return static_cast<std::uint32_t>(mixed(bodyOf(code) + 0x5252u) >> 16); }

}  // namespace kamata::online
