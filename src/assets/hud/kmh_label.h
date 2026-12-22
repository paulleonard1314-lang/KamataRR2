#pragma once
// RR2 project: RRV's own gauges in km/h.
namespace kamata::assets {

struct HudArt;

// Makes the HUD show km/h: its digits (`HudArt::kmh`), and "km/h" in place of the picture of "mph", in that one's colours. A gauge without that picture keeps its art.
void showKmh(HudArt& art);

}  // namespace kamata::assets
