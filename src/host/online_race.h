#pragma once
// OURS: a race of an online room as the race's screen steps it (src/online/lockstep.h). This PC's controller goes to the other PC, a tick is run once both controllers of it are here, and what the race was is compared as it goes. The
// race never pauses: the pause menu opens over it, with this player's controller let go.
#include <cstdint>
#include <optional>

#include "core/live_sound_steps.h"
#include "host/control_state.h"
#include "host/race_stage.h"

namespace kamata::host {

class OnlineRace {
 public:
  // The race in place is an online one: its first tick is next.
  void begin(const RaceStage& stage);
  bool active() const { return active_; }

  // One tick of the screen. `live`: this player's controller, let go while the menu is up. None: the tick waits for the other PC. `steps`: as `RaceStage::tick`'s.
  std::optional<TickResult> step(RaceStage& stage, const ControlState& live, std::optional<core::LiveSoundSteps> steps);
  bool waiting() const { return waited_ > 0; }         // the last step ran no tick: the picture stands
  bool flyover() const { return !introOver_; }         // Start still skips the flyover, as in every race
  bool over() const { return over_; }                  // the race cannot go on: the other player or the connection has gone, or the two races are not alike

  // The race ended or was left: how the cars stood goes to the room, and the other PC is told.
  void end(const RaceStage& stage);

 private:
  bool active_ = false, introOver_ = false, over_ = false;
  std::uint16_t race_ = 0;
  std::uint32_t waited_ = 0;   // the screen's ticks since the last tick of the race
};

// The wait for the room's race: this PC has loaded it, and whether the other has too, or will not.
void onlineRaceLoaded();
bool onlineRaceReady();
// This PC is through with the room's race (it was left, or could not be loaded).
void leaveOnlineRace();

}  // namespace kamata::host
