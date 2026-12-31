/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The steps follow tools/p2pcheck/p2pcheck.cpp, which proves them between two real machines: the
// guest's first note carries both handshakes' opening messages, the host's answer the rest and a
// fresh tag for the pair, and from then on sealed status notes carry each end's network, address
// commitment and candidates until the route stands. What the check measures afterwards is left out;
// the link is kept instead, for the match.
//
// No address is ever written to the log or handed to the screen.

#include "p2plink.h"

#include "p2pinvite.h"
#include "p2pnostr.h"
#include "p2pportclient.h"
#include "p2proute.h"
#include "p2pseal.h"
#include "p2pservers.h"
#include "p2pstun.h"
#include "p2pwebsocket.h"
#include "sockethandover.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <mswsock.h>
#include <windows.h>
#include <bcrypt.h>
// windows.h defines STRICT, which is also a name of NetworkType.
#undef STRICT

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <utility>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")

namespace P2P {

namespace {

TimeType const POST_INTERVAL = 1000;
TimeType const FIRST_PAUSE = 2000;
TimeType const LONGEST_PAUSE = 10000;
TimeType const OVERLAP_TIME = 7000;			// Both ends must have searched at the same time for this long.
TimeType const ASK_TIME = 180000;			// How long a guest asks a silent host.
TimeType const SEARCH_TIME = 90000;			// How long both ends look for a route once they have met.
TimeType const LOST_TIME = 30000;			// How long a broken route may take to come back.
TimeType const CHECK_TIME = 20000;			// The connection check gives up on what has not answered by then.
int const MAX_ANSWERS = 8;					// To the guest's first note, which anyone can post again.
std::size_t const DATAGRAM_MAX = 2048;
int const READS_PER_TICK = 64;

char const * const ADDRESS_SERVERS[] = {"stun.cloudflare.com:3478", "stun.l.google.com:19302"};

bool Random_Bytes(std::span<std::uint8_t> bytes)
{
	if (bytes.empty()) {
		return(true);
	}
	if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
		std::fill(bytes.begin(), bytes.end(), std::uint8_t(0));
		return(false);
	}
	return(true);
}


LinkNetwork To_Link(NetworkType type)
{
	switch (type) {
		case NetworkType::OPEN:			return(LinkNetwork::OPEN);
		case NetworkType::OWN_ADDRESS:	return(LinkNetwork::OWN_ADDRESS);
		case NetworkType::NORMAL:		return(LinkNetwork::NORMAL);
		case NetworkType::STRICT:		return(LinkNetwork::NAT_STRICT);
		case NetworkType::BLOCKED:		return(LinkNetwork::BLOCKED);
		case NetworkType::UNKNOWN:		break;
	}
	return(LinkNetwork::UNKNOWN);
}


LinkRoute To_Link(CandidateKind kind)
{
	switch (kind) {
		case CandidateKind::IPV6:	return(LinkRoute::IPV6);
		case CandidateKind::HOME:	return(LinkRoute::HOME);
		case CandidateKind::MAPPED:	return(LinkRoute::MAPPED);
		case CandidateKind::PUBLIC:	break;
	}
	return(LinkRoute::PUBLIC);
}


/*
 * Sockets.
 */

EndpointType From_Sockaddr(sockaddr_storage const & from)
{
	EndpointType endpoint;
	if (from.ss_family == AF_INET6) {
		sockaddr_in6 const & v6 = reinterpret_cast<sockaddr_in6 const &>(from);
		endpoint.IsV6 = true;
		std::memcpy(endpoint.Address.data(), &v6.sin6_addr, 16);
		endpoint.Port = ntohs(v6.sin6_port);
	} else {
		sockaddr_in const & v4 = reinterpret_cast<sockaddr_in const &>(from);
		std::memcpy(endpoint.Address.data(), &v4.sin_addr, 4);
		endpoint.Port = ntohs(v4.sin_port);
	}
	return(endpoint);
}


int To_Sockaddr(EndpointType const & endpoint, sockaddr_storage & to)
{
	to = {};
	if (endpoint.IsV6) {
		sockaddr_in6 & v6 = reinterpret_cast<sockaddr_in6 &>(to);
		v6.sin6_family = AF_INET6;
		std::memcpy(&v6.sin6_addr, endpoint.Address.data(), 16);
		v6.sin6_port = htons(endpoint.Port);
		return(sizeof(v6));
	}
	sockaddr_in & v4 = reinterpret_cast<sockaddr_in &>(to);
	v4.sin_family = AF_INET;
	std::memcpy(&v4.sin_addr, endpoint.Address.data(), 4);
	v4.sin_port = htons(endpoint.Port);
	return(sizeof(v4));
}


// Port zero of the endpoint leaves the choice to Windows. The result holds the port, not the address.
SOCKET Open_Socket(EndpointType bind_to, std::uint16_t & port)
{
	SOCKET const handle = socket(bind_to.IsV6 ? AF_INET6 : AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (handle == INVALID_SOCKET) {
		return(handle);
	}
	DWORD const on = 1;
	if (bind_to.IsV6) {
		setsockopt(handle, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<char const *>(&on), sizeof(on));
	}

	// Otherwise one unreachable peer makes the next read fail.
	BOOL report = FALSE;
	DWORD size = 0;
	WSAIoctl(handle, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &size, nullptr, nullptr);

	u_long nonblocking = 1;
	sockaddr_storage address;
	int length = To_Sockaddr(bind_to, address);
	if (ioctlsocket(handle, FIONBIO, &nonblocking) != 0
		|| bind(handle, reinterpret_cast<sockaddr *>(&address), length) != 0
		|| getsockname(handle, reinterpret_cast<sockaddr *>(&address), &length) != 0) {
		closesocket(handle);
		return(INVALID_SOCKET);
	}
	port = From_Sockaddr(address).Port;
	return(handle);
}


struct AdapterType
{
	EndpointType Address;
	NET_IFINDEX Index = 0;
	bool IsTunnel = false;
};


// The adapter that carries internet traffic. Connecting a datagram socket sends nothing.
std::optional<AdapterType> Internet_Adapter(bool v6)
{
	sockaddr_storage target{};
	int length;
	if (v6) {
		sockaddr_in6 & to = reinterpret_cast<sockaddr_in6 &>(target);
		to.sin6_family = AF_INET6;
		to.sin6_port = htons(443);
		inet_pton(AF_INET6, "2606:4700:4700::1111", &to.sin6_addr);
		length = sizeof(to);
	} else {
		sockaddr_in & to = reinterpret_cast<sockaddr_in &>(target);
		to.sin_family = AF_INET;
		to.sin_port = htons(443);
		inet_pton(AF_INET, "1.1.1.1", &to.sin_addr);
		length = sizeof(to);
	}

	AdapterType adapter;
	MIB_IF_ROW2 row{};
	DWORD index = 0;
	if (GetBestInterfaceEx(reinterpret_cast<sockaddr *>(&target), &index) != NO_ERROR) {
		return(std::nullopt);
	}
	adapter.Index = index;
	row.InterfaceIndex = index;
	if (GetIfEntry2(&row) == NO_ERROR) {
		adapter.IsTunnel = row.Type == IF_TYPE_PPP || row.Type == IF_TYPE_TUNNEL || row.Type == IF_TYPE_PROP_VIRTUAL;
	}

	SOCKET const handle = socket(target.ss_family, SOCK_DGRAM, IPPROTO_UDP);
	if (handle == INVALID_SOCKET) {
		return(std::nullopt);
	}
	sockaddr_storage own{};
	int own_length = sizeof(own);
	bool const known = connect(handle, reinterpret_cast<sockaddr *>(&target), length) == 0
		&& getsockname(handle, reinterpret_cast<sockaddr *>(&own), &own_length) == 0;
	closesocket(handle);
	adapter.Address = From_Sockaddr(own);
	return(known ? std::optional(adapter) : std::nullopt);
}


// Looks the two address servers up. This asks the name servers once, when a link or check begins.
std::vector<EndpointType> Find_Address_Servers(void)
{
	std::vector<EndpointType> found;
	for (char const * const entry : ADDRESS_SERVERS) {
		std::string const server = entry;
		std::size_t const colon = server.rfind(':');
		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		hints.ai_flags = AI_NUMERICSERV;
		addrinfo * list = nullptr;
		if (getaddrinfo(server.substr(0, colon).c_str(), server.substr(colon + 1).c_str(), &hints, &list) == 0) {
			if (list != nullptr && list->ai_addr != nullptr && list->ai_addrlen <= sizeof(sockaddr_storage)) {
				sockaddr_storage address{};
				std::memcpy(&address, list->ai_addr, list->ai_addrlen);
				found.push_back(From_Sockaddr(address));
			}
			freeaddrinfo(list);
		}
	}
	return(found);
}


// The sockets of a link, its own network as far as Windows knows it, and the router's opened port.
class SocketsClass
{
	public:
		SocketsClass(void)
		{
			WSADATA data;
			IsStarted = WSAStartup(MAKEWORD(2, 2), &data) == 0;
		}

		~SocketsClass(void)
		{
			Close();
			if (IsStarted) {
				WSACleanup();
			}
		}

		SocketsClass(SocketsClass const &) = delete;
		SocketsClass & operator = (SocketsClass const &) = delete;

		bool Open(bool map_port)
		{
			if (!IsStarted) {
				return(false);
			}
			std::optional<AdapterType> const v4 = Internet_Adapter(false);
			std::optional<AdapterType> const v6 = Internet_Adapter(true);
			if (!v4 && !v6) {
				return(false);
			}

			std::uint16_t port = 0;
			V4 = Open_Socket(EndpointType{}, port);
			if (V4 == INVALID_SOCKET) {
				return(false);
			}
			Port = port;

			EndpointType home;
			if (v4) {
				home = v4->Address;
			}
			Network.OnlyPublic = (v4 && v4->IsTunnel) || (v6 && v6->IsTunnel) || (v4 && v6 && v4->Index != v6->Index);
			if (v6 && !Network.OnlyPublic) {
				EndpointType any;
				any.IsV6 = true;
				Network.IPv6 = v6->Address;
				V6 = Open_Socket(any, Network.IPv6.Port);
				if (V6 == INVALID_SOCKET) {
					Network.IPv6 = {};
				}
			}
			if (home.Address[0] != 0) {
				home.Port = port;
				Network.Home = {home};
			}
			if (v4) {
				AddressServers = Find_Address_Servers();
			}
			if (map_port && !Network.OnlyPublic) {
				Mapper = Make_Port_Mapper();
				if (Mapper) {
					Mapper->Open(port, Clock_Now());
				}
			}
			return(true);
		}

		void Close(bool keep_mapper = false)
		{
			if (!keep_mapper) {
				Mapper.reset();
			}
			for (SOCKET * const handle : {&V4, &V6}) {
				if (*handle != INVALID_SOCKET) {
					closesocket(*handle);
					*handle = INVALID_SOCKET;
				}
			}
		}

		bool Send(EndpointType const & to, ViewType datagram)
		{
			SOCKET const handle = to.IsV6 ? V6 : V4;
			sockaddr_storage address;
			int const length = To_Sockaddr(to, address);
			return(handle != INVALID_SOCKET && sendto(handle, reinterpret_cast<char const *>(datagram.data()), static_cast<int>(datagram.size()), 0,
				reinterpret_cast<sockaddr *>(&address), length) != SOCKET_ERROR);
		}

		// Hands every waiting datagram to take, a bounded number per socket.
		template<typename TakeType>
		void Receive(TakeType && take)
		{
			std::array<std::uint8_t, DATAGRAM_MAX> buffer;
			for (SOCKET const handle : {V4, V6}) {
				for (int count = 0; handle != INVALID_SOCKET && count < READS_PER_TICK; count++) {
					EndpointType from;
					std::size_t size = 0;
					if (!Receive_Datagram(handle, from, buffer, size)) {
						break;
					}
					take(from, ViewType(buffer).first(size));
				}
			}
		}

		// True when the router's answer changed what strangers reach.
		bool Tick_Port(TimeType now)
		{
			if (!Mapper) {
				return(false);
			}
			Mapper->Tick(now);
			if (Mapper->External() == Network.Mapped) {
				return(false);
			}
			Network.Mapped = Mapper->External();
			return(true);
		}

		bool IsStarted = false;
		SOCKET V4 = INVALID_SOCKET;
		SOCKET V6 = INVALID_SOCKET;
		std::uint16_t Port = 0;
		OwnNetworkType Network;
		std::vector<EndpointType> AddressServers;
		std::unique_ptr<PortMapperInterface> Mapper;
};


/*
 * What the two ends tell each other in sealed notes. Each note holds everything, so a lost one does
 * no harm once a later one arrives.
 */

struct StatusType
{
	std::uint32_t Revision = 0;
	std::uint32_t Seen = 0;			// The newest revision of the other end.
	bool WantsAnswer = false;
	bool IsOffered = false;			// Network and Offer are known.
	NetworkType Network = NetworkType::UNKNOWN;
	std::optional<KeyType> Commitment;
	std::optional<KeyType> Opening;
	std::vector<CandidateType> Offer;
};

std::uint8_t const STATUS_VERSION = 1;
std::size_t const STATUS_SIZE = 76;
std::size_t const CANDIDATE_SIZE = 19;
std::uint8_t const V6_FLAG = 0x80;


BytesType Write_Status(StatusType const & status)
{
	BytesType out;
	out.push_back(STATUS_VERSION);
	for (std::uint32_t const number : {status.Revision, status.Seen}) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			out.push_back(static_cast<std::uint8_t>(number >> shift));
		}
	}
	out.push_back(static_cast<std::uint8_t>((status.WantsAnswer ? 1 : 0) | (status.IsOffered ? 2 : 0)
		| (status.Commitment ? 4 : 0) | (status.Opening ? 8 : 0)));
	out.push_back(static_cast<std::uint8_t>(status.Network));
	out.push_back(static_cast<std::uint8_t>(status.Offer.size()));
	for (std::optional<KeyType> const & key : {status.Commitment, status.Opening}) {
		KeyType const bytes = key.value_or(KeyType{});
		out.insert(out.end(), bytes.begin(), bytes.end());
	}
	for (CandidateType const & candidate : status.Offer) {
		EndpointType const & endpoint = candidate.Endpoint;
		out.push_back(static_cast<std::uint8_t>(static_cast<std::uint8_t>(candidate.Kind) | (endpoint.IsV6 ? V6_FLAG : 0)));
		out.insert(out.end(), endpoint.Address.begin(), endpoint.Address.end());
		out.push_back(static_cast<std::uint8_t>(endpoint.Port >> 8));
		out.push_back(static_cast<std::uint8_t>(endpoint.Port));
	}
	return(out);
}


std::optional<StatusType> Read_Status(ViewType data)
{
	if (data.size() < STATUS_SIZE || data[0] != STATUS_VERSION || data[10] > static_cast<std::uint8_t>(NetworkType::BLOCKED)
		|| data[11] > MAX_CANDIDATES || data.size() != STATUS_SIZE + data[11] * CANDIDATE_SIZE) {
		return(std::nullopt);
	}
	StatusType status;
	std::size_t at = 1;
	for (std::uint32_t * const number : {&status.Revision, &status.Seen}) {
		*number = 0;
		for (int i = 0; i < 4; i++) {
			*number = *number << 8 | data[at++];
		}
	}
	status.WantsAnswer = (data[9] & 1) != 0;
	status.IsOffered = (data[9] & 2) != 0;
	status.Network = static_cast<NetworkType>(data[10]);
	if ((data[9] & 4) != 0) {
		std::copy_n(data.begin() + 12, 32, status.Commitment.emplace().begin());
	}
	if ((data[9] & 8) != 0) {
		std::copy_n(data.begin() + 44, 32, status.Opening.emplace().begin());
	}
	for (at = STATUS_SIZE; at < data.size(); at += CANDIDATE_SIZE) {
		CandidateType candidate;
		std::uint8_t const kind = data[at] & ~V6_FLAG;
		if (kind > static_cast<std::uint8_t>(CandidateKind::PUBLIC)) {
			return(std::nullopt);
		}
		candidate.Kind = static_cast<CandidateKind>(kind);
		candidate.Endpoint.IsV6 = (data[at] & V6_FLAG) != 0;
		std::copy_n(data.begin() + at + 1, 16, candidate.Endpoint.Address.begin());
		candidate.Endpoint.Port = static_cast<std::uint16_t>(data[at + 17] << 8 | data[at + 18]);
		status.Offer.push_back(candidate);
	}
	return(status);
}


class SealerClass : public SealerInterface
{
	public:
		SealedLinkClass Link;

		bool Seal(ViewType plain, BytesType & out) override {return(Link.Seal(plain, out));}
		bool Open(ViewType datagram, BytesType & out) override {return(Link.Open(datagram, out));}
};


// What both ends agree on before any message counts.
BytesType Make_Prologue(char const * what, InviteType const & invite)
{
	BytesType prologue(what, what + std::strlen(what));
	for (std::uint32_t const number : {invite.Build, invite.Rules}) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			prologue.push_back(static_cast<std::uint8_t>(number >> shift));
		}
	}
	return(prologue);
}


std::vector<NoteServerType> Servers_Of(InviteType const & invite)
{
	std::vector<NoteServerType> servers;
	for (NoteServerType const & server : Note_Server_List()) {
		if (std::find(invite.ServerIds.begin(), invite.ServerIds.end(), server.Id) != invite.ServerIds.end()) {
			servers.push_back(server);
		}
	}
	return(servers);
}


void Count_Servers(NoteCarrierClass const & carrier, int & working, int & failed)
{
	working = 0;
	failed = 0;
	for (NoteServerReportType const & server : carrier.Report()) {
		(server.IsWorking ? working : failed)++;
	}
}

}	// namespace


/*
 * Text for the screens.
 */

char const * Link_Network_Name(LinkNetwork network)
{
	switch (network) {
		case LinkNetwork::OPEN:			return("OPEN");
		case LinkNetwork::OWN_ADDRESS:	return("PUBLIC ADDRESS");
		case LinkNetwork::NORMAL:		return("NORMAL NAT");
		case LinkNetwork::NAT_STRICT:	return("STRICT NAT");
		case LinkNetwork::BLOCKED:		return("BLOCKED");
		case LinkNetwork::UNKNOWN:		break;
	}
	return("UNKNOWN");
}


char const * Link_Route_Name(LinkRoute route)
{
	switch (route) {
		case LinkRoute::IPV6:	return("IPv6");
		case LinkRoute::HOME:	return("SAME HOME NETWORK");
		case LinkRoute::MAPPED:	return("OPENED ROUTER PORT");
		case LinkRoute::PUBLIC:	return("PUBLIC ADDRESS");
		case LinkRoute::NONE:	break;
	}
	return("NONE");
}


char const * Link_Error_Text(LinkError error)
{
	switch (error) {
		case LinkError::NO_RANDOM:		return("Windows gave no random numbers for the keys.");
		case LinkError::NO_SOCKET:		return("No network port is available. Check your connection and firewall, then try again.");
		case LinkError::NO_NOTE_SERVER:	return("None of the public note servers can be reached from here.");
		case LinkError::BAD_INVITE:		return("That is not an invite code. Copy the whole code your friend sent.");
		case LinkError::OTHER_VERSION:	return("The invite is for another game version or other rules. Both of you need the same.");
		case LinkError::NO_ANSWER:		return("Your friend's game did not answer. Is their PEER-TO-PEER screen still open?");
		case LinkError::NO_ROUTE:		return("No direct route was found between your two networks.");
		case LinkError::LINK_LOST:		return("The direct link was lost.");
		case LinkError::HAND_OVER:		return("The match could not take over the link.");
		case LinkError::NONE:			break;
	}
	return("");
}


bool Link_Network_Hopeful(LinkNetwork own, LinkNetwork peer)
{
	if (own == LinkNetwork::BLOCKED || peer == LinkNetwork::BLOCKED) {
		return(false);
	}
	return(!(own == LinkNetwork::NAT_STRICT && peer == LinkNetwork::NAT_STRICT));
}


/*
 * The link.
 */

struct DirectLinkClass::ImplType
{
	explicit ImplType(LinkSetupType const & setup) :
		Setup(setup),
		Keys(Make_Key_Pair(Random))
	{
	}

	bool Begin(void);
	void Make_Handshakes(void);
	void Take_Note(NoteType const & note);
	void Take_Request(ViewType note);
	void Take_Answer(ViewType note);
	void Take_Status(ViewType note);
	void Met(TimeType now);
	void Start_Route(TimeType now);
	void Tick_Route(TimeType now);
	void Tick_Status(TimeType now);
	void Tick_Hand_Over(TimeType now);
	void Change(void);
	void Renew(TimeType now);
	bool Is_Hopeless(TimeType now);
	void Set_Phase(LinkPhase phase, TimeType now);
	void Fail(LinkError why, TimeType now);
	BytesType Snapshot(void);

	LinkSetupType Setup;
	LinkStatusType State;
	TimeType PhaseStart = 0;
	TimeType NextCount = 0;

	bool RandomFailed = false;
	RandomType Random = [this](std::span<std::uint8_t> bytes) {
		if (!Random_Bytes(bytes)) {
			RandomFailed = true;
		}
	};
	KeyPairType Keys;
	InviteType Invite;
	std::string RoomTag;
	std::string PairTag;
	std::unique_ptr<NoteCarrierClass> Carrier;

	std::optional<HandshakeClass> NoteShake;
	std::optional<HandshakeClass> RouteShake;
	BytesType Request;
	BytesType Answer;
	bool AnswerWanted = false;
	int Answers = 0;
	TimeType NextAnswer = 0;
	TimeType AnswerPause = FIRST_PAUSE;
	SealedLinkClass NoteLink;
	SealerClass RouteLink;
	std::array<std::uint8_t, 16> KeepToken{};

	SocketsClass Sockets;
	std::optional<NetworkProbeClass> Probe;
	std::optional<RouteProbeClass> Route;
	std::optional<HomeProofClass> Proof;

	StatusType Own;
	StatusType Peer;
	bool PeerWaits = false;
	TimeType LastPost = 0;
	TimeType NextPost = 0;
	TimeType Pause = FIRST_PAUSE;
	std::uint32_t OfferRevision = 0;
	TimeType OfferKnown = 0;			// When the peer said that it has our newest offer.

	bool WasConnected = false;
	TimeType LostSince = 0;

	EndpointType HandoverRemote;
	std::unique_ptr<SocketGiverClass> Giver;
};


void DirectLinkClass::ImplType::Set_Phase(LinkPhase phase, TimeType now)
{
	if (State.Phase != phase) {
		State.Phase = phase;
		PhaseStart = now;
		State.PhaseSeconds = 0;
	}
}


void DirectLinkClass::ImplType::Fail(LinkError why, TimeType now)
{
	State.Error = why;
	Set_Phase(LinkPhase::FAILED, now);
	State.Route = LinkRoute::NONE;

	// Nothing more is sent: the route, the notes and the sockets go. A socket the match took is no
	// longer among them.
	Route.reset();
	Probe.reset();
	Carrier.reset();
	Giver.reset();
	Sockets.Close(false);
}


// Opens the sockets and the note carrier, and starts the address check at once so the screen can
// show the kind of network while the friend is awaited.
bool DirectLinkClass::ImplType::Begin(void)
{
	TimeType const now = Clock_Now();
	if (RandomFailed) {
		Fail(LinkError::NO_RANDOM, now);
		return(false);
	}
	if (!Sockets.Open(Setup.MapPort)) {
		Fail(LinkError::NO_SOCKET, now);
		return(false);
	}
	State.HasIPv6 = Sockets.V6 != INVALID_SOCKET;
	RoomTag = Room_Tag(Invite.Secret);
	Carrier = std::make_unique<NoteCarrierClass>(Open_Web_Socket, Random, Room_Kind(Invite.Secret), [this](NoteType const & note) {Take_Note(note);});
	Proof.emplace(State.IsHost, Random);
	Make_Handshakes();
	Carrier->Listen({RoomTag});

	SendType const send = [this](EndpointType const & to, ViewType datagram) {return(Sockets.Send(to, datagram));};
	Probe.emplace(send, Random, Sockets.AddressServers, NetworkProbeClass::REFRESH_TIME);
	Probe->Set_Adapters(Sockets.Network.Home);
	Probe->Set_Mapped(Sockets.Network.Mapped);
	Probe->Start(now);
	return(true);
}


void DirectLinkClass::ImplType::Make_Handshakes(void)
{
	HandshakeSetupType setup;
	setup.Initiator = !State.IsHost;
	setup.OwnSecret = Keys.Secret;
	setup.RemotePublic = Invite.HostKey;
	setup.SharedSecret = Room_Shared_Secret(Invite.Secret);
	setup.Prologue = Make_Prologue("OpenTS link notes", Invite);
	NoteShake.emplace(setup, Random);
	setup.Prologue = Make_Prologue("OpenTS link route", Invite);
	RouteShake.emplace(setup, Random);
}


void DirectLinkClass::ImplType::Take_Note(NoteType const & note)
{
	if (NoteLink.Is_Open()) {
		if (note.Tag == PairTag) {
			Take_Status(note.Bytes);
		} else if (State.IsHost && note.Bytes == Request && Answers < MAX_ANSWERS && Clock_Now() >= NextAnswer) {
			AnswerWanted = true;
		}
	} else if (State.IsHost) {
		Take_Request(note.Bytes);
	} else {
		Take_Answer(note.Bytes);
	}
}


void DirectLinkClass::ImplType::Take_Request(ViewType note)
{
	std::optional<BytesType> const opened = NoteShake->Read(note);
	if (!opened) {
		return;
	}
	std::optional<BytesType> const inner = Unpad_Note(*opened);
	std::optional<BytesType> const reply = inner && RouteShake->Read(*inner) ? RouteShake->Write({}) : std::nullopt;
	if (!reply) {
		Make_Handshakes();
		return;
	}

	// The invite does not reveal this tag, so nobody else who holds it can crowd the place.
	KeyType tag;
	Random(tag);
	PairTag = Hex_Encode(tag);
	BytesType plain(tag.begin(), tag.end());
	plain.insert(plain.end(), reply->begin(), reply->end());
	std::optional<BytesType> const answer = NoteShake->Write(Pad_Note(plain, HandshakeClass::OVERHEAD));
	if (answer && RouteShake->Split(RouteLink.Link) && NoteShake->Split(NoteLink)) {
		Request.assign(note.begin(), note.end());
		Answer = *answer;
		AnswerWanted = true;
		Carrier->Listen({RoomTag, PairTag});
		Met(Clock_Now());
	}
}


void DirectLinkClass::ImplType::Take_Answer(ViewType note)
{
	std::optional<BytesType> const opened = NoteShake->Read(note);
	std::optional<BytesType> const plain = opened ? Unpad_Note(*opened) : std::nullopt;
	if (!plain || plain->size() < KeyType{}.size()) {
		return;
	}
	ViewType const view = *plain;
	if (RouteShake->Read(view.subspan(KeyType{}.size())) && RouteShake->Split(RouteLink.Link) && NoteShake->Split(NoteLink)) {
		PairTag = Hex_Encode(view.first(KeyType{}.size()));
		Carrier->Listen({PairTag});
		Met(Clock_Now());
	}
}


// Both handshakes are done: the friend is there.
void DirectLinkClass::ImplType::Met(TimeType now)
{
	// Both ends hold the same handshake hash. It is no secret, and neither is this token: it only
	// lets the match that takes the link over answer the friend's keep-alive questions.
	KeyType const token = Derive_Key(RouteShake->Hash(), "OpenTS link keep alive");
	std::copy_n(token.begin(), KeepToken.size(), KeepToken.begin());

	State.PeerJoined = true;
	Start_Route(now);
	Set_Phase(LinkPhase::SEARCHING, now);
}


void DirectLinkClass::ImplType::Start_Route(TimeType now)
{
	SendType const send = [this](EndpointType const & to, ViewType datagram) {return(Sockets.Send(to, datagram));};
	NextPost = 0;
	Pause = FIRST_PAUSE;
	Route.emplace(State.IsHost, RouteLink, send, Random, [](ViewType) {});
	if (!Probe) {
		Probe.emplace(send, Random, Sockets.AddressServers, NetworkProbeClass::REFRESH_TIME);
		Probe->Set_Adapters(Sockets.Network.Home);
		Probe->Set_Mapped(Sockets.Network.Mapped);
		Probe->Start(now);
	}
}


void DirectLinkClass::ImplType::Take_Status(ViewType note)
{
	BytesType opened;
	if (!NoteLink.Open(note, opened)) {
		return;
	}
	std::optional<BytesType> const plain = Unpad_Note(opened);
	std::optional<StatusType> status = plain ? Read_Status(*plain) : std::nullopt;
	if (!status) {
		return;
	}

	// The guest has our answer, so nothing in the room's public place concerns us any more.
	Carrier->Listen({PairTag});
	AnswerWanted = false;
	PeerWaits |= status->WantsAnswer;
	status->Seen = std::max(status->Seen, Peer.Seen);
	if (OfferKnown == 0 && Own.IsOffered && status->Seen >= OfferRevision) {
		OfferKnown = Clock_Now();
	}
	if (status->Revision <= Own.Seen) {
		Peer.Seen = status->Seen;
		return;
	}
	bool const renewed = status->Commitment != Peer.Commitment || status->Opening != Peer.Opening
		|| (status->IsOffered && (!Peer.IsOffered || status->Offer != Peer.Offer));
	if (status->Commitment) {
		Proof->Take_Commitment(*status->Commitment);
	}
	if (status->Opening) {
		Proof->Take_Opening(*status->Opening);
	}
	Peer = std::move(*status);
	Own.Seen = Peer.Revision;
	State.PeerNetwork = To_Link(Peer.Network);
	if (renewed && Route) {
		Renew(Clock_Now());
	}
}


void DirectLinkClass::ImplType::Change(void)
{
	Own.Revision++;
	NextPost = 0;
	Pause = FIRST_PAUSE;
}


void DirectLinkClass::ImplType::Renew(TimeType now)
{
	std::optional<std::vector<CandidateType>> offer = Offer_Candidates(Sockets.Network, *Proof);
	if (!offer) {
		return;
	}
	if (!Own.IsOffered || *offer != Own.Offer) {
		Own.IsOffered = true;
		Own.Opening = Proof->Opening();
		Own.Offer = std::move(*offer);
		Change();
		OfferRevision = Own.Revision;
		OfferKnown = 0;
	}
	if (Peer.IsOffered) {
		Route->Set_Candidates(Own.Offer, Peer.Offer, now);
	}
}


bool DirectLinkClass::ImplType::Is_Hopeless(TimeType now)
{
	if (Own.IsOffered && Peer.IsOffered && (Own.Offer.empty() || Peer.Offer.empty())) {
		return(true);
	}
	if (Route->State() != RouteState::FAILED || OfferKnown == 0) {
		return(false);
	}
	if (now >= OfferKnown + OVERLAP_TIME) {
		return(true);
	}

	// Our offer was slow to arrive, so the peer has only just begun.
	Renew(now);
	return(false);
}


void DirectLinkClass::ImplType::Tick_Route(TimeType now)
{
	// While the match takes the link over, the phase stays HANDING_OVER whatever the route does.
	bool const handing = Giver != nullptr;
	bool const connected = Route->State() == RouteState::CONNECTED;
	if (WasConnected && !connected) {
		State.Breaks++;
		LostSince = now;
		Probe->Start(now);
		if (!handing) {
			Set_Phase(LinkPhase::LOST, now);
		}
	}
	WasConnected = connected;

	if (connected) {
		LostSince = 0;
		State.Route = To_Link(Route->Kind());
		State.RoundTrip = static_cast<std::uint32_t>(std::min<TimeType>(Route->Round_Trip(), 0xFFFFFFFFu));
		if (!handing) {
			Set_Phase(LinkPhase::CONNECTED, now);
		}
		return;
	}
	State.Route = LinkRoute::NONE;
	if (Probe->Is_Done()) {
		if (!Probe->Public().Is_Set() && Sockets.Network.Public.Is_Set()) {
			Probe->Start(now);
		} else if (!Own.Commitment || Sockets.Network.Public != Probe->Public()) {
			Sockets.Network.Public = Probe->Public();
			Own.Network = Probe->Result();
			if (!Own.Commitment) {
				Proof->Commit(Sockets.Network.Public);
				Own.Commitment = Proof->Commitment();
				Change();
			}
			Renew(now);
		}
	}
	if (State.Phase == LinkPhase::LOST && now >= LostSince + LOST_TIME) {
		Fail(LinkError::LINK_LOST, now);
	} else if (State.Phase == LinkPhase::SEARCHING && (now >= PhaseStart + SEARCH_TIME || Is_Hopeless(now))) {
		Fail(LinkError::NO_ROUTE, now);
	}
}


void DirectLinkClass::ImplType::Tick_Status(TimeType now)
{
	Own.WantsAnswer = Peer.Seen < Own.Revision;
	if (now < LastPost + POST_INTERVAL) {
		return;
	}

	// Only the first answer goes before a status: strangers can ask for the others.
	bool const due = PeerWaits || (Own.WantsAnswer && now >= NextPost);
	if (AnswerWanted && (Answers == 0 || !due)) {
		AnswerWanted = false;
		Answers++;
		NextAnswer = now + AnswerPause;
		AnswerPause = std::min(AnswerPause * 3 / 2, LONGEST_PAUSE);
		LastPost = now;
		Carrier->Post(RoomTag, Answer);
	} else if (due) {
		BytesType sealed;
		if (NoteLink.Seal(Pad_Note(Write_Status(Own), SealedLinkClass::OVERHEAD), sealed) && Carrier->Post(PairTag, sealed)) {
			PeerWaits = false;
			LastPost = now;
			NextPost = now + Pause;
			Pause = std::min(Pause * 3 / 2, LONGEST_PAUSE);
		}
	}
}


BytesType DirectLinkClass::ImplType::Snapshot(void)
{
	KeepAliveClass::PeerType peer;
	peer.Endpoint = HandoverRemote;
	peer.Token = KeepToken;
	return(KeepAliveClass::Pack({peer}));
}


void DirectLinkClass::ImplType::Tick_Hand_Over(TimeType now)
{
	SOCKET & handle = HandoverRemote.IsV6 ? Sockets.V6 : Sockets.V4;
	SocketType socket = static_cast<SocketType>(handle);
	SocketGiverClass::StateType const result = Giver->Poll(socket, [this]() {return(Snapshot());});
	handle = static_cast<SOCKET>(socket);
	if (result == SocketGiverClass::StateType::DONE) {
		// The match drives the link now, with the same keys: nothing here may seal or send again.
		Route.reset();
		Probe.reset();
		Carrier.reset();
		Sockets.Close(true);
		State.Route = LinkRoute::NONE;
		Set_Phase(LinkPhase::HANDED_OVER, now);
	} else if (result == SocketGiverClass::StateType::FAILED) {
		if (Giver->Was_Offered()) {
			Fail(LinkError::HAND_OVER, now);
		} else {
			// The program ended before it asked for the link, so the link is still ours.
			Giver.reset();
			if (!WasConnected && LostSince == 0) {
				LostSince = now;
			}
			Set_Phase(WasConnected ? LinkPhase::CONNECTED : LinkPhase::LOST, now);
		}
	}
}


DirectLinkClass::DirectLinkClass(LinkSetupType const & setup) :
	Impl(std::make_unique<ImplType>(setup))
{
}


DirectLinkClass::~DirectLinkClass(void) = default;


LinkStatusType const & DirectLinkClass::Status(void) const
{
	return(Impl->State);
}


LinkError DirectLinkClass::Check_Invite(std::string_view invite, LinkSetupType const & setup)
{
	// Spaces and line breaks come along when an invite is copied out of a chat.
	std::string text;
	for (char const ch : invite) {
		if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
			text.push_back(ch);
		}
	}
	std::optional<InviteType> const parsed = Parse_Invite(text);
	if (!parsed) {
		return(LinkError::BAD_INVITE);
	}
	if (parsed->Build != setup.Build || parsed->Rules != setup.Rules) {
		return(LinkError::OTHER_VERSION);
	}
	return(Servers_Of(*parsed).empty() ? LinkError::BAD_INVITE : LinkError::NONE);
}


bool DirectLinkClass::Host(void)
{
	ImplType & link = *Impl;
	if (link.State.Phase != LinkPhase::IDLE) {
		return(false);
	}
	link.State.IsHost = true;
	link.Invite = InviteType{};
	link.Invite.HostKey = link.Keys.Public;
	link.Random(link.Invite.Secret);
	link.Invite.Build = link.Setup.Build;
	link.Invite.Rules = link.Setup.Rules;
	if (!link.Begin()) {
		return(false);
	}
	link.Carrier->Choose(Note_Server_List());
	link.Set_Phase(LinkPhase::CHOOSING, Clock_Now());
	return(true);
}


bool DirectLinkClass::Join(std::string_view invite)
{
	ImplType & link = *Impl;
	if (link.State.Phase != LinkPhase::IDLE) {
		return(false);
	}
	TimeType const now = Clock_Now();
	LinkError const why = Check_Invite(invite, link.Setup);
	if (why != LinkError::NONE) {
		link.State.Error = why;
		return(false);
	}
	std::string text;
	for (char const ch : invite) {
		if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
			text.push_back(ch);
		}
	}
	link.Invite = *Parse_Invite(text);
	link.State.IsHost = false;
	if (!link.Begin()) {
		return(false);
	}
	std::optional<BytesType> const inner = link.RouteShake->Write({});
	std::optional<BytesType> const outer = inner ? link.NoteShake->Write(Pad_Note(*inner, HandshakeClass::OVERHEAD)) : std::nullopt;
	if (!outer) {
		link.Fail(LinkError::BAD_INVITE, now);
		return(false);
	}
	link.Request = *outer;
	link.Carrier->Use(Servers_Of(link.Invite));
	link.Set_Phase(LinkPhase::ASKING, now);
	return(true);
}


void DirectLinkClass::Tick(void)
{
	ImplType & link = *Impl;
	LinkPhase const phase = link.State.Phase;
	if (phase == LinkPhase::IDLE || phase == LinkPhase::FAILED || phase == LinkPhase::HANDED_OVER) {
		return;
	}
	TimeType const now = Clock_Now();
	if (link.RandomFailed && phase != LinkPhase::HANDING_OVER) {
		link.Fail(LinkError::NO_RANDOM, now);
		return;
	}
	link.State.PhaseSeconds = static_cast<std::uint32_t>((now - link.PhaseStart) / 1000);

	link.Sockets.Receive([&link, now](EndpointType const & from, ViewType datagram) {
		if (link.Probe && link.Probe->Receive(from, datagram)) {
			return;
		}
		if (link.Route) {
			link.Route->Receive(from, datagram, now);
		}
	});
	if (link.Carrier) {
		link.Carrier->Tick(now);
	}

	// The router may agree at any time, also long after the search has begun.
	if (link.Sockets.Tick_Port(now)) {
		link.State.PortMapped = link.Sockets.Network.Mapped.Is_Set();
		if (link.Probe) {
			link.Probe->Set_Mapped(link.Sockets.Network.Mapped);
			if (link.Probe->Is_Done()) {
				link.Own.Network = link.Probe->Result();
			}
		}
		if (link.Route && link.Own.Commitment) {
			link.Renew(now);
		}
	}
	if (link.Probe) {
		link.Probe->Tick(now);
		if (link.Probe->Is_Done()) {
			link.State.Network = To_Link(link.Probe->Result());
		}
	}

	switch (link.State.Phase) {
		case LinkPhase::CHOOSING:
			if (!link.Carrier->Is_Choosing()) {
				for (NoteServerReportType const & server : link.Carrier->Report()) {
					if (server.IsWorking) {
						link.Invite.ServerIds.push_back(server.Id);
					}
				}
				std::sort(link.Invite.ServerIds.begin(), link.Invite.ServerIds.end());
				link.Invite.ServerIds.erase(std::unique(link.Invite.ServerIds.begin(), link.Invite.ServerIds.end()), link.Invite.ServerIds.end());
				if (link.Invite.ServerIds.size() > InviteType::MAX_SERVERS) {
					link.Invite.ServerIds.resize(InviteType::MAX_SERVERS);
				}
				std::string const text = link.Invite.ServerIds.empty() ? std::string() : Format_Invite(link.Invite);
				if (text.empty()) {
					link.Fail(LinkError::NO_NOTE_SERVER, now);
					return;
				}
				link.State.Invite = text;
				link.Set_Phase(LinkPhase::WAITING, now);
			}
			break;

		case LinkPhase::ASKING:
			if (now >= link.PhaseStart + ASK_TIME) {
				link.Fail(LinkError::NO_ANSWER, now);
				return;
			}
			if (now >= link.NextPost) {
				link.Carrier->Post(link.RoomTag, link.Request);
				link.NextPost = now + link.Pause;
				link.Pause = std::min(link.Pause * 3 / 2, LONGEST_PAUSE);
			}
			break;

		case LinkPhase::SEARCHING:
		case LinkPhase::CONNECTED:
		case LinkPhase::LOST:
		case LinkPhase::HANDING_OVER:
			link.Tick_Route(now);
			if (link.State.Phase == LinkPhase::FAILED) {
				return;
			}
			link.Route->Tick(now);
			link.Tick_Status(now);
			break;

		default:
			break;
	}

	// After the link has run its turn: until the program asks for it, the link must keep going.
	if (link.Giver && link.State.Phase == LinkPhase::HANDING_OVER) {
		link.Tick_Hand_Over(now);
	}

	if (link.Carrier && now >= link.NextCount) {
		link.NextCount = now + 500;
		Count_Servers(*link.Carrier, link.State.ServersWorking, link.State.ServersFailed);
	}
}


bool DirectLinkClass::Hand_Over(std::wstring const & exe, std::wstring const & arguments, std::wstring const & directory)
{
	ImplType & link = *Impl;
	if (link.State.Phase != LinkPhase::CONNECTED || link.Giver || !link.Route || link.Route->State() != RouteState::CONNECTED) {
		return(false);
	}
	link.HandoverRemote = link.Route->Remote();
	link.Giver = std::make_unique<SocketGiverClass>();
	if (!link.Giver->Start(exe, arguments, directory)) {
		link.Giver.reset();
		return(false);
	}
	link.Set_Phase(LinkPhase::HANDING_OVER, Clock_Now());
	return(true);
}


/*
 * The connection check.
 */

struct ConnectionCheckClass::ImplType
{
	CheckStatusType State;
	TimeType Started = 0;
	SocketsClass Sockets;
	std::optional<NetworkProbeClass> Probe;
	std::unique_ptr<NoteCarrierClass> Carrier;
};


ConnectionCheckClass::ConnectionCheckClass(bool map_port) :
	Impl(std::make_unique<ImplType>())
{
	ImplType & check = *Impl;
	check.Started = Clock_Now();
	check.State.Running = true;
	check.State.PortAsked = map_port;
	check.State.HasSocket = check.Sockets.Open(map_port);
	if (!check.State.HasSocket) {
		check.State.Running = false;
		check.State.Done = true;
		return;
	}
	check.State.HasIPv6 = check.Sockets.V6 != INVALID_SOCKET;
	check.State.OnlyPublic = check.Sockets.Network.OnlyPublic;
	check.State.PortAsked = check.Sockets.Mapper != nullptr;

	SendType const send = [&check](EndpointType const & to, ViewType datagram) {return(check.Sockets.Send(to, datagram));};
	check.Probe.emplace(send, Random_Bytes, check.Sockets.AddressServers, NetworkProbeClass::REFRESH_TIME);
	check.Probe->Set_Adapters(check.Sockets.Network.Home);
	check.Probe->Start(check.Started);

	// A room of its own that nobody else knows, only to see which servers take a note.
	RoomSecretType secret;
	Random_Bytes(secret);
	check.Carrier = std::make_unique<NoteCarrierClass>(Open_Web_Socket, Random_Bytes, Room_Kind(secret), [](NoteType const &) {});
	check.Carrier->Choose(Note_Server_List());
}


ConnectionCheckClass::~ConnectionCheckClass(void) = default;


CheckStatusType const & ConnectionCheckClass::Status(void) const
{
	return(Impl->State);
}


void ConnectionCheckClass::Tick(void)
{
	ImplType & check = *Impl;
	if (!check.State.Running) {
		return;
	}
	TimeType const now = Clock_Now();
	check.State.Seconds = static_cast<std::uint32_t>((now - check.Started) / 1000);
	check.Sockets.Receive([&check](EndpointType const & from, ViewType datagram) {
		check.Probe->Receive(from, datagram);
	});
	if (check.Sockets.Tick_Port(now)) {
		check.Probe->Set_Mapped(check.Sockets.Network.Mapped);
		check.State.PortMapped = check.Sockets.Network.Mapped.Is_Set();
	}
	check.Probe->Tick(now);
	check.Carrier->Tick(now);

	bool const late = now >= check.Started + CHECK_TIME;
	if (check.Probe->Is_Done() || late) {
		check.State.AddressDone = true;
		check.State.Network = check.Probe->Is_Done() ? To_Link(check.Probe->Result()) : LinkNetwork::BLOCKED;
	}
	Count_Servers(*check.Carrier, check.State.ServersWorking, check.State.ServersFailed);
	check.State.ServersDone = !check.Carrier->Is_Choosing();

	// A router that agrees late still counts; one that never answers leaves the port unmapped.
	bool const port_settled = !check.State.PortAsked || check.State.PortMapped || late;
	if (check.State.AddressDone && (check.State.ServersDone || late) && port_settled) {
		check.State.Running = false;
		check.State.Done = true;
		check.Carrier.reset();
		check.Probe.reset();
		check.Sockets.Close(false);
	}
}

}
