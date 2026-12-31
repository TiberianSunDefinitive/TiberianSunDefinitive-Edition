/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Opening the match's port on the router: the messages of NAT-PMP (RFC 6886) and PCP (RFC 6887),
// and the interface behind which every way of doing it stands. Nothing here sends anything.
//
// p2pportclient.h does the talking, and knows UPnP as well.

#pragma once

#include "p2ptypes.h"

#include <optional>


namespace P2P {

class PortMapInterface
{
	public:
		virtual ~PortMapInterface(void) = default;

		virtual void Open(std::uint16_t port, TimeType now) = 0;
		virtual void Tick(TimeType now) = 0;
		virtual void Close(void) = 0;

		// Where the router says strangers reach the port; not set until it has agreed. The address
		// is the router's own claim, so compare it with the one the public servers see.
		virtual EndpointType External(void) const = 0;
};


// The port both protocols are asked at, on the router's own address.
std::uint16_t const PORT_MAP_SERVER_PORT = 5351;

using MapNonceType = std::array<std::uint8_t, 12>;

// False for the system's ports and for the one the LAN lobby listens at.
bool Is_Mappable_Port(std::uint16_t port);

enum class PortMapAnswer : std::uint8_t
{
	GRANTED,
	REFUSED,
	OTHER_VERSION		// The router speaks the other of the two protocols.
};

struct PortMapReplyType
{
	PortMapAnswer Answer = PortMapAnswer::REFUSED;
	EndpointType External;				// NAT-PMP tells the address and the port in separate replies.
	std::uint32_t Lifetime = 0;			// Seconds.
	std::uint32_t Epoch = 0;			// Seconds the router has run; a step back means it forgot.
};

// The map requests are empty for a port that must not be mapped. A lifetime of zero closes it.
BytesType Make_Pmp_Address_Request(void);
BytesType Make_Pmp_Map_Request(std::uint16_t port, std::uint16_t wanted, std::uint32_t lifetime);
BytesType Make_Pcp_Map_Request(EndpointType const & own, MapNonceType const & nonce, std::uint16_t wanted, std::uint32_t lifetime);

// Nothing for a datagram that is not an answer to that request.
std::optional<PortMapReplyType> Read_Pmp_Address_Reply(ViewType datagram);
std::optional<PortMapReplyType> Read_Pmp_Map_Reply(ViewType datagram, std::uint16_t port);
std::optional<PortMapReplyType> Read_Pcp_Map_Reply(ViewType datagram, MapNonceType const & nonce, std::uint16_t port);

}
