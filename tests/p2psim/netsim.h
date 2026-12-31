/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A small internet in memory: hosts, home and carrier routers, STUN servers, loss, delay and
// reordering, on a clock that only moves when told to. One seed always gives the same run.
//
// Router behaviour follows RFC 4787. A router that keeps the port gives a local port the same
// number outside for every peer, as Linux does, whatever its mapping rule says.

#pragma once

#include "p2ptypes.h"

#include <algorithm>
#include <map>
#include <random>
#include <utility>


namespace NetSim {

using namespace P2P;

int const INTERNET = -1;


// For mapping: one outside port for all peers, one per address, one per address and port.
// For filtering: let in anyone, addresses contacted before, endpoints contacted before.
enum class Rule
{
	ANY,
	ADDRESS,
	ENDPOINT
};


inline EndpointType V4(int a, int b, int c, int d, int port = 0)
{
	EndpointType endpoint;
	endpoint.Address = {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b),
		static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(d)};
	endpoint.Port = static_cast<std::uint16_t>(port);
	return(endpoint);
}


// An address in the range set aside for documentation.
inline EndpointType V6(int home, int port)
{
	EndpointType endpoint;
	endpoint.IsV6 = true;
	endpoint.Address = {0x20, 0x01, 0x0D, 0xB8, 0, static_cast<std::uint8_t>(home)};
	endpoint.Address[15] = 7;
	endpoint.Port = static_cast<std::uint16_t>(port);
	return(endpoint);
}


struct RouterType
{
	EndpointType External;				// Only the address counts.
	int Upstream = INTERNET;
	Rule Mapping = Rule::ANY;
	Rule Filtering = Rule::ENDPOINT;
	bool KeepsPort = false;
	bool Hairpin = false;
	bool MapsPorts = false;
	TimeType Timeout = 30000;
};


struct HostType
{
	EndpointType V4;
	EndpointType V6;
	int Router = INTERNET;
	bool Firewall = false;				// Lets in only what answers.
	bool Blocked = false;
	std::function<void(EndpointType const & from, ViewType data)> Receive;
};


class NetClass
{
	public:
		explicit NetClass(std::uint64_t seed) : Generator(seed), Delay(10 + Random(40)) {}

		TimeType Now = 1000;
		TimeType Jitter = 15;			// More than the time between two packets reorders them.
		TimeType SlowerV6 = 0;
		int LossPercent = 2;
		std::uint64_t Trace = 14695981039346656037ull;

		// Sees every datagram a host hands over; false cuts it off.
		std::function<bool(int host, EndpointType const & to, ViewType data)> Watch;

		std::vector<HostType> Hosts;
		std::vector<RouterType> Routers;


		int Add(HostType host)
		{
			Hosts.push_back(std::move(host));
			Contacts.emplace_back();
			return(static_cast<int>(Hosts.size()) - 1);
		}


		int Add(RouterType router)
		{
			Routers.push_back(router);
			Mappings.emplace_back();
			return(static_cast<int>(Routers.size()) - 1);
		}


		std::uint64_t Random(std::uint64_t limit)
		{
			return(Generator() % limit);
		}


		void At(TimeType when, std::function<void(void)> what)
		{
			Events.emplace(std::pair(when, Serial++), std::move(what));
		}


		void Run_Until(TimeType end)
		{
			while (!Events.empty() && Events.begin()->first.first <= end) {
				auto const event = Events.extract(Events.begin());
				Now = event.key().first;
				event.mapped()();
			}
			Now = end;
		}


		bool Send(int index, EndpointType const & to, ViewType data)
		{
			HostType const & host = Hosts[index];
			if (Watch && !Watch(index, to, data)) {
				return(true);
			}
			if (host.Blocked || (to.IsV6 && !host.V6.Is_Set())) {
				return(true);
			}
			Contacts[index][to] = Now;
			PacketType const packet = {to.IsV6 ? host.V6 : host.V4, to, BytesType(data.begin(), data.end())};
			Forward(to.IsV6 ? INTERNET : host.Router, packet);
			return(true);
		}


		// Hands a datagram straight to a host, with any sender's address on it.
		void Inject(int index, EndpointType const & from, ViewType data)
		{
			for (std::uint64_t const part : {Now, static_cast<TimeType>(index), static_cast<TimeType>(from.Port), static_cast<TimeType>(data.size())}) {
				Trace = (Trace ^ part) * 1099511628211ull;
			}
			if (Hosts[index].Receive) {
				Hosts[index].Receive(from, data);
			}
		}


		// Opens a host's port on a router, for good. Not set if the router does no such thing.
		EndpointType Open_Port(int index, int router)
		{
			if (router == INTERNET || !Routers[router].MapsPorts) {
				return{};
			}
			MappingType mapping;
			mapping.Inside = Hosts[index].V4;
			mapping.Port = Free_Port(router);
			mapping.Fixed = true;
			Mappings[router].push_back(mapping);
			EndpointType external = Routers[router].External;
			external.Port = mapping.Port;
			return(external);
		}


		// The router forgets every port it handed out, as after a reconnect, and gives new ones.
		void Forget_Ports(int router)
		{
			Mappings[router].clear();
			Routers[router].KeepsPort = false;
		}

	private:
		struct PacketType
		{
			EndpointType From;
			EndpointType To;
			BytesType Data;
		};

		struct MappingType
		{
			EndpointType Inside;
			EndpointType Key;
			std::uint16_t Port = 0;
			bool Fixed = false;
			std::map<EndpointType, TimeType> Peers;
		};


		static bool Same_Address(EndpointType const & left, EndpointType const & right)
		{
			return(left.IsV6 == right.IsV6 && left.Address == right.Address);
		}


		std::uint16_t Free_Port(int router)
		{
			for (;;) {
				std::uint16_t const port = static_cast<std::uint16_t>(20000 + Random(40000));
				if (std::none_of(Mappings[router].begin(), Mappings[router].end(), [&](MappingType const & mapping) {
					return(mapping.Port == port);
				})) {
					return(port);
				}
			}
		}


		// Puts a packet on one network: the internet, or the inside of a router.
		void Forward(int network, PacketType const & packet)
		{
			TimeType when = Now + 1;
			if (network == INTERNET) {
				if (Random(100) < static_cast<std::uint64_t>(LossPercent)) {
					return;
				}
				when = Now + Delay + Random(Jitter + 1) + (packet.To.IsV6 ? SlowerV6 : 0);
			}
			for (int i = 0; i < static_cast<int>(Hosts.size()); i++) {
				if ((packet.To.IsV6 && Hosts[i].V6 == packet.To) || (Hosts[i].Router == network && Hosts[i].V4 == packet.To)) {
					At(when, [=, this] {Arrive(i, packet);});
					return;
				}
			}
			for (int i = 0; i < static_cast<int>(Routers.size()); i++) {
				if (Routers[i].Upstream == network && Same_Address(Routers[i].External, packet.To)) {
					At(when, [=, this] {Come_In(i, packet);});
					return;
				}
			}
			if (network != INTERNET) {
				Go_Out(network, packet);
			}
		}


		void Arrive(int index, PacketType const & packet)
		{
			HostType const & host = Hosts[index];
			auto const contact = Contacts[index].find(packet.From);
			bool const answer = contact != Contacts[index].end() && Now - contact->second <= 30000;
			if (!host.Blocked && (!host.Firewall || answer)) {
				Inject(index, packet.From, packet.Data);
			}
		}


		void Go_Out(int index, PacketType packet)
		{
			RouterType const & router = Routers[index];
			bool const back = Same_Address(router.External, packet.To);
			if (back && !router.Hairpin) {
				return;
			}
			EndpointType const inside = packet.From;
			packet.From = router.External;
			packet.From.Port = Outside_Port(index, inside, packet.To);
			if (back) {
				Come_In(index, packet);
			} else {
				Forward(router.Upstream, packet);
			}
		}


		std::uint16_t Outside_Port(int index, EndpointType const & inside, EndpointType const & to)
		{
			RouterType const & router = Routers[index];
			std::vector<MappingType> & mappings = Mappings[index];
			std::erase_if(mappings, [&](MappingType const & mapping) {
				return(!mapping.Fixed && std::none_of(mapping.Peers.begin(), mapping.Peers.end(), [&](auto const & peer) {
					return(Now - peer.second <= router.Timeout);
				}));
			});

			// An answer leaves by the open port it came in through.
			for (MappingType & mapping : mappings) {
				if (mapping.Fixed && mapping.Inside == inside && Knows(router, mapping, to, Rule::ENDPOINT)) {
					mapping.Peers[to] = Now;
					return(mapping.Port);
				}
			}

			EndpointType key;
			if (router.Mapping != Rule::ANY) {
				key = to;
				key.Port = router.Mapping == Rule::ENDPOINT ? to.Port : 0;
			}
			for (MappingType & mapping : mappings) {
				if (!mapping.Fixed && mapping.Inside == inside && mapping.Key == key) {
					mapping.Peers[to] = Now;
					return(mapping.Port);
				}
			}

			bool const taken = std::any_of(mappings.begin(), mappings.end(), [&](MappingType const & mapping) {
				return(mapping.Port == inside.Port && mapping.Inside != inside);
			});
			MappingType mapping;
			mapping.Inside = inside;
			mapping.Key = key;
			mapping.Port = router.KeepsPort && !taken ? inside.Port : Free_Port(index);
			mapping.Peers[to] = Now;
			mappings.push_back(mapping);
			return(mapping.Port);
		}


		void Come_In(int index, PacketType packet)
		{
			RouterType const & router = Routers[index];
			for (MappingType & mapping : Mappings[index]) {
				if (mapping.Port == packet.To.Port && (mapping.Fixed || Knows(router, mapping, packet.From, router.Filtering))) {
					if (mapping.Fixed) {
						mapping.Peers[packet.From] = Now;
					}
					packet.To = mapping.Inside;
					Forward(index, packet);
					return;
				}
			}
		}


		bool Knows(RouterType const & router, MappingType const & mapping, EndpointType const & from, Rule rule) const
		{
			return(std::any_of(mapping.Peers.begin(), mapping.Peers.end(), [&](auto const & peer) {
				return(Now - peer.second <= router.Timeout
					&& (rule == Rule::ANY || (rule == Rule::ADDRESS ? Same_Address(peer.first, from) : peer.first == from)));
			}));
		}


		std::mt19937_64 Generator;
		TimeType Delay;
		std::uint64_t Serial = 0;
		std::map<std::pair<TimeType, std::uint64_t>, std::function<void(void)>> Events;
		std::vector<std::map<EndpointType, TimeType>> Contacts;
		std::vector<std::vector<MappingType>> Mappings;
};


inline BytesType Make_Stun_Reply(ViewType request, EndpointType const & from)
{
	std::size_t const size = from.IsV6 ? 16 : 4;
	BytesType reply(request.begin(), request.begin() + 20);
	reply[0] = 1;
	reply[1] = 1;
	reply[3] = static_cast<std::uint8_t>(size + 8);
	for (std::size_t const part : {std::size_t(0), std::size_t(0x20), std::size_t(0), size + 4, std::size_t(0), std::size_t(from.IsV6 ? 2 : 1)}) {
		reply.push_back(static_cast<std::uint8_t>(part));
	}
	reply.push_back(static_cast<std::uint8_t>(from.Port >> 8 ^ request[4]));
	reply.push_back(static_cast<std::uint8_t>(from.Port ^ request[5]));
	for (std::size_t i = 0; i < size; i++) {
		reply.push_back(from.Address[i] ^ request[4 + i]);
	}
	return(reply);
}


inline int Add_Stun_Server(NetClass & net, EndpointType const & v4)
{
	HostType host;
	host.V4 = v4;
	int const index = net.Add(host);
	net.Hosts[index].Receive = [&net, index](EndpointType const & from, ViewType data) {
		if (data.size() >= 20 && data[0] == 0 && data[1] == 1) {
			net.Send(index, from, Make_Stun_Reply(data, from));
		}
	};
	return(index);
}

}
