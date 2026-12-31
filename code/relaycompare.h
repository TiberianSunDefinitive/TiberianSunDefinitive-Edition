/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "p2ptypes.h"

#include <optional>
#include <string_view>

// Compares the relays two linked players could use. Each player's ping to a relay is a round trip,
// so the two pings add up to the round trip between the players through it.
namespace RelayCompare {

struct PingType
{
	std::uint32_t Address = 0;	// IPv4, most significant byte first.
	std::uint16_t Port = 0;
	std::uint16_t Ping = 0;

	auto operator <=> (PingType const &) const = default;
};

struct RouteType
{
	PingType Mine;
	int Theirs = 0;

	int Total(void) const {return(Mine.Ping + Theirs);}
};

// How many relays, nearest first, one message carries.
constexpr std::size_t LIMIT = 100;
// Differences under this disappear in the way the two kinds of relay are measured.
constexpr int MARGIN = 15;

std::optional<std::uint32_t> Parse_Address(std::string_view text);

P2P::BytesType Write_Pings(std::vector<PingType> pings);
std::optional<std::vector<PingType>> Read_Pings(P2P::ViewType bytes);

// The relays both players reached, the shortest round trip first.
std::vector<RouteType> Rank(std::vector<PingType> const & mine, std::vector<PingType> const & theirs);

enum class VerdictType {UNKNOWN, CNCNET, EPIC, EVEN};
VerdictType Judge(int epic, std::vector<RouteType> const & routes);

}
