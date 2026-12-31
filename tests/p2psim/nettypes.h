/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The network types that the tests put players in, and what theory says about every pair of them.
// Theory takes a router's ports to be kept alive.

#pragma once

#include "netsim.h"
#include "p2proute.h"
#include "p2pstun.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>


namespace NetSim {

enum class CarrierType
{
	NONE,
	NORMAL,
	STRICT
};

struct NetType
{
	char const * Name;
	bool Router = true;
	Rule Mapping = Rule::ANY;
	Rule Filtering = Rule::ENDPOINT;
	bool KeepsPort = false;
	bool MapsPorts = false;
	CarrierType Carrier = CarrierType::NONE;
	bool Firewall = false;
	bool Blocked = false;
	bool HasV6 = false;
	bool Vpn = false;				// The router is the VPN's; IPv6 and port mapping bypass it.
};

inline NetType const NET_TYPES[] = {
	{.Name = "open", .Router = false},
	{.Name = "open+fw", .Router = false, .Firewall = true},
	{.Name = "any/any", .Filtering = Rule::ANY},
	{.Name = "any/addr", .Filtering = Rule::ADDRESS},
	{.Name = "any/port", .Filtering = Rule::ENDPOINT},
	{.Name = "addr/any", .Mapping = Rule::ADDRESS, .Filtering = Rule::ANY},
	{.Name = "addr/addr", .Mapping = Rule::ADDRESS, .Filtering = Rule::ADDRESS},
	{.Name = "addr/port", .Mapping = Rule::ADDRESS, .Filtering = Rule::ENDPOINT},
	{.Name = "port/any", .Mapping = Rule::ENDPOINT, .Filtering = Rule::ANY},
	{.Name = "port/addr", .Mapping = Rule::ENDPOINT, .Filtering = Rule::ADDRESS},
	{.Name = "port/port", .Mapping = Rule::ENDPOINT, .Filtering = Rule::ENDPOINT},
	{.Name = "keepsport", .Mapping = Rule::ENDPOINT, .Filtering = Rule::ENDPOINT, .KeepsPort = true},
	{.Name = "mapped", .Mapping = Rule::ENDPOINT, .Filtering = Rule::ENDPOINT, .MapsPorts = true},
	{.Name = "carrier", .MapsPorts = true, .Carrier = CarrierType::NORMAL},
	{.Name = "carrier-s", .Carrier = CarrierType::STRICT},
	{.Name = "open+v6", .Router = false, .HasV6 = true},
	{.Name = "v6", .Mapping = Rule::ENDPOINT, .HasV6 = true},
	{.Name = "v6+fw", .Mapping = Rule::ENDPOINT, .Firewall = true, .HasV6 = true},
	{.Name = "vpn", .MapsPorts = true, .HasV6 = true, .Vpn = true},
	{.Name = "blocked", .Blocked = true},
};


inline Rule Whole_Mapping(NetType const & net)
{
	Rule const own = net.Router && !net.KeepsPort ? net.Mapping : Rule::ANY;
	return(net.Carrier == CarrierType::STRICT ? Rule::ENDPOINT : own);
}


inline Rule Whole_Filtering(NetType const & net)
{
	if (net.Firewall || net.Carrier != CarrierType::NONE) {
		return(Rule::ENDPOINT);
	}
	return(net.Router ? net.Filtering : Rule::ANY);
}


inline bool Is_Mapped(NetType const & net)
{
	return(net.MapsPorts && net.Carrier == CarrierType::NONE && !net.Vpn);
}


// True when what "from" sends to the endpoint that "to" shows the public servers gets in, and
// the answer gets back.
inline bool Can_Open(NetType const & from, NetType const & to)
{
	Rule const filter = Whole_Filtering(to);
	bool const steady = Whole_Mapping(to) == Rule::ANY;
	bool const in = filter == Rule::ANY
		|| (steady && filter == Rule::ADDRESS)
		|| (steady && filter == Rule::ENDPOINT && Whole_Mapping(from) == Rule::ANY);
	bool const back = steady || Whole_Filtering(from) != Rule::ENDPOINT;
	return(in && back);
}


inline std::optional<CandidateKind> Theory(NetType const & a, NetType const & b)
{
	if (a.Blocked || b.Blocked) {
		return(std::nullopt);
	}
	if (a.HasV6 && b.HasV6 && !a.Vpn && !b.Vpn) {
		return(CandidateKind::IPV6);
	}
	if (Is_Mapped(a) || Is_Mapped(b)) {
		return(CandidateKind::MAPPED);
	}
	if (Can_Open(a, b) || Can_Open(b, a)) {
		return(CandidateKind::PUBLIC);
	}
	return(std::nullopt);
}


inline NetworkType Expected_Type(NetType const & net)
{
	if (net.Blocked) {
		return(NetworkType::BLOCKED);
	}
	if (Is_Mapped(net)) {
		return(NetworkType::OPEN);
	}
	if (!net.Router) {
		return(NetworkType::OWN_ADDRESS);
	}
	return(Whole_Mapping(net) == Rule::ANY ? NetworkType::NORMAL : NetworkType::STRICT);
}


inline NetType const & Net_Type(char const * name)
{
	for (NetType const & net : NET_TYPES) {
		if (std::strcmp(net.Name, name) == 0) {
			return(net);
		}
	}
	std::printf("no network type %s\n", name);
	std::abort();
}

}
