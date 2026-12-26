#include "load/close_grid.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "sim/race.h"

namespace kamata::load {

namespace {

constexpr std::size_t kCourseSlots = static_cast<std::size_t>(sim::kGameRaceCars);

float between(float from, float to, float share) { return from + (to - from) * share; }

// The course's line of every second slot (`side` 0 or 1) at the place `at`, in slots from the first; a place before or after the line's own slots is on its straight continuation.
sim::StartSlot onLine(const sim::StartGrid& course, std::size_t side, float at) {
  std::size_t from = side;
  while (from + 4 < kCourseSlots && static_cast<float>(from + 2) <= at) from += 2;
  const sim::StartSlot &a = course.slots[from], &b = course.slots[from + 2];
  const float share = (at - static_cast<float>(from)) / 2.0f;
  const float turn = std::remainder(b.heading - a.heading, 6.2831853f);
  return {between(a.x, b.x, share), between(a.z, b.z, share), a.heading + turn * std::clamp(share, 0.0f, 1.0f)};
}

}  // namespace

sim::StartGrid closeGrid(const sim::StartGrid& course, std::int32_t slots, float gap) {
  const std::size_t count = static_cast<std::size_t>(std::clamp(slots, 2, sim::kMaxRaceCars));
  // How far each of the course's slots is from the first, in metres and in nodes.
  std::array<float, kCourseSlots> metres{}, nodes{};
  for (std::size_t i = 1; i < kCourseSlots; ++i) {
    const sim::StartSlot &a = course.slots[i - 1], &b = course.slots[i];
    metres[i] = metres[i - 1] + std::hypot(b.x - a.x, b.z - a.z);
    nodes[i] = nodes[i - 1] + static_cast<float>(course.gaps[i - 1]);
  }
  gap = std::min(gap, metres.back() / static_cast<float>(count - 1));
  sim::StartGrid out = course;
  std::array<std::int32_t, static_cast<std::size_t>(sim::kMaxRaceCars)> node{};
  for (std::size_t slot = 0; slot < count; ++slot) {
    const std::size_t fromLast = count - 1 - slot;
    const float place = metres.back() - static_cast<float>(fromLast) * gap;
    std::size_t i = 0;
    while (i + 2 < kCourseSlots && metres[i + 1] <= place) ++i;
    const float share = metres[i + 1] > metres[i] ? (place - metres[i]) / (metres[i + 1] - metres[i]) : 0.0f;
    const std::size_t side = (kCourseSlots - 1 - fromLast % 2) % 2;
    out.slots[slot] = onLine(course, side, static_cast<float>(i) + share);
    node[slot] = static_cast<std::int32_t>(std::lround(between(nodes[i], nodes[i + 1], share)));
  }
  out.secondWord = course.secondWord + node[0];
  out.gaps.fill(0);
  for (std::size_t slot = 0; slot + 1 < count; ++slot) out.gaps[slot] = static_cast<std::int16_t>(node[slot + 1] - node[slot]);
  return out;
}

}  // namespace kamata::load
