/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pstun.h"

#include <algorithm>
#include <utility>


namespace P2P {

namespace {

constexpr std::array<std::uint8_t, 4> COOKIE = {0x21, 0x12, 0xA4, 0x42};
constexpr std::size_t HEADER_SIZE = 20;
constexpr std::uint16_t BINDING_REQUEST = 0x0001;
constexpr std::uint16_t BINDING_REPLY = 0x0101;
constexpr std::uint16_t XOR_MAPPED_ADDRESS = 0x0020;

constexpr int MAX_TRIES = 5;
constexpr TimeType RETRY_TIME = 500;

std::uint16_t Read_16(ViewType data, std::size_t at)
{
	return(static_cast<std::uint16_t>(data[at] << 8 | data[at + 1]));
}


bool Same_Address(EndpointType const & left, EndpointType const & right)
{
	return(left.IsV6 == right.IsV6 && left.Address == right.Address);
}

}	// namespace


BytesType Make_Stun_Request(StunIdType const & id)
{
	BytesType request = {BINDING_REQUEST >> 8, BINDING_REQUEST & 0xFF, 0, 0};
	request.insert(request.end(), COOKIE.begin(), COOKIE.end());
	request.insert(request.end(), id.begin(), id.end());
	return(request);
}


std::optional<EndpointType> Read_Stun_Reply(ViewType datagram, StunIdType const & id)
{
	if (datagram.size() < HEADER_SIZE || datagram.size() % 4 != 0
		|| Read_16(datagram, 0) != BINDING_REPLY
		|| Read_16(datagram, 2) != datagram.size() - HEADER_SIZE
		|| !std::equal(COOKIE.begin(), COOKIE.end(), datagram.begin() + 4)
		|| !std::equal(id.begin(), id.end(), datagram.begin() + 8)) {
		return(std::nullopt);
	}

	for (std::size_t at = HEADER_SIZE; at + 4 <= datagram.size(); ) {
		std::uint16_t const type = Read_16(datagram, at);
		std::size_t const size = Read_16(datagram, at + 2);
		at += 4;
		if (size > datagram.size() - at) {
			return(std::nullopt);
		}
		if (type == XOR_MAPPED_ADDRESS) {
			EndpointType found;
			found.IsV6 = size == 20;
			if ((size != 8 && size != 20) || datagram[at + 1] != (found.IsV6 ? 2 : 1)) {
				return(std::nullopt);
			}
			found.Port = static_cast<std::uint16_t>(Read_16(datagram, at + 2) ^ Read_16(COOKIE, 0));

			// The address is masked with the cookie and the id, which stand side by side in the header.
			for (std::size_t i = 0; i < size - 4; i++) {
				found.Address[i] = datagram[at + 4 + i] ^ datagram[4 + i];
			}
			return(found.Is_Set() ? std::optional(found) : std::nullopt);
		}
		at += (size + 3) / 4 * 4;
	}
	return(std::nullopt);
}


NetworkProbeClass::NetworkProbeClass(SendType send, RandomType random, std::span<EndpointType const> servers, TimeType refresh) :
	Send(std::move(send)),
	Random(std::move(random)),
	Servers(servers.begin(), servers.end()),
	Interval(refresh)
{
}


void NetworkProbeClass::Set_Adapters(std::span<EndpointType const> endpoints)
{
	Adapters.assign(endpoints.begin(), endpoints.end());
}


void NetworkProbeClass::Start(TimeType now)
{
	Asks = {};
	Unused = 0;
	Started = true;
	Done = false;
	Strict = false;
	for (AskType & ask : Asks) {
		ask.Server = Next_Server();
		if (ask.Server) {
			Ask(ask, now);
		}
	}
	Tick(now);
}


void NetworkProbeClass::Tick(TimeType now)
{
	if (!Started) {
		return;
	}
	for (AskType & ask : Asks) {
		if (!ask.Waiting || now < ask.Next) {
			continue;
		}
		if (ask.Tries < MAX_TRIES) {
			ask.Tries++;
			ask.Next = now + RETRY_TIME;
			Send(Servers[*ask.Server], Make_Stun_Request(ask.Id));
			continue;
		}
		ask.Waiting = false;
		if (!Done) {
			if (std::optional<std::size_t> const other = Next_Server()) {
				ask.Server = other;
				Ask(ask, now);
			}
		}
	}

	if (!Done) {
		if (!Asks[0].Waiting && !Asks[1].Waiting) {
			Done = true;
			Strict = Asks[0].Seen.Is_Set() && Asks[1].Seen.Is_Set() && Asks[0].Seen != Asks[1].Seen;
			Refresh = now + Interval;
		}
	} else if (now >= Refresh && Public().Is_Set()) {
		Refresh = now + Interval;
		Ask(Asks[Asks[0].Seen.Is_Set() ? 0 : 1], now);
	}
}


bool NetworkProbeClass::Receive(EndpointType const & from, ViewType datagram)
{
	bool known = false;
	for (AskType & ask : Asks) {
		if (!ask.Server || Servers[*ask.Server] != from) {
			continue;
		}
		known = true;
		if (ask.Waiting) {
			if (std::optional<EndpointType> const seen = Read_Stun_Reply(datagram, ask.Id)) {
				ask.Seen = *seen;
				ask.Waiting = false;
			}
		}
	}
	return(known);
}


NetworkType NetworkProbeClass::Result(void) const
{
	if (!Done) {
		return(NetworkType::UNKNOWN);
	}
	EndpointType const & seen = Public();
	if (!seen.Is_Set()) {
		return(NetworkType::BLOCKED);
	}
	if (Mapped.Is_Set() && Same_Address(Mapped, seen)) {
		return(NetworkType::OPEN);
	}
	if (std::any_of(Adapters.begin(), Adapters.end(), [&](EndpointType const & own) {return(Same_Address(own, seen));})) {
		return(NetworkType::OWN_ADDRESS);
	}
	if (!Asks[0].Seen.Is_Set() || !Asks[1].Seen.Is_Set()) {
		return(NetworkType::UNKNOWN);
	}
	return(Strict ? NetworkType::STRICT : NetworkType::NORMAL);
}


void NetworkProbeClass::Ask(AskType & ask, TimeType now)
{
	Random(ask.Id);
	ask.Tries = 0;
	ask.Waiting = true;
	ask.Next = now;
}


// A router may tell peers apart by address alone, so a second server at the first one's address
// would prove nothing.
std::optional<std::size_t> NetworkProbeClass::Next_Server(void)
{
	while (Unused < Servers.size()) {
		std::size_t const index = Unused++;
		bool const repeated = std::any_of(Asks.begin(), Asks.end(), [&](AskType const & ask) {
			return(ask.Server && Servers[*ask.Server].Address == Servers[index].Address);
		});
		if (!repeated) {
			return(index);
		}
	}
	return(std::nullopt);
}

}
