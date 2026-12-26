#pragma once
// The settings menu's Wheel page (RR2 project, ours): what the player does in a race by the part of the steering wheel that does it (host/wheel_bindings.h). OK on a row waits for the wheel to be turned, a pedal or a
// button to be pressed (`capturing`), and the last row forgets them all. State and words only, as the Buttons page's (host/buttons_page.h); how far the wheel turns and how strong its motor is are rows of the Controls page.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "host/overlay_keys.h"
#include "host/wheel_bindings.h"
#include "ui/pc_settings/page.h"

namespace kamata::host {

// The name of the wheel that is plugged in, empty when there is none.
using WheelName = std::function<std::string()>;

class WheelPage {
 public:
  WheelPage(const WheelBindings& bindings, WheelName wheelName) : bindings_(bindings), written_(bindings), wheelName_(std::move(wheelName)) {}

  static constexpr std::size_t kRows = kWheelActions + 1;   // the actions, and the clearing

  const WheelBindings& bindings() const { return bindings_; }
  bool changed() const { return bindings_ != written_; }   // since the page was made or last written
  void commit() { written_ = bindings_; }

  std::optional<WheelAction> capturing() const { return capturing_; }
  void cancelCapture() { capturing_.reset(); }

  // A press with the cursor on `row`, and what the player moved while the page waited. Both answer whether the bindings changed.
  bool press(OverlayKey key, std::size_t row);
  bool captured(const WheelInput& input);

  void show(ui::pc_settings::PageView& view, std::size_t row) const;

 private:
  std::string information(std::size_t row) const;

  WheelBindings bindings_, written_;
  WheelName wheelName_;
  std::optional<WheelAction> capturing_;
};

}  // namespace kamata::host
