#pragma once
// RR2 project: the sound of a mod course's moving objects. RR2's courses have helicopters, aeroplanes and trains of their own (assets/mod_course.h) in place of the game's scenery objects; they are heard with the
// game's own positional sound of its helicopter, aeroplanes and monorail (scenery_sound.h), from where the view shows them (host/view_adapter.cpp). The game has one voice a sound word: of two objects of a
// kind the nearest to the listener is heard.
#include <cstdint>

#include "core/vec4.h"
#include "sim/scenery.h"
#include "sim/scenery_data.h"

namespace kamata::sim {

// Whether `node` is on the stretch from `first` up to `last` (past the end of the lap: round to the start; the same: everywhere).
inline bool onModStretch(std::int32_t node, std::int32_t first, std::int32_t last) {
  if (first == last) return true;
  return first < last ? node >= first && node < last : node >= first || node < last;
}

// One field, after the scenery's own: the clock goes on (not in a pause), and the nearest object there of each word sounds from where it is (a helicopter or an aeroplane from nearer, to be heard as far as RR2's fly), or the word fades out when the last has gone. `listener` is in metres.
void stepModScenerySound(SceneryPool& pool, const SceneryData& data, const SceneryInput& input, const core::Vec4& listener, ScenerySoundCalls& sounds);
// The clock alone: a run with no sound.
void stepModSceneryClock(SceneryPool& pool, const SceneryInput& input);

}  // namespace kamata::sim
