#include "host/live/net_link.h"

#include <array>
#include <chrono>
#include <optional>
#include <utility>

#include "host/live/net_socket.h"
#include "host/live/router_port.h"

namespace kamata::host::live {

struct NamesJob {
  std::atomic<bool> ended{false};        // `servers` may be read
  std::vector<online::Address> servers;
};

namespace {

constexpr int kTurnMilliseconds = 4;     // the longest between two turns of the room
constexpr int kMostAtOnce = 64;          // datagrams read between two turns
constexpr std::size_t kMostBytes = 1500;
constexpr int kNearHops = 5;             // the routers a datagram of `sendNear` passes: the home's and the provider's own

online::Milliseconds clockNow() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1; }

std::optional<online::Address> resolved(const char* host, const char* port) {
  addrinfo wanted{}, *found = nullptr;
  wanted.ai_family = AF_INET;
  wanted.ai_socktype = SOCK_DGRAM;
  if (::getaddrinfo(host, port, &wanted, &found) != 0 || found == nullptr) return std::nullopt;
  sockaddr_in address{};
  std::memcpy(&address, found->ai_addr, sizeof address);
  ::freeaddrinfo(found);
  return net::addressOf(address);
}

// The room's socket: at the port a room is asked for on the home network when it is free, else at any.
net::Socket openSocket() {
  if (!net::begin()) return net::kNone;
  const net::Socket s = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (s == net::kNone) return s;
  const int yes = 1;
  ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof yes);
#ifdef _WIN32
  // A datagram nobody took must not end the socket's reads (the system's answer to a port that is closed).
  BOOL off = FALSE;
  DWORD unused = 0;
  ::WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, nullptr, 0, &unused, nullptr, nullptr);
#endif
  for (const std::uint16_t port : {online::kRoomPort, std::uint16_t{0}}) {
    const sockaddr_in at = net::systemAddress({INADDR_ANY, port});
    if (::bind(s, reinterpret_cast<const sockaddr*>(&at), sizeof at) == 0) return s;
  }
  net::closeSocket(s);
  return net::kNone;
}

std::uint16_t portOf(net::Socket s) {
  sockaddr_in self{};
  net::Length size = sizeof self;
  return ::getsockname(s, reinterpret_cast<sockaddr*>(&self), &size) == 0 ? ntohs(self.sin_port) : std::uint16_t{0};
}

void askNames(NamesJob& job) {
  for (const auto& [host, port] : std::array<std::pair<const char*, const char*>, 3>{{{"stun.l.google.com", "19302"}, {"stun1.l.google.com", "19302"}, {"stun.cloudflare.com", "3478"}}})
    if (const auto server = resolved(host, port)) job.servers.push_back(*server);
  job.ended = true;
}

}  // namespace

NetLink::NetLink(online::Room& room) : room_(room) { room_.useLink(this); }

NetLink::~NetLink() {
  room_.leave();
  close();
  room_.useLink(nullptr);
  for (Worker& w : workers_) w.thread.join();   // (each ends within its own time limits)
}

void NetLink::joinEnded() {
  std::erase_if(workers_, [](Worker& w) {
    if (!w.job->ended) return false;
    w.thread.join();
    return true;
  });
}

void NetLink::open(bool makesRoom) {
  close();
  joinEnded();
  const net::Socket s = openSocket();
  if (s == net::kNone) {
    room_.report({.local = {}, .stunServers = {}, .mapped = {}, .mappingDone = true, .failed = true});
  } else if (names_ == nullptr || (names_->ended && names_->servers.empty())) {   // (once for the program, unless there was no network then)
    names_ = std::make_shared<NamesJob>();
    std::thread([job = names_] { askNames(*job); }).detach();   // (it holds its own words alone)
  }
  socket_ = s == net::kNone ? std::intptr_t{-1} : static_cast<std::intptr_t>(s);
  stop_ = false;
  if (s != net::kNone) {   // (a guest's router too: the maker may be the one who can only write first)
    auto job = std::make_shared<RouterJob>();
    job->local = {net::ownIp(), portOf(s)};
    job->ownPort = makesRoom;
    workers_.push_back({job, std::thread([job] { runRouterJob(*job); })});
  }
  thread_ = std::thread([this] { run(); });
}

void NetLink::close() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
  if (!workers_.empty()) workers_.back().job->end();
  const std::intptr_t s = socket_.exchange(-1);
  if (s != -1) net::closeSocket(static_cast<net::Socket>(s));
}

void NetLink::send(const online::Address& to, std::span<const std::uint8_t> bytes) {
  const std::intptr_t s = socket_;
  if (s == -1) return;
  const sockaddr_in at = net::systemAddress(to);
  ::sendto(static_cast<net::Socket>(s), reinterpret_cast<const char*>(bytes.data()), static_cast<net::Length>(bytes.size()), 0, reinterpret_cast<const sockaddr*>(&at), sizeof at);
}

void NetLink::sendNear(const online::Address& to, std::span<const std::uint8_t> bytes) {
  const std::intptr_t handle = socket_;
  if (handle == -1) return;
  const auto s = static_cast<net::Socket>(handle);
  int whole = 0;
  net::Length size = sizeof whole;
  if (::getsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<char*>(&whole), &size) != 0 || ::setsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<const char*>(&kNearHops), sizeof kNearHops) != 0) return;
  send(to, bytes);   // (the room sends under its lock: no other datagram goes between)
  ::setsockopt(s, IPPROTO_IP, IP_TTL, reinterpret_cast<const char*>(&whole), sizeof whole);
}

void NetLink::run() {
  const std::intptr_t handle = socket_;
  if (handle == -1) {   // the room is told, and there is nothing more to do
    room_.poll(clockNow());
    return;
  }
  const auto s = static_cast<net::Socket>(handle);
  online::LinkReport report;
  if (const std::uint32_t ip = net::ownIp(); ip != 0) report.local = online::Address{ip, portOf(s)};
  report.homes = net::homeBroadcasts();
  const std::shared_ptr<RouterJob> job = workers_.back().job;
  const std::shared_ptr<NamesJob> names = names_;
  room_.report(report);
  room_.poll(clockNow());
  std::array<std::uint8_t, kMostBytes> bytes;
  while (!stop_) {
    if (report.walled != job->walled) {
      report.walled = job->walled;
      room_.report(report);
    }
    if (!report.mappingDone && job->answered) {
      report.mapped = job->mapped();
      report.mappingDone = true;
      room_.report(report);
    }
    if (report.stunServers.empty() && names->ended && !names->servers.empty()) {
      report.stunServers = names->servers;
      room_.report(report);
    }
    int wait = kTurnMilliseconds;
    for (int i = 0; i < kMostAtOnce && net::waitFor(s, wait); ++i) {
      sockaddr_in from{};
      net::Length size = sizeof from;
      const auto got = ::recvfrom(s, reinterpret_cast<char*>(bytes.data()), static_cast<net::Length>(bytes.size()), 0, reinterpret_cast<sockaddr*>(&from), &size);
      if (got > 0) room_.receive(net::addressOf(from), std::span(bytes).first(static_cast<std::size_t>(got)));
      wait = 0;
    }
    room_.poll(clockNow());
  }
}

}  // namespace kamata::host::live
