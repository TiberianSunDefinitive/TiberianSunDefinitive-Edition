/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Asks the router to open the match's port, by PCP, NAT-PMP or UPnP, whichever it takes first.
// All of it happens on a thread of its own; no call here waits for the network.
//
// Only the default gateway is ever asked, and only if its address is a private one. A mapping
// lasts an hour at most and is renewed at half its time, so one that a crash leaves behind closes
// by itself. A router that opens ports only for good is not used.

#pragma once

#include "p2pportmap.h"

#include <memory>
#include <string>
#include <string_view>


namespace P2P {

using PortMapperInterface = PortMapInterface;

// The defaults are for the game. Tests put a router of their own in the place of the real one.
struct PortMapperSetupType
{
	EndpointType Gateway;					// Where PCP and NAT-PMP are asked. Not set: the default gateway.
	EndpointType Own;						// This machine's address towards Gateway; the port is not used.
	EndpointType Discovery;					// Where UPnP routers are looked for. Not set: the SSDP group.

	// Asked on the mapper's thread before anything is sent or connected; false forbids it.
	std::function<bool(EndpointType const & to)> May_Contact;

	std::uint32_t Patience = 250;			// Milliseconds of the first wait; every other wait is a multiple.
	std::uint32_t LeaseSecond = 1000;		// Milliseconds that a second of a lease takes.
};

// Closing or destroying the mapper returns at once; the mapping is removed behind it, within about
// four seconds. A mapper opened meanwhile waits for that. The time arguments are not used.
std::unique_ptr<PortMapperInterface> Make_Port_Mapper(void);
std::unique_ptr<PortMapperInterface> Make_Port_Mapper(PortMapperSetupType setup);

// Waits until every closed mapper has removed its mapping; false when the time ran out. For the end
// of the program, which would otherwise cut the removal short.
bool Finish_Port_Mappers(std::uint32_t milliseconds);

// The default gateway and the address of this machine that faces it, from the system's routing
// table. Sends nothing. False without a gateway or if its address is not a private one.
bool Find_Gateway(EndpointType & gateway, EndpointType & own);


// What a UPnP router says. Nothing of it is believed unless it points back at the gateway itself.
struct HttpReplyType
{
	int Status = 0;
	std::string Body;
};

enum class HttpState : std::uint8_t
{
	MORE,
	DONE,
	BAD
};

struct RouterUrlType
{
	EndpointType Server;
	std::string Path;

	bool operator == (RouterUrlType const &) const = default;
};

struct RouterControlType
{
	RouterUrlType Url;
	std::string Service;
};

// The longest reply that is read, headers included.
std::size_t const HTTP_REPLY_MAX = 65536;

HttpState Read_Http_Reply(std::string_view received, bool ended, HttpReplyType & reply);
std::optional<RouterUrlType> Read_Router_Url(std::string_view url, EndpointType const & gateway);
std::optional<RouterUrlType> Read_Search_Reply(std::string_view datagram, EndpointType const & gateway);
std::vector<RouterControlType> Read_Router_Description(std::string_view xml, RouterUrlType const & from, EndpointType const & gateway);

}
