#include "online/typing.h"

#include <algorithm>
#include <utility>

namespace kamata::online {

namespace {
constexpr int kSamplesKept = 3;           // the window samples the controls before the page's tick, so a page in front always renews its wish in time
constexpr std::size_t kMostTyped = 256;   // a paste can be anything
}  // namespace

void Typing::want() {
  const std::lock_guard guard(lock_);
  if (wanted_ == 0) typed_.clear();
  wanted_ = kSamplesKept;
}

std::string Typing::take() {
  const std::lock_guard guard(lock_);
  return std::exchange(typed_, {});
}

void Typing::copyOut(std::string_view text) {
  const std::lock_guard guard(lock_);
  copy_ = text;
}

void Typing::tick() {
  const std::lock_guard guard(lock_);
  if (wanted_ > 0) --wanted_;
}

bool Typing::wanted() const {
  const std::lock_guard guard(lock_);
  return wanted_ > 0;
}

void Typing::typed(std::string_view text) {
  const std::lock_guard guard(lock_);
  if (wanted_ > 0) typed_.append(text.substr(0, kMostTyped - std::min(kMostTyped, typed_.size())));
}

std::string Typing::takeCopy() {
  const std::lock_guard guard(lock_);
  return std::exchange(copy_, {});
}

Typing& typing() {
  static Typing keyboard;
  return keyboard;
}

}  // namespace kamata::online
