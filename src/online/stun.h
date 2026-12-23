#pragma once
// The question by which a PC behind a home router learns the address the internet sees it at (RFC 5389, a Binding request): asked of a public server on the room's own socket, so that the port in the answer is the room's.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "online/address.h"

namespace kamata::online {

using StunId = std::array<std::uint8_t, 12>;

std::vector<std::uint8_t> stunRequest(const StunId& id);
// The address of the answer to the request `id`; none when the bytes are not that answer.
std::optional<Address> stunAnswer(std::span<const std::uint8_t> bytes, const StunId& id);

}  // namespace kamata::online
