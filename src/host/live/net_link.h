#pragma once
// The online room's sockets (online/address.h `Link`): one UDP socket, a thread that gives the room its turns and its datagrams, the public servers that say the address the internet sees the socket at, and the home router asked to
// open the room's port (router_port.h). Nothing here is a server of ours and nothing is sent anywhere but there and to the other player.
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "online/address.h"
#include "online/room.h"

namespace kamata::host::live {

struct RouterJob;
struct NamesJob;

class NetLink final : public online::Link {
 public:
  explicit NetLink(online::Room& room);
  ~NetLink() override;
  NetLink(const NetLink&) = delete;
  NetLink& operator=(const NetLink&) = delete;

  void open(bool makesRoom) override;
  void close() override;
  void send(const online::Address& to, std::span<const std::uint8_t> bytes) override;
  void sendNear(const online::Address& to, std::span<const std::uint8_t> bytes) override;

 private:
  void run();
  void joinEnded();

  online::Room& room_;
  std::atomic<std::intptr_t> socket_{-1};
  std::atomic<bool> stop_{false};
  std::thread thread_;
  // The names of the public servers, asked for on a thread of their own: the system may take many seconds to say it does not know one, and the room's thread must be able to end at once.
  std::shared_ptr<NamesJob> names_;
  struct Worker {
    std::shared_ptr<RouterJob> job;
    std::thread thread;
  };
  std::vector<Worker> workers_;   // the routers asked: each takes its port back when its room has closed, which may be after the next one opens
};

}  // namespace kamata::host::live
