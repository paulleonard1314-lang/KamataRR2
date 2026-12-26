#include "ui/menu/screens/team_career/engine_words.h"

#include "assets/engine_swap.h"
#include "assets/mod_car.h"
#include "assets/speed_unit.h"
#include "online/room_cards.h"
#include "ui/menu/screens/online/online_words.h"
#include "ui/menu/screens/select_car/select_car_state.h"

namespace kamata::ui::menu::engine_words {

std::string carName(MenuKit& kit, std::int32_t row) {
  online::PlayerCard card;
  card.row = row;
  if (const assets::ModCarPack* pack = assets::modCarOfRow(row); pack != nullptr) card.car = pack->displayName;
  return online_words::carName(kit, card);
}

std::string topSpeed(MenuKit& kit, std::int32_t row) {
  constexpr std::int32_t kClasses = 6;
  const assets::EngineDonor car = assets::engineDonorOf(row);
  const int mph = select_car::sheetSpeed(kit, assets::modCarOfRow(row), car.variant * kClasses + car.carClass);
  return assets::speedInKmh() ? std::to_string((mph * 1609 + 500) / 1000) + " km/h" : std::to_string(mph) + " mph";
}

const char* drive(std::int32_t row) {
  switch (assets::drivenWheels(row)) {
    case assets::DrivenWheels::Front: return "front drive";
    case assets::DrivenWheels::All: return "four wheel drive";
    case assets::DrivenWheels::Rear: break;
  }
  return "rear drive";
}

}  // namespace kamata::ui::menu::engine_words
