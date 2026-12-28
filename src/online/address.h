#pragma once
// An internet address (IPv4) and the interface the room sends its datagrams through. The sockets are the host's (host/live/net_link.h); here, and in the tests, a datagram is bytes and who they came from.
#include <cstdint>
#include <span>

namespace kamata::online {

struct Address {
  std::uint32_t ip = 0;     // the first number of the four in the highest byte
  std::uint16_t port = 0;

  bool operator==(const Address&) const = default;
  bool known() const { return ip != 0 && port != 0; }
};

inline constexpr std::uint32_t kBroadcastIp = 0xFFFFFFFFu;

// Whether the address is one a home network (or the provider's own, 100.64/10) gives and the internet does not reach.
constexpr bool isPrivateIp(std::uint32_t ip) {
  return (ip >> 24) == 10 || (ip >> 24) == 127 || (ip >> 20) == (172u << 4 | 1) || (ip >> 16) == (192u << 8 | 168) || (ip >> 22) == (100u << 2 | 1) || (ip >> 16) == (169u << 8 | 254);
}

// What carries the room's datagrams. `open` begins it (a thread of its own that calls `Room::poll` and `Room::receive` until `close`), `send` never waits.
class Link {
 public:
  virtual ~Link() = default;
  virtual void open(bool makesRoom) = 0;
  virtual void close() = 0;   // returns once the thread has ended
  virtual void send(const Address& to, std::span<const std::uint8_t> bytes) = 0;
  // A datagram that dies on its way: it passes this side's own routers, which then let the other's answer in, and does not reach the other's.
  virtual void sendNear(const Address& to, std::span<const std::uint8_t> bytes) = 0;
};

}  // namespace kamata::online
