#include "host/live/wheel_devices.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <utility>

#include "host/latest_sender.h"
#include "host/pad_press_latch.h"

namespace kamata::host::live {

namespace {

WheelDeviceId idOf(SDL_JoystickID instance) { return {SDL_GetJoystickVendorForID(instance), SDL_GetJoystickProductForID(instance)}; }

// A joystick SDL has no gamepad's layout for, or one it knows for a wheel.
bool candidate(SDL_JoystickID instance) { return !SDL_IsGamepad(instance) || SDL_GetJoystickTypeForID(instance) == SDL_JOYSTICK_TYPE_WHEEL; }

std::string plainName(const char* name) {
  std::string out;
  for (const char* c = name != nullptr ? name : ""; *c != '\0' && out.size() < 40; ++c) {
    if (*c >= ' ' && *c < 0x7F) out += *c;
  }
  return out.empty() ? "Steering wheel" : out;
}

std::optional<OverlayKey> menuKeyOfHat(std::uint8_t direction) {
  switch (direction) {
    case SDL_HAT_UP: return OverlayKey::Up;
    case SDL_HAT_RIGHT: return OverlayKey::Right;
    case SDL_HAT_DOWN: return OverlayKey::Down;
    case SDL_HAT_LEFT: return OverlayKey::Left;
    default: return std::nullopt;
  }
}

constexpr Uint32 kShakePeriodMs = 60, kBuzzPeriodMs = 25;   // [choice] a landing's or a wall's slow shake, and a rough road's fine one

}  // namespace

struct WheelDevices::Device {
  SDL_Joystick* joystick = nullptr;
  SDL_JoystickID instance = 0;
  WheelDeviceId id;
  std::array<std::uint64_t, 256> pressedAt{};   // each button's last press the controls have not taken, on SDL_GetTicksNS's clock (0: none)
  std::vector<std::uint8_t> hats;               // as last seen, to tell a push from a hold

  ~Device() { SDL_CloseJoystick(joystick); }
};

// The motor as the sender's thread reaches it. The main thread opens and closes the device under the same lock, so a call in flight ends before it goes.
struct WheelDevices::Motor final : LevelsDevice<WheelMotorLevels> {
  std::mutex mutex;
  SDL_JoystickID instance = 0;
  SDL_Haptic* haptic = nullptr;
  int spring = -1, damper = -1, shake = -1, buzz = -1;   // SDL's ids of the running effects (-1: not made)
  Uint16 damperType = 0;
  WheelMotorLevels sent;                                 // what the effects are at
  LatestSender<WheelMotorLevels> sender{*this};          // last: its thread uses the rest

  static SDL_HapticDirection steering() {
    SDL_HapticDirection direction{};
    direction.type = SDL_HAPTIC_STEERING_AXIS;
    return direction;
  }
  static SDL_HapticEffect condition(Uint16 type, float strength, float centre) {
    SDL_HapticEffect effect{};
    effect.condition.type = type;
    effect.condition.direction = steering();
    effect.condition.length = SDL_HAPTIC_INFINITY;
    effect.condition.right_sat[0] = effect.condition.left_sat[0] = 0xFFFF;
    effect.condition.right_coeff[0] = effect.condition.left_coeff[0] = static_cast<Sint16>(std::lround(std::clamp(strength, 0.0f, 1.0f) * 32767.0f));
    effect.condition.center[0] = static_cast<Sint16>(std::lround(std::clamp(centre, -1.0f, 1.0f) * 32767.0f));
    return effect;
  }
  static SDL_HapticEffect wave(Uint32 period, float strength) {
    SDL_HapticEffect effect{};
    effect.periodic.type = SDL_HAPTIC_SINE;
    effect.periodic.direction = steering();
    effect.periodic.length = SDL_HAPTIC_INFINITY;
    effect.periodic.period = static_cast<Uint16>(period);
    effect.periodic.magnitude = static_cast<Sint16>(std::lround(std::clamp(strength, 0.0f, 1.0f) * 32767.0f));
    return effect;
  }

  int start(const SDL_HapticEffect& effect) {
    const int id = SDL_CreateHapticEffect(haptic, &effect);
    if (id >= 0 && !SDL_RunHapticEffect(haptic, id, 1)) {
      SDL_DestroyHapticEffect(haptic, id);
      return -1;
    }
    return id;
  }

  // Opens `joystick`'s motor, its effects running at no strength. Says in the log what there is: it is all a player without a working wheel can send us.
  void open(SDL_Joystick* joystick) {
    const std::lock_guard<std::mutex> lock(mutex);
    instance = SDL_GetJoystickID(joystick);
    haptic = SDL_InitSubSystem(SDL_INIT_HAPTIC) && SDL_IsJoystickHaptic(joystick) ? SDL_OpenHapticFromJoystick(joystick) : nullptr;
    if (haptic == nullptr) {
      std::printf("wheel: no force feedback (%s)\n", SDL_GetError());
      return;
    }
    const Uint32 features = SDL_GetHapticFeatures(haptic);
    damperType = (features & SDL_HAPTIC_DAMPER) != 0 ? SDL_HAPTIC_DAMPER : SDL_HAPTIC_FRICTION;
    if ((features & SDL_HAPTIC_SPRING) != 0) spring = start(condition(SDL_HAPTIC_SPRING, 0.0f, 0.0f));
    if ((features & damperType) != 0) damper = start(condition(damperType, 0.0f, 0.0f));
    if ((features & SDL_HAPTIC_SINE) != 0) {
      shake = start(wave(kShakePeriodMs, 0.0f));
      buzz = start(wave(kBuzzPeriodMs, 0.0f));
    }
    std::printf("wheel: force feedback, features %08x: spring %s, damping %s, shake %s, fine shake %s\n", static_cast<unsigned>(features), spring >= 0 ? "yes" : "no", damper >= 0 ? "yes" : "no", shake >= 0 ? "yes" : "no",
                buzz >= 0 ? "yes" : "no");
  }

  void close() {
    const std::lock_guard<std::mutex> lock(mutex);
    if (haptic != nullptr) SDL_CloseHaptic(haptic);   // stops and destroys its effects
    haptic = nullptr;
    instance = 0;
    spring = damper = shake = buzz = -1;
    sent = {};
  }

  void send(const WheelMotorLevels& levels) override {
    const std::lock_guard<std::mutex> lock(mutex);
    if (haptic == nullptr) return;
    const auto update = [&](int id, const SDL_HapticEffect& effect) {
      if (id >= 0) SDL_UpdateHapticEffect(haptic, id, &effect);
    };
    if (levels.spring != sent.spring || levels.centre != sent.centre) update(spring, condition(SDL_HAPTIC_SPRING, levels.spring, levels.centre));
    if (levels.damping != sent.damping) update(damper, condition(damperType, levels.damping, 0.0f));
    if (levels.shake != sent.shake) update(shake, wave(kShakePeriodMs, levels.shake));
    if (levels.buzz != sent.buzz) update(buzz, wave(kBuzzPeriodMs, levels.buzz));
    sent = levels;
  }

  ~Motor() override {
    sender.stop();
    close();
  }
};

WheelDevices::WheelDevices() = default;

WheelDevices::~WheelDevices() { motor_.reset(); }   // before the joysticks it was opened from

WheelDevices::Device* WheelDevices::of(WheelDeviceId id) const {
  const auto at = std::find_if(devices_.begin(), devices_.end(), [&](const auto& device) { return device->id == id; });
  return at != devices_.end() ? at->get() : nullptr;
}

bool WheelDevices::owns(std::uint32_t instance) const { return bindings_.uses(idOf(instance)); }

void WheelDevices::open(std::uint32_t instance) {
  if (std::any_of(devices_.begin(), devices_.end(), [&](const auto& device) { return device->instance == instance; })) return;
  if (!owns(instance) && !(candidate(instance) && (pageUsed_ || SDL_GetJoystickTypeForID(instance) == SDL_JOYSTICK_TYPE_WHEEL))) return;
  SDL_Joystick* joystick = SDL_OpenJoystick(instance);
  if (joystick == nullptr) return;
  auto device = std::make_unique<Device>();
  device->joystick = joystick;
  device->instance = instance;
  device->id = idOf(instance);
  device->hats.resize(static_cast<std::size_t>(std::max(0, SDL_GetNumJoystickHats(joystick))));
  std::printf("wheel: %s (%04x:%04x), %d axes, %d buttons, %d hats%s\n", plainName(SDL_GetJoystickName(joystick)).c_str(), device->id.vendor, device->id.product, SDL_GetNumJoystickAxes(joystick),
              SDL_GetNumJoystickButtons(joystick), SDL_GetNumJoystickHats(joystick), owns(instance) ? ", bound" : "");
  devices_.push_back(std::move(device));
}

void WheelDevices::openKnown() {
  int count = 0;
  SDL_JoystickID* all = SDL_GetJoysticks(&count);
  for (int i = 0; all != nullptr && i < count; ++i) open(all[i]);
  SDL_free(all);
  bindMotor();
}

void WheelDevices::close(std::uint32_t instance) {
  const auto at = std::find_if(devices_.begin(), devices_.end(), [&](const auto& device) { return device->instance == instance; });
  if (at == devices_.end()) return;
  if (motor_ && motor_->instance == instance) motor_->close();
  capture_.forget((*at)->id);
  for (std::size_t a = 0; a < kWheelActions; ++a) {
    if (bindings_.of(static_cast<WheelAction>(a)).device == (*at)->id) guards_[a] = {};
  }
  devices_.erase(at);
  bindMotor();
}

// The motor is that of the device that steers. It is opened once for as long as it steers: opening takes the wheel from its own centring.
void WheelDevices::bindMotor() {
  const WheelInput& steer = bindings_.of(WheelAction::Steer);
  const Device* device = steer.kind == WheelInput::Kind::Axis && strength_ > 0 ? of(steer.device) : nullptr;
  const SDL_JoystickID wanted = device != nullptr ? device->instance : 0;
  if (wanted == (motor_ ? motor_->instance : 0)) return;
  if (!motor_) motor_ = std::make_unique<Motor>();
  motor_->close();
  if (device != nullptr) motor_->open(device->joystick);
  motor_->sender.forget();
}

void WheelDevices::setBindings(const WheelBindings& bindings) {
  bindings_ = bindings;
  guards_ = {};
  openKnown();
}

void WheelDevices::setForce(int percent) {
  strength_ = percent;
  bindMotor();
}

void WheelDevices::capture(std::optional<WheelAction> action) {
  if (action && !pageUsed_) {
    pageUsed_ = true;
    openKnown();
  }
  capture_.wait(action, bindings_);
}

std::optional<WheelInput> WheelDevices::takeCaptured() { return std::exchange(captured_, std::nullopt); }

std::string WheelDevices::name() const {
  if (const WheelInput& steer = bindings_.of(WheelAction::Steer); steer.kind != WheelInput::Kind::None) {
    if (const Device* device = of(steer.device)) return plainName(SDL_GetJoystickName(device->joystick));
  }
  std::string first;
  int count = 0;
  SDL_JoystickID* all = SDL_GetJoysticks(&count);
  for (int i = 0; all != nullptr && i < count; ++i) {
    if (!candidate(all[i])) continue;
    const bool wheel = SDL_GetJoystickTypeForID(all[i]) == SDL_JOYSTICK_TYPE_WHEEL;
    if (first.empty() || wheel) first = plainName(SDL_GetJoystickNameForID(all[i]));
    if (wheel) break;
  }
  SDL_free(all);
  return first;
}

void WheelDevices::note(const SDL_Event& event, std::vector<OverlayKey>& menu) {
  const auto deviceOf = [&](SDL_JoystickID instance) -> Device* {
    const auto at = std::find_if(devices_.begin(), devices_.end(), [&](const auto& device) { return device->instance == instance; });
    return at != devices_.end() ? at->get() : nullptr;
  };
  const auto found = [&](std::optional<WheelInput> input) {
    if (!input || captured_) return false;
    captured_ = input;
    capture_.wait(std::nullopt, bindings_);   // one part; the menu asks again when it goes on waiting
    return true;
  };
  switch (event.type) {
    case SDL_EVENT_JOYSTICK_ADDED:
      open(event.jdevice.which);
      bindMotor();
      break;
    case SDL_EVENT_JOYSTICK_REMOVED: close(event.jdevice.which); break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
      if (const Device* device = deviceOf(event.jaxis.which)) found(capture_.axis({device->id, event.jaxis.axis}, event.jaxis.value));
      break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN: {
      Device* device = deviceOf(event.jbutton.which);
      if (device == nullptr) break;
      if (capture_.waiting()) {
        found(capture_.button(device->id, event.jbutton.button));
        break;
      }
      device->pressedAt[event.jbutton.button] = event.jbutton.timestamp;
      const auto is = [&](WheelAction action) {
        const WheelInput& in = bindings_.of(action);
        return in.kind == WheelInput::Kind::Button && in.device == device->id && in.index == event.jbutton.button;
      };
      if (is(WheelAction::Pause)) menu.push_back(OverlayKey::Confirm);
      if (is(WheelAction::View)) menu.push_back(OverlayKey::Back);
      break;
    }
    case SDL_EVENT_JOYSTICK_HAT_MOTION: {
      Device* device = deviceOf(event.jhat.which);
      if (device == nullptr || event.jhat.hat >= device->hats.size()) break;
      const std::uint8_t before = std::exchange(device->hats[event.jhat.hat], event.jhat.value);
      for (const std::uint8_t direction : {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT}) {
        if ((event.jhat.value & direction) == 0 || (before & direction) != 0) continue;
        if (capture_.waiting()) found(capture_.hat(device->id, event.jhat.hat, direction));
        else if (const auto key = menuKeyOfHat(direction); key && bindings_.uses(device->id)) menu.push_back(*key);
      }
      break;
    }
    default: break;
  }
}

float WheelDevices::amountOf(const Device& device, WheelAction action, std::uint64_t now) const {
  const WheelInput& in = bindings_.of(action);
  switch (in.kind) {
    case WheelInput::Kind::Axis: return axisAmount(in, SDL_GetJoystickAxis(device.joystick, in.index), action == WheelAction::Steer);
    case WheelInput::Kind::Button: {
      const std::uint64_t at = device.pressedAt[in.index];   // a tap between two samples is a press (host/pad_press_latch.h)
      return SDL_GetJoystickButton(device.joystick, in.index) || (at != 0 && (now < at || now - at <= PadPressLatch::kMaxAgeNs)) ? 1.0f : 0.0f;
    }
    case WheelInput::Kind::Hat: return (SDL_GetJoystickHat(device.joystick, in.index) & in.hat) != 0 ? 1.0f : 0.0f;
    case WheelInput::Kind::None: break;
  }
  return 0.0f;
}

float WheelDevices::turned() const {
  const Device* device = of(bindings_.of(WheelAction::Steer).device);
  return device != nullptr ? amountOf(*device, WheelAction::Steer, 0) : 0.0f;
}

void WheelDevices::apply(ControlState& state) {
  if (!bindings_.any()) return;
  WheelReading reading;
  bool there = false;
  const std::uint64_t now = SDL_GetTicksNS();
  for (std::size_t a = 0; a < kWheelActions; ++a) {
    const auto action = static_cast<WheelAction>(a);
    const WheelInput& in = bindings_.of(action);
    const Device* device = in.kind != WheelInput::Kind::None ? of(in.device) : nullptr;
    if (device == nullptr) continue;
    there = true;
    const float amount = amountOf(*device, action, now);
    reading.amount[a] = in.kind == WheelInput::Kind::Axis && action != WheelAction::Steer ? guards_[a].pass(amount) : amount;
  }
  for (const auto& device : devices_) {
    device->pressedAt.fill(0);
    if (!bindings_.uses(device->id)) continue;
    for (std::size_t hat = 0; hat < device->hats.size(); ++hat) {
      std::uint8_t directions = SDL_GetJoystickHat(device->joystick, static_cast<int>(hat));
      for (std::size_t a = 0; a < kWheelActions; ++a) {   // a direction that does something of its own is no direction
        const WheelInput& in = bindings_.of(static_cast<WheelAction>(a));
        if (in.kind == WheelInput::Kind::Hat && in.device == device->id && in.index == hat) directions = static_cast<std::uint8_t>(directions & ~in.hat);
      }
      reading.hat |= directions;
    }
  }
  if (there) applyWheel(reading, lock_, state);
}

void WheelDevices::force(const WheelForce& wanted) {
  const WheelForce eased = easing_.step(wanted);
  if (!motor_) return;
  WheelMotorLevels levels = wheelMotorLevels(eased, turned(), lock_, strength_);
  const WheelInput& steer = bindings_.of(WheelAction::Steer);
  if (steer.full < steer.rest) levels.centre = -levels.centre;   // an axis that counts the other way
  motor_->sender.post(levels);
}

}  // namespace kamata::host::live
