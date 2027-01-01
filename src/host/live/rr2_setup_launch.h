#pragma once
// RR2 project: the setup that takes the mod's cars, courses and sounds out of the player's own Ridge Racer 2 disc (tools/rr2_disc, shipped as rr2_setup\rr2_setup.exe beside kamata.exe).
#include <filesystem>
#include <string>

namespace kamata::host::live {

// Whether a start should offer the setup: it is there, and mods/rr2_ready.txt, its last word, is not or is of an older setup than the one beside the game (rr2_setup/version.txt): that one makes only what is new.
bool wantsRr2Setup(const std::filesystem::path& root);

// Runs the setup and waits for its window to close: it asks for the disc, shows its progress and writes into `root`/mods. `disc` is the unpacked Ridge Racer V disc it also reads. The game goes on
// after it either way: without the disc it is Ridge Racer V alone. Returns a line for the log; empty: nothing was offered.
std::string offerRr2Setup(const std::filesystem::path& root, const std::filesystem::path& disc);

}  // namespace kamata::host::live
