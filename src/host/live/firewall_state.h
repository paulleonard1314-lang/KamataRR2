#pragma once
// Whether the system's firewall keeps out who writes to the online room's port first (Windows asks once, in a window that a game in front hides, and takes no answer for a no).
#include <cstdint>

namespace kamata::host::live {

// True only when the system says so; asked on a thread that may wait. False where there is nothing to ask.
bool firewallShuts(std::uint16_t udpPort);

}  // namespace kamata::host::live
