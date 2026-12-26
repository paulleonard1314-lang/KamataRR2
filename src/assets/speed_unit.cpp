#include "assets/speed_unit.h"

#include <fstream>
#include <string>

namespace kamata::assets {

namespace {
std::filesystem::path g_file;   // empty: not offered
bool g_kmh = false;
}  // namespace

void loadSpeedUnit(const std::filesystem::path& modsFolder) {
  g_file = modsFolder / "speed_unit.txt";
  std::ifstream file(g_file);
  std::string unit;
  g_kmh = !(file >> unit) || unit != "mph";
}

bool speedUnitOffered() { return !g_file.empty(); }

bool speedInKmh() { return g_kmh; }

void switchSpeedUnit() {
  if (g_file.empty()) return;
  g_kmh = !g_kmh;
  std::ofstream(g_file) << (g_kmh ? "kmh\n" : "mph\n");
}

const std::string& speedUnitText() {
  static const std::string text = "Choose km/h or mph for the speed on the gauges. It counts from the next race on.";
  return text;
}

}  // namespace kamata::assets
