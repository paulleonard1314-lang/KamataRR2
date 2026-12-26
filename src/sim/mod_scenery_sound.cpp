#include "sim/mod_scenery_sound.h"

#include <array>
#include <cstddef>
#include <optional>

#include "sim/mod_mover_path.h"
#include "sim/scenery_types.h"

namespace kamata::sim {
namespace {

constexpr float kMetre = 16.0f;   // of the objects' units
// How far an object is heard from, as a share of how far it is: the game's helicopter and aeroplanes, whose sound is lost at 100 m, go by over the road, and RR2's at up to 300 m. Its monorail is heard far enough.
constexpr float kHeardDistance = 0.35f;

// The object's place at the clock, or none: it is on another stretch or lap, and the car has passed it.
std::optional<core::Vec4> placeOf(const ModSoundingObject& object, std::uint32_t& seenAt, std::uint32_t clock, const SceneryInput& in) {
  const bool called = modMoverCalled({object.firstNode, object.lastNode, object.lap}, in.heardNode, in.heardLap);
  if (seenAt != ModSceneryMemory::kNotSeen && clock < seenAt) seenAt = ModSceneryMemory::kNotSeen;   // the race has started again
  if (called && seenAt == ModSceneryMemory::kNotSeen) seenAt = clock;
  if (seenAt == ModSceneryMemory::kNotSeen || object.path.size() < 2 || object.ticksPerFrame <= 0.0f) return std::nullopt;
  const ModPathPlace at = modPathPlace(object.path.size(), object.ticksPerFrame, object.firstFrame, object.once, object.word == kModAeroplaneWord, clock - seenAt);
  const core::Vec4 place = modPathPoint(object.path[at.frame], object.path[at.next], at.between);
  if (!called && !modMoverAhead(place, in.heardPlace, in.heardForward)) {
    seenAt = ModSceneryMemory::kNotSeen;
    return std::nullopt;
  }
  return place;
}

}  // namespace

void stepModSceneryClock(SceneryPool& pool, const SceneryInput& input) {
  if (!input.paused) ++pool.mod.clock;
}

void stepModScenerySound(SceneryPool& pool, const SceneryData& data, const SceneryInput& input, const core::Vec4& listener, ScenerySoundCalls& sounds) {
  stepModSceneryClock(pool, input);
  if (data.modSounding.empty()) return;
  ModSceneryMemory& memory = pool.mod;
  memory.seenAt.resize(data.modSounding.size(), ModSceneryMemory::kNotSeen);
  std::array<std::optional<core::Vec4>, kScenerySoundWordCount> nearest;
  std::array<float, kScenerySoundWordCount> distance{};
  for (std::size_t i = 0; i < data.modSounding.size(); ++i) {
    const ModSoundingObject& object = data.modSounding[i];
    const std::optional<core::Vec4> place = placeOf(object, memory.seenAt[i], memory.clock, input);
    if (!place) continue;
    const float x = place->x / kMetre - listener.x, y = place->y / kMetre - listener.y, z = place->z / kMetre - listener.z;
    const float square = x * x + y * y + z * z;
    const auto word = static_cast<std::size_t>(object.word);
    if (nearest[word] && distance[word] <= square) continue;
    nearest[word] = place;
    distance[word] = square;
  }
  for (std::size_t word = 0; word < nearest.size(); ++word) {
    const auto call = static_cast<std::int32_t>(word);
    const bool two = call == kSceneryTwoVoicesWord;   // the game asks for word 3 after word 2
    if (nearest[word]) {
      core::Vec4 heard = *nearest[word];
      if (!two) {
        const auto nearer = [](float at, float ear) { return ear * kMetre + (at - ear * kMetre) * kHeardDistance; };
        heard = {nearer(heard.x, listener.x), nearer(heard.y, listener.y), nearer(heard.z, listener.z), heard.w};
      }
      sounds.emit(call, heard);
      if (two) sounds.emit(kScenerySecondVoiceWord, heard);
    } else if (memory.sounding[word]) {
      sounds.stop(call);
      if (two) sounds.stop(kScenerySecondVoiceWord);
    }
    memory.sounding[word] = nearest[word].has_value();
  }
}

}  // namespace kamata::sim
