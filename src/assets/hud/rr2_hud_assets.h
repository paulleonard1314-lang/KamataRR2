#pragma once
namespace kamata::assets {
struct HudArt;
struct ModCarPack;
// Loads a gauge only for the selected mod car. Missing or invalid art leaves the stock HUD.
void loadRr2Hud(HudArt& art,const ModCarPack* car);
}

