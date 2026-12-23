#include "host/buttons_page.h"

namespace kamata::host {

namespace {

constexpr std::size_t kResetRow = kBoundActions;
constexpr const char* kColumns[kBoundDevices] = {"Keyboard 1", "Gamepad 1", "Keyboard 2", "Gamepad 2"};
constexpr const char* kNothing = "---";

}  // namespace

bool ButtonsPage::press(OverlayKey key, std::size_t row) {
  if (key == OverlayKey::Left || key == OverlayKey::Right) {
    column_ = (column_ + (key == OverlayKey::Right ? 1 : kBoundDevices - 1)) % kBoundDevices;
    return false;
  }
  if (key != OverlayKey::Confirm) return false;
  if (row == kResetRow) {
    const ControlBindings before = bindings_;
    bindings_.reset(device());
    return bindings_ != before;
  }
  capturing_ = actionOnDevice(device(), static_cast<BoundAction>(row));
  refused_ = false;
  capturedRow_ = row;
  return false;
}

bool ButtonsPage::captured(InputCode input, PadLayout layout) {
  if (!capturing_) return false;
  const ControlBindings before = bindings_;
  refused_ = !bindings_.bind(device(), static_cast<BoundAction>(capturedRow_), input, layout);
  capturing_ = refused_;
  return bindings_ != before;
}

std::string ButtonsPage::cell(BoundDevice device, std::size_t row, PadLayout layout) const {
  if (row == kResetRow) return "Reset";
  if (capturing_ && device == this->device() && row == capturedRow_) return "Press...";
  std::string out;
  std::size_t shown = 0;
  for (const InputCode input : bindings_.inputs(device, static_cast<BoundAction>(row), layout)) {
    if (input == 0 || shown == 2) break;   // a third one (the keypad's Enter) works, but the column has no room for its name
    std::string label = !isGamepad(device) && keyLabel_ ? keyLabel_(input) : std::string();
    if (label.empty()) label = inputLabel(device, input);
    out += (shown++ == 0 ? "" : " / ") + label;
  }
  return out.empty() ? kNothing : out;
}

std::string ButtonsPage::information(std::size_t row) const {
  const bool pad = isGamepad(device()), second = device() == BoundDevice::SecondGamepad;
  if (capturing_ && refused_) return "Kamata keeps that one for itself. Press another, or Escape to leave it as it was.";
  if (capturing_ && second) return "Press the new button on the second player's controller. Escape leaves it as it was.";
  if (capturing_) return pad ? "Press the new button on the controller. Select or Escape leaves it as it was." : "Press the new key. Escape leaves it as it was.";
  if (row == kResetRow) return "OK puts this column back to the buttons Kamata comes with.";
  if (!actionOnDevice(device(), static_cast<BoundAction>(row))) return "The second player has no view button.";
  if (second) return "The second controller plugged in. OK, then press the new button on it. The left stick always steers.";
  if (pad) return "OK, then press the new button. For the race, with Type A in the game's controller setup; the left stick always steers.";
  return "OK, then press the new key. For the race: the menus keep their own keys, and Escape always pauses.";
}

void ButtonsPage::show(ui::pc_settings::PageView& view, std::size_t row, PadLayout layout) const {
  for (const char* column : kColumns) view.columns.emplace_back(column);
  for (std::size_t r = 0; r < kRows; ++r) {
    ui::pc_settings::PageRow out;
    out.label = r == kResetRow ? "Defaults" : std::string(actionLabel(static_cast<BoundAction>(r)));
    for (std::size_t d = 0; d < kBoundDevices; ++d) out.choices.push_back(cell(static_cast<BoundDevice>(d), r, layout));
    out.chosen = static_cast<int>(column_);
    view.rows.push_back(std::move(out));
  }
  view.info = information(row);
}

}  // namespace kamata::host
