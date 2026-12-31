/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What a machine looks like from outside: the STUN binding request (RFC 8489) and the check that
// asks two public servers from the match's own port. A router that shows each server a different
// port cannot be reached by a peer that only knows one of them.

#pragma once

#include "p2ptypes.h"

#include <optional>


namespace P2P {

using StunIdType = std::array<std::uint8_t, 12>;

BytesType Make_Stun_Request(StunIdType const & id);

// The public endpoint in the answer to the request with this id; nothing for any other datagram.
std::optional<EndpointType> Read_Stun_Reply(ViewType datagram, StunIdType const & id);


enum class NetworkType : std::uint8_t
{
	UNKNOWN,		// Still asking, or only one server answered.
	OPEN,			// The router passes strangers on to the port that was opened on it.
	OWN_ADDRESS,	// The public address is the machine's own. Whether its firewall lets strangers in is unknown.
	NORMAL,			// The router shows every peer the same port.
	STRICT,			// The router shows every peer another port.
	BLOCKED			// Nobody answered.
};


class NetworkProbeClass
{
	public:
		// Half of the shortest time after which common routers forget a silent port.
		static constexpr TimeType REFRESH_TIME = 15000;

		// Servers in order of preference. Two with different addresses are asked, the others only
		// stand in for one that stays silent.
		NetworkProbeClass(SendType send, RandomType random, std::span<EndpointType const> servers, TimeType refresh = REFRESH_TIME);

		// What the result is compared with: the machine's own adapters, and the port opened on the
		// router, which may come later.
		void Set_Adapters(std::span<EndpointType const> endpoints);
		void Set_Mapped(EndpointType const & endpoint) {Mapped = endpoint;}

		void Start(TimeType now);

		// Also keeps the router's port alive after the result, for as long as it is called. A route may
		// depend on that port, so go on while connected.
		void Tick(TimeType now);

		// True when the datagram came from one of the servers asked, so nobody else needs to read it.
		bool Receive(EndpointType const & from, ViewType datagram);

		bool Is_Done(void) const {return(Done);}
		NetworkType Result(void) const;

		// Follows a router that changes its port while the check is kept alive.
		EndpointType const & Public(void) const {return(Asks[0].Seen.Is_Set() ? Asks[0].Seen : Asks[1].Seen);}

	private:
		struct AskType
		{
			std::optional<std::size_t> Server;
			StunIdType Id{};
			int Tries = 0;
			bool Waiting = false;
			TimeType Next = 0;
			EndpointType Seen;
		};

		void Ask(AskType & ask, TimeType now);
		std::optional<std::size_t> Next_Server(void);

		SendType Send;
		RandomType Random;
		std::vector<EndpointType> Servers;
		std::vector<EndpointType> Adapters;
		EndpointType Mapped;
		std::array<AskType, 2> Asks;
		std::size_t Unused = 0;
		TimeType Interval;
		TimeType Refresh = 0;
		bool Started = false;
		bool Done = false;
		bool Strict = false;
};

}
