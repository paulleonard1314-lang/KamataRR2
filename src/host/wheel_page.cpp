#include "host/wheel_page.h"

namespace kamata::host {

namespace {

constexpr std::size_t kClearRow = kWheelActions;

}  // namespace

bool WheelPage::press(OverlayKey key, std::size_t row) {
  if (key != OverlayKey::Confirm) return false;
  if (row == kClearRow) {
    const bool had = bindings_.any();
    bindings_ = {};
    return had;
  }
  if (!wheelName_ || wheelName_().empty()) return false;   // nothing to wait for
  capturing_ = static_cast<WheelAction>(row);
  return false;
}

bool WheelPage::captured(const WheelInput& input) {
  if (!capturing_) return false;
  const WheelBindings before = bindings_;
  if (bindings_.bind(*capturing_, input)) capturing_.reset();
  return bindings_ != before;
}

std::string WheelPage::information(std::size_t row) const {
  if (capturing_ == WheelAction::Steer) return "Turn the wheel to the right. Escape leaves it as it was.";
  if (capturing_ == WheelAction::Accelerate || capturing_ == WheelAction::Brake) return "Press the pedal slowly, all the way. Escape leaves it as it was.";
  if (capturing_) return "Press the button or the paddle on the wheel. Escape leaves it as it was.";
  if (row == kClearRow) return "OK forgets the wheel. How far it turns and its force are on the Controls page.";
  const std::string wheel = wheelName_ ? wheelName_() : std::string();
  if (wheel.empty()) return "No steering wheel is plugged in.";
  return wheel + ". OK, then turn the wheel or press the pedal or button for this row.";
}

void WheelPage::show(ui::pc_settings::PageView& view, std::size_t row) const {
  view.columns.emplace_back("Steering wheel");
  for (std::size_t r = 0; r < kRows; ++r) {
    ui::pc_settings::PageRow out;
    const auto action = static_cast<WheelAction>(r);
    out.label = r == kClearRow ? "Clear" : std::string(wheelActionLabel(action));
    std::string cell = r == kClearRow ? "Forget all" : capturing_ == action ? "Waiting..." : wheelInputLabel(bindings_.of(action));
    out.choices.push_back(cell.empty() ? "---" : std::move(cell));
    out.chosen = 0;
    view.rows.push_back(std::move(out));
  }
  view.info = information(row);
}

}  // namespace kamata::host
