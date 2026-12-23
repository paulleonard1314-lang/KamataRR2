#pragma once
// The settings menu's Buttons page (RR2 project, ours): a table of what the player does in a race by what does it, a column for the first player's keyboard, one for the gamepads and one for the second player's keyboard.
// OK on a cell waits for the new key or button (`capturing`; the window sends the next one pressed: `Window::captureInput`), and the last row puts a column back to its defaults. State and words only: the menu
// (host/settings_menu.h) owns the cursor's row and the writing, the window the devices.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "host/control_bindings.h"
#include "host/overlay_keys.h"
#include "ui/pc_settings/page.h"

namespace kamata::host {

// The name of a key on the player's own keyboard layout, empty when the game's fonts cannot write it (then `inputLabel`'s).
using KeyLabel = std::function<std::string(InputCode)>;

class ButtonsPage {
 public:
  ButtonsPage(const ControlBindings& bindings, KeyLabel keyLabel) : bindings_(bindings), written_(bindings), keyLabel_(std::move(keyLabel)) {}

  static constexpr std::size_t kRows = kBoundActions + 1;   // the actions, and the reset

  const ControlBindings& bindings() const { return bindings_; }
  bool changed() const { return bindings_ != written_; }   // since the page was made or last written
  void commit() { written_ = bindings_; }

  // The device whose next key or button the page waits for, none when it waits for nothing.
  std::optional<BoundDevice> capturing() const { return capturing_ ? std::optional<BoundDevice>(device()) : std::nullopt; }
  void cancelCapture() { capturing_ = refused_ = false; }

  // A press with the cursor on `row` (Left, Right or Confirm; nothing else is the page's). Both answer whether the bindings changed.
  bool press(OverlayKey key, std::size_t row);
  // The key or button pressed while the page waited: bound, or refused when it is one of Kamata's own (the page goes on waiting and says so).
  bool captured(InputCode input, PadLayout layout);

  // The page's columns, rows and information line.
  void show(ui::pc_settings::PageView& view, std::size_t row, PadLayout layout) const;

 private:
  BoundDevice device() const { return static_cast<BoundDevice>(column_); }
  std::string cell(BoundDevice device, std::size_t row, PadLayout layout) const;
  std::string information(std::size_t row) const;

  ControlBindings bindings_, written_;
  KeyLabel keyLabel_;
  std::size_t column_ = 0;
  std::size_t capturedRow_ = 0;   // the row that waits
  bool capturing_ = false, refused_ = false;
};

}  // namespace kamata::host
