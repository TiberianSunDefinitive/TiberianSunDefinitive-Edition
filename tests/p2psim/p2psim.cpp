/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Two players look for a direct route over the simulated network in netsim.h: every pair of
// network types against what theory allows, then the things that go wrong in a match.
// "p2psim --table" prints the pairs.

#include "nettypes.h"
#include "p2pportmap.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>


using namespace NetSim;

namespace {

int Failures = 0;

int const GAME_PORT = 32100;
TimeType const TICK = 40;


void Check(bool condition, std::string const & what)
{
	if (!condition) {
		std::printf("FAILED  %s\n", what.c_str());
		Failures++;
	}
}


/*
 * The players.
 */

// Stands in for the real encryption. It does not refuse repeats, so the route's own guard against
// them is what the tests see.
class SealerClass : public SealerInterface
{
	public:
		SealerClass(std::uint64_t key, bool leads) : Key(key), Leads(leads) {}

		bool Seal(ViewType plain, BytesType & out) override
		{
			out.assign(plain.begin(), plain.end());
			Append(out, Mark(out, Leads));
			return(true);
		}

		bool Open(ViewType datagram, BytesType & out) override
		{
			if (datagram.size() < 8) {
				return(false);
			}
			out.assign(datagram.begin(), datagram.end() - 8);
			BytesType whole = out;
			Append(whole, Mark(out, !Leads));
			return(std::equal(whole.begin(), whole.end(), datagram.begin(), datagram.end()));
		}

	private:
		std::uint64_t Mark(BytesType const & data, bool leads) const
		{
			std::uint64_t mark = Key + leads;
			for (std::uint8_t const byte : data) {
				mark = (mark ^ byte) * 1099511628211ull;
				mark ^= mark >> 29;
			}
			return(mark);
		}

		static void Append(BytesType & out, std::uint64_t mark)
		{
			for (int i = 0; i < 8; i++) {
				out.push_back(static_cast<std::uint8_t>(mark >> i * 8));
			}
		}

		std::uint64_t Key;
		bool Leads;
};


// The router is asked in another part of the game; here it just agrees.
class PortMapClass : public PortMapInterface
{
	public:
		PortMapClass(NetClass & net, int host, int router) : Net(net), Host(host), Router(router) {}

		void Open(std::uint16_t, TimeType) override {Endpoint = Net.Open_Port(Host, Router);}
		void Tick(TimeType) override {}
		void Close(void) override {Endpoint = {};}
		EndpointType External(void) const override {return(Endpoint);}

	private:
		NetClass & Net;
		int Host;
		int Router;
		EndpointType Endpoint;
};


// Every note holds everything, so a late one does no harm.
struct NoteType
{
	int Serial = 0;
	std::optional<KeyType> Commitment;
	std::optional<KeyType> Opening;
	std::optional<std::vector<CandidateType>> Offer;

	bool operator == (NoteType const &) const = default;
};


struct PlayerType
{
	int Host = 0;
	int Router = INTERNET;
	OwnNetworkType Own;
	NoteType Note;
	NoteType Theirs;
	std::unique_ptr<SealerClass> Sealer;
	std::unique_ptr<PortMapClass> PortMap;
	std::unique_ptr<NetworkProbeClass> Probe;
	std::unique_ptr<RouteProbeClass> Route;
	std::unique_ptr<HomeProofClass> Proof;
	PlayerType * Peer = nullptr;
	std::uint64_t Sent = 0;
	std::uint64_t Got = 0;
	TimeType LastGot = 0;
	TimeType LongestGap = 0;
	int TimesLost = 0;
	int Moves = 0;
	EndpointType LastRemote;
	bool WasConnected = false;
};


// Two players, the public servers, and somebody who carries their notes.
class DuelClass
{
	public:
		DuelClass(std::uint64_t seed, NetType const & first, NetType const & second, bool secondleads = false, TimeType tellat = 0) :
			Net(seed),
			TellAt(tellat)
		{
			Servers = {V4(192, 0, 2, 1, 3478), V4(192, 0, 2, 2, 3478)};
			for (EndpointType const & server : Servers) {
				Add_Stun_Server(Net, server);
			}
			Place(0, first);
			Place(1, second);
			Join(secondleads);
		}


		// Two machines in one home, or two homes behind one carrier.
		DuelClass(std::uint64_t seed, bool samehome, bool hairpin, Rule mapping) :
			Net(seed)
		{
			Servers = {V4(192, 0, 2, 1, 3478), V4(192, 0, 2, 2, 3478)};
			for (EndpointType const & server : Servers) {
				Add_Stun_Server(Net, server);
			}
			RouterType shared;
			shared.External = V4(198, 51, 100, 9);
			shared.Mapping = mapping;
			shared.Hairpin = hairpin;
			int const router = Net.Add(shared);
			for (int i = 0; i < 2; i++) {
				PlayerType & player = Players[i];
				player.Router = router;
				if (!samehome) {
					RouterType home;
					home.External = V4(100, 64, 0, 10 + i);
					home.Upstream = router;
					player.Router = Net.Add(home);
				}
				HostType host;
				host.V4 = V4(192, 168, 1, 20 + i, GAME_PORT);
				host.Router = player.Router;
				player.Host = Net.Add(host);
				player.Own.Home = {host.V4};
				player.PortMap = std::make_unique<PortMapClass>(Net, player.Host, INTERNET);
			}
			Join(false);
		}


		bool Both(RouteState state) const
		{
			return(Players[0].Route->State() == state && Players[1].Route->State() == state);
		}


		// Runs until both are in the state, for at most this long.
		bool Wait_For(RouteState state, TimeType most)
		{
			TimeType const end = Net.Now + most;
			while (!Both(state) && Net.Now < end) {
				Net.Run_Until(Net.Now + TICK);
			}
			return(Both(state));
		}


		void Run(TimeType time)
		{
			Net.Run_Until(Net.Now + time);
		}


		void Count_Again(void)
		{
			for (PlayerType & player : Players) {
				player.Sent = 0;
				player.Got = 0;
				player.LongestGap = 0;
				player.LastGot = Net.Now;
				player.TimesLost = 0;
				player.Moves = 0;
			}
		}


		NetClass Net;
		PlayerType Players[2];

	private:
		void Place(int index, NetType const & net)
		{
			PlayerType & player = Players[index];
			HostType host;
			host.Firewall = net.Firewall;
			host.Blocked = net.Blocked;
			host.V4 = V4(192, 168, 1, 20 + index, GAME_PORT);
			if (net.HasV6) {
				host.V6 = V6(index + 1, GAME_PORT);
			}
			int maprouter = INTERNET;
			if (net.Router) {
				RouterType router;
				router.External = V4(198, 51, 100, 10 + index);
				router.Mapping = net.Mapping;
				router.Filtering = net.Filtering;
				router.KeepsPort = net.KeepsPort;
				router.MapsPorts = net.MapsPorts;
				if (net.Carrier != CarrierType::NONE) {
					RouterType carrier;
					carrier.External = router.External;
					carrier.Mapping = net.Carrier == CarrierType::STRICT ? Rule::ENDPOINT : Rule::ANY;
					router.External = V4(100, 64, 0, 10 + index);
					router.Upstream = Net.Add(carrier);
				}
				player.Router = Net.Add(router);
				host.Router = player.Router;
				maprouter = player.Router;
				if (net.Vpn) {
					router.External = V4(198, 51, 100, 110 + index);
					maprouter = Net.Add(router);
				}
			} else {
				host.V4 = V4(198, 51, 100, 10 + index, GAME_PORT);
			}
			player.Host = Net.Add(host);
			player.Own.IPv6 = host.V6;
			player.Own.Home = {host.V4};
			player.Own.OnlyPublic = net.Vpn;
			player.PortMap = std::make_unique<PortMapClass>(Net, player.Host, maprouter);
		}


		void Join(bool secondleads)
		{
			std::uint64_t const key = Net.Random(~0ull);
			for (int i = 0; i < 2; i++) {
				PlayerType & player = Players[i];
				player.Peer = &Players[1 - i];
				bool const leads = (i == 1) == secondleads;
				SendType const send = [this, host = player.Host](EndpointType const & to, ViewType data) {
					return(Net.Send(host, to, data));
				};
				RandomType const random = [this](std::span<std::uint8_t> bytes) {
					for (std::uint8_t & byte : bytes) {
						byte = static_cast<std::uint8_t>(Net.Random(256));
					}
				};
				player.Sealer = std::make_unique<SealerClass>(key, leads);
				player.Proof = std::make_unique<HomeProofClass>(leads, random);
				player.Probe = std::make_unique<NetworkProbeClass>(send, random, Servers);
				player.Route = std::make_unique<RouteProbeClass>(leads, *player.Sealer, send, random, [this, &player](ViewType) {
					player.Got++;
					player.LongestGap = std::max(player.LongestGap, Net.Now - player.LastGot);
					player.LastGot = Net.Now;
				});
				Net.Hosts[player.Host].Receive = [this, &player](EndpointType const & from, ViewType data) {
					if (!player.Probe->Receive(from, data)) {
						player.Route->Receive(from, data, Net.Now);
					}
				};
				player.PortMap->Open(GAME_PORT, Net.Now);
				player.Own.Mapped = player.PortMap->External();
				player.Probe->Set_Adapters(player.Own.Home);
				player.Probe->Set_Mapped(player.Own.Mapped);
				player.Probe->Start(Net.Now);
				Step(player);
			}
		}


		void Step(PlayerType & player)
		{
			RouteState const state = player.Route->State();
			bool const connected = state == RouteState::CONNECTED;
			if (player.WasConnected && !connected) {
				player.TimesLost++;
				player.Probe->Start(Net.Now);
			}
			player.WasConnected = connected;

			player.Probe->Tick(Net.Now);
			if (!connected) {
				bool const seen = player.Probe->Public().Is_Set();
				if (player.Probe->Is_Done() && !seen && player.Own.Public.Is_Set()) {
					player.Probe->Start(Net.Now);
				} else if (player.Probe->Is_Done() && Net.Now >= TellAt && (!player.Proof->Commitment() || player.Own.Public != player.Probe->Public())) {
					player.Own.Public = player.Probe->Public();
					player.Proof->Commit(player.Own.Public);
					Renew(player);
				}
			}
			player.Route->Tick(Net.Now);
			if (connected && player.Route->Send_Data(BytesType(40))) {
				player.Sent++;
			}
			if (player.Route->State() == RouteState::CONNECTED && player.Route->Remote() != player.LastRemote) {
				player.LastRemote = player.Route->Remote();
				player.Moves++;
			}
			Net.At(Net.Now + TICK, [this, &player] {Step(player);});
		}


		// Tells the peer when the offer has changed, and starts or renews the search.
		void Renew(PlayerType & player)
		{
			NoteType note = {player.Note.Serial, player.Proof->Commitment(), player.Proof->Opening(), Offer_Candidates(player.Own, *player.Proof)};
			if (note != player.Note) {
				note.Serial++;
				player.Note = note;
				Net.At(Net.Now + 200 + Net.Random(1300), [this, peer = player.Peer, note] {Hear(*peer, note);});
			}
			if (player.Note.Offer && player.Theirs.Offer) {
				player.Route->Set_Candidates(*player.Note.Offer, *player.Theirs.Offer, Net.Now);
			}
		}


		void Hear(PlayerType & player, NoteType const & note)
		{
			if (note.Serial <= player.Theirs.Serial) {
				return;
			}
			player.Theirs = note;
			player.Proof->Take_Commitment(*note.Commitment);
			if (note.Opening) {
				player.Proof->Take_Opening(*note.Opening);
			}
			if (player.Proof->Commitment()) {
				Renew(player);
			}
		}


		std::vector<EndpointType> Servers;
		TimeType TellAt = 0;
};


/*
 * The tests.
 */

void Test_Stun(void)
{
	// The sample replies of RFC 5769, sections 2.2 and 2.3.
	StunIdType const id = {0xB7, 0xE7, 0xA7, 0x01, 0xBC, 0x34, 0xD6, 0x86, 0xFA, 0x87, 0xDF, 0xAE};
	BytesType const reply4 = {
		0x01, 0x01, 0x00, 0x3C, 0x21, 0x12, 0xA4, 0x42, 0xB7, 0xE7, 0xA7, 0x01, 0xBC, 0x34, 0xD6, 0x86, 0xFA, 0x87, 0xDF, 0xAE,
		0x80, 0x22, 0x00, 0x0B, 0x74, 0x65, 0x73, 0x74, 0x20, 0x76, 0x65, 0x63, 0x74, 0x6F, 0x72, 0x20,
		0x00, 0x20, 0x00, 0x08, 0x00, 0x01, 0xA1, 0x47, 0xE1, 0x12, 0xA6, 0x43,
		0x00, 0x08, 0x00, 0x14, 0x2B, 0x91, 0xF5, 0x99, 0xFD, 0x9E, 0x90, 0xC3, 0x8C, 0x74, 0x89, 0xF9, 0x2A, 0xF9, 0xBA, 0x53, 0xF0, 0x6B, 0xE7, 0xD7,
		0x80, 0x28, 0x00, 0x04, 0xC0, 0x7D, 0x4C, 0x96};
	BytesType const reply6 = {
		0x01, 0x01, 0x00, 0x48, 0x21, 0x12, 0xA4, 0x42, 0xB7, 0xE7, 0xA7, 0x01, 0xBC, 0x34, 0xD6, 0x86, 0xFA, 0x87, 0xDF, 0xAE,
		0x80, 0x22, 0x00, 0x0B, 0x74, 0x65, 0x73, 0x74, 0x20, 0x76, 0x65, 0x63, 0x74, 0x6F, 0x72, 0x20,
		0x00, 0x20, 0x00, 0x14, 0x00, 0x02, 0xA1, 0x47, 0x01, 0x13, 0xA9, 0xFA, 0xA5, 0xD3, 0xF1, 0x79, 0xBC, 0x25, 0xF4, 0xB5, 0xBE, 0xD2, 0xB9, 0xD9,
		0x00, 0x08, 0x00, 0x14, 0xA3, 0x82, 0x95, 0x4E, 0x4B, 0xE6, 0x7B, 0xF1, 0x17, 0x84, 0xC9, 0x7C, 0x82, 0x92, 0xC2, 0x75, 0xBF, 0xE3, 0xED, 0x41,
		0x80, 0x28, 0x00, 0x04, 0xC8, 0xFB, 0x0B, 0x4C};
	EndpointType want6;
	want6.IsV6 = true;
	want6.Port = 32853;
	want6.Address = {0x20, 0x01, 0x0D, 0xB8, 0x12, 0x34, 0x56, 0x78, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};
	Check(Read_Stun_Reply(reply4, id) == V4(192, 0, 2, 1, 32853), "STUN: the published IPv4 reply");
	Check(Read_Stun_Reply(reply6, id) == want6, "STUN: the published IPv6 reply");

	BytesType const request = Make_Stun_Request(id);
	Check(request.size() == 20 && std::equal(id.begin(), id.end(), request.begin() + 8), "STUN: the request");
	Check(Read_Stun_Reply(Make_Stun_Reply(request, want6), id) == want6, "STUN: a reply to our request");

	StunIdType other = id;
	other[11] ^= 1;
	Check(!Read_Stun_Reply(reply4, other), "STUN: another request's reply is refused");
	Check(!Read_Stun_Reply(request, id), "STUN: a request is no reply");
	for (std::size_t size = 0; size < reply6.size(); size++) {
		Check(!Read_Stun_Reply(ViewType(reply6).first(size), id), "STUN: a cut reply is refused");
	}

	// The address claims to be longer than the reply. The buffer holds the rest, so only the check refuses it.
	BytesType overlong = Make_Stun_Reply(request, want6);
	overlong[3] = 16;
	Check(!Read_Stun_Reply(ViewType(overlong).first(36), id), "STUN: an address that runs past the end is refused");

	std::mt19937_64 random(1);
	for (int i = 0; i < 50000; i++) {
		BytesType damaged = i % 2 ? reply4 : reply6;
		for (std::uint64_t n = random() % 4 + 1; n > 0; n--) {
			damaged[random() % damaged.size()] = static_cast<std::uint8_t>(random());
		}
		damaged.shrink_to_fit();
		Read_Stun_Reply(damaged, id);
	}
}


void Test_Port_Map(void)
{
	Check(Make_Pmp_Address_Request() == BytesType{0, 0}, "NAT-PMP: address request");
	Check(Make_Pmp_Map_Request(0x7D64, 0x7D65, 3600) == BytesType{0, 1, 0, 0, 0x7D, 0x64, 0x7D, 0x65, 0, 0, 0x0E, 0x10}, "NAT-PMP: map request");
	Check(Make_Pmp_Map_Request(0x7D64, 0x7D65, 0) == BytesType{0, 1, 0, 0, 0x7D, 0x64, 0, 0, 0, 0, 0, 0}, "NAT-PMP: closing request");

	BytesType const address = {0, 128, 0, 0, 0, 0, 1, 2, 198, 51, 100, 7};
	std::optional<PortMapReplyType> reply = Read_Pmp_Address_Reply(address);
	Check(reply && reply->Answer == PortMapAnswer::GRANTED && reply->External == V4(198, 51, 100, 7) && reply->Epoch == 0x102, "NAT-PMP: address reply");

	BytesType const map = {0, 129, 0, 0, 0, 0, 1, 2, 0x7D, 0x64, 0x9C, 0x40, 0, 0, 0x0E, 0x10};
	reply = Read_Pmp_Map_Reply(map, 0x7D64);
	Check(reply && reply->Answer == PortMapAnswer::GRANTED && reply->External.Port == 40000 && reply->Lifetime == 3600, "NAT-PMP: map reply");
	Check(!Read_Pmp_Map_Reply(map, 0x7D65), "NAT-PMP: a reply about another port is refused");
	Check(!Read_Pmp_Map_Reply(address, 0x7D64), "NAT-PMP: an address reply is no map reply");
	Check(!Read_Pmp_Map_Reply(ViewType(map).first(15), 0x7D64), "NAT-PMP: a cut reply is refused");
	reply = Read_Pmp_Map_Reply(BytesType{0, 129, 0, 2, 0, 0, 1, 2}, 0x7D64);
	Check(reply && reply->Answer == PortMapAnswer::REFUSED, "NAT-PMP: not authorized");

	MapNonceType const nonce = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
	BytesType const want = {2, 1, 0, 0, 0, 0, 0x0E, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 192, 168, 1, 20,
		1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 17, 0, 0, 0, 0x7D, 0x64, 0x7D, 0x65, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0};
	Check(Make_Pcp_Map_Request(V4(192, 168, 1, 20, 0x7D64), nonce, 0x7D65, 3600) == want, "PCP: map request");
	BytesType const want6 = Make_Pcp_Map_Request(V6(1, 0x7D64), nonce, 0x7D65, 3600);
	Check(want6.size() == 60 && want6[8] == 0x20 && want6[23] == 7 && want6[59] == 0 && want6[54] == 0, "PCP: map request for IPv6");

	BytesType granted = {2, 129, 0, 0, 0, 0, 0x0E, 0x10, 0, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 17, 0, 0, 0, 0x7D, 0x64, 0x9C, 0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 198, 51, 100, 7};
	reply = Read_Pcp_Map_Reply(granted, nonce, 0x7D64);
	Check(reply && reply->Answer == PortMapAnswer::GRANTED && reply->External == V4(198, 51, 100, 7, 40000)
		&& reply->Lifetime == 3600 && reply->Epoch == 0x102, "PCP: map reply");
	MapNonceType other = nonce;
	other[0]++;
	Check(!Read_Pcp_Map_Reply(granted, other, 0x7D64), "PCP: another nonce is refused");
	Check(!Read_Pcp_Map_Reply(granted, nonce, 0x7D65), "PCP: another port is refused");
	Check(!Read_Pcp_Map_Reply(ViewType(granted).first(56), nonce, 0x7D64), "PCP: a cut reply is refused");
	Check(!Read_Pcp_Map_Reply(want, nonce, 0x7D64), "PCP: a request is no reply");
	granted[3] = 2;
	reply = Read_Pcp_Map_Reply(granted, nonce, 0x7D64);
	Check(reply && reply->Answer == PortMapAnswer::REFUSED && !reply->External.Is_Set(), "PCP: not authorized");
	reply = Read_Pcp_Map_Reply(BytesType{0, 129, 0, 1, 0, 0, 1, 2}, nonce, 0x7D64);
	Check(reply && reply->Answer == PortMapAnswer::OTHER_VERSION, "PCP: a router that speaks only NAT-PMP");

	for (int const port : {0, 80, 1023, 1234}) {
		std::uint16_t const bad = static_cast<std::uint16_t>(port);
		Check(Make_Pmp_Map_Request(bad, 32100, 60).empty() && Make_Pmp_Map_Request(32100, bad, 60).empty()
			&& Make_Pcp_Map_Request(V4(192, 168, 1, 20, port), nonce, 32100, 60).empty()
			&& Make_Pcp_Map_Request(V4(192, 168, 1, 20, 32100), nonce, bad, 60).empty(), "port mapping: a forbidden port is never asked for");
	}

	std::mt19937_64 random(2);
	granted[3] = 0;
	for (int i = 0; i < 50000; i++) {
		BytesType damaged(granted.begin(), granted.begin() + static_cast<std::ptrdiff_t>(random() % (granted.size() + 1)));
		if (!damaged.empty()) {
			damaged[random() % damaged.size()] = static_cast<std::uint8_t>(random());
		}
		damaged.shrink_to_fit();
		Read_Pcp_Map_Reply(damaged, nonce, 0x7D64);
		Read_Pmp_Map_Reply(damaged, 0x7D64);
		Read_Pmp_Address_Reply(damaged);
	}
}


void Test_Probe_Servers(void)
{
	NetClass net(3);
	Add_Stun_Server(net, V4(192, 0, 2, 1, 3478));
	Add_Stun_Server(net, V4(192, 0, 2, 3, 3478));
	HostType self;
	self.V4 = V4(198, 51, 100, 10, GAME_PORT);
	int const host = net.Add(self);
	int asked = 0;
	net.Watch = [&](int from, EndpointType const & to, ViewType) {
		asked += from == host && to.Port == 3479;
		return(true);
	};
	SendType const send = [&](EndpointType const & to, ViewType data) {return(net.Send(host, to, data));};
	RandomType const random = [&](std::span<std::uint8_t> bytes) {
		for (std::uint8_t & byte : bytes) {
			byte = static_cast<std::uint8_t>(net.Random(256));
		}
	};
	auto const probe = [&](std::vector<EndpointType> const & servers) {
		NetworkProbeClass probing(send, random, servers);
		net.Hosts[host].Receive = [&](EndpointType const & from, ViewType data) {probing.Receive(from, data);};
		probing.Start(net.Now);
		for (int i = 0; i < 1000 && !probing.Is_Done(); i++) {
			net.Run_Until(net.Now + TICK);
			probing.Tick(net.Now);
		}
		net.Hosts[host].Receive = nullptr;
		Check(probing.Is_Done(), "network check: it ends");
		return(probing.Result());
	};
	EndpointType const one = V4(192, 0, 2, 1, 3478);
	EndpointType const silent = V4(192, 0, 2, 2, 3478);
	EndpointType const three = V4(192, 0, 2, 3, 3478);
	Check(probe({one, silent, three}) == NetworkType::NORMAL, "network check: a spare server steps in for a silent one");
	Check(probe({one, V4(192, 0, 2, 1, 3479), three}) == NetworkType::NORMAL && asked == 0, "network check: the second server has another address");
	Check(probe({one, silent}) == NetworkType::UNKNOWN, "network check: one answer does not tell the type");
	Check(probe({silent}) == NetworkType::BLOCKED, "network check: no answer");
	Check(probe({}) == NetworkType::BLOCKED, "network check: no servers");
}


void Test_Matrix(bool print)
{
	int const count = static_cast<int>(std::size(NET_TYPES));
	int const seeds = 3;
	int direct = 0;
	int pairs = 0;
	if (print) {
		std::printf("6 = IPv6, M = opened port, P = public address, - = no direct route, ! = not as theory says\n%-10s", "");
		for (NetType const & net : NET_TYPES) {
			std::printf(" %9s", net.Name);
		}
		std::printf("\n");
	}
	for (int a = 0; a < count; a++) {
		if (print) {
			std::printf("%-10s%*s", NET_TYPES[a].Name, a * 10, "");
		}
		for (int b = a; b < count; b++) {
			std::optional<CandidateKind> const theory = Theory(NET_TYPES[a], NET_TYPES[b]);
			int const before = Failures;
			for (int seed = 0; seed < seeds; seed++) {
				std::string const name = std::string(NET_TYPES[a].Name) + " with " + NET_TYPES[b].Name + ", seed " + std::to_string(seed) + ": ";
				DuelClass duel(static_cast<std::uint64_t>(a * 1000 + b * 10 + seed), NET_TYPES[a], NET_TYPES[b], seed % 2 != 0);

				bool leak = false;
				TimeType lastsent = 0;
				duel.Net.Watch = [&](int host, EndpointType const & to, ViewType) {
					for (int i = 0; i < 2; i++) {
						if (duel.Players[i].Host == host) {
							leak |= NET_TYPES[i == 0 ? a : b].Vpn && to.IsV6;
							leak |= !to.IsV6 && to.Address[0] == 192 && to.Address[1] == 168;
							if (to.Address[0] != 192 || to.IsV6) {
								lastsent = duel.Net.Now;
							}
						}
					}
					return(true);
				};

				duel.Run(theory ? 10000 : 19000);
				PlayerType const & one = duel.Players[0];
				PlayerType const & two = duel.Players[1];
				if (theory) {
					Check(duel.Both(RouteState::CONNECTED), name + "a direct route exists but was not found");
					Check(one.Route->Kind() == *theory && two.Route->Kind() == *theory, name + "the ends disagree with theory on the kind of route");
					Check(one.Got > 100 && two.Got > 100, name + "data does not flow both ways");
					Check(one.TimesLost + two.TimesLost == 0, name + "the route was lost");
					Check(one.Route->Round_Trip() >= 20 && one.Route->Round_Trip() < 200, name + "the round trip time is wrong");

					// A port that nobody keeps alive is forgotten in this time. Without losses there is no
					// other reason to move. The first two seeds have each end lead once.
					if (seed < 2) {
						duel.Net.LossPercent = 0;
						duel.Run(1000);
						duel.Count_Again();
						duel.Run(3 * RouterType().Timeout);
						TimeType const silence = std::max(one.LongestGap, two.LongestGap);
						Check(duel.Both(RouteState::CONNECTED) && one.TimesLost + two.TimesLost == 0, name + "the route did not last");
						Check(silence < 200, name + "silence of " + std::to_string(silence) + " ms");
						Check(one.Moves + two.Moves == 0, name + std::to_string(one.Moves + two.Moves) + " route changes");
					}
				} else {
					Check(one.Route->State() == RouteState::FAILED && two.Route->State() == RouteState::FAILED, name + "no direct route is possible, yet the search did not fail");
					Check(duel.Net.Now - lastsent > 1000, name + "the search did not stop");
				}
				Check(one.Probe->Result() == Expected_Type(NET_TYPES[a]) && two.Probe->Result() == Expected_Type(NET_TYPES[b]), name + "wrong network type");
				Check(!leak, name + "something was sent where it must not be");
				for (int i = 0; i < 2; i++) {
					NetType const & net = NET_TYPES[i == 0 ? a : b];
					for (CandidateType const & candidate : *duel.Players[i].Note.Offer) {
						bool const right = candidate.Kind == CandidateKind::PUBLIC
							|| (candidate.Kind == CandidateKind::MAPPED && Is_Mapped(net))
							|| (candidate.Kind == CandidateKind::IPV6 && !net.Vpn);
						Check(right, name + "an address was given away, or offered though it leads nowhere");
					}
				}
			}
			pairs++;
			direct += theory.has_value();
			if (print) {
				std::printf(" %8s%c", !theory ? "-" : *theory == CandidateKind::IPV6 ? "6" : *theory == CandidateKind::MAPPED ? "M" : "P", Failures != before ? '!' : ' ');
			}
		}
		if (print) {
			std::printf("\n");
		}
	}
	std::printf("%d pairs of network types, %d with a direct route, %d runs each\n", pairs, direct, seeds);
}


void Test_Shared_Address(void)
{
	for (bool const hairpin : {false, true}) {
		for (Rule const mapping : {Rule::ANY, Rule::ENDPOINT}) {
			int away = 0;
			for (int seed = 0; seed < 40; seed++) {
				DuelClass home(static_cast<std::uint64_t>(1100 + seed), true, hairpin, mapping);
				Check(home.Wait_For(RouteState::CONNECTED, 10000), "same home: connected");
				home.Run(5000);
				away += home.Players[0].Route->Kind() != CandidateKind::HOME || home.Players[1].Route->Kind() != CandidateKind::HOME;
				Check(home.Players[0].TimesLost + home.Players[1].TimesLost == 0, "same home: the route is not lost on the way");
			}
			Check(away == 0, "same home: " + std::to_string(away) + " of 40 pairs are not on the home network");
		}

		DuelClass carrier(12, false, hairpin, Rule::ANY);
		carrier.Run(20000);
		Check(carrier.Both(hairpin ? RouteState::CONNECTED : RouteState::FAILED), "two homes behind one carrier: only if it turns packets back");
	}
}


// The other end's marked questions prove that it uses the route, also when its answers get lost.
void Test_Lost_Answers(void)
{
	DuelClass duel(27, Net_Type("any/port"), Net_Type("any/port"));
	PlayerType & leader = duel.Players[0];
	TimeType follows = 0;
	duel.Net.LossPercent = 0;
	duel.Net.Watch = [&](int host, EndpointType const &, ViewType data) {
		bool const answer = host == duel.Players[1].Host && data.size() == 26 && data[0] == 2 && (data[1] & 0x80) != 0;
		return(!answer || (follows != 0 && duel.Net.Now >= follows + 1500));
	};
	while (leader.Route->State() != RouteState::CONNECTED && duel.Net.Now < 20000) {
		duel.Run(TICK);
		if (follows == 0 && duel.Players[1].Route->State() == RouteState::CONNECTED) {
			follows = duel.Net.Now;
		}
	}
	Check(follows != 0 && duel.Net.Now - follows <= 600, "lost answers: the leading end was " + std::to_string(duel.Net.Now - follows) + " ms late");
	duel.Run(5000);
	Check(duel.Both(RouteState::CONNECTED) && leader.TimesLost == 0, "lost answers: the route stays");
}


// The players take a while to agree, longer than the router remembers a silent port.
void Test_Slow_Players(void)
{
	DuelClass duel(21, Net_Type("any/port"), Net_Type("any/port"), false, 120000);
	duel.Run(5000);
	EndpointType const first = duel.Players[0].Probe->Public();
	duel.Run(114000);
	Check(first.Is_Set() && duel.Players[0].Probe->Public() == first, "the router does not give out a new port meanwhile");
	Check(duel.Wait_For(RouteState::CONNECTED, 5000), "the router's port is kept alive while the players talk");
}


void Test_Better_Path_Later(void)
{
	DuelClass duel(26, Net_Type("open+v6"), Net_Type("open+v6"));
	duel.Net.SlowerV6 = 120;
	Check(duel.Wait_For(RouteState::CONNECTED, 10000) && duel.Players[0].Route->Kind() == CandidateKind::IPV6
		&& duel.Players[1].Route->Kind() == CandidateKind::IPV6, "the better path is waited for when a worse one answers first");
}


// Each answer from two such routers comes from yet another port, so following them never ends.
// Strict routers and heavy loss: the leading end must settle on one route and not hop between them.
void Test_Strict_Search(std::uint64_t first, std::uint64_t count)
{
	for (std::uint64_t seed = first; seed < first + count; seed++) {
		DuelClass duel(seed, Net_Type("port/any"), Net_Type("port/any"));
		duel.Net.LossPercent = 10;
		Check(duel.Wait_For(RouteState::CONNECTED, 15000), "strict search: no route with seed " + std::to_string(seed));
	}
}


void Test_Strict_Pair(void)
{
	for (std::uint64_t seed = 0; seed < 10; seed++) {
		DuelClass duel(2500 + seed, Net_Type("port/any"), Net_Type("port/any"));
		Check(duel.Wait_For(RouteState::CONNECTED, 10000), "strict pair: connected first");
		duel.Run(30000);
		duel.Net.LossPercent = 0;
		std::map<EndpointType, int> asked;
		duel.Net.Watch = [&](int, EndpointType const & to, ViewType) {
			asked[to]++;
			return(true);
		};
		duel.Run(20000);
		Check(asked.size() <= 7, "strict pair: " + std::to_string(asked.size()) + " ports used by a steady route");
	}

	// Here the leading end's route lives on a port that only questions to an older address keep open.
	for (char const * const leading : {"addr/any", "port/any"}) {
		DuelClass match(28, Net_Type(leading), Net_Type("port/addr"));
		match.Net.LossPercent = 5;
		Check(match.Wait_For(RouteState::CONNECTED, 10000), "strict pair: connected first");
		match.Run(3000);
		match.Count_Again();
		match.Run(300000);
		TimeType const silence = std::max(match.Players[0].LongestGap, match.Players[1].LongestGap);
		Check(match.Players[0].TimesLost + match.Players[1].TimesLost == 0 && silence < 500, "strict pair: silence of " + std::to_string(silence) + " ms in five minutes");
	}
}


void Test_Losses(void)
{
	DuelClass duel(31, Net_Type("any/addr"), Net_Type("port/addr"));
	duel.Net.LossPercent = 20;
	duel.Net.Jitter = 120;
	Check(duel.Wait_For(RouteState::CONNECTED, 12000), "20% loss: connected");
	duel.Count_Again();
	duel.Run(120000);
	Check(duel.Players[0].TimesLost + duel.Players[1].TimesLost == 0, "20% loss: the route is kept for two minutes");
	Check(duel.Players[0].Got > duel.Players[1].Sent * 7 / 10, "20% loss: the rest arrives");
}


void Test_Dead_Route(void)
{
	for (int const way : {0, 1, 2}) {
		std::string const name = way == 2 ? "both ways cut: " : "one way cut: ";
		DuelClass duel(static_cast<std::uint64_t>(40 + way), Net_Type("any/port"), Net_Type("any/addr"));
		Check(duel.Wait_For(RouteState::CONNECTED, 10000), name + "connected first");
		duel.Run(3000);
		TimeType const cut = duel.Net.Now;
		duel.Net.Watch = [&](int host, EndpointType const & to, ViewType) {
			return(to.Address[0] == 192 || (way != 2 && host != duel.Players[way].Host));
		};
		TimeType noticed[2] = {};
		while (duel.Net.Now < cut + 5000) {
			duel.Run(TICK);
			for (int i = 0; i < 2; i++) {
				if (noticed[i] == 0 && duel.Players[i].Route->State() == RouteState::LOST) {
					noticed[i] = duel.Net.Now - cut;
				}
			}
		}
		for (TimeType const time : noticed) {
			Check(time >= 2000 && time <= 3000, name + "noticed after " + std::to_string(time) + " ms");
		}
		duel.Net.Watch = nullptr;
		Check(duel.Wait_For(RouteState::CONNECTED, 8000), name + "found again when it works again");
	}
}


void Test_Moving_Router(void)
{
	struct CaseType
	{
		char const * Steady;
		bool NewAddress;
		bool Seamless;
	};
	CaseType const cases[] = {
		{"open", true, true},
		{"any/any", true, true},
		{"any/addr", false, true},
		{"any/addr", true, false},
		{"any/port", false, false},
	};
	for (CaseType const & item : cases) {
		for (bool const moverleads : {false, true}) {
			std::string const name = std::string("router change against ") + item.Steady + (moverleads ? ", leading: " : ", following: ");
			DuelClass duel(51, Net_Type(item.Steady), Net_Type("any/port"), moverleads);
			Check(duel.Wait_For(RouteState::CONNECTED, 10000), name + "connected first");
			duel.Run(3000);
			EndpointType const before = duel.Players[0].Route->Remote();
			int const router = duel.Players[1].Router;
			duel.Net.Forget_Ports(router);
			if (item.NewAddress) {
				duel.Net.Routers[router].External = V4(198, 51, 100, 77);
			}
			duel.Count_Again();
			duel.Run(12000);
			TimeType const gap = std::max(duel.Players[0].LongestGap, duel.Players[1].LongestGap);
			Check(duel.Both(RouteState::CONNECTED) && duel.Players[0].Route->Remote() != before, name + "the route moved");
			Check((duel.Players[0].TimesLost + duel.Players[1].TimesLost == 0) == item.Seamless, name + "seamless exactly when the other router lets the new port in");
			Check(gap < (item.Seamless ? 1500u : 7000u), name + "silence of " + std::to_string(gap) + " ms");
		}
	}
}


// Somebody between the players records packets and sends them again, under any address.
void Test_False_Sender(void)
{
	DuelClass duel(61, Net_Type("open"), Net_Type("open"));
	EndpointType const victim = V4(203, 0, 113, 5, 5000);
	int const target = duel.Players[1].Host;
	std::vector<BytesType> recorded;
	int tovictim = 0;
	std::size_t largest = 0;
	bool hold = false;
	duel.Net.Watch = [&](int host, EndpointType const & to, ViewType data) {
		if (to == victim) {
			tovictim++;
			largest = std::max(largest, data.size());
		}
		if (host == duel.Players[0].Host && to.Address[0] != 192) {
			recorded.emplace_back(data.begin(), data.end());
			return(!hold);
		}
		return(true);
	};
	Check(duel.Wait_For(RouteState::CONNECTED, 10000), "false sender: connected first");
	duel.Run(2000);
	EndpointType const right = duel.Players[1].Route->Remote();

	std::vector<BytesType> const old = recorded;
	duel.Run(500);
	for (BytesType const & packet : old) {
		duel.Net.Inject(target, victim, packet);
	}
	duel.Run(1000);
	Check(!old.empty() && tovictim == 0, "false sender: a repeated packet earns no answer");

	hold = true;
	recorded.clear();
	duel.Run(300);
	hold = false;
	std::vector<BytesType> const fresh = recorded;
	for (BytesType const & packet : fresh) {
		duel.Net.Inject(target, victim, packet);
	}
	duel.Run(5000);
	Check(!fresh.empty() && duel.Players[1].Route->Remote() == right && duel.Both(RouteState::CONNECTED), "false sender: a new packet from a silent address does not move the route");
	Check(tovictim <= 4 && largest < 40, "false sender: the address gets a question or two, and no data");
}


void Test_Hostile_Candidates(void)
{
	NetClass net(71);
	std::map<EndpointType, int> asked;
	SealerClass sealer(1, true);
	SealerClass peer(1, false);
	RandomType const random = [&](std::span<std::uint8_t> bytes) {
		for (std::uint8_t & byte : bytes) {
			byte = static_cast<std::uint8_t>(net.Random(256));
		}
	};
	int delivered = 0;
	RouteProbeClass route(true, sealer, [&](EndpointType const & to, ViewType) {
		asked[to]++;
		return(true);
	}, random, [&](ViewType) {delivered++;});
	EndpointType const good = V4(198, 51, 100, 20, 4000);
	std::vector<CandidateType> const own = {{CandidateKind::PUBLIC, V4(198, 51, 100, 10, GAME_PORT)}};
	std::vector<CandidateType> hostile = {
		{CandidateKind::PUBLIC, V4(127, 0, 0, 1, 4000)},
		{CandidateKind::PUBLIC, V4(224, 0, 0, 1, 4000)},
		{CandidateKind::PUBLIC, V4(255, 255, 255, 255, 4000)},
		{CandidateKind::PUBLIC, V4(192, 168, 1, 1, 4000)},
		{CandidateKind::HOME, V4(192, 168, 1, 1, 4000)},
		{CandidateKind::MAPPED, V4(198, 51, 100, 30, 53)},
		{CandidateKind::IPV6, V6(1, 4000)},
		{CandidateKind::PUBLIC, good}};
	for (int i = 0; i < 40; i++) {
		hostile.push_back({CandidateKind::PUBLIC, V4(198, 51, 100, 40 + i, 4000)});
	}
	route.Set_Candidates(own, hostile, 1000);
	route.Tick(1000);
	Check(asked.size() == 1 && asked.contains(good), "hostile candidates: only a sound one is probed");

	asked.clear();
	BytesType sealed;
	for (int i = 0; i < 50000; i++) {
		BytesType junk(net.Random(i % 10 == 0 ? 2000 : 40));
		random(junk);
		if (junk.size() == 18) {
			junk[0] = 9;
		}
		EndpointType const from = V4(static_cast<int>(net.Random(256)), 1, 2, 3, static_cast<int>(net.Random(65536)));
		if (i % 2 != 0) {
			peer.Seal(junk, sealed);
			junk = sealed;
		}
		route.Receive(from, junk, 1000);
	}
	Check(asked.empty() && route.State() == RouteState::PROBING, "hostile packets: junk earns no answer");

	// The peer itself may claim to be everywhere at once.
	for (std::uint8_t i = 1; i < 200; i++) {
		BytesType const ping = {1, 3, 0, 0, 0, 0, 0, 0, 0, i, 1, 2, 3, 4, 5, 6, 7, 8};
		peer.Seal(ping, sealed);
		route.Receive(V4(203, 0, 113, i, 4000), sealed, 2000);
	}
	asked.clear();
	route.Tick(3000);
	Check(asked.size() == 16, "hostile packets: the number of addresses probed is limited");
	EndpointType const home6 = V6(2, 4000);
	BytesType const ping = {1, 3, 0, 0, 0, 0, 0, 0, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8};
	peer.Seal(ping, sealed);
	route.Receive(home6, sealed, 3000);
	Check(!asked.contains(home6), "nothing is answered over IPv6 when no IPv6 address was offered");
}


void Test_Home_Proof(void)
{
	std::mt19937_64 random(5);
	RandomType const bytes = [&](std::span<std::uint8_t> out) {
		for (std::uint8_t & byte : out) {
			byte = static_cast<std::uint8_t>(random());
		}
	};
	OwnNetworkType own;
	own.Public = V4(198, 51, 100, 9, 5000);
	own.Home = {V4(192, 168, 1, 20, GAME_PORT)};
	auto const tells_home = [&](HomeProofClass const & proof) {
		std::optional<std::vector<CandidateType>> const offer = Offer_Candidates(own, proof);
		return(offer && std::any_of(offer->begin(), offer->end(), [](CandidateType const & candidate) {return(candidate.Kind == CandidateKind::HOME);}));
	};

	for (bool const same : {false, true}) {
		HomeProofClass us(true, bytes);
		HomeProofClass peer(false, bytes);
		us.Commit(own.Public);
		Check(!us.Opening() && !Offer_Candidates(own, us), "home proof: no address is told before the peer has committed itself");
		peer.Commit(V4(198, 51, 100, same ? 9 : 10, 6000));
		us.Take_Commitment(*peer.Commitment());
		peer.Take_Commitment(*us.Commitment());
		Check(us.Opening() && Offer_Candidates(own, us) && !tells_home(us), "home proof: a commitment alone gives no home address");
		us.Take_Opening(*peer.Opening());
		peer.Take_Opening(*us.Opening());
		Check(tells_home(us) == same && peer.Is_Shared(own.Public) == same, "home proof: home addresses exactly when the public one is shared");
		Check(!us.Is_Shared(V4(198, 51, 100, 10, 5000)), "home proof: it does not cover an address that came later");
		own.OnlyPublic = true;
		Check(!tells_home(us), "home proof: a VPN gives no home address");
		own.OnlyPublic = false;
	}

	// The peer hands back what it was given.
	HomeProofClass us(true, bytes);
	us.Commit(own.Public);
	us.Take_Commitment(*us.Commitment());
	us.Take_Opening(*us.Opening());
	Check(!tells_home(us), "home proof: our own commitment proves nothing");

	// The peer sees our address and then commits itself to it.
	HomeProofClass peer(false, bytes);
	peer.Commit(own.Public);
	us.Take_Commitment(*peer.Commitment());
	peer.Take_Commitment(*us.Commitment());
	us.Take_Opening(*peer.Opening());
	Check(!tells_home(us), "home proof: a second commitment does not count");

	HomeProofClass early(true, bytes);
	early.Take_Opening(*peer.Opening());
	early.Commit(own.Public);
	early.Take_Opening(*peer.Opening());
	Check(!early.Is_Shared(own.Public), "home proof: an opening without a commitment does not count");
}


// Whoever really shares our home could still have it searched, a few addresses at a time.
void Test_Home_Targets(void)
{
	std::map<EndpointType, int> asked;
	SealerClass sealer(1, true);
	SealerClass peer(1, false);
	RouteProbeClass route(true, sealer, [&](EndpointType const & to, ViewType) {
		asked[to]++;
		return(true);
	}, [](std::span<std::uint8_t>) {}, [](ViewType) {});
	EndpointType const shared = V4(198, 51, 100, 10, GAME_PORT);
	std::vector<CandidateType> const own = {{CandidateKind::PUBLIC, shared}, {CandidateKind::HOME, V4(192, 168, 1, 20, GAME_PORT)}};
	TimeType now = 1000;
	BytesType sealed;
	for (std::uint8_t i = 1; i < 50; i++, now += 500) {
		std::vector<CandidateType> const theirs = {{CandidateKind::PUBLIC, shared},
			{CandidateKind::HOME, V4(192, 168, 1, 100 + i, 4000)}, {CandidateKind::HOME, V4(10, 0, 0, i, 4000)}};
		route.Set_Candidates(own, theirs, now);
		route.Tick(now);
		peer.Seal(BytesType{1, 1, 0, 0, 0, 0, 0, 0, 0, i, 1, 2, 3, 4, 5, 6, 7, 8}, sealed);
		route.Receive(V4(172, 16, 0, i, 4000), sealed, now);
	}
	std::size_t const home = asked.size() - asked.contains(shared);
	Check(home > 0 && home <= MAX_HOME_TARGETS, "home targets: " + std::to_string(home) + " addresses asked in one session");
}


void Test_Network_Types(void)
{
	EndpointType const seen = V4(198, 51, 100, 10, GAME_PORT);
	EndpointType const server = V4(192, 0, 2, 1, 3478);
	NetworkProbeClass * asking = nullptr;
	NetworkProbeClass probe([&](EndpointType const & to, ViewType request) {
		return(asking->Receive(to, Make_Stun_Reply(request, seen)));
	}, [](std::span<std::uint8_t>) {}, std::vector{server, V4(192, 0, 2, 2, 3478)});
	asking = &probe;
	probe.Start(1000);
	Check(probe.Result() == NetworkType::NORMAL, "network type: behind a router");
	probe.Set_Adapters(std::vector{seen});
	Check(probe.Result() == NetworkType::OWN_ADDRESS, "network type: an address of its own is not yet open");
	probe.Set_Mapped(V4(100, 64, 0, 1, 5000));
	Check(probe.Result() == NetworkType::OWN_ADDRESS, "network type: a port opened behind a second router does not count");
	probe.Set_Adapters({});
	probe.Set_Mapped(V4(198, 51, 100, 10, 5000));
	Check(probe.Result() == NetworkType::OPEN, "network type: a port opened on the router");
}


// A player switches a VPN on in the middle of a match.
void Test_Withdrawn_Address(void)
{
	DuelClass duel(81, Net_Type("v6"), Net_Type("v6+fw"));
	Check(duel.Wait_For(RouteState::CONNECTED, 10000) && duel.Players[0].Route->Kind() == CandidateKind::IPV6, "withdrawn address: connected over IPv6 first");
	PlayerType & player = duel.Players[0];
	std::vector<CandidateType> const own = {{CandidateKind::PUBLIC, player.Own.Public}};
	player.Route->Set_Candidates(own, *player.Theirs.Offer, duel.Net.Now);
	bool leak = false;
	duel.Net.Watch = [&](int host, EndpointType const & to, ViewType) {
		leak |= host == player.Host && to.IsV6;
		return(true);
	};
	Check(player.Route->State() == RouteState::LOST, "withdrawn address: the route is given up at once");
	player.Route->Tick(duel.Net.Now);
	Check(!player.Route->Send_Data(BytesType(10)) && !leak, "withdrawn address: nothing more is sent from it");
}


void Test_Repeatable(void)
{
	std::uint64_t traces[3];
	for (int i = 0; i < 3; i++) {
		DuelClass duel(i == 2 ? 92 : 91, Net_Type("any/port"), Net_Type("addr/addr"));
		duel.Run(10000);
		traces[i] = duel.Net.Trace;
	}
	Check(traces[0] == traces[1] && traces[0] != traces[2], "one seed, one run");
}

}	// namespace


int main(int argc, char ** argv)
{
	if (argc == 4 && std::strcmp(argv[1], "--search") == 0) {
		Test_Strict_Search(std::strtoull(argv[2], nullptr, 10), std::strtoull(argv[3], nullptr, 10));
		return(Failures == 0 ? 0 : 1);
	}
	Test_Stun();
	Test_Port_Map();
	Test_Probe_Servers();
	Test_Matrix(argc > 1 && std::strcmp(argv[1], "--table") == 0);
	Test_Shared_Address();
	Test_Slow_Players();
	Test_Better_Path_Later();
	Test_Lost_Answers();
	Test_Strict_Search(300, 800);
	Test_Strict_Pair();
	Test_Losses();
	Test_Dead_Route();
	Test_Moving_Router();
	Test_False_Sender();
	Test_Hostile_Candidates();
	Test_Home_Proof();
	Test_Home_Targets();
	Test_Network_Types();
	Test_Withdrawn_Address();
	Test_Repeatable();
	std::printf("%s\n", Failures == 0 ? "all checks passed" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
