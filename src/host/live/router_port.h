#pragma once
// Asks the home router to open the online room's port (UPnP: the question to the network's gateway, its description, and two calls of its port service), and to close it when the room ends. Many routers do it, many do not or have it
// turned off; then the room has the address the public servers see (online/room.h). Everything is said on the home network alone.
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "online/address.h"

namespace kamata::host::live {

struct RouterJob {
  online::Address local;                 // the PC's own, with the room's port
  bool ownPort = true;                   // the router's port is asked to be the same (else any: another PC of the home may have the room's)
  std::atomic<bool> walled{false};       // firewall_state.h, asked again and again while the room is open
  std::atomic<bool> answered{false};     // `mapped` says what came of it
  std::atomic<bool> ended{false};        // the job is through
  std::optional<online::Address> mapped() const;
  void answer(const std::optional<online::Address>& opened);
  void end();                            // the room has closed
  bool waitForEnd(int milliseconds);     // true: it has
  bool closed() const;

 private:
  mutable std::mutex lock_;
  std::condition_variable change_;
  std::optional<online::Address> mapped_;
  bool closed_ = false;
};

// The whole of it, on a thread of its own: asks, opens, says so, waits for the room to close and takes the port back. Each step has a time limit.
void runRouterJob(RouterJob& job);

// The parts that read what a router wrote, for the test.
struct RouterService {
  std::string type;      // the port service's name, as its calls must have it
  std::string control;   // the path its calls go to
};
std::optional<RouterService> routerServiceOf(std::string_view description);
std::optional<std::string> xmlValue(std::string_view text, std::string_view tag);   // the text of the first element `tag`
struct HttpPlace {
  online::Address address;
  std::string path;
};
std::optional<HttpPlace> httpPlaceOf(std::string_view url);   // "http://192.168.0.1:5000/desc.xml"; none for a host that is a name

}  // namespace kamata::host::live
