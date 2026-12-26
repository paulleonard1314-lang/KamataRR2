#pragma once
// RR2 project: what the pages of the engine swap (assets/engine_swap.h) say of an engine, by the row of the car it comes from.
#include <cstdint>
#include <string>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::engine_words {

std::string carName(MenuKit& kit, std::int32_t row);
std::string topSpeed(MenuKit& kit, std::int32_t row);   // the car's own, in the unit of the player's choice
const char* drive(std::int32_t row);

}  // namespace kamata::ui::menu::engine_words
