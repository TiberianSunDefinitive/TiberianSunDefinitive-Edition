/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "relaycompare.h"

#include <algorithm>
#include <charconv>

namespace RelayCompare {

namespace {

constexpr std::uint8_t KIND = 'R';
constexpr std::uint8_t VERSION = 1;
constexpr std::size_t HEAD = 3;
constexpr std::size_t ENTRY = 8;


bool Same_Relay(PingType const & a, PingType const & b)
{
	return(a.Address == b.Address && a.Port == b.Port);
}

}


std::optional<std::uint32_t> Parse_Address(std::string_view text)
{
	std::uint32_t address = 0;
	for (int part = 0; part < 4; part++) {
		unsigned number = 0;
		auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
		if (error != std::errc() || number > 255) return(std::nullopt);
		text.remove_prefix(end - text.data());
		if (part < 3) {
			if (!text.starts_with('.')) return(std::nullopt);
			text.remove_prefix(1);
		}
		address = (address << 8) | number;
	}
	if (!text.empty()) return(std::nullopt);
	return(address);
}


P2P::BytesType Write_Pings(std::vector<PingType> pings)
{
	std::stable_sort(pings.begin(), pings.end(), [](PingType const & a, PingType const & b) {return(a.Ping < b.Ping);});
	if (pings.size() > LIMIT) pings.resize(LIMIT);
	P2P::BytesType bytes{KIND, VERSION, static_cast<std::uint8_t>(pings.size())};
	auto const put = [&](std::uint32_t value, int size) {
		for (int shift = (size - 1) * 8; shift >= 0; shift -= 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift));
	};
	for (PingType const & ping : pings) {
		put(ping.Address, 4);
		put(ping.Port, 2);
		put(ping.Ping, 2);
	}
	return(bytes);
}


std::optional<std::vector<PingType>> Read_Pings(P2P::ViewType bytes)
{
	if (bytes.size() < HEAD || bytes[0] != KIND || bytes[1] != VERSION || bytes[2] > LIMIT
		|| bytes.size() != HEAD + bytes[2] * ENTRY) return(std::nullopt);
	std::vector<PingType> pings;
	for (std::size_t at = HEAD; at < bytes.size(); at += ENTRY) {
		auto const get = [&](std::size_t offset, int size) {
			std::uint32_t value = 0;
			for (int i = 0; i < size; i++) value = (value << 8) | bytes[at + offset + i];
			return(value);
		};
		pings.push_back({get(0, 4), static_cast<std::uint16_t>(get(4, 2)), static_cast<std::uint16_t>(get(6, 2))});
	}
	return(pings);
}


std::vector<RouteType> Rank(std::vector<PingType> const & mine, std::vector<PingType> const & theirs)
{
	std::vector<RouteType> routes;
	for (PingType const & ping : mine) {
		auto const found = std::find_if(theirs.begin(), theirs.end(), [&](PingType const & other) {return(Same_Relay(ping, other));});
		if (found != theirs.end()) routes.push_back({ping, found->Ping});
	}
	std::stable_sort(routes.begin(), routes.end(), [](RouteType const & a, RouteType const & b) {return(a.Total() < b.Total());});
	return(routes);
}


VerdictType Judge(int epic, std::vector<RouteType> const & routes)
{
	if (epic < 0 || routes.empty()) return(VerdictType::UNKNOWN);
	int const lead = routes.front().Total() - epic;
	if (lead >= MARGIN) return(VerdictType::EPIC);
	return(lead <= -MARGIN ? VerdictType::CNCNET : VerdictType::EVEN);
}

}
