/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pportclient.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

extern "C" {
#include "igd_desc_parse.h"
#include "minixml.h"
}
#include "upnpreplyparse.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

namespace P2P {

namespace {

constexpr std::uint32_t LEASE = 3600;			// Seconds; also the longest that is accepted.
constexpr std::uint32_t LEASE_MIN = 60;			// A shorter one would mean asking all the time.
constexpr std::uint32_t RENEW_PAUSE = 5;
constexpr std::uint32_t SEARCH_PAUSE = 10;

// In units of the setup's Patience.
constexpr TimeType SEARCH_WAIT = 4;
constexpr TimeType HTTP_WAIT = 16;
constexpr TimeType MAP_WAIT = 48;
constexpr TimeType RELEASE_WAIT = 16;

constexpr int ASK_TRIES = 3;
constexpr int SEARCH_ROUNDS = 2;
constexpr int REPLIES_MAX = 64;					// Datagrams looked at for one question.
constexpr int READS_MAX = 1024;
constexpr std::size_t DATAGRAM_MAX = 2048;
constexpr std::size_t HEADER_MAX = 8192;
constexpr std::size_t LOCATIONS_MAX = 4;
constexpr int PORT_TRIES = 4;
constexpr TimeType POLL_STEP = 20;

constexpr int UPNP_CONFLICT = 718;
constexpr int UPNP_NO_ENTRY = 714;

constexpr std::string_view SEARCH_TARGETS[] = {
	"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
	"urn:schemas-upnp-org:service:WANIPConnection:1",
	"urn:schemas-upnp-org:service:WANPPPConnection:1"
};

constexpr std::string_view SERVICES[] = {
	"urn:schemas-upnp-org:service:WANIPConnection:1",
	"urn:schemas-upnp-org:service:WANIPConnection:2",
	"urn:schemas-upnp-org:service:WANPPPConnection:1",
	"urn:schemas-upnp-org:service:WANPPPConnection:2"
};

// Mappers that were closed and may still be removing their mapping.
std::atomic<int> Closing = 0;


TimeType Now(void)
{
	return(static_cast<TimeType>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()));
}


bool Same_Address(EndpointType const & one, EndpointType const & two)
{
	return(one.IsV6 == two.IsV6 && one.Address == two.Address);
}


bool Is_Private(EndpointType const & endpoint)
{
	std::uint8_t const one = endpoint.Address[0];
	std::uint8_t const two = endpoint.Address[1];
	return(!endpoint.IsV6 && (one == 10 || (one == 172 && two >= 16 && two < 32) || (one == 192 && two == 168)));
}


// For the messages to the router only.
std::string Address_Text(EndpointType const & endpoint)
{
	std::string text;
	for (int index = 0; index < 4; ++index) {
		text += (index != 0 ? "." : "") + std::to_string(endpoint.Address[index]);
	}
	return(text);
}


// The whole text as a number, or nothing.
std::optional<std::uint32_t> Read_Number(std::string_view text, int base = 10)
{
	std::uint32_t value = 0;
	auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
	if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
		return(std::nullopt);
	}
	return(value);
}


std::optional<EndpointType> Read_Address(std::string_view text)
{
	EndpointType endpoint;
	std::string_view rest = text;
	for (int index = 0; index < 4; ++index) {
		std::size_t const dot = index < 3 ? rest.find('.') : rest.size();
		if (dot == std::string_view::npos) {
			return(std::nullopt);
		}
		std::optional<std::uint32_t> const part = Read_Number(rest.substr(0, dot));
		if (!part || *part > 255) {
			return(std::nullopt);
		}
		endpoint.Address[index] = static_cast<std::uint8_t>(*part);
		rest.remove_prefix(std::min(dot + 1, rest.size()));
	}
	return(endpoint);
}


bool Same_Word(std::string_view one, std::string_view two)
{
	return(std::equal(one.begin(), one.end(), two.begin(), two.end(), [](char a, char b) {
		return((a >= 'A' && a <= 'Z' ? a + 32 : a) == (b >= 'A' && b <= 'Z' ? b + 32 : b));
	}));
}


std::string_view Trim(std::string_view text)
{
	constexpr std::string_view SPACE = " \t\r\n";
	std::size_t const first = text.find_first_not_of(SPACE);
	if (first == std::string_view::npos) {
		return{};
	}
	return(text.substr(first, text.find_last_not_of(SPACE) - first + 1));
}


std::string_view Take_Line(std::string_view & text)
{
	std::size_t const end = std::min(text.find('\n'), text.size());
	std::string_view const line = text.substr(0, end);
	text.remove_prefix(std::min(end + 1, text.size()));
	return(Trim(line));
}


std::string_view Find_Header(std::string_view headers, std::string_view name)
{
	Take_Line(headers);
	while (!headers.empty()) {
		std::string_view const line = Take_Line(headers);
		std::size_t const colon = line.find(':');
		if (colon != std::string_view::npos && Same_Word(Trim(line.substr(0, colon)), name)) {
			return(Trim(line.substr(colon + 1)));
		}
	}
	return{};
}


HttpState Read_Chunks(std::string_view rest, std::string & body)
{
	for (;;) {
		std::size_t const end = rest.find('\n');
		if (end == std::string_view::npos) {
			return(rest.size() > HEADER_MAX ? HttpState::BAD : HttpState::MORE);
		}
		std::string_view line = Trim(rest.substr(0, end));
		rest.remove_prefix(end + 1);
		line = Trim(line.substr(0, line.find(';')));
		std::optional<std::uint32_t> const size = Read_Number(line, 16);
		if (!size || *size > HTTP_REPLY_MAX) {
			return(HttpState::BAD);
		}
		if (*size == 0) {
			return(HttpState::DONE);
		}
		if (rest.size() < *size + 2) {
			return(HttpState::MORE);
		}
		body.append(rest.substr(0, *size));
		rest.remove_prefix(*size);
		rest.remove_prefix(rest[0] == '\r' ? 2 : 1);
	}
}


sockaddr_in To_Socket_Address(EndpointType const & endpoint)
{
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_port = htons(endpoint.Port);
	std::memcpy(&address.sin_addr, endpoint.Address.data(), 4);
	return(address);
}


EndpointType From_Socket_Address(sockaddr_in const & address)
{
	EndpointType endpoint;
	endpoint.Port = ntohs(address.sin_port);
	std::memcpy(endpoint.Address.data(), &address.sin_addr, 4);
	return(endpoint);
}


class SocketClass
{
	public:
		// Bound to the given address, so that nothing leaves through another network.
		SocketClass(int type, EndpointType const & own) : Handle(socket(AF_INET, type, 0))
		{
			EndpointType local = own;
			local.Port = 0;
			sockaddr_in const address = To_Socket_Address(local);
			u_long on = 1;
			Good = Handle != INVALID_SOCKET
				&& ioctlsocket(Handle, FIONBIO, &on) == 0
				&& bind(Handle, reinterpret_cast<sockaddr const *>(&address), sizeof(address)) == 0;
		}
		~SocketClass(void) {if (Handle != INVALID_SOCKET) {closesocket(Handle);}}
		SocketClass(SocketClass const &) = delete;
		SocketClass & operator = (SocketClass const &) = delete;

		bool Is_Good(void) const {return(Good);}
		operator SOCKET (void) const {return(Handle);}

	private:
		SOCKET Handle;
		bool Good = false;
};


struct StateType
{
	std::mutex Lock;
	std::condition_variable Wake;
	EndpointType External;
	std::atomic<bool> Stop = false;
	bool Finished = false;
};


struct SoapReplyType
{
	bool Answered = false;
	int Error = 0;						// Zero when the router did it.
	std::string Address;
	std::string Client;
	std::uint32_t ClientPort = 0;
	std::uint32_t Lease = 0;
};


class WorkerClass
{
	public:
		WorkerClass(PortMapperSetupType setup, std::uint16_t port, StateType & state)
			: Setup(std::move(setup)), State(state), Port(port), Wanted(port), IsInjected(Setup.Gateway.Is_Set())
		{
			if (!Setup.Discovery.Is_Set()) {
				Setup.Discovery.Address = {239, 255, 255, 250};
				Setup.Discovery.Port = 1900;
			}
		}

		void Run(void);

	private:
		enum class WayType : std::uint8_t {PCP, PMP, UPNP};
		using ReaderType = std::function<std::optional<PortMapReplyType>(ViewType)>;

		bool Cancelled(void) const {return(!IsLeaving && State.Stop);}
		bool Sleep_Until(TimeType until);
		bool Ready(SOCKET socket, bool write, TimeType until) const;
		bool Allowed(EndpointType const & to) const;
		void Publish(EndpointType const & external);

		bool Search(void);
		bool Map(void);
		void Keep(void);
		void Release(void);
		bool Accept(EndpointType const & external, std::uint32_t lifetime, TimeType asked);

		std::optional<PortMapReplyType> Ask(BytesType const & request, ReaderType const & reader, int tries) const;
		std::optional<PortMapReplyType> Ask_Map(std::uint32_t lifetime, int tries) const;
		bool Map_Datagram(void);

		bool Find_Upnp(void);
		bool Map_Upnp(void);
		bool Is_Own_Entry(SoapReplyType const & entry) const;
		std::optional<HttpReplyType> Exchange(EndpointType const & server, std::string const & request) const;
		SoapReplyType Command(std::string_view action, std::string const & arguments) const;
		SoapReplyType Entry_Command(std::string_view action) const;

		PortMapperSetupType Setup;
		StateType & State;
		std::uint16_t const Port;
		std::uint16_t Wanted;			// The router's port that is asked for.
		bool const IsInjected;
		bool IsLeaving = false;			// Stopped, and now cleaning up.

		WayType Way = WayType::PCP;
		RouterControlType Control;
		MapNonceType Nonce = {};
		bool IsAsked = false;			// The router may hold a mapping of ours.
		bool IsGranted = false;			// It said that it does.
		TimeType Expires = 0;
		TimeType Limit = 0;				// No wait goes past it.
		std::random_device Random;
};


// False when nobody wants the port any more.
bool WorkerClass::Sleep_Until(TimeType until)
{
	std::unique_lock lock(State.Lock);
	TimeType const now = Now();
	if (until > now) {
		State.Wake.wait_for(lock, std::chrono::milliseconds(until - now), [this] {return(State.Stop.load());});
	}
	return(!State.Stop);
}


bool WorkerClass::Ready(SOCKET socket, bool write, TimeType until) const
{
	until = std::min(until, Limit);
	for (;;) {
		TimeType const now = Now();
		if (now >= until || Cancelled()) {
			return(false);
		}
		fd_set wanted;
		fd_set failed;
		FD_ZERO(&wanted);
		FD_ZERO(&failed);
		FD_SET(socket, &wanted);
		FD_SET(socket, &failed);
		timeval const wait = {0, static_cast<long>(std::min(until - now, POLL_STEP) * 1000)};
		int const count = select(0, write ? nullptr : &wanted, write ? &wanted : nullptr, &failed, &wait);
		if (count != 0) {
			return(count > 0 && FD_ISSET(socket, &wanted));
		}
	}
}


bool WorkerClass::Allowed(EndpointType const & to) const
{
	return((Same_Address(to, Setup.Gateway) || to == Setup.Discovery) && (!Setup.May_Contact || Setup.May_Contact(to)));
}


void WorkerClass::Publish(EndpointType const & external)
{
	std::lock_guard const lock(State.Lock);
	State.External = external;
}


void WorkerClass::Run(void)
{
	// Its removal could otherwise hit the mapping made here.
	while (Closing != 0) {
		if (!Sleep_Until(Now() + POLL_STEP)) {
			return;
		}
	}
	for (std::uint8_t & byte : Nonce) {
		byte = static_cast<std::uint8_t>(Random());
	}
	while (!Cancelled()) {
		if (!IsInjected) {
			if (!Find_Gateway(Setup.Gateway, Setup.Own)) {
				break;
			}
			Setup.Gateway.Port = PORT_MAP_SERVER_PORT;
		}
		if (!Search()) {
			break;
		}
		Keep();
		Publish({});
		Release();
		if (!IsAsked) {
			Wanted = Port;
		}
		Sleep_Until(Now() + SEARCH_PAUSE * Setup.LeaseSecond);
	}
	IsLeaving = true;
	Release();
}


bool WorkerClass::Search(void)
{
	for (WayType way : {WayType::PCP, WayType::PMP, WayType::UPNP}) {
		Way = way;
		if (Map()) {
			return(true);
		}
		Release();
		if (Cancelled()) {
			return(false);
		}
	}
	return(false);
}


bool WorkerClass::Map(void)
{
	Limit = Now() + MAP_WAIT * Setup.Patience;
	if (Way != WayType::UPNP) {
		return(Map_Datagram());
	}
	return(IsGranted ? Map_Upnp() : Find_Upnp());
}


// Renews until the mapping has run out or nobody wants it any more.
void WorkerClass::Keep(void)
{
	TimeType next = 0;
	for (bool renewed = true; ; renewed = Map()) {
		TimeType const now = Now();
		if (now >= Expires) {
			return;
		}
		next = now + (Expires - now) / 2;
		if (!renewed) {
			next = std::max<TimeType>(next, now + RENEW_PAUSE * Setup.LeaseSecond);
		}
		if (!Sleep_Until(std::min(next, Expires)) || Now() >= Expires) {
			return;
		}
	}
}


// Takes back whatever the router may hold for us. Interrupted by a stop, it is done again on leaving.
void WorkerClass::Release(void)
{
	if (!IsAsked) {
		return;
	}
	TimeType const before = Limit;
	Limit = Now() + RELEASE_WAIT * Setup.Patience;
	if (Way != WayType::UPNP) {
		Ask_Map(0, IsGranted ? ASK_TRIES : 1);
	} else {
		SoapReplyType const entry = Entry_Command("GetSpecificPortMappingEntry");
		bool const known = entry.Answered && (entry.Error == 0 || entry.Error == UPNP_NO_ENTRY);
		if (known ? Is_Own_Entry(entry) : IsGranted) {
			Entry_Command("DeletePortMapping");
		}
	}
	if (!Cancelled()) {
		IsAsked = false;
		IsGranted = false;
	}
	Limit = before;
}


// Terms that are not acceptable end the mapping at once.
bool WorkerClass::Accept(EndpointType const & external, std::uint32_t lifetime, TimeType asked)
{
	bool const good = lifetime >= LEASE_MIN && lifetime <= LEASE && !external.IsV6
		&& external.Address[0] != 0 && Is_Mappable_Port(external.Port);
	Expires = good ? asked + static_cast<TimeType>(lifetime) * Setup.LeaseSecond : 0;
	if (good) {
		Wanted = external.Port;
		Publish(external);
	}
	return(good);
}


std::optional<PortMapReplyType> WorkerClass::Ask(BytesType const & request, ReaderType const & reader, int tries) const
{
	SocketClass const socket(SOCK_DGRAM, Setup.Own);
	sockaddr_in const server = To_Socket_Address(Setup.Gateway);

	// Connected, so that Windows drops whatever does not come from the gateway's own port.
	if (request.empty() || !socket.Is_Good() || !Allowed(Setup.Gateway)
		|| connect(socket, reinterpret_cast<sockaddr const *>(&server), sizeof(server)) != 0) {
		return(std::nullopt);
	}
	int seen = 0;
	for (int attempt = 0; attempt < tries && !Cancelled(); ++attempt) {
		if (send(socket, reinterpret_cast<char const *>(request.data()), static_cast<int>(request.size()), 0) < 0) {
			return(std::nullopt);
		}
		TimeType const until = Now() + (static_cast<TimeType>(Setup.Patience) << attempt);
		while (Ready(socket, false, until)) {
			std::array<std::uint8_t, DATAGRAM_MAX> buffer;
			int const size = recv(socket, reinterpret_cast<char *>(buffer.data()), static_cast<int>(buffer.size()), 0);
			if ((size < 0 && WSAGetLastError() != WSAEMSGSIZE) || ++seen > REPLIES_MAX) {
				return(std::nullopt);
			}
			if (size > 0) {
				std::optional<PortMapReplyType> const reply = reader(ViewType(buffer.data(), static_cast<std::size_t>(size)));
				if (reply) {
					return(reply);
				}
			}
		}
	}
	return(std::nullopt);
}


std::optional<PortMapReplyType> WorkerClass::Ask_Map(std::uint32_t lifetime, int tries) const
{
	if (Way == WayType::PCP) {
		EndpointType own = Setup.Own;
		own.Port = Port;
		return(Ask(Make_Pcp_Map_Request(own, Nonce, Wanted, lifetime), [this](ViewType datagram) {
			return(Read_Pcp_Map_Reply(datagram, Nonce, Port));
		}, tries));
	}
	return(Ask(Make_Pmp_Map_Request(Port, Wanted, lifetime), [this](ViewType datagram) {
		return(Read_Pmp_Map_Reply(datagram, Port));
	}, tries));
}


bool WorkerClass::Map_Datagram(void)
{
	EndpointType address;
	if (Way == WayType::PMP) {
		std::optional<PortMapReplyType> const reply = Ask(Make_Pmp_Address_Request(), Read_Pmp_Address_Reply, ASK_TRIES);
		if (!reply || reply->Answer != PortMapAnswer::GRANTED) {
			return(false);
		}
		address = reply->External;
	}
	TimeType const asked = Now();
	IsAsked = true;
	std::optional<PortMapReplyType> const reply = Ask_Map(LEASE, ASK_TRIES);
	if (!reply) {
		return(false);
	}
	if (reply->Answer != PortMapAnswer::GRANTED) {
		IsAsked = IsGranted;
		return(false);
	}
	IsGranted = true;
	if (Way == WayType::PCP) {
		address = reply->External;
	}
	address.Port = reply->External.Port;
	return(Accept(address, reply->Lifetime, asked));
}


bool WorkerClass::Find_Upnp(void)
{
	SocketClass const socket(SOCK_DGRAM, Setup.Own);
	if (!socket.Is_Good() || !Allowed(Setup.Discovery)) {
		return(false);
	}
	sockaddr_in const group = To_Socket_Address(Setup.Discovery);
	if ((Setup.Discovery.Address[0] & 0xF0) == 0xE0) {
		sockaddr_in const own = To_Socket_Address(Setup.Own);
		DWORD const hops = 2;
		if (setsockopt(socket, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<char const *>(&own.sin_addr), sizeof(own.sin_addr)) != 0
			|| setsockopt(socket, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<char const *>(&hops), sizeof(hops)) != 0) {
			return(false);
		}
	}

	std::vector<RouterUrlType> known;
	int seen = 0;
	for (int round = 0; round < SEARCH_ROUNDS; ++round) {
		for (std::string_view target : SEARCH_TARGETS) {
			std::string const search = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: "
				+ std::string(target) + "\r\n\r\n";
			sendto(socket, search.data(), static_cast<int>(search.size()), 0, reinterpret_cast<sockaddr const *>(&group), sizeof(group));
		}
		TimeType const until = Now() + SEARCH_WAIT * Setup.Patience;
		while (Ready(socket, false, until)) {
			std::array<char, DATAGRAM_MAX> buffer;
			sockaddr_in from = {};
			int length = sizeof(from);
			int const size = recvfrom(socket, buffer.data(), static_cast<int>(buffer.size()), 0, reinterpret_cast<sockaddr *>(&from), &length);
			if (++seen > REPLIES_MAX) {
				return(false);
			}
			if (size <= 0 || !Same_Address(From_Socket_Address(from), Setup.Gateway)) {
				continue;
			}
			std::optional<RouterUrlType> const location = Read_Search_Reply(std::string_view(buffer.data(), static_cast<std::size_t>(size)), Setup.Gateway);
			if (!location || known.size() >= LOCATIONS_MAX || std::find(known.begin(), known.end(), *location) != known.end()) {
				continue;
			}
			known.push_back(*location);

			std::optional<HttpReplyType> const reply = Exchange(location->Server, "GET " + location->Path + " HTTP/1.1\r\nHost: "
				+ Address_Text(location->Server) + ":" + std::to_string(location->Server.Port) + "\r\nConnection: close\r\n\r\n");
			if (!reply || reply->Status != 200) {
				continue;
			}
			for (RouterControlType const & control : Read_Router_Description(reply->Body, *location, Setup.Gateway)) {
				Control = control;
				if (Map_Upnp()) {
					return(true);
				}
				Release();
				if (Cancelled()) {
					return(false);
				}
			}
		}
	}
	return(false);
}


bool WorkerClass::Is_Own_Entry(SoapReplyType const & entry) const
{
	return(entry.Answered && entry.Error == 0 && entry.Client == Address_Text(Setup.Own) && entry.ClientPort == Port);
}


bool WorkerClass::Map_Upnp(void)
{
	SoapReplyType const address = Command("GetExternalIPAddress", {});
	std::optional<EndpointType> external = Read_Address(address.Address);
	if (!address.Answered || address.Error != 0 || !external || external->Address[0] == 0) {
		return(false);
	}
	for (int attempt = 0; attempt < PORT_TRIES; ++attempt) {
		SoapReplyType entry = Entry_Command("GetSpecificPortMappingEntry");
		if (!entry.Answered) {
			return(false);
		}

		// One without an end was not made here, even if it leads to this port: the player set it up.
		if (entry.Error != 0 || (Is_Own_Entry(entry) && (IsGranted || entry.Lease != 0))) {
			TimeType const asked = Now();
			IsAsked = true;
			SoapReplyType const added = Command("AddPortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(Wanted)
				+ "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" + std::to_string(Port)
				+ "</NewInternalPort><NewInternalClient>" + Address_Text(Setup.Own)
				+ "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Direct link</NewPortMappingDescription><NewLeaseDuration>"
				+ std::to_string(LEASE) + "</NewLeaseDuration>");
			if (!added.Answered) {
				return(false);
			}
			if (added.Error == 0) {
				IsGranted = true;

				// Some routers agree to a lease and then keep the port open for good.
				entry = Entry_Command("GetSpecificPortMappingEntry");
				external->Port = Wanted;
				return(Is_Own_Entry(entry) && Accept(*external, entry.Lease, asked));
			}
			IsAsked = IsGranted;
			if (added.Error != UPNP_CONFLICT) {
				return(false);
			}
		}
		if (IsGranted) {
			return(false);
		}
		Wanted = static_cast<std::uint16_t>(20000 + Random() % 40000);
	}
	return(false);
}


std::optional<HttpReplyType> WorkerClass::Exchange(EndpointType const & server, std::string const & request) const
{
	SocketClass const socket(SOCK_STREAM, Setup.Own);
	sockaddr_in const address = To_Socket_Address(server);
	if (!socket.Is_Good() || !Allowed(server)) {
		return(std::nullopt);
	}
	TimeType const until = Now() + HTTP_WAIT * Setup.Patience;
	if (connect(socket, reinterpret_cast<sockaddr const *>(&address), sizeof(address)) != 0 && WSAGetLastError() != WSAEWOULDBLOCK) {
		return(std::nullopt);
	}
	for (std::size_t sent = 0; sent < request.size(); ) {
		if (!Ready(socket, true, until)) {
			return(std::nullopt);
		}
		int const size = send(socket, request.data() + sent, static_cast<int>(request.size() - sent), 0);
		if (size <= 0) {
			return(std::nullopt);
		}
		sent += static_cast<std::size_t>(size);
	}
	std::string received;
	for (int reads = 0; reads < READS_MAX && Ready(socket, false, until); ++reads) {
		std::array<char, 4096> buffer;
		int const size = recv(socket, buffer.data(), static_cast<int>(buffer.size()), 0);
		if (size < 0 || received.size() + static_cast<std::size_t>(size) > HTTP_REPLY_MAX) {
			return(std::nullopt);
		}
		received.append(buffer.data(), static_cast<std::size_t>(size));
		HttpReplyType reply;
		HttpState const state = Read_Http_Reply(received, size == 0, reply);
		if (state == HttpState::DONE) {
			return(reply);
		}
		if (state == HttpState::BAD) {
			return(std::nullopt);
		}
	}
	return(std::nullopt);
}


SoapReplyType WorkerClass::Command(std::string_view action, std::string const & arguments) const
{
	std::string const name(action);
	std::string const body = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
		"s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + name + " xmlns:u=\"" + Control.Service + "\">"
		+ arguments + "</u:" + name + "></s:Body></s:Envelope>\r\n";
	std::optional<HttpReplyType> const reply = Exchange(Control.Url.Server, "POST " + Control.Url.Path + " HTTP/1.1\r\nHost: "
		+ Address_Text(Control.Url.Server) + ":" + std::to_string(Control.Url.Server.Port)
		+ "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + Control.Service + "#" + name
		+ "\"\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);

	SoapReplyType result;
	if (!reply) {
		return(result);
	}
	NameValueParserData data;
	ParseNameValue(reply->Body.data(), static_cast<int>(reply->Body.size()), &data);
	auto const value = [&data](char const * key) {
		char const * const text = GetValueFromNameValueList(&data, key);
		return(text != nullptr ? Trim(text) : std::string_view());
	};
	result.Answered = true;
	if (reply->Status != 200) {
		result.Error = static_cast<int>(std::clamp<std::uint32_t>(Read_Number(value("errorCode")).value_or(1), 1, 9999));
	}
	result.Address = value("NewExternalIPAddress").substr(0, 16);
	result.Client = value("NewInternalClient").substr(0, 16);
	result.ClientPort = Read_Number(value("NewInternalPort")).value_or(0);
	result.Lease = Read_Number(value("NewLeaseDuration")).value_or(0);
	ClearNameValueList(&data);
	return(result);
}


SoapReplyType WorkerClass::Entry_Command(std::string_view action) const
{
	return(Command(action, "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(Wanted)
		+ "</NewExternalPort><NewProtocol>UDP</NewProtocol>"));
}


class PortMapperClass final : public PortMapperInterface
{
	public:
		explicit PortMapperClass(PortMapperSetupType setup) : Setup(std::move(setup)) {}
		~PortMapperClass(void) override {Close();}
		PortMapperClass(PortMapperClass const &) = delete;
		PortMapperClass & operator = (PortMapperClass const &) = delete;

		void Open(std::uint16_t port, TimeType now) override;
		void Tick(TimeType) override {}
		void Close(void) override;
		EndpointType External(void) const override;

	private:
		PortMapperSetupType const Setup;
		std::shared_ptr<StateType> State;
		std::uint16_t Port = 0;
};


void Finish(StateType & state)
{
	std::lock_guard const lock(state.Lock);
	state.External = {};
	state.Finished = true;
	if (state.Stop) {
		--Closing;
	}
}


void PortMapperClass::Open(std::uint16_t port, TimeType)
{
	if (State != nullptr && port == Port) {
		return;
	}
	Close();
	if (!Is_Mappable_Port(port)) {
		return;
	}
	try {
		std::shared_ptr<StateType> state = std::make_shared<StateType>();
		std::thread([state, port, setup = Setup] {
			try {
				WSADATA data;
				if (WSAStartup(MAKEWORD(2, 2), &data) == 0) {
					WorkerClass(setup, port, *state).Run();
					WSACleanup();
				}
			} catch (...) {
			}
			Finish(*state);
		}).detach();
		State = std::move(state);
		Port = port;
	} catch (...) {
	}
}


void PortMapperClass::Close(void)
{
	if (State == nullptr) {
		return;
	}
	{
		std::lock_guard const lock(State->Lock);
		if (!State->Finished) {
			State->Stop = true;
			++Closing;
		}
	}
	State->Wake.notify_all();
	State.reset();
}


EndpointType PortMapperClass::External(void) const
{
	if (State == nullptr) {
		return{};
	}
	std::lock_guard const lock(State->Lock);
	return(State->External);
}

}	// namespace


std::unique_ptr<PortMapperInterface> Make_Port_Mapper(void)
{
	return(Make_Port_Mapper(PortMapperSetupType()));
}


std::unique_ptr<PortMapperInterface> Make_Port_Mapper(PortMapperSetupType setup)
{
	return(std::make_unique<PortMapperClass>(std::move(setup)));
}


bool Finish_Port_Mappers(std::uint32_t milliseconds)
{
	TimeType const until = Now() + milliseconds;
	while (Closing != 0) {
		if (Now() >= until) {
			return(false);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return(true);
}


bool Find_Gateway(EndpointType & gateway, EndpointType & own)
{
	// Any address of the Internet will do to look up the way there; this one is kept for examples.
	EndpointType outside;
	outside.Address = {198, 51, 100, 1};
	SOCKADDR_INET to = {};
	SOCKADDR_INET source = {};
	MIB_IPFORWARD_ROW2 route = {};
	to.Ipv4 = To_Socket_Address(outside);
	if (GetBestRoute2(nullptr, 0, nullptr, &to, 0, &route, &source) != NO_ERROR || route.NextHop.si_family != AF_INET) {
		return(false);
	}
	gateway = From_Socket_Address(route.NextHop.Ipv4);
	own = From_Socket_Address(source.Ipv4);
	return(Is_Private(gateway));
}


HttpState Read_Http_Reply(std::string_view received, bool ended, HttpReplyType & reply)
{
	std::size_t const crlf = received.find("\r\n\r\n");
	std::size_t const lf = received.find("\n\n");
	if (std::min(crlf, lf) > HEADER_MAX) {
		return(ended || received.size() > HEADER_MAX ? HttpState::BAD : HttpState::MORE);
	}
	std::string_view const headers = received.substr(0, std::min(crlf, lf));
	std::string_view const body = received.substr(crlf < lf ? crlf + 4 : lf + 2);
	std::optional<std::uint32_t> const status = Read_Number(headers.substr(0, 12).substr(std::min<std::size_t>(headers.size(), 9)));
	if (!headers.starts_with("HTTP/1.") || !status) {
		return(HttpState::BAD);
	}
	reply.Status = static_cast<int>(*status);
	reply.Body.clear();
	if (Same_Word(Find_Header(headers, "transfer-encoding"), "chunked")) {
		HttpState const state = Read_Chunks(body, reply.Body);
		return(ended && state == HttpState::MORE ? HttpState::BAD : state);
	}
	std::string_view const length = Find_Header(headers, "content-length");
	if (length.empty()) {
		reply.Body = ended ? body : std::string_view();
		return(ended ? HttpState::DONE : HttpState::MORE);
	}
	std::optional<std::uint32_t> const size = Read_Number(length);
	if (!size || *size > HTTP_REPLY_MAX || (ended && body.size() < *size)) {
		return(HttpState::BAD);
	}
	if (body.size() < *size) {
		return(HttpState::MORE);
	}
	reply.Body = body.substr(0, *size);
	return(HttpState::DONE);
}


std::optional<RouterUrlType> Read_Router_Url(std::string_view url, EndpointType const & gateway)
{
	std::string const start = "http://" + Address_Text(gateway);
	if (url.size() >= MINIUPNPC_URL_MAXSIZE || !Same_Word(url.substr(0, start.size()), start)
		|| !std::all_of(url.begin(), url.end(), [](char letter) {return(letter > ' ' && letter < 127);})) {
		return(std::nullopt);
	}
	url.remove_prefix(start.size());
	std::size_t const slash = std::min(url.find('/'), url.size());
	std::string_view const port = url.substr(0, slash);

	RouterUrlType result;
	result.Server = gateway;
	result.Server.Port = 80;
	result.Path = slash < url.size() ? url.substr(slash) : std::string_view("/");
	if (!port.empty()) {
		std::optional<std::uint32_t> const number = Read_Number(port.substr(1));
		if (port[0] != ':' || !number || *number == 0 || *number > 65535) {
			return(std::nullopt);
		}
		result.Server.Port = static_cast<std::uint16_t>(*number);
	}
	return(result);
}


std::optional<RouterUrlType> Read_Search_Reply(std::string_view datagram, EndpointType const & gateway)
{
	std::string_view first = datagram;
	std::string_view const line = Take_Line(first);
	if (!line.starts_with("HTTP/1.") || line.substr(0, 12).substr(line.size() > 8 ? 8 : 0) != " 200") {
		return(std::nullopt);
	}
	return(Read_Router_Url(Find_Header(datagram, "location"), gateway));
}


std::vector<RouterControlType> Read_Router_Description(std::string_view xml, RouterUrlType const & from, EndpointType const & gateway)
{
	std::vector<RouterControlType> result;
	if (xml.empty() || xml.size() > HTTP_REPLY_MAX) {
		return(result);
	}
	IGDdatas data = {};
	xmlparser parser = {};
	parser.xmlstart = xml.data();
	parser.xmlsize = static_cast<int>(xml.size());
	parser.data = &data;
	parser.starteltfunc = IGDstartelt;
	parser.endeltfunc = IGDendelt;
	parser.datafunc = IGDdata;
	parsexml(&parser);

	std::string_view const base = Trim(data.urlbase);
	std::optional<RouterUrlType> const server = base.empty() ? from : Read_Router_Url(base, gateway);
	for (IGDdatas_service const * service : {&data.first, &data.second}) {
		std::string_view const type = Trim(service->servicetype);
		std::string_view const path = Trim(service->controlurl);
		if (path.empty() || std::find(std::begin(SERVICES), std::end(SERVICES), type) == std::end(SERVICES)) {
			continue;
		}
		std::string url(path);
		if (!Same_Word(path.substr(0, 7), "http://")) {
			if (!server) {
				continue;
			}
			url = "http://" + Address_Text(gateway) + ":" + std::to_string(server->Server.Port) + (path[0] == '/' ? "" : "/") + url;
		}
		std::optional<RouterUrlType> const control = Read_Router_Url(url, gateway);
		if (control) {
			result.push_back({*control, std::string(type)});
		}
	}
	return(result);
}

}
