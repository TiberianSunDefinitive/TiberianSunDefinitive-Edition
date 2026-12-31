/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the parts of a direct link between players share. The rules of a link touch no socket, no
// clock and no random source of their own: all three are handed in, so a simulated network can
// drive them. There is deliberately no function here that turns an address into text, because
// addresses belong in no log and on no screen.

#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace P2P {

using TimeType = std::uint64_t;		// Milliseconds on a clock that never goes back.
using BytesType = std::vector<std::uint8_t>;
using ViewType = std::span<std::uint8_t const>;
using KeyType = std::array<std::uint8_t, 32>;

struct EndpointType
{
	std::array<std::uint8_t, 16> Address{};		// Network order; an IPv4 address fills the first four bytes.
	std::uint16_t Port = 0;						// Host order.
	bool IsV6 = false;

	bool Is_Set(void) const {return(Port != 0);}
	auto operator <=> (EndpointType const &) const = default;
};

// Fills the buffer with random bytes fit for keys.
using RandomType = std::function<void(std::span<std::uint8_t>)>;

// Sends one datagram from the match's own socket; false when it could not be handed over.
using SendType = std::function<bool(EndpointType const & to, ViewType datagram)>;

}
