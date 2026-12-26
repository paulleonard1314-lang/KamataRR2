#include "host/wheel_bindings.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <vector>

namespace kamata::host {

namespace {

struct ActionName {
  std::string_view word, label;
};
constexpr std::array<ActionName, kWheelActions> kNames = {{{"steer", "Steering"}, {"accelerate", "Accelerate"}, {"brake", "Brake"}, {"gear_up", "Gear up"}, {"gear_down", "Gear down"}, {"view", "View / Back"},
                                                          {"look_back", "Look back"}, {"pause", "Pause / OK"}}};

constexpr int kFullTravel = 32767;
constexpr int kMeantTurn = 8000;       // an eighth of the whole turn: about 110 degrees of a 900 degree wheel
constexpr int kMeantPress = 16000;     // a quarter of a pedal's travel
constexpr int kExtreme = 20000;        // an axis resting past this rests at its end
constexpr int kUnreadYet = 3000;       // a pedal that has not been touched reads the middle on some drivers

std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

std::vector<std::string_view> split(std::string_view s, char by) {
  std::vector<std::string_view> out;
  for (;;) {
    const std::size_t at = s.find(by);
    out.push_back(trimmed(s.substr(0, at)));
    if (at == std::string_view::npos) return out;
    s.remove_prefix(at + 1);
  }
}

template <class Number>
bool read(std::string_view s, Number& out, int base = 10) {
  const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), out, base);
  return error == std::errc{} && end == s.data() + s.size();
}

std::string hex4(std::uint16_t value) {
  std::string out(4, '0');
  for (std::size_t i = 0; i < 4; ++i) out[3 - i] = "0123456789abcdef"[(value >> (4 * i)) & 0xF];
  return out;
}

std::string textOf(const WheelInput& in) {
  const std::string head = hex4(in.device.vendor) + ":" + hex4(in.device.product) + "/", index = std::to_string(in.index);
  switch (in.kind) {
    case WheelInput::Kind::Axis: return head + "a" + index + "/" + std::to_string(in.rest) + "/" + std::to_string(in.full);
    case WheelInput::Kind::Button: return head + "b" + index;
    case WheelInput::Kind::Hat: return head + "h" + index + "/" + std::to_string(in.hat);
    case WheelInput::Kind::None: break;
  }
  return {};
}

std::optional<WheelInput> inputOf(std::string_view text) {
  const std::vector<std::string_view> parts = split(text, '/');
  if (parts.size() < 2 || parts[0].size() != 9 || parts[0][4] != ':' || parts[1].size() < 2) return std::nullopt;
  WheelInput in;
  if (!read(parts[0].substr(0, 4), in.device.vendor, 16) || !read(parts[0].substr(5), in.device.product, 16) || !read(parts[1].substr(1), in.index)) return std::nullopt;
  const char kind = parts[1].front();
  if (kind == 'a' && parts.size() == 4 && read(parts[2], in.rest) && read(parts[3], in.full) && std::abs(in.full - in.rest) >= kMeantPress) in.kind = WheelInput::Kind::Axis;
  else if (kind == 'b' && parts.size() == 2) in.kind = WheelInput::Kind::Button;
  else if (kind == 'h' && parts.size() == 3 && read(parts[2], in.hat) && (in.hat == 1 || in.hat == 2 || in.hat == 4 || in.hat == 8)) in.kind = WheelInput::Kind::Hat;
  else return std::nullopt;
  return in;
}

// The same part of the same device: two pedals on one axis (each its own way) are two.
bool samePart(const WheelInput& a, const WheelInput& b) {
  if (a.kind != b.kind || a.kind == WheelInput::Kind::None || a.device != b.device || a.index != b.index) return false;
  return a.kind != WheelInput::Kind::Axis ? a.hat == b.hat : (a.full > a.rest) == (b.full > b.rest);
}

}  // namespace

std::string_view wheelActionLabel(WheelAction action) { return kNames[static_cast<std::size_t>(action)].label; }

std::string wheelInputLabel(const WheelInput& input) {
  const std::string number = std::to_string(input.index + 1);
  switch (input.kind) {
    case WheelInput::Kind::Axis: return "Axis " + number;
    case WheelInput::Kind::Button: return "Button " + number;
    case WheelInput::Kind::Hat: return std::string("Pad ") + (input.hat == 1 ? "up" : input.hat == 2 ? "right" : input.hat == 4 ? "down" : "left");
    case WheelInput::Kind::None: break;
  }
  return {};
}

bool WheelBindings::bind(WheelAction action, const WheelInput& input) {
  if (input.kind == WheelInput::Kind::None || (action == WheelAction::Steer && input.kind != WheelInput::Kind::Axis)) return false;
  for (WheelInput& other : inputs_) {
    if (samePart(other, input)) other = {};
  }
  inputs_[static_cast<std::size_t>(action)] = input;
  return true;
}

bool WheelBindings::uses(WheelDeviceId device) const {
  return std::any_of(inputs_.begin(), inputs_.end(), [&](const WheelInput& in) { return in.kind != WheelInput::Kind::None && in.device == device; });
}

std::string WheelBindings::text() const {
  std::string out;
  for (std::size_t a = 0; a < kWheelActions; ++a) {
    if (inputs_[a].kind == WheelInput::Kind::None) continue;
    out += (out.empty() ? "" : ", ") + std::string(kNames[a].word) + "=" + textOf(inputs_[a]);
  }
  return out;
}

std::optional<WheelBindings> WheelBindings::parse(std::string_view text, std::string& why) {
  WheelBindings out;
  if (trimmed(text).empty()) return out;
  for (const std::string_view item : split(text, ',')) {
    why = "wheel is a list like steer=046d:c24f/a0/0/32767, gear_up=046d:c24f/b4 (\"" + std::string(item) + "\" is not one of its items)";
    const std::size_t equals = item.find('=');
    if (equals == std::string_view::npos) return std::nullopt;
    const auto name = std::find_if(kNames.begin(), kNames.end(), [&](const ActionName& n) { return n.word == trimmed(item.substr(0, equals)); });
    const std::optional<WheelInput> input = inputOf(trimmed(item.substr(equals + 1)));
    if (name == kNames.end() || !input || !out.bind(static_cast<WheelAction>(name - kNames.begin()), *input)) return std::nullopt;
  }
  why.clear();
  return out;
}

void WheelCapture::wait(std::optional<WheelAction> action, const WheelBindings& now) {
  action_ = action;
  now_ = now;
  for (auto& [id, axis] : axes_) {
    axis.start = axis.value;
    axis.nearest = std::abs(axis.value - axis.home);
  }
}

void WheelCapture::forget(WheelDeviceId device) {
  std::erase_if(axes_, [&](const auto& entry) { return entry.first.first == device; });
}

std::optional<WheelInput> WheelCapture::axis(AxisId id, std::int16_t value) {
  const auto [at, first] = axes_.try_emplace(id, Axis{value, value, value, 0});
  Axis& axis = at->second;
  if (first) return std::nullopt;
  const int before = std::exchange(axis.value, static_cast<int>(value));
  // An untouched pedal that read the middle jumps to where it really rests with its first movement.
  if (std::abs(axis.home) < kUnreadYet && std::abs(before) < kUnreadYet && std::abs(axis.value) > kExtreme) {
    axis.home = axis.start = axis.value;
    axis.nearest = 0;
    return std::nullopt;
  }
  if (!action_) return std::nullopt;
  const auto bound = [&](WheelAction action) {
    const WheelInput& in = now_.of(action);
    return in.kind == WheelInput::Kind::Axis && in.device == id.first && in.index == id.second;
  };
  WheelInput found{WheelInput::Kind::Axis, id.first, id.second, 0, 0, 0};
  if (*action_ == WheelAction::Steer) {
    const int turned = axis.value - axis.start;
    if (bound(WheelAction::Accelerate) || bound(WheelAction::Brake) || std::abs(axis.home) > kExtreme || std::abs(turned) < kMeantTurn) return std::nullopt;
    found.full = static_cast<std::int16_t>(turned > 0 ? kFullTravel : -kFullTravel);
    return found;
  }
  if (bound(WheelAction::Steer)) return std::nullopt;
  const int away = std::abs(axis.value - axis.home);
  axis.nearest = std::min(axis.nearest, away);   // a pedal still held from the row before has to be let go first
  if (away < axis.nearest + kMeantPress) return std::nullopt;
  const bool up = axis.value > axis.home;
  if (std::abs(axis.home) > kExtreme) found.rest = static_cast<std::int16_t>(axis.home > 0 ? kFullTravel : -kFullTravel);
  found.full = static_cast<std::int16_t>(up ? kFullTravel : -kFullTravel);
  return found;
}

std::optional<WheelInput> WheelCapture::button(WheelDeviceId device, std::uint8_t index) const {
  if (!action_ || *action_ == WheelAction::Steer) return std::nullopt;
  return WheelInput{WheelInput::Kind::Button, device, index, 0, 0, 0};
}

std::optional<WheelInput> WheelCapture::hat(WheelDeviceId device, std::uint8_t index, std::uint8_t direction) const {
  if (!action_ || *action_ == WheelAction::Steer || (direction != 1 && direction != 2 && direction != 4 && direction != 8)) return std::nullopt;
  return WheelInput{WheelInput::Kind::Hat, device, index, direction, 0, 0};
}

}  // namespace kamata::host
