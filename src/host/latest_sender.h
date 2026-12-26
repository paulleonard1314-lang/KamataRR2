#pragma once
// A device's levels sent off the tick (K10 deck pacing, docs/status/k10/deck-pacing.md 1): the thread behind the gamepad's motors (host/rumble_sender.h, which says why) and a steering wheel's (live/wheel_devices.h).
// `post` only stores the newest levels; a thread of its own makes the platform call, and only when they differ from the ones it last sent. Levels posted and replaced before the thread looked at them are never sent
// (no queue to grow). `Levels` compares with ==, and `Levels{}` is at rest.
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace kamata::host {

// The platform's side: one call that sets the levels. Called from the sender's thread only. A device that cannot do it is the platform's to ignore: nothing is retried and the race plays on.
template <class Levels>
class LevelsDevice {
 public:
  virtual ~LevelsDevice() = default;
  virtual void send(const Levels& levels) = 0;
};

template <class Levels>
class LatestSender {
 public:
  // Starts the thread. `device` outlives the sender.
  explicit LatestSender(LevelsDevice<Levels>& device) : device_(device), thread_([this] { run(); }) {}
  ~LatestSender() { stop(); }
  LatestSender(const LatestSender&) = delete;
  LatestSender& operator=(const LatestSender&) = delete;

  // What the device should do from now on: stored, and sent when it differs from what was last sent. Cheap and never waits for the platform. Ignored after `stop`.
  void post(const Levels& levels) {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_ || levels == wanted_) return;
      wanted_ = levels;
    }
    wake_.notify_one();
  }

  // The device is another one (or was away): nothing of what was sent holds for it, so the levels wanted are sent again when they are not at rest (a device starts at rest).
  void forget() {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      sent_ = {};
      ++epoch_;
    }
    wake_.notify_one();
  }

  // Waits until the levels wanted have been sent and no call is in flight (for tests: the run never waits for the platform).
  void settle() {
    std::unique_lock<std::mutex> lock(mutex_);
    settled_.wait(lock, [&] { return !sending_ && wanted_ == sent_; });
  }

  // Sends the rest when the device is not at rest, ends the thread. Called by the destructor; calls after it do nothing. One owner thread (the window's) calls it.
  void stop() {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) return;
      stopping_ = true;
      wanted_ = {};   // the thread sends this when the device is not at rest, and ends
    }
    wake_.notify_one();
    if (thread_.joinable()) thread_.join();
  }

 private:
  void run() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
      wake_.wait(lock, [&] { return stopping_ || wanted_ != sent_; });
      if (wanted_ == sent_) return;   // stopping, and at rest
      const Levels next = wanted_;
      const std::uint64_t epoch = epoch_;
      sending_ = true;
      lock.unlock();
      device_.send(next);   // the platform's call, with the lock free: `post` never waits for it
      lock.lock();
      sending_ = false;
      if (epoch == epoch_) sent_ = next;
      settled_.notify_all();
    }
  }

  LevelsDevice<Levels>& device_;
  std::mutex mutex_;
  std::condition_variable wake_;     // the thread waits for levels to send, or for the stop
  std::condition_variable settled_;  // `settle` waits for the thread to catch up
  Levels wanted_{}, sent_{};
  std::uint64_t epoch_ = 0;          // counts `forget`: a call that was in flight across one says nothing about the new device
  bool sending_ = false, stopping_ = false;
  std::thread thread_;               // last: it starts when the rest is made
};

}  // namespace kamata::host
