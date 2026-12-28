#include "host/live/router_port.h"

#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>

#include "host/live/firewall_state.h"
#include "host/live/net_socket.h"

namespace kamata::host::live {

namespace {

constexpr int kSearchMilliseconds = 1800, kHttpMilliseconds = 1500;
constexpr std::size_t kMostReply = 256 * 1024;
constexpr int kLeaseSeconds = 4 * 3600;
constexpr int kPortTries = 3, kFirewallEvery = 3000;

std::string ipText(std::uint32_t ip) { return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255); }

std::optional<std::uint32_t> ipOf(std::string_view text) {
  std::uint32_t ip = 0;
  const char* at = text.data();
  const char* const end = at + text.size();
  for (int i = 0; i < 4; ++i) {
    unsigned part = 0;
    const auto [next, error] = std::from_chars(at, end, part);
    if (error != std::errc() || part > 255 || next - at > 3) return std::nullopt;
    ip = ip << 8 | part;
    at = next;
    if (i < 3 && (at == end || *at++ != '.')) return std::nullopt;
  }
  return at == end ? std::optional<std::uint32_t>(ip) : std::nullopt;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// The value of the header line `name` (lower case, with its colon) of an answer.
std::optional<std::string> headerOf(std::string_view text, std::string_view name) {
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::string_view line = text.substr(at, end - at);
    bool same = line.size() >= name.size();
    for (std::size_t i = 0; same && i < name.size(); ++i) same = lower(line[i]) == name[i];
    if (same) {
      line.remove_prefix(name.size());
      while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
      return std::string(line);
    }
    at = end + 1;
  }
  return std::nullopt;
}

// The gateway's description, by its answer to the question sent to the home network. The answer must come from the place it names.
std::optional<HttpPlace> findRouter() {
  const net::Socket s = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (s == net::kNone) return std::nullopt;
  const sockaddr_in all = net::systemAddress({0xEFFFFFFAu, 1900});
  for (const char* what : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
    const std::string question = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: ") + what + "\r\n\r\n";
    ::sendto(s, question.data(), static_cast<net::Length>(question.size()), 0, reinterpret_cast<const sockaddr*>(&all), sizeof all);
  }
  std::optional<HttpPlace> found;
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(kSearchMilliseconds);
  std::array<char, 2048> bytes;
  while (!found) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
    if (left <= 0 || !net::waitFor(s, static_cast<int>(left))) break;
    sockaddr_in from{};
    net::Length size = sizeof from;
    const auto got = ::recvfrom(s, bytes.data(), static_cast<net::Length>(bytes.size()), 0, reinterpret_cast<sockaddr*>(&from), &size);
    if (got <= 0) continue;
    const std::string_view text(bytes.data(), static_cast<std::size_t>(got));
    if (text.find("InternetGatewayDevice") == std::string_view::npos && text.find("WANIPConnection") == std::string_view::npos) continue;
    const auto url = headerOf(text, "location:");
    const auto place = url ? httpPlaceOf(*url) : std::nullopt;
    if (place && place->address.ip == net::addressOf(from).ip && online::isPrivateIp(place->address.ip)) found = place;
  }
  net::closeSocket(s);
  return found;
}

// One question over HTTP: the answer's text, its head included; empty when there was none in time.
std::string httpAsk(const online::Address& to, const std::string& question) {
  const net::Socket s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s == net::kNone) return {};
#ifdef _WIN32
  u_long on = 1;
  ::ioctlsocket(s, FIONBIO, &on);
#else
  timeval limit{kHttpMilliseconds / 1000, (kHttpMilliseconds % 1000) * 1000};
  ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
#endif
  const sockaddr_in at = net::systemAddress(to);
  ::connect(s, reinterpret_cast<const sockaddr*>(&at), sizeof at);
  std::string answer;
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2 * kHttpMilliseconds);
  if (net::waitFor(s, kHttpMilliseconds, true) && ::send(s, question.data(), static_cast<net::Length>(question.size()), 0) == static_cast<int>(question.size())) {
    std::array<char, 4096> bytes;
    while (answer.size() < kMostReply && std::chrono::steady_clock::now() < until && net::waitFor(s, kHttpMilliseconds)) {
      const auto got = ::recv(s, bytes.data(), static_cast<net::Length>(bytes.size()), 0);
      if (got <= 0) break;
      answer.append(bytes.data(), static_cast<std::size_t>(got));
    }
  }
  net::closeSocket(s);
  return answer;
}

std::string call(const online::Address& router, const RouterService& service, const std::string& action, const std::string& arguments) {
  const std::string body = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + service.type +
                           "\">" + arguments + "</u:" + action + "></s:Body></s:Envelope>\r\n";
  return httpAsk(router, "POST " + service.control + " HTTP/1.0\r\nHOST: " + ipText(router.ip) + ":" + std::to_string(router.port) + "\r\nCONTENT-TYPE: text/xml; charset=\"utf-8\"\r\nSOAPACTION: \"" + service.type + "#" + action +
                             "\"\r\nCONTENT-LENGTH: " + std::to_string(body.size()) + "\r\nCONNECTION: close\r\n\r\n" + body);
}

bool worked(const std::string& answer, const std::string& action) { return answer.find(" 200 ") < 16 && answer.find(action + "Response") != std::string::npos; }

std::string portArguments(std::uint16_t port) { return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>UDP</NewProtocol>"; }

bool openPort(const online::Address& router, const RouterService& service, std::uint16_t outer, const online::Address& local, int lease) {
  return worked(call(router, service, "AddPortMapping",
                     portArguments(outer) + "<NewInternalPort>" + std::to_string(local.port) + "</NewInternalPort><NewInternalClient>" + ipText(local.ip) +
                         "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Kamata</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(lease) + "</NewLeaseDuration>"),
                "AddPortMapping");
}

}  // namespace

std::optional<std::string> xmlValue(std::string_view text, std::string_view tag) {
  const std::string open = "<" + std::string(tag) + ">", close = "</" + std::string(tag) + ">";
  const std::size_t from = text.find(open);
  if (from == std::string_view::npos) return std::nullopt;
  const std::size_t to = text.find(close, from);
  if (to == std::string_view::npos) return std::nullopt;
  std::string_view value = text.substr(from + open.size(), to - from - open.size());
  while (!value.empty() && static_cast<unsigned char>(value.front()) <= ' ') value.remove_prefix(1);
  while (!value.empty() && static_cast<unsigned char>(value.back()) <= ' ') value.remove_suffix(1);
  return std::string(value);
}

std::optional<RouterService> routerServiceOf(std::string_view description) {
  for (std::size_t at = 0; (at = description.find("<service>", at)) != std::string_view::npos;) {
    const std::size_t end = description.find("</service>", at);
    if (end == std::string_view::npos) break;
    const std::string_view service = description.substr(at, end - at);
    at = end;
    const auto type = xmlValue(service, "serviceType");
    auto control = xmlValue(service, "controlURL");
    if (!type || !control || (type->find(":WANIPConnection:") == std::string::npos && type->find(":WANPPPConnection:") == std::string::npos)) continue;
    if (const auto whole = httpPlaceOf(*control)) control = whole->path;   // (a whole address: the calls go to the router's own all the same)
    if (control->empty() || control->front() != '/') control = "/" + *control;
    if (type->find_first_of("\"\r\n<>") != std::string::npos || control->find_first_of(" \r\n") != std::string::npos) continue;
    return RouterService{*type, *control};
  }
  return std::nullopt;
}

std::optional<HttpPlace> httpPlaceOf(std::string_view url) {
  constexpr std::string_view kHttp = "http://";
  if (url.substr(0, kHttp.size()) != kHttp) return std::nullopt;
  url.remove_prefix(kHttp.size());
  const std::size_t slash = std::min(url.find('/'), url.size());
  std::string_view host = url.substr(0, slash);
  HttpPlace place;
  place.path = slash < url.size() ? std::string(url.substr(slash)) : "/";
  if (place.path.find_first_of(" \r\n") != std::string::npos) return std::nullopt;
  unsigned port = 80;
  if (const std::size_t colon = host.find(':'); colon != std::string_view::npos) {
    const std::string_view digits = host.substr(colon + 1);
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), port);
    if (error != std::errc() || end != digits.data() + digits.size() || port == 0 || port > 0xFFFF) return std::nullopt;
    host = host.substr(0, colon);
  }
  const auto ip = ipOf(host);
  if (!ip) return std::nullopt;
  place.address = {*ip, static_cast<std::uint16_t>(port)};
  return place;
}

std::optional<online::Address> RouterJob::mapped() const {
  const std::lock_guard held(lock_);
  return mapped_;
}

void RouterJob::answer(const std::optional<online::Address>& opened) {
  {
    const std::lock_guard held(lock_);
    mapped_ = opened;
  }
  answered = true;
}

void RouterJob::end() {
  {
    const std::lock_guard held(lock_);
    closed_ = true;
  }
  change_.notify_all();
}

bool RouterJob::closed() const {
  const std::lock_guard held(lock_);
  return closed_;
}

bool RouterJob::waitForEnd(int milliseconds) {
  std::unique_lock held(lock_);
  return change_.wait_for(held, std::chrono::milliseconds(milliseconds), [this] { return closed_; });
}

// A while of the room's, at the end of which the firewall is asked. True: the room has closed.
static bool watchUntilEnd(RouterJob& job) {
  if (job.waitForEnd(kFirewallEvery)) return true;
  job.walled = firewallShuts(job.local.port);
  return false;
}

static void askRouter(RouterJob& job) {
  if (job.local.ip == 0 || !online::isPrivateIp(job.local.ip)) return;   // no router between: the address is the PC's own
  const auto place = findRouter();
  if (!place || job.closed()) return;
  const std::string where = ipText(place->address.ip) + ":" + std::to_string(place->address.port);
  const auto service = routerServiceOf(httpAsk(place->address, "GET " + place->path + " HTTP/1.0\r\nHOST: " + where + "\r\nCONNECTION: close\r\n\r\n"));
  if (!service || job.closed()) return;
  const auto outside = xmlValue(call(place->address, *service, "GetExternalIPAddress", ""), "NewExternalIPAddress");
  const auto ip = outside ? ipOf(*outside) : std::nullopt;
  if (!ip || online::isPrivateIp(*ip) || job.closed()) return;
  int lease = kLeaseSeconds;
  std::random_device device;
  const auto anyPort = [&] { return static_cast<std::uint16_t>(20000 + device() % 27000); };
  std::uint16_t outer = job.ownPort ? job.local.port : anyPort();
  bool opened = false;
  for (int i = 0; i < kPortTries && !opened && !job.closed(); ++i) {   // (the port may be another PC's, or be left from a game that ended badly)
    if (i != 0) outer = anyPort();
    opened = openPort(place->address, *service, outer, job.local, lease = kLeaseSeconds) || openPort(place->address, *service, outer, job.local, lease = 0);   // (a router that keeps ports for good only)
  }
  if (!opened) return;
  job.answer(online::Address{*ip, outer});
  for (int waited = 0; !watchUntilEnd(job); waited += kFirewallEvery)
    if (lease != 0 && waited >= lease * 500) {   // half the time it was given: asked for again
      openPort(place->address, *service, outer, job.local, lease);
      waited = 0;
    }
  call(place->address, *service, "DeletePortMapping", portArguments(outer));
}

void runRouterJob(RouterJob& job) {
  if (net::begin()) askRouter(job);
  if (!job.answered) job.answer(std::nullopt);
  while (!watchUntilEnd(job)) {
  }
  job.ended = true;
}

}  // namespace kamata::host::live
