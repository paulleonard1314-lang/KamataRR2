#pragma once
// The few calls of the system's sockets the online room uses, under one spelling for Windows and the others (net_link.cpp, router_port.cpp). Included by those two alone.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "online/address.h"

namespace kamata::host::live::net {

#ifdef _WIN32
using Socket = SOCKET;
inline constexpr Socket kNone = INVALID_SOCKET;
using Length = int;
inline void closeSocket(Socket s) { ::closesocket(s); }
#else
using Socket = int;
inline constexpr Socket kNone = -1;
using Length = socklen_t;
inline void closeSocket(Socket s) { ::close(s); }
#endif

// The system's sockets, begun once for as long as the program runs.
inline bool begin() {
#ifdef _WIN32
  static const bool begun = [] {
    WSADATA data;
    return ::WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return begun;
#else
  return true;
#endif
}

inline sockaddr_in systemAddress(const online::Address& a) {
  sockaddr_in out{};
  out.sin_family = AF_INET;
  out.sin_addr.s_addr = htonl(a.ip);
  out.sin_port = htons(a.port);
  return out;
}
inline online::Address addressOf(const sockaddr_in& a) { return {ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)}; }

// Whether `s` has something to read (or, with `write`, can be written) within `milliseconds`.
inline bool waitFor(Socket s, int milliseconds, bool write = false) {
  fd_set set;
  FD_ZERO(&set);
  FD_SET(s, &set);
  timeval time{milliseconds / 1000, (milliseconds % 1000) * 1000};
  return ::select(static_cast<int>(s) + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &time) > 0;
}

// The PC's own address on the way to the internet (nothing is sent: the socket only chooses its way); 0: none.
inline std::uint32_t ownIp() {
  const Socket s = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (s == kNone) return 0;
  const sockaddr_in out = systemAddress({0x08080808u, 53});
  sockaddr_in self{};
  Length size = sizeof self;
  const bool found = ::connect(s, reinterpret_cast<const sockaddr*>(&out), sizeof out) == 0 && ::getsockname(s, reinterpret_cast<sockaddr*>(&self), &size) == 0;
  closeSocket(s);
  return found ? ntohl(self.sin_addr.s_addr) : 0;
}

// The broadcast address of each network the PC is on.
inline std::vector<std::uint32_t> homeBroadcasts() {
  std::vector<std::uint32_t> all;
#ifdef _WIN32
  const Socket s = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (s == kNone) return all;
  std::array<INTERFACE_INFO, 32> found{};
  DWORD bytes = 0;
  if (::WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, found.data(), static_cast<DWORD>(sizeof found), &bytes, nullptr, nullptr) == 0)
    for (std::size_t i = 0; i < bytes / sizeof found[0]; ++i)
      if ((found[i].iiFlags & IFF_UP) != 0 && (found[i].iiFlags & IFF_LOOPBACK) == 0 && (found[i].iiFlags & IFF_BROADCAST) != 0)
        all.push_back(ntohl(found[i].iiAddress.AddressIn.sin_addr.s_addr) | ~ntohl(found[i].iiNetmask.AddressIn.sin_addr.s_addr));
  closeSocket(s);
#else
  ifaddrs* found = nullptr;
  if (::getifaddrs(&found) != 0) return all;
  for (const ifaddrs* at = found; at != nullptr; at = at->ifa_next) {
    if (at->ifa_addr == nullptr || at->ifa_netmask == nullptr || at->ifa_addr->sa_family != AF_INET || (at->ifa_flags & IFF_UP) == 0 || (at->ifa_flags & IFF_LOOPBACK) != 0 || (at->ifa_flags & IFF_BROADCAST) == 0) continue;
    sockaddr_in own{}, mask{};
    std::memcpy(&own, at->ifa_addr, sizeof own);
    std::memcpy(&mask, at->ifa_netmask, sizeof mask);
    all.push_back(ntohl(own.sin_addr.s_addr) | ~ntohl(mask.sin_addr.s_addr));
  }
  ::freeifaddrs(found);
#endif
  return all;
}

}  // namespace kamata::host::live::net
