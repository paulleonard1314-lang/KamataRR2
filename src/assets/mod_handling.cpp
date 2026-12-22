#include "assets/mod_handling.h"

#include <array>
#include <cstdlib>
#include <sstream>
#include <string_view>

namespace kamata::assets {

namespace {

constexpr std::array<std::string_view, 6> kClassNames = {"fiaro", "toreador", "solare", "fortune", "mercurio", "eo"};
constexpr float kLeast = 0.25f, kMost = 4.0f;

struct Name {
  std::string_view name;
  float ModHandling::*field;
};
constexpr std::array<Name, 11> kNames = {{{"mass", &ModHandling::mass},
                                          {"torque", &ModHandling::torque},
                                          {"top_torque", &ModHandling::topTorque},
                                          {"gearing", &ModHandling::gearing},
                                          {"brakes", &ModHandling::brakes},
                                          {"steering", &ModHandling::steering},
                                          {"lateral", &ModHandling::lateral},
                                          {"steer_time", &ModHandling::steerTime},
                                          {"steer_blend", &ModHandling::steerBlend},
                                          {"cornering_push", &ModHandling::corneringPush},
                                          {"look_ahead", &ModHandling::lookAhead}}};

}  // namespace

std::optional<ModHandling> parseModHandling(const std::string& value, std::string& error) {
  std::istringstream words(value);
  std::string word;
  words >> word;
  ModHandling handling;
  handling.carClass = -1;
  for (std::size_t c = 0; c < kClassNames.size(); ++c)
    if (word == kClassNames[c]) handling.carClass = static_cast<std::int32_t>(c);
  if (handling.carClass < 0) {
    error = "no class \"" + word + "\"";
    return std::nullopt;
  }
  while (words >> word) {
    const std::size_t eq = word.find('=');
    const Name* found = nullptr;
    for (const Name& n : kNames)
      if (eq != std::string::npos && word.compare(0, eq, n.name) == 0) found = &n;
    if (found == nullptr) {
      error = "no setting \"" + word + "\"";
      return std::nullopt;
    }
    const char* text = word.c_str() + eq + 1;
    char* end = nullptr;
    const float number = std::strtof(text, &end);
    if (end == text || *end != '\0' || !(number >= kLeast && number <= kMost)) {
      error = "\"" + word + "\" is not a number from 0.25 to 4";
      return std::nullopt;
    }
    handling.*(found->field) = number;
  }
  return handling;
}

}  // namespace kamata::assets
