#include "host/control_bindings.h"

#include <algorithm>
#include <vector>

namespace kamata::host {

namespace {

struct Named {
  InputCode code;
  std::string_view word, label;   // as kamata.ini writes it, and as the menu shows it
};

constexpr InputCode pad(PadInput input) { return static_cast<InputCode>(input); }

constexpr Named kPadInputs[] = {
    {pad(PadInput::DpadLeft), "left", "Pad left"}, {pad(PadInput::DpadRight), "right", "Pad right"}, {pad(PadInput::DpadUp), "up", "Pad up"}, {pad(PadInput::DpadDown), "down", "Pad down"},
    {pad(PadInput::South), "cross", "Cross (A)"}, {pad(PadInput::East), "circle", "Circle (B)"}, {pad(PadInput::West), "square", "Square (X)"}, {pad(PadInput::North), "triangle", "Triangle (Y)"},
    {pad(PadInput::Start), "start", "Start"}, {pad(PadInput::LeftShoulder), "l1", "L1"}, {pad(PadInput::RightShoulder), "r1", "R1"}, {pad(PadInput::LeftTrigger), "l2", "L2"},
    {pad(PadInput::RightTrigger), "r2", "R2"}, {pad(PadInput::LeftStickClick), "l3", "L3"}, {pad(PadInput::RightStickClick), "r3", "R3"}, {pad(PadInput::RightStickLeft), "rs_left", "R Stick left"},
    {pad(PadInput::RightStickRight), "rs_right", "R Stick right"}, {pad(PadInput::RightStickUp), "rs_up", "R Stick up"}, {pad(PadInput::RightStickDown), "rs_down", "R Stick down"},
};

// The keys that can be bound, by USB usage number. Not here, so never bound: Escape (it always pauses), the function keys (F1 the settings menu, F11 full screen, the developer's), Alt (Alt+Enter, Alt+Tab) and the Windows key.
constexpr Named kKeys[] = {
    {4, "a", "A"}, {5, "b", "B"}, {6, "c", "C"}, {7, "d", "D"}, {8, "e", "E"}, {9, "f", "F"}, {10, "g", "G"}, {11, "h", "H"}, {12, "i", "I"}, {13, "j", "J"}, {14, "k", "K"}, {15, "l", "L"}, {16, "m", "M"},
    {17, "n", "N"}, {18, "o", "O"}, {19, "p", "P"}, {20, "q", "Q"}, {21, "r", "R"}, {22, "s", "S"}, {23, "t", "T"}, {24, "u", "U"}, {25, "v", "V"}, {26, "w", "W"}, {27, "x", "X"}, {28, "y", "Y"}, {29, "z", "Z"},
    {30, "1", "1"}, {31, "2", "2"}, {32, "3", "3"}, {33, "4", "4"}, {34, "5", "5"}, {35, "6", "6"}, {36, "7", "7"}, {37, "8", "8"}, {38, "9", "9"}, {39, "0", "0"},
    {40, "enter", "Enter"}, {42, "backspace", "Backspace"}, {43, "tab", "Tab"}, {44, "space", "Space"}, {45, "minus", "-"}, {46, "equals", "Key 46"}, {47, "left_bracket", "Key 47"}, {48, "right_bracket", "Key 48"},
    {49, "backslash", "Key 49"}, {50, "hash_key", "Key 50"}, {51, "semicolon", "Key 51"}, {52, "quote", "Key 52"}, {53, "grave", "Key 53"}, {54, "comma", "Comma"}, {55, "period", "Period"}, {56, "slash", "Slash"},
    {57, "caps_lock", "Caps Lock"}, {73, "insert", "Insert"}, {74, "home", "Home"}, {75, "page_up", "Page up"}, {76, "delete", "Delete"}, {77, "end", "End"}, {78, "page_down", "Page down"},
    {79, "right", "Right"}, {80, "left", "Left"}, {81, "down", "Down"}, {82, "up", "Up"},
    {84, "kp_divide", "Num /"}, {85, "kp_multiply", "Num X"}, {86, "kp_minus", "Num -"}, {87, "kp_plus", "Num plus"}, {88, "kp_enter", "Num enter"}, {89, "kp_1", "Num 1"}, {90, "kp_2", "Num 2"}, {91, "kp_3", "Num 3"},
    {92, "kp_4", "Num 4"}, {93, "kp_5", "Num 5"}, {94, "kp_6", "Num 6"}, {95, "kp_7", "Num 7"}, {96, "kp_8", "Num 8"}, {97, "kp_9", "Num 9"}, {98, "kp_0", "Num 0"}, {99, "kp_period", "Num ."},
    {100, "iso", "Key 100"}, {133, "kp_comma", "Num comma"}, {135, "abnt", "Key 135"}, {224, "left_ctrl", "L Ctrl"}, {225, "left_shift", "L Shift"}, {228, "right_ctrl", "R Ctrl"}, {229, "right_shift", "R Shift"},
};

struct ActionName {
  std::string_view word, label;
};
constexpr std::array<ActionName, kBoundActions> kActionNames = {{{"steer_left", "Steer left"}, {"steer_right", "Steer right"}, {"accelerate", "Accelerate"}, {"brake", "Brake"}, {"gear_up", "Gear up"},
                                                                {"gear_down", "Gear down"}, {"view", "View"}, {"look_back", "Look back"}, {"pause", "Pause"}}};
constexpr std::array<std::string_view, kBoundDevices> kDeviceWords = {"keyboard", "gamepad", "keyboard2", "gamepad2"};

const Named* named(BoundDevice device, InputCode code) {
  const auto find = [code](const auto& table) -> const Named* {
    for (const Named& n : table) if (n.code == code) return &n;
    return nullptr;
  };
  return isGamepad(device) ? find(kPadInputs) : find(kKeys);
}

// The defaults, in the order of `BoundAction`: the keys of README's list, and the two pad layouts.
constexpr std::array<ActionInputs, kBoundActions> kKeyboard = {{{80, 4}, {79, 7}, {82, 26}, {81, 22}, {8}, {20}, {25}, {6}, {40, 44, 88}}};
constexpr std::array<ActionInputs, kBoundActions> kSecondKeyboard = {{{13}, {15}, {12}, {14}, {18}, {24}, {}, {17}, {19}}};
constexpr std::array<ActionInputs, kBoundActions> kGamePad = {{{pad(PadInput::DpadLeft)}, {pad(PadInput::DpadRight)}, {pad(PadInput::South)}, {pad(PadInput::West)}, {pad(PadInput::RightShoulder)},
                                                              {pad(PadInput::LeftShoulder)}, {pad(PadInput::North)}, {pad(PadInput::LeftTrigger), pad(PadInput::RightTrigger)}, {pad(PadInput::Start)}}};

ActionInputs defaultInputs(BoundDevice device, BoundAction action, PadLayout layout) {
  if (!actionOnDevice(device, action)) return {};
  const auto at = static_cast<std::size_t>(action);
  if (device == BoundDevice::Keyboard) return kKeyboard[at];
  if (device == BoundDevice::SecondKeyboard) return kSecondKeyboard[at];
  if (layout == PadLayout::Analog) {   // the triggers are the pedals (Cross and Square too) and Circle looks back
    if (action == BoundAction::Accelerate) return {pad(PadInput::RightTrigger), pad(PadInput::South)};
    if (action == BoundAction::Brake) return {pad(PadInput::LeftTrigger), pad(PadInput::West)};
    if (action == BoundAction::LookBack) return {pad(PadInput::East)};
  }
  return kGamePad[at];
}

// Calls `use(device, action)` for every action that shares `device`'s inputs: the two keyboards are one, a gamepad is its own.
template <class Use>
void forEachSharing(BoundDevice device, Use use) {
  for (std::size_t d = 0; d < kBoundDevices; ++d) {
    const auto other = static_cast<BoundDevice>(d);
    if (other != device && (isGamepad(other) || isGamepad(device))) continue;
    for (std::size_t a = 0; a < kBoundActions; ++a) use(other, static_cast<BoundAction>(a));
  }
}

std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

}  // namespace

bool actionOnDevice(BoundDevice device, BoundAction action) { return action != BoundAction::View || device == BoundDevice::Keyboard || device == BoundDevice::Gamepad; }
bool canBind(BoundDevice device, InputCode input) { return named(device, input) != nullptr; }
std::string_view actionLabel(BoundAction action) { return kActionNames[static_cast<std::size_t>(action)].label; }
std::string_view inputLabel(BoundDevice device, InputCode input) {
  const Named* n = named(device, input);
  return n != nullptr ? n->label : std::string_view{};
}

bool ControlBindings::taken(BoundDevice device, InputCode input) const {
  bool found = false;
  forEachSharing(device, [&](BoundDevice d, BoundAction a) { found = found || chosen(d, a) == input; });
  return found;
}

ActionInputs ControlBindings::inputs(BoundDevice device, BoundAction action, PadLayout layout) const {
  if (const InputCode mine = chosen(device, action); mine != 0) return {mine};
  ActionInputs out{};
  std::size_t count = 0;
  for (const InputCode input : defaultInputs(device, action, layout)) {
    if (input != 0 && !taken(device, input)) out[count++] = input;
  }
  return out;
}

bool ControlBindings::bind(BoundDevice device, BoundAction action, InputCode input, PadLayout layout) {
  if (!actionOnDevice(device, action) || !canBind(device, input)) return false;
  const ControlBindings before = *this;
  const InputCode had = inputs(device, action, layout)[0];
  forEachSharing(device, [&](BoundDevice d, BoundAction a) {
    if (chosen(d, a) == input) chosen(d, a) = 0;
  });
  chosen(device, action) = input;
  forEachSharing(device, [&](BoundDevice d, BoundAction a) {
    const bool emptied = inputs(d, a, layout)[0] == 0 && before.inputs(d, a, layout)[0] != 0;
    if (emptied && had != 0 && !taken(device, had)) chosen(d, a) = had;
  });
  return true;
}

void ControlBindings::reset(BoundDevice device) {
  chosen_[static_cast<std::size_t>(device)] = {};
  for (std::size_t a = 0; a < kBoundActions; ++a) {
    for (const InputCode input : defaultInputs(device, static_cast<BoundAction>(a), PadLayout::Game)) {
      forEachSharing(device, [&](BoundDevice d, BoundAction other) {
        if (chosen(d, other) == input) chosen(d, other) = 0;
      });
    }
  }
}

std::string ControlBindings::text() const {
  std::string out;
  for (std::size_t d = 0; d < kBoundDevices; ++d) {
    for (std::size_t a = 0; a < kBoundActions; ++a) {
      const Named* n = named(static_cast<BoundDevice>(d), chosen_[d][a]);
      if (n == nullptr) continue;
      if (!out.empty()) out += ", ";
      out += std::string(kDeviceWords[d]) + "." + std::string(kActionNames[a].word) + "=" + std::string(n->word);
    }
  }
  return out;
}

std::optional<ControlBindings> ControlBindings::parse(std::string_view text, std::string& why) {
  ControlBindings out;
  text = trimmed(text);
  while (!text.empty()) {
    const std::size_t comma = text.find(',');
    const std::string_view item = trimmed(text.substr(0, comma));
    text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);
    const std::size_t dot = item.find('.'), equals = item.find('=');
    why = "bindings is a list like keyboard.accelerate=space, gamepad.brake=l2 (\"" + std::string(item) + "\" is not one of its items)";
    if (dot == std::string_view::npos || equals == std::string_view::npos || equals < dot) return std::nullopt;
    const std::string_view deviceWord = trimmed(item.substr(0, dot)), actionWord = trimmed(item.substr(dot + 1, equals - dot - 1)), inputWord = trimmed(item.substr(equals + 1));
    const auto device = std::find(kDeviceWords.begin(), kDeviceWords.end(), deviceWord);
    const auto action = std::find_if(kActionNames.begin(), kActionNames.end(), [&](const ActionName& n) { return n.word == actionWord; });
    if (device == kDeviceWords.end() || action == kActionNames.end()) return std::nullopt;
    const auto d = static_cast<BoundDevice>(device - kDeviceWords.begin());
    const auto a = static_cast<BoundAction>(action - kActionNames.begin());
    InputCode code = 0;
    const auto look = [&](const auto& table) {
      for (const Named& n : table) if (n.word == inputWord) code = n.code;
    };
    if (isGamepad(d)) look(kPadInputs);
    else look(kKeys);
    if (code == 0 || !actionOnDevice(d, a) || out.taken(d, code)) return std::nullopt;   // (one key, one action)
    out.chosen(d, a) = code;
  }
  why.clear();
  return out;
}

}  // namespace kamata::host
