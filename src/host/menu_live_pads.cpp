#include "host/menu_live_pads.h"

#include <algorithm>
#include <vector>

#include "host/default_race.h"
#include "sim/pad_setup.h"

namespace kamata::host {

core::LivePadSetups menuLivePadConfig() {
  const std::vector<std::uint8_t> records = sim::padSetupsToRecords(defaultPadSetups(Vibration::Off));   // the vibration is the race's switch, not the menus'
  core::LivePadSetups bytes{};
  std::copy_n(records.begin(), bytes.size(), bytes.begin());
  return bytes;
}

}  // namespace kamata::host
