#include "ui/menu/kit/ext/difficulty_option.h"

#include <algorithm>
#include <array>

#include "assets/rr2_tours.h"
#include "assets/speed_unit.h"
#include "career/new_record.h"
#include "career/rules/awards.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::options {

bool difficultyOffered(const career::Record& record) { return assets::speedUnitOffered() && entryExists(record); }

const char* difficultyLabel(const career::Record& record) {
  static constexpr std::array<const char*, career::kExtremeLevel + 1> kLabels = {"DIFFICULTY EASY", "DIFFICULTY NORMAL", "DIFFICULTY HARD", "DIFFICULTY EXTREME"};
  return kLabels[static_cast<std::size_t>(std::clamp<int>(career::levelOf(record), 0, career::kExtremeLevel))];
}

void switchDifficulty(career::Record& record) {
  noteStandardGrandPrix(record);
  career::changeLevel(record, career::nextLevel(career::levelOf(record), assets::extremeOpen()));
}

void noteStandardGrandPrix(career::Record& record) {
  if (record.gp_wins[0] == 0 || record.difficulty_changed != 0) return;
  const bool wasOpen = assets::extremeOpen();
  assets::winStandardGrandPrix(career::levelOf(record));
  if (!wasOpen && assets::extremeOpen()) career::raise_award(record, career::kAwardExtreme, 0, 0, 0);
}

const std::string& difficultyText() {
  static const std::string open = "Change the difficulty of this career. It counts from the next race on. Save the game to keep it.";
  static const std::string locked = "Change the difficulty of this career. It counts from the next race on. Save the game to keep it. EXTREME is locked: win all of STANDARD on HARD to open it.";
  return assets::extremeOpen() ? open : locked;
}

}  // namespace kamata::ui::menu::options
