#include "online/stun.h"

#include <algorithm>

namespace kamata::online {

namespace {
constexpr std::array<std::uint8_t, 4> kCookie{0x21, 0x12, 0xA4, 0x42};
constexpr std::size_t kHeader = 20;
constexpr std::uint16_t kMappedAddress = 0x0001, kXorMappedAddress = 0x0020;

std::uint16_t word(std::span<const std::uint8_t> b, std::size_t at) { return static_cast<std::uint16_t>((b[at] << 8) | b[at + 1]); }
}  // namespace

std::vector<std::uint8_t> stunRequest(const StunId& id) {
  std::vector<std::uint8_t> bytes{0x00, 0x01, 0x00, 0x00};
  bytes.insert(bytes.end(), kCookie.begin(), kCookie.end());
  bytes.insert(bytes.end(), id.begin(), id.end());
  return bytes;
}

std::optional<Address> stunAnswer(std::span<const std::uint8_t> b, const StunId& id) {
  if (b.size() < kHeader || b[0] != 0x01 || b[1] != 0x01) return std::nullopt;
  if (!std::equal(kCookie.begin(), kCookie.end(), b.begin() + 4) || !std::equal(id.begin(), id.end(), b.begin() + 8)) return std::nullopt;
  const std::size_t end = std::min(b.size(), kHeader + word(b, 2));
  std::optional<Address> plain;
  for (std::size_t at = kHeader; at + 4 <= end;) {
    const std::uint16_t type = word(b, at);
    const std::size_t length = word(b, at + 2), value = at + 4;
    if (value + length > end) break;
    if ((type == kMappedAddress || type == kXorMappedAddress) && length >= 8 && b[value + 1] == 0x01) {
      const bool hidden = type == kXorMappedAddress;
      Address found;
      found.port = static_cast<std::uint16_t>(word(b, value + 2) ^ (hidden ? word(kCookie, 0) : 0));
      for (std::size_t i = 0; i < 4; ++i) found.ip = (found.ip << 8) | static_cast<std::uint32_t>(b[value + 4 + i] ^ (hidden ? kCookie[i] : 0));
      if (hidden && found.known()) return found;
      if (found.known()) plain = found;
    }
    at = value + ((length + 3) & ~std::size_t{3});
  }
  return plain;
}

}  // namespace kamata::online
