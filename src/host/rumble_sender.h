#pragma once
// The controller's motors off the tick (K10 deck pacing, docs/status/k10/deck-pacing.md 1). A rumble call costs about 1.8 ms on the Steam Deck under Proton, and the race asked for one nearly
// every tick (the large motor's level changes while the car moves): it sat inside the tick and the picture's CPU time. The race hands each tick's levels to `post`, which only stores the
// newest pair; a thread of its own makes the platform call (host/latest_sender.h), and only when the pair differs from the one it last sent.
//
// The levels are held until they change, as the DualShock holds the original's actuator write: no duration to run out and no re-send of an unchanged pair (Fukami's note: re-sending the same
// level pulsed on the Steam Deck). The motors therefore stop only when a zero pair is sent: the callers post it at a pause, the race's end, the window's focus loss, the vibration switch and
// before the controller is closed, and `stop` sends it before the thread ends.
#include "host/latest_sender.h"
#include "host/rumble.h"

namespace kamata::host {

using RumbleDevice = LevelsDevice<RumbleLevels>;
using RumbleSender = LatestSender<RumbleLevels>;

}  // namespace kamata::host
