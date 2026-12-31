/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The connection check: two friends run it to see whether their machines find a direct route to
// each other. It prints no address, and nothing it prints apart from the invite is a secret.

#include "p2pinvite.h"
#include "p2pnostr.h"
#include "p2pportclient.h"
#include "p2proute.h"
#include "p2pseal.h"
#include "p2pservers.h"
#include "p2pstun.h"
#include "p2pwebsocket.h"

#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <mswsock.h>
#include <bcrypt.h>
#undef STRICT

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")

using namespace P2P;

namespace {

std::uint32_t const CHECK_VERSION = 1;

TimeType const DATA_INTERVAL = 40;
std::size_t const DATA_SIZE = 517;				// The largest packet of a match.
TimeType const POST_INTERVAL = 1000;
TimeType const FIRST_PAUSE = 2000;
TimeType const LONGEST_PAUSE = 10000;
TimeType const STRAGGLER_TIME = 1000;			// For datagrams still on their way when the peer has stopped.
TimeType const OVERLAP_TIME = 7000;				// Both ends must have searched at the same time for this long.
TimeType const PEER_TIME = 60000;				// For everything besides the measurement.
TimeType const FAREWELL_TIME = 10000;
int const MAX_ANSWERS = 8;						// To the guest's first note, which anyone can post again.
std::uint32_t const CLOSE_PORT_TIME = 5000;

int const EXIT_CONNECTED = 0;
int const EXIT_NO_ROUTE = 1;
int const EXIT_ERROR = 2;


void Random_Bytes(std::span<std::uint8_t> bytes)
{
	if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
		std::abort();
	}
}


TimeType Now(void)
{
	static auto const start = std::chrono::steady_clock::now();
	return(1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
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


/*
 * What the two ends tell each other in sealed notes. Each note holds everything, so a lost one
 * does no harm once a later one arrives.
 */

enum class PhaseType : std::uint8_t
{
	LOOKING,
	MEASURED,		// Sends no more packets; Sent is final.
	FINAL			// Received is final too.
};

struct StatusType
{
	std::uint32_t Revision = 0;
	std::uint32_t Seen = 0;			// The newest revision of the other end.
	bool WantsAnswer = false;
	bool IsOffered = false;			// Network and Offer are known.
	NetworkType Network = NetworkType::UNKNOWN;
	PhaseType Phase = PhaseType::LOOKING;
	std::uint32_t Sent = 0;
	std::uint32_t Received = 0;
	std::uint32_t Silence = 0;		// The longest pause between two packets that arrived, in milliseconds.
	std::optional<KeyType> Commitment;
	std::optional<KeyType> Opening;
	std::vector<CandidateType> Offer;
};

std::size_t const STATUS_SIZE = 88;
std::size_t const CANDIDATE_SIZE = 19;
std::uint8_t const V6_FLAG = 0x80;


BytesType Write_Status(StatusType const & status)
{
	BytesType out;
	for (std::uint32_t const number : {status.Revision, status.Seen, status.Sent, status.Received, status.Silence}) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			out.push_back(static_cast<std::uint8_t>(number >> shift));
		}
	}
	out.push_back(static_cast<std::uint8_t>((status.WantsAnswer ? 1 : 0) | (status.IsOffered ? 2 : 0)
		| (status.Commitment ? 4 : 0) | (status.Opening ? 8 : 0)));
	out.push_back(static_cast<std::uint8_t>(status.Network));
	out.push_back(static_cast<std::uint8_t>(status.Phase));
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
	if (data.size() < STATUS_SIZE || data[21] > static_cast<std::uint8_t>(NetworkType::BLOCKED)
		|| data[22] > static_cast<std::uint8_t>(PhaseType::FINAL) || data[23] > MAX_CANDIDATES
		|| data.size() != STATUS_SIZE + data[23] * CANDIDATE_SIZE) {
		return(std::nullopt);
	}
	StatusType status;
	std::size_t at = 0;
	for (std::uint32_t * const number : {&status.Revision, &status.Seen, &status.Sent, &status.Received, &status.Silence}) {
		*number = 0;
		for (int i = 0; i < 4; i++) {
			*number = *number << 8 | data[at++];
		}
	}
	status.WantsAnswer = (data[20] & 1) != 0;
	status.IsOffered = (data[20] & 2) != 0;
	status.Network = static_cast<NetworkType>(data[21]);
	status.Phase = static_cast<PhaseType>(data[22]);
	if ((data[20] & 4) != 0) {
		std::copy_n(data.begin() + 24, 32, status.Commitment.emplace().begin());
	}
	if ((data[20] & 8) != 0) {
		std::copy_n(data.begin() + 56, 32, status.Opening.emplace().begin());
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


/*
 * Text.
 */

char const * Name(NetworkType type)
{
	switch (type) {
		case NetworkType::OPEN:			return("open");
		case NetworkType::OWN_ADDRESS:	return("own address (firewall unknown)");
		case NetworkType::NORMAL:		return("normal");
		case NetworkType::STRICT:		return("strict");
		case NetworkType::BLOCKED:		return("blocked");
		case NetworkType::UNKNOWN:		break;
	}
	return("unknown");
}


char const * Name(CandidateKind kind)
{
	switch (kind) {
		case CandidateKind::IPV6:	return("IPv6");
		case CandidateKind::HOME:	return("home network");
		case CandidateKind::MAPPED:	return("opened port");
		case CandidateKind::PUBLIC:	break;
	}
	return("public address");
}


char const * Name(RefusalType why)
{
	switch (why) {
		case RefusalType::RATE_LIMITED:		return("limits the rate");
		case RefusalType::BLOCKED:			return("blocked");
		case RefusalType::RESTRICTED:		return("restricted");
		case RefusalType::AUTH_REQUIRED:	return("wants a sign-in");
		case RefusalType::POW:				return("wants proof of work");
		case RefusalType::BANNED:			return("banned");
		case RefusalType::UNREACHABLE:		return("not reached");
		case RefusalType::NONE:
		case RefusalType::NO_ANSWER:		return("no answer");
		case RefusalType::FORGED:			return("sent false notes");
		case RefusalType::OTHER:			break;
	}
	return("refused");
}


std::string Percent_Lost(std::uint32_t sent, std::uint32_t received)
{
	double const lost = sent == 0 ? 0.0 : 100.0 * (sent - std::min(sent, received)) / sent;
	char text[16];
	std::snprintf(text, sizeof(text), "%.1f%%", lost);
	return(text);
}


/*
 * The command line.
 */

struct OptionsType
{
	std::vector<NoteServerType> NoteServers = Note_Server_List();
	std::vector<std::string> AddressServers = {"stun.cloudflare.com:3478", "stun.l.google.com:19302"};
	EndpointType Bind;				// Only the addresses of these two count.
	EndpointType Shown;
	bool IsLocal = false;			// Bound to this PC: a test.
	TimeType Seconds = 120;			// Routers forget silent ports only after 30 s and more.
	TimeType Wait = 600;
	TimeType Refresh = NetworkProbeClass::REFRESH_TIME;
	std::optional<bool> MapPort;	// Not set: the player is asked.
};


std::vector<std::string> Split_List(std::string const & text)
{
	std::vector<std::string> parts;
	for (std::size_t at = 0; at <= text.size(); ) {
		std::size_t const end = std::min(text.find(',', at), text.size());
		if (end != at) {
			parts.push_back(text.substr(at, end - at));
		}
		at = end + 1;
	}
	return(parts);
}


bool Read_Address(std::string const & text, EndpointType & out)
{
	return(inet_pton(AF_INET, text.c_str(), out.Address.data()) == 1);
}


bool Read_Seconds(char const * text, TimeType & out)
{
	int const value = std::atoi(text);
	out = static_cast<TimeType>(value);
	return(value >= 1 && value <= 3600);
}


bool Read_Options(int count, char ** words, OptionsType & options)
{
	bool new_notes = false;
	bool new_addresses = false;
	bool new_refresh = false;
	for (int i = 0; i < count; i += 2) {
		std::string const name = words[i];
		if (i + 1 >= count) {
			return(false);
		}
		std::string const value = words[i + 1];
		if (name == "--notes") {
			new_notes = true;
			options.NoteServers.clear();
			for (std::string const & url : Split_List(value)) {
				std::uint8_t const id = static_cast<std::uint8_t>(options.NoteServers.size() + 1);
				if (id == 0 || !Parse_Socket_Url(url)) {
					return(false);
				}
				options.NoteServers.push_back({id, id, url});
			}
		} else if (name == "--stun") {
			new_addresses = true;
			options.AddressServers = Split_List(value);
		} else if (name == "--bind") {
			if (!Read_Address(value, options.Bind)) {
				return(false);
			}
			options.IsLocal = options.Bind.Address[0] == 127;
		} else if (name == "--shown") {
			if (!Read_Address(value, options.Shown)) {
				return(false);
			}
		} else if (name == "--map") {
			if (value != "yes" && value != "no") {
				return(false);
			}
			options.MapPort = value == "yes";
		} else if (name == "--keepalive") {
			new_refresh = true;
			if (!Read_Seconds(value.c_str(), options.Refresh)) {
				return(false);
			}
			options.Refresh *= 1000;
		} else if (name == "--seconds") {
			if (!Read_Seconds(value.c_str(), options.Seconds)) {
				return(false);
			}
		} else if (name != "--wait" || !Read_Seconds(value.c_str(), options.Wait)) {
			return(false);
		}
	}
	if (!options.IsLocal) {
		return(!new_refresh);
	}
	options.MapPort = false;
	return(new_notes && new_addresses);
}


// Nobody at the keyboard means no.
bool Ask_For_Port(void)
{
	for (;;) {
		std::printf("May this check ask your router to open a port for it? That makes a direct route more\n"
			"likely. The port is closed again at the end. (y/n) ");
		char line[64] = "";
		if (std::fgets(line, sizeof(line), stdin) == nullptr || line[0] == 'n' || line[0] == 'N') {
			return(false);
		}
		if (line[0] == 'y' || line[0] == 'Y') {
			return(true);
		}
	}
}


// A test looks up no names, so it asks nobody outside this PC.
std::vector<EndpointType> Find_Address_Servers(OptionsType const & options)
{
	std::vector<EndpointType> found;
	for (std::string const & server : options.AddressServers) {
		std::size_t const colon = server.rfind(':');
		if (colon == std::string::npos) {
			continue;
		}
		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		hints.ai_flags = AI_NUMERICSERV | (options.IsLocal ? AI_NUMERICHOST : 0);
		addrinfo * list = nullptr;
		if (getaddrinfo(server.substr(0, colon).c_str(), server.substr(colon + 1).c_str(), &hints, &list) == 0) {
			sockaddr_storage address{};
			std::memcpy(&address, list->ai_addr, list->ai_addrlen);
			found.push_back(From_Sockaddr(address));
			freeaddrinfo(list);
		}
	}
	return(found);
}


/*
 * The check.
 */

class SealerClass : public SealerInterface
{
	public:
		SealedLinkClass Link;

		bool Seal(ViewType plain, BytesType & out) override {return(Link.Seal(plain, out));}
		bool Open(ViewType datagram, BytesType & out) override {return(Link.Open(datagram, out));}
};


class CheckClass
{
	public:
		// Without an invite this end is the host.
		CheckClass(OptionsType const & options, InviteType const * invite);
		~CheckClass(void);

		int Run(void);

	private:
		static InviteType Make_Room(KeyPairType const & keys);

		bool Open_Sockets(void);
		bool Meet(void);
		void Make_Handshakes(void);
		void Take_Note(NoteType const & note);
		void Take_Request(ViewType note);
		void Take_Answer(ViewType note);
		void Take_Status(ViewType note);
		void Start_Route(void);
		void Pump(void);
		void Take_Data(void);
		void Tick_Port(TimeType now);
		void Tick_Route(TimeType now);
		void Tick_Phase(TimeType now);
		void Tick_Status(TimeType now);
		void Change(void);
		void Renew(TimeType now);
		bool Is_Hopeless(TimeType now);
		TimeType Deadline(void) const {return(std::max(Joined, Connected) + PEER_TIME + Options.Seconds * 1000);}
		void Print_Result(void);

		OptionsType Options;
		bool IsHost;
		KeyPairType Keys;
		InviteType Invite;
		std::string RoomTag;
		std::string PairTag;
		NoteCarrierClass Carrier;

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

		SOCKET V4 = INVALID_SOCKET;
		SOCKET V6 = INVALID_SOCKET;
		OwnNetworkType Network;
		std::vector<EndpointType> AddressServers;
		std::optional<NetworkProbeClass> Probe;
		std::optional<RouteProbeClass> Route;
		HomeProofClass Proof;
		std::unique_ptr<PortMapperInterface> Mapper;

		StatusType Own;
		StatusType Peer;
		bool PeerWaits = false;
		TimeType LastPost = 0;
		TimeType NextPost = 0;
		TimeType Pause = FIRST_PAUSE;

		std::uint32_t OfferRevision = 0;
		TimeType OfferKnown = 0;			// When the peer said that it has our newest offer.

		TimeType Joined = 0;
		TimeType Connected = 0;
		TimeType PeerStopped = 0;
		TimeType NextData = 0;
		CandidateKind Kind = CandidateKind::PUBLIC;
		TimeType RoundTrip = 0;
		std::uint32_t Received = 0;
		TimeType LastData = 0;
		bool WasConnected = false;
		int Breaks = 0;
};


InviteType CheckClass::Make_Room(KeyPairType const & keys)
{
	InviteType invite;
	invite.HostKey = keys.Public;
	Random_Bytes(invite.Secret);
	invite.Build = CHECK_VERSION;
	return(invite);
}


CheckClass::CheckClass(OptionsType const & options, InviteType const * invite) :
	Options(options),
	IsHost(invite == nullptr),
	Keys(Make_Key_Pair(Random_Bytes)),
	Invite(IsHost ? Make_Room(Keys) : *invite),
	RoomTag(Room_Tag(Invite.Secret)),
	Carrier(Open_Web_Socket, Random_Bytes, Room_Kind(Invite.Secret), [this](NoteType const & note) {Take_Note(note);}),
	Proof(IsHost, Random_Bytes)
{
	Make_Handshakes();
	Carrier.Listen({RoomTag});
}


CheckClass::~CheckClass(void)
{
	for (SOCKET const handle : {V4, V6}) {
		if (handle != INVALID_SOCKET) {
			closesocket(handle);
		}
	}
	if (Mapper) {
		Mapper.reset();
		Finish_Port_Mappers(CLOSE_PORT_TIME);
	}
}


bool CheckClass::Open_Sockets(void)
{
	std::uint16_t port = 0;
	V4 = Open_Socket(Options.Bind, port);
	if (V4 == INVALID_SOCKET) {
		return(false);
	}

	EndpointType home = Options.Shown.Address[0] != 0 ? Options.Shown : Options.Bind;
	if (home.Address[0] == 0) {
		std::optional<AdapterType> const v4 = Internet_Adapter(false);
		std::optional<AdapterType> const v6 = Internet_Adapter(true);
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
	}
	if (home.Address[0] != 0) {
		home.Port = port;
		Network.Home = {home};
	}
	AddressServers = Find_Address_Servers(Options);
	if (Options.MapPort.value_or(false) && !Network.OnlyPublic) {
		// The router opens the port for the address that faces it, so a socket bound elsewhere gains nothing.
		EndpointType gateway, facing;
		bool const is_bound = Options.Bind.Address != EndpointType{}.Address;
		if (is_bound && Find_Gateway(gateway, facing) && facing.Address != Options.Bind.Address) {
			std::printf("No port is opened: --bind names another address than the one your router sees.\n");
		} else {
			std::printf("Asking your router to open a port.\n");
			Mapper = Make_Port_Mapper();
			Mapper->Open(port, Now());
		}
	}
	return(true);
}


void CheckClass::Make_Handshakes(void)
{
	HandshakeSetupType setup;
	setup.Initiator = !IsHost;
	setup.OwnSecret = Keys.Secret;
	setup.RemotePublic = Invite.HostKey;
	setup.SharedSecret = Room_Shared_Secret(Invite.Secret);
	setup.Prologue = {'n', 'o', 't', 'e', 's'};
	NoteShake.emplace(setup, Random_Bytes);
	setup.Prologue = {'r', 'o', 'u', 't', 'e'};
	RouteShake.emplace(setup, Random_Bytes);
}


// Finds the note servers and the friend. False if there are none.
bool CheckClass::Meet(void)
{
	if (IsHost) {
		std::printf("Testing the note servers.\n");
		Carrier.Choose(Options.NoteServers);
		while (Carrier.Is_Choosing()) {
			Pump();
		}
		for (NoteServerReportType const & server : Carrier.Report()) {
			if (server.IsWorking) {
				Invite.ServerIds.push_back(server.Id);
			}
		}
		std::sort(Invite.ServerIds.begin(), Invite.ServerIds.end());
		std::string const text = Format_Invite(Invite);
		if (Invite.ServerIds.empty() || text.empty()) {
			std::printf("No note server works from here.\n");
			return(false);
		}
		std::printf("Your friend has to run this while your window stays open:\n\n  p2pcheck join %s\n\nWaiting for your friend.\n", text.c_str());
	} else {
		std::vector<NoteServerType> servers;
		for (NoteServerType const & server : Options.NoteServers) {
			if (std::find(Invite.ServerIds.begin(), Invite.ServerIds.end(), server.Id) != Invite.ServerIds.end()) {
				servers.push_back(server);
			}
		}
		std::optional<BytesType> const inner = RouteShake->Write({});
		std::optional<BytesType> const outer = inner ? NoteShake->Write(Pad_Note(*inner, HandshakeClass::OVERHEAD)) : std::nullopt;
		if (servers.empty() || !outer) {
			std::printf("This invite does not work with this version of the check.\n");
			return(false);
		}
		Request = *outer;
		Carrier.Use(servers);
		std::printf("Asking your friend's window for an answer.\n");
	}

	TimeType const end = Now() + Options.Wait * 1000;
	while (!NoteLink.Is_Open()) {
		TimeType const now = Now();
		if (now >= end) {
			std::printf("Nobody answered.\n");
			return(false);
		}
		if (!IsHost && now >= NextPost) {
			Carrier.Post(RoomTag, Request);
			NextPost = now + Pause;
			Pause = std::min(Pause * 3 / 2, LONGEST_PAUSE);
		}
		Pump();
	}
	return(true);
}


void CheckClass::Take_Note(NoteType const & note)
{
	if (NoteLink.Is_Open()) {
		if (note.Tag == PairTag) {
			Take_Status(note.Bytes);
		} else if (IsHost && note.Bytes == Request && Answers < MAX_ANSWERS && Now() >= NextAnswer) {
			AnswerWanted = true;
		}
	} else if (IsHost) {
		Take_Request(note.Bytes);
	} else {
		Take_Answer(note.Bytes);
	}
}


void CheckClass::Take_Request(ViewType note)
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
	Random_Bytes(tag);
	PairTag = Hex_Encode(tag);
	BytesType plain(tag.begin(), tag.end());
	plain.insert(plain.end(), reply->begin(), reply->end());
	std::optional<BytesType> const answer = NoteShake->Write(Pad_Note(plain, HandshakeClass::OVERHEAD));
	if (answer && RouteShake->Split(RouteLink.Link) && NoteShake->Split(NoteLink)) {
		Request.assign(note.begin(), note.end());
		Answer = *answer;
		AnswerWanted = true;
		Carrier.Listen({RoomTag, PairTag});
	}
}


void CheckClass::Take_Answer(ViewType note)
{
	std::optional<BytesType> const opened = NoteShake->Read(note);
	std::optional<BytesType> const plain = opened ? Unpad_Note(*opened) : std::nullopt;
	if (!plain || plain->size() < KeyType{}.size()) {
		return;
	}
	ViewType const view = *plain;
	if (RouteShake->Read(view.subspan(KeyType{}.size())) && RouteShake->Split(RouteLink.Link) && NoteShake->Split(NoteLink)) {
		PairTag = Hex_Encode(view.first(KeyType{}.size()));
		Carrier.Listen({PairTag});
	}
}


void CheckClass::Take_Status(ViewType note)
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
	Carrier.Listen({PairTag});
	AnswerWanted = false;
	PeerWaits |= status->WantsAnswer;
	status->Seen = std::max(status->Seen, Peer.Seen);
	if (OfferKnown == 0 && Own.IsOffered && status->Seen >= OfferRevision) {
		OfferKnown = Now();
	}
	if (status->Revision <= Own.Seen) {
		Peer.Seen = status->Seen;
		return;
	}
	bool const renewed = status->Commitment != Peer.Commitment || status->Opening != Peer.Opening
		|| (status->IsOffered && (!Peer.IsOffered || status->Offer != Peer.Offer));
	if (status->Commitment) {
		Proof.Take_Commitment(*status->Commitment);
	}
	if (status->Opening) {
		Proof.Take_Opening(*status->Opening);
	}
	Peer = std::move(*status);
	Own.Seen = Peer.Revision;
	if (Peer.Phase != PhaseType::LOOKING && PeerStopped == 0) {
		PeerStopped = Now();
	}
	if (renewed) {
		Renew(Now());
	}
}


void CheckClass::Start_Route(void)
{
	SendType const send = [this](EndpointType const & to, ViewType datagram) {
		SOCKET const handle = to.IsV6 ? V6 : V4;
		sockaddr_storage address;
		int const length = To_Sockaddr(to, address);
		return(handle != INVALID_SOCKET && sendto(handle, reinterpret_cast<char const *>(datagram.data()), static_cast<int>(datagram.size()), 0,
			reinterpret_cast<sockaddr *>(&address), length) != SOCKET_ERROR);
	};
	Joined = Now();
	NextPost = 0;
	Pause = FIRST_PAUSE;
	Probe.emplace(send, Random_Bytes, AddressServers, Options.Refresh);
	Probe->Set_Adapters(Network.Home);
	Probe->Set_Mapped(Network.Mapped);
	Route.emplace(IsHost, RouteLink, send, Random_Bytes, [this](ViewType) {Take_Data();}, Options.IsLocal);
	Probe->Start(Joined);
}


// Waits a moment for something to arrive and hands it on.
void CheckClass::Pump(void)
{
	WSAPOLLFD polls[2] = {{V4, POLLRDNORM, 0}, {V6, POLLRDNORM, 0}};
	WSAPoll(polls, V6 != INVALID_SOCKET ? 2 : 1, 10);
	TimeType const now = Now();
	for (SOCKET const handle : {V4, V6}) {
		for (int count = 0; handle != INVALID_SOCKET && count < 64; count++) {
			std::array<std::uint8_t, 2048> buffer;
			sockaddr_storage address{};
			int length = sizeof(address);
			int const size = recvfrom(handle, reinterpret_cast<char *>(buffer.data()), static_cast<int>(buffer.size()), 0, reinterpret_cast<sockaddr *>(&address), &length);
			if (size == SOCKET_ERROR) {
				if (WSAGetLastError() == WSAEWOULDBLOCK) {
					break;
				}
				continue;
			}
			ViewType const datagram = ViewType(buffer).first(static_cast<std::size_t>(size));
			EndpointType const from = From_Sockaddr(address);
			if (Probe && !Probe->Receive(from, datagram)) {
				Route->Receive(from, datagram, now);
			}
		}
	}
	Carrier.Tick(now);
	Tick_Port(now);
}


void CheckClass::Take_Data(void)
{
	TimeType const now = Now();
	if (LastData != 0) {
		Own.Silence = std::max(Own.Silence, static_cast<std::uint32_t>(now - LastData));
	}
	LastData = now;
	Received++;
}


// The router may agree at any time, also long after the search has begun.
void CheckClass::Tick_Port(TimeType now)
{
	if (!Mapper) {
		return;
	}
	Mapper->Tick(now);
	if (Mapper->External() == Network.Mapped) {
		return;
	}
	Network.Mapped = Mapper->External();
	if (Probe) {
		Probe->Set_Mapped(Network.Mapped);
		if (Probe->Is_Done()) {
			Own.Network = Probe->Result();
		}
		Renew(now);
	}
}


void CheckClass::Change(void)
{
	Own.Revision++;
	NextPost = 0;
	Pause = FIRST_PAUSE;
}


void CheckClass::Renew(TimeType now)
{
	std::optional<std::vector<CandidateType>> offer = Offer_Candidates(Network, Proof);
	if (!offer) {
		return;
	}
	if (!Own.IsOffered || *offer != Own.Offer) {
		Own.IsOffered = true;
		Own.Opening = Proof.Opening();
		Own.Offer = std::move(*offer);
		Change();
		OfferRevision = Own.Revision;
		OfferKnown = 0;
	}
	if (Peer.IsOffered) {
		Route->Set_Candidates(Own.Offer, Peer.Offer, now);
	}
}


bool CheckClass::Is_Hopeless(TimeType now)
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


void CheckClass::Tick_Route(TimeType now)
{
	bool const connected = Route->State() == RouteState::CONNECTED;
	if (WasConnected && !connected) {
		Breaks++;
		Probe->Start(now);
	}
	WasConnected = connected;

	if (connected) {
		if (Connected == 0) {
			Connected = now;
			std::printf("Connected. Measuring for %d seconds.\n", static_cast<int>(Options.Seconds));
		}
		Kind = Route->Kind();
		RoundTrip = Route->Round_Trip();
		if (now >= NextData) {
			NextData = std::max(NextData + DATA_INTERVAL, now);
			Own.Sent += Route->Send_Data(BytesType(DATA_SIZE));
		}
	} else if (Probe->Is_Done()) {
		if (!Probe->Public().Is_Set() && Network.Public.Is_Set()) {
			Probe->Start(now);
		} else if (!Own.Commitment || Network.Public != Probe->Public()) {
			Network.Public = Probe->Public();
			Own.Network = Probe->Result();
			if (!Own.Commitment) {
				Proof.Commit(Network.Public);
				Own.Commitment = Proof.Commitment();
				Change();
			}
			Renew(now);
		}
	}
}


void CheckClass::Tick_Phase(TimeType now)
{
	bool const measured = Connected != 0 && WasConnected && now >= Connected + Options.Seconds * 1000;
	bool const late = now >= Deadline();
	if (Own.Phase == PhaseType::LOOKING && (measured || late || Is_Hopeless(now))) {
		Own.Phase = PhaseType::MEASURED;
		if (!WasConnected && LastData != 0) {
			Own.Silence = std::max(Own.Silence, static_cast<std::uint32_t>(now - LastData));
		}
		Change();
	}
	if (Own.Phase == PhaseType::MEASURED && (late || (PeerStopped != 0 && now >= PeerStopped + STRAGGLER_TIME))) {
		Own.Phase = PhaseType::FINAL;
		Own.Received = Received;
		Change();
	}
}


void CheckClass::Tick_Status(TimeType now)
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
		Carrier.Post(RoomTag, Answer);
	} else if (due) {
		BytesType sealed;
		if (NoteLink.Seal(Pad_Note(Write_Status(Own), SealedLinkClass::OVERHEAD), sealed) && Carrier.Post(PairTag, sealed)) {
			PeerWaits = false;
			LastPost = now;
			NextPost = now + Pause;
			Pause = std::min(Pause * 3 / 2, LONGEST_PAUSE);
		}
	}
}


void CheckClass::Print_Result(void)
{
	bool const complete = Peer.Phase == PhaseType::FINAL;
	StatusType const & host = IsHost ? Own : Peer;
	StatusType const & guest = IsHost ? Peer : Own;
	std::string line = "P2PCHECK " + std::to_string(CHECK_VERSION) + (IsHost ? " by host" : " by guest")
		+ " | host " + Name(host.Network) + ", guest " + Name(guest.Network);
	if (Connected == 0) {
		line += " | no route";
	} else {
		line += std::string(" | route ") + Name(Kind) + " | " + std::to_string(RoundTrip) + " ms | loss ";
		line += complete ? Percent_Lost(guest.Sent, host.Received) + " to host, " + Percent_Lost(host.Sent, guest.Received) + " to guest" : "unknown";
		line += " | longest silence ";
		line += complete ? std::to_string(host.Silence) + " ms to host, " + std::to_string(guest.Silence) + " ms to guest" : "unknown";
		char text[64];
		std::snprintf(text, sizeof(text), " | found in %.1f s | breaks %d", static_cast<double>(Connected - Joined) / 1000.0, Breaks);
		line += text;
	}
	if (!complete) {
		line += " | friend went silent";
	}

	std::string working;
	std::string failed;
	std::vector<NoteServerReportType> servers = Carrier.Report();
	std::sort(servers.begin(), servers.end(), [](NoteServerReportType const & a, NoteServerReportType const & b) {return(a.Id < b.Id);});
	for (NoteServerReportType const & server : servers) {
		if (server.IsWorking) {
			working += " " + std::to_string(server.Id);
		} else {
			failed += " " + std::to_string(server.Id) + " (" + Name(server.Why) + ")";
		}
	}
	line += " | notes ok" + (working.empty() ? " none" : working) + (failed.empty() ? "" : ", failed" + failed);
	std::printf("\n%s\n", line.c_str());
}


int CheckClass::Run(void)
{
	if (!Open_Sockets()) {
		std::printf("Windows gave no network port.\n");
		return(EXIT_ERROR);
	}
	if (!Meet()) {
		return(EXIT_ERROR);
	}
	std::printf("Your friend is there. Looking for a route.\n");
	Start_Route();

	TimeType printed = 0;
	for (;;) {
		Pump();
		TimeType const now = Now();
		Probe->Tick(now);
		if (Own.Phase == PhaseType::LOOKING) {
			Tick_Route(now);
		}
		Route->Tick(now);
		Tick_Phase(now);
		Tick_Status(now);

		// The friend still needs the last status after this end has its result.
		bool const late = now >= Deadline() + FAREWELL_TIME;
		if (printed == 0 && Own.Phase == PhaseType::FINAL && (Peer.Phase == PhaseType::FINAL || late)) {
			printed = now;
			Print_Result();
		}
		if (printed != 0 && (late || now >= printed + FAREWELL_TIME
			|| (Peer.Seen >= Own.Revision && !PeerWaits && now >= LastPost + 2 * POST_INTERVAL))) {
			return(Connected != 0 ? EXIT_CONNECTED : EXIT_NO_ROUTE);
		}
	}
}


int Test_Servers(OptionsType const & options)
{
	RoomSecretType secret;
	Random_Bytes(secret);
	std::vector<std::unique_ptr<NoteCarrierClass>> carriers;
	for (NoteServerType const & server : options.NoteServers) {
		carriers.push_back(std::make_unique<NoteCarrierClass>(Open_Web_Socket, Random_Bytes, Room_Kind(secret), [](NoteType const &) {}));
		carriers.back()->Choose({server});
	}
	bool busy = true;
	while (busy) {
		busy = false;
		for (std::unique_ptr<NoteCarrierClass> const & carrier : carriers) {
			if (carrier->Is_Choosing()) {
				carrier->Tick(Now());
				busy = true;
			}
		}
		Sleep(10);
	}

	int working = 0;
	for (std::size_t i = 0; i < carriers.size(); i++) {
		NoteServerReportType const report = carriers[i]->Report().front();
		std::string const result = report.IsWorking ? "works, " + std::to_string(report.RoundTrip) + " ms" : Name(report.Why);
		std::printf("%3d  %-40s %s\n", report.Id, options.NoteServers[i].Url.c_str(), result.c_str());
		working += report.IsWorking;
	}
	std::printf("%d of %d note servers work from here.\n", working, static_cast<int>(carriers.size()));
	return(working > 0 ? EXIT_CONNECTED : EXIT_NO_ROUTE);
}


int Print_Usage(void)
{
	std::printf(
		"Checks whether two PCs find a direct route to each other.\n\n"
		"  p2pcheck host             makes an invite and waits for your friend\n"
		"  p2pcheck join <invite>    joins your friend\n"
		"  p2pcheck servers          tests the list of note servers\n\n"
		"Your friend's PC, the note servers and two public address servers will see your internet\n"
		"address. The check prints no address. The last line it prints is meant to be passed on.\n\n"
		"  --seconds <n>             length of the measurement, 120 if not given\n"
		"  --map <yes|no>            whether your router is asked to open a port; asks you if not given\n"
		"  --wait <n>                seconds to wait for your friend, 600 if not given\n"
		"  --notes <url,url>         other note servers; both PCs need the same list\n"
		"  --stun <host:port,...>    other address servers\n"
		"  --bind <address>          own IPv4 address to use; for 127.x both lists above are needed\n"
		"                            and no port is opened\n"
		"  --shown <address>         for tests: the address to take for this PC's own\n"
		"  --keepalive <n>           for tests with 127.x: seconds between two questions to an address server\n");
	return(EXIT_ERROR);
}

}	// namespace


int main(int count, char ** words)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	std::string const command = count > 1 ? words[1] : "";
	int const first = command == "join" ? 3 : 2;
	OptionsType options;
	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0 || count < first || !Read_Options(count - first, words + first, options)) {
		return(Print_Usage());
	}
	if (command == "servers") {
		return(Test_Servers(options));
	}
	std::optional<InviteType> invite;
	if (command == "join") {
		invite = Parse_Invite(words[2]);
		if (!invite || invite->Build != CHECK_VERSION) {
			std::printf("This is no invite for this version of the check.\n");
			return(EXIT_ERROR);
		}
	} else if (command != "host") {
		return(Print_Usage());
	}
	if (!options.MapPort) {
		options.MapPort = Ask_For_Port();
	}
	return(CheckClass(options, invite ? &*invite : nullptr).Run());
}
