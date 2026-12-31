/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The port mapper against a router that is played here, on 127.0.0.2, for all three protocols.
// 127.0.0.3 plays a stranger in the same network. Nothing outside 127.0.0.0/8 may be contacted.

#include "p2pportclient.h"
#include "upnpreplyparse.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <thread>

using namespace P2P;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t PATIENCE = 40;
constexpr std::uint32_t LEASE_SECOND = 10;
constexpr std::uint16_t GAME_PORT = 41234;
constexpr char const * OWN = "127.0.0.1";
constexpr char const * ROUTER = "127.0.0.2";
constexpr char const * STRANGER = "127.0.0.3";

std::atomic<int> Failures = 0;
std::atomic<int> Contacts = 0;
std::atomic<int> Outside = 0;
std::atomic<long long> LongestCall = 0;

// Scenarios with a router each run side by side.
std::vector<std::thread> Scenarios;


void Check(bool good, char const * scenario, char const * what)
{
	if (!good) {
		++Failures;
		std::printf("FAILED: %s: %s\n", scenario, what);
	}
}


sockaddr_in Address(char const * text, std::uint16_t port)
{
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_port = htons(port);
	inet_pton(AF_INET, text, &address.sin_addr);
	return(address);
}


EndpointType Endpoint(char const * text, std::uint16_t port)
{
	EndpointType endpoint;
	inet_pton(AF_INET, text, endpoint.Address.data());
	endpoint.Port = port;
	return(endpoint);
}


SOCKET Open_Socket(int type, char const * at, std::uint16_t & port)
{
	SOCKET const handle = socket(AF_INET, type, 0);
	sockaddr_in address = Address(at, 0);
	int size = sizeof(address);
	if (bind(handle, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0
		|| (type == SOCK_STREAM && listen(handle, 8) != 0)
		|| getsockname(handle, reinterpret_cast<sockaddr *>(&address), &size) != 0) {
		std::printf("FAILED: no loopback socket\n");
		std::exit(1);
	}
	port = ntohs(address.sin_port);
	return(handle);
}


enum class WayType {NONE, SILENT, REFUSE, GRANT, WRONG_KEY, OVERSIZED, ONLY_STRANGER};
enum class HttpType {NORMAL, CHUNKED, STALL, DRIP, ENDLESS, CLAIM};
enum class LocationType {OWN, STRANGER, NAME, FROM_STRANGER};

struct BehaviourType
{
	WayType Pcp = WayType::NONE;		// NONE answers that it speaks only the other version.
	WayType Pmp = WayType::NONE;
	bool Upnp = false;
	std::uint32_t Lifetime = 0;			// Zero grants what was asked for.
	std::uint16_t OtherPort = 0;
	HttpType Http = HttpType::NORMAL;
	LocationType Location = LocationType::OWN;
	std::string Control = "/control";
	std::string Base;
	int AddError = 0;
	bool IsForever = false;				// Agrees to a lease and keeps the port open for good.
	bool HasLookup = true;
	int StallAdd = 0;					// Milliseconds before the answer to the first AddPortMapping.
};

struct MappingType
{
	std::string Client;
	std::uint16_t Port = 0;
	std::uint32_t Lease = 0;

	bool operator == (MappingType const &) const = default;
};


class RouterClass
{
	public:
		explicit RouterClass(BehaviourType behaviour) : Behaviour(std::move(behaviour))
		{
			Map = Open_Socket(SOCK_DGRAM, ROUTER, MapPort);
			Search = Open_Socket(SOCK_DGRAM, ROUTER, SearchPort);
			Http = Open_Socket(SOCK_STREAM, ROUTER, HttpPort);
			Stranger = Open_Socket(SOCK_DGRAM, STRANGER, StrangerPort);
			StrangerHttp = Open_Socket(SOCK_STREAM, STRANGER, StrangerHttpPort);
			Thread = std::thread([this] {Run();});
		}
		~RouterClass(void)
		{
			Stop = true;
			Thread.join();
			for (SOCKET handle : {Map, Search, Http, Stranger, StrangerHttp}) {
				closesocket(handle);
			}
		}

		std::map<std::uint16_t, MappingType> Mappings(void) {std::lock_guard const lock(Lock); return(Table);}
		void Add(std::uint16_t port, MappingType mapping) {std::lock_guard const lock(Lock); Table[port] = std::move(mapping);}

		std::uint16_t MapPort = 0;
		std::uint16_t SearchPort = 0;
		std::uint16_t HttpPort = 0;
		std::uint16_t StrangerPort = 0;
		std::uint16_t StrangerHttpPort = 0;
		std::atomic<int> Grants = 0;		// Of any protocol, renewals included.
		std::atomic<int> Removals = 0;
		std::atomic<int> MapRequests = 0;
		std::atomic<int> Searches = 0;
		std::atomic<int> Downloads = 0;
		std::atomic<int> Adds = 0;
		std::atomic<int> StrangerVisits = 0;
		std::atomic<int> Visits = 0;			// Finished ones.
		std::atomic<long long> LongestVisit = 0;

	private:
		void Run(void);
		void On_Map(void);
		void On_Search(void);
		void On_Http(void);
		std::string Description(void) const;
		std::string Soap(std::string const & request);
		std::vector<std::uint8_t> Grant_Reply(std::vector<std::uint8_t> const & request, bool wrongkey);

		BehaviourType const Behaviour;
		SOCKET Map, Search, Http, Stranger, StrangerHttp;
		std::atomic<bool> Stop = false;
		std::mutex Lock;
		std::map<std::uint16_t, MappingType> Table;
		std::thread Thread;
};


void RouterClass::Run(void)
{
	while (!Stop) {
		fd_set ready;
		FD_ZERO(&ready);
		for (SOCKET handle : {Map, Search, Http, StrangerHttp}) {
			FD_SET(handle, &ready);
		}
		timeval const wait = {0, 5000};
		if (select(0, &ready, nullptr, nullptr, &wait) <= 0) {
			continue;
		}
		if (FD_ISSET(Map, &ready)) {
			On_Map();
		}
		if (FD_ISSET(Search, &ready)) {
			On_Search();
		}
		if (FD_ISSET(Http, &ready)) {
			On_Http();
		}
		if (FD_ISSET(StrangerHttp, &ready)) {
			++StrangerVisits;
			closesocket(accept(StrangerHttp, nullptr, nullptr));
		}
	}
}


void Put(std::vector<std::uint8_t> & out, std::uint32_t value, int bytes)
{
	while (bytes-- > 0) {
		out.push_back(static_cast<std::uint8_t>(value >> (8 * bytes)));
	}
}


// Written from the RFCs, not with the game's own message code.
std::vector<std::uint8_t> RouterClass::Grant_Reply(std::vector<std::uint8_t> const & request, bool wrongkey)
{
	bool const pcp = request[0] == 2;
	std::size_t const at = pcp ? 40 : 4;
	std::uint32_t const asked = pcp ? request[4] << 24 | request[5] << 16 | request[6] << 8 | request[7]
		: request[8] << 24 | request[9] << 16 | request[10] << 8 | request[11];
	std::uint16_t const inside = static_cast<std::uint16_t>(request[at] << 8 | request[at + 1]);
	std::uint16_t outside = static_cast<std::uint16_t>(request[at + 2] << 8 | request[at + 3]);
	std::uint32_t const lifetime = asked != 0 && Behaviour.Lifetime != 0 ? Behaviour.Lifetime : asked;
	if (Behaviour.OtherPort != 0) {
		outside = Behaviour.OtherPort;
	}
	if (!wrongkey) {
		std::lock_guard const lock(Lock);
		if (asked == 0) {
			++Removals;
			std::erase_if(Table, [inside](auto const & entry) {return(entry.second.Port == inside && entry.second.Client == OWN);});
		} else {
			++Grants;
			Table[outside] = {OWN, inside, lifetime};
		}
	}
	std::vector<std::uint8_t> reply;
	if (pcp) {
		Put(reply, 0x02810000, 4);
		Put(reply, lifetime, 4);
		Put(reply, 1000, 4);
		reply.resize(24);
		reply.insert(reply.end(), request.begin() + 24, request.begin() + 42);
		reply[24] ^= wrongkey ? 1 : 0;
		Put(reply, outside, 2);
		reply.resize(54);
		Put(reply, 0xFFFF, 2);
		Put(reply, 0xCB007107, 4);
	} else {
		Put(reply, 0x00810000, 4);
		Put(reply, 1000, 4);
		Put(reply, wrongkey ? inside + 1 : inside, 2);
		Put(reply, asked != 0 ? outside : 0, 2);
		Put(reply, lifetime, 4);
	}
	return(reply);
}


void RouterClass::On_Map(void)
{
	std::vector<std::uint8_t> request(2048);
	sockaddr_in from = {};
	int length = sizeof(from);
	int const size = recvfrom(Map, reinterpret_cast<char *>(request.data()), 2048, 0, reinterpret_cast<sockaddr *>(&from), &length);
	if (size < 2) {
		return;
	}
	request.resize(static_cast<std::size_t>(size));
	++MapRequests;
	bool const pcp = request[0] == 2;
	bool const address = !pcp && request[1] == 0;
	std::vector<std::uint8_t> reply;
	SOCKET by = Map;
	switch (pcp ? Behaviour.Pcp : Behaviour.Pmp) {
		case WayType::NONE:
			Put(reply, pcp ? 0x00800001 : 0x02800001, 4);
			Put(reply, 1000, 4);
			break;

		case WayType::SILENT:
			return;

		case WayType::REFUSE:
			Put(reply, pcp ? 0x02810002 : (address ? 0x00800002 : 0x00810002), 4);
			Put(reply, 0, 4);
			Put(reply, 1000, 4);
			if (pcp) {
				reply.resize(24);
				reply.insert(reply.end(), request.begin() + 24, request.end());
			}
			break;

		case WayType::OVERSIZED:
			reply.assign(60000, 0x81);
			break;

		case WayType::ONLY_STRANGER:
			by = Stranger;
			[[fallthrough]];

		case WayType::GRANT:
		case WayType::WRONG_KEY:
			if (address) {
				Put(reply, 0x00800000, 4);
				Put(reply, 1000, 4);
				Put(reply, 0xCB007107, 4);
			} else {
				reply = Grant_Reply(request, by == Stranger ? false : (pcp ? Behaviour.Pcp : Behaviour.Pmp) == WayType::WRONG_KEY);
			}
			break;
	}
	sendto(by, reinterpret_cast<char const *>(reply.data()), static_cast<int>(reply.size()), 0, reinterpret_cast<sockaddr *>(&from), sizeof(from));
}


void RouterClass::On_Search(void)
{
	char buffer[2048];
	sockaddr_in from = {};
	int length = sizeof(from);
	int const size = recvfrom(Search, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr *>(&from), &length);
	++Searches;
	if (!Behaviour.Upnp || size < 9 || std::memcmp(buffer, "M-SEARCH ", 9) != 0) {
		return;
	}
	std::string host = ROUTER;
	std::uint16_t port = HttpPort;
	if (Behaviour.Location == LocationType::STRANGER) {
		host = STRANGER;
		port = StrangerHttpPort;
	} else if (Behaviour.Location == LocationType::NAME) {
		host = "localhost";
	}
	std::string const reply = "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nLocation:  http://"
		+ host + ":" + std::to_string(port) + "/root.xml\r\nEXT:\r\n\r\n";
	sendto(Behaviour.Location == LocationType::FROM_STRANGER ? Stranger : Search, reply.data(), static_cast<int>(reply.size()), 0,
		reinterpret_cast<sockaddr *>(&from), sizeof(from));
}


std::string RouterClass::Description(void) const
{
	return("<?xml version=\"1.0\"?>\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\">" + (Behaviour.Base.empty() ? "" : "<URLBase>" + Behaviour.Base + "</URLBase>")
		+ "<device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><deviceList><device><serviceList>"
		"<service><serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType><controlURL>/common</controlURL></service>"
		"<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId>"
		"<controlURL>" + Behaviour.Control + "</controlURL><eventSubURL>/event</eventSubURL><SCPDURL>/scpd.xml</SCPDURL></service>"
		"</serviceList></device></deviceList></device></root>");
}


std::string Between(std::string const & text, std::string const & name)
{
	std::size_t const first = text.find("<" + name + ">");
	std::size_t const last = text.find("</" + name + ">");
	if (first == std::string::npos || last == std::string::npos) {
		return{};
	}
	return(text.substr(first + name.size() + 2, last - first - name.size() - 2));
}


// The reply's body; a fault starts with its number.
std::string RouterClass::Soap(std::string const & request)
{
	auto const fault = [](int code) {
		return(std::to_string(code) + "<s:Envelope><s:Body><s:Fault><detail><UPnPError><errorCode>" + std::to_string(code)
			+ "</errorCode><errorDescription>no</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>");
	};
	auto const answer = [](std::string const & name, std::string const & values) {
		return("<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:" + name + "Response xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
			+ values + "</u:" + name + "Response></s:Body></s:Envelope>");
	};
	std::string const action = "SOAPAction: \"urn:schemas-upnp-org:service:WANIPConnection:1#";
	std::size_t const at = request.find(action);
	if (at == std::string::npos) {
		return(fault(401));
	}
	std::string const name = request.substr(at + action.size(), request.find('"', at + action.size()) - at - action.size());
	std::uint16_t const outside = static_cast<std::uint16_t>(std::atoi(Between(request, "NewExternalPort").c_str()));
	if (name == "GetExternalIPAddress") {
		return(answer(name, "<NewExternalIPAddress>203.0.113.7</NewExternalIPAddress>"));
	}
	if (Between(request, "NewProtocol") != "UDP" || outside == 0) {
		return(fault(402));
	}
	if (name == "AddPortMapping" && Behaviour.StallAdd != 0 && Adds == 0) {
		++Adds;
		for (int wait = 0; wait < Behaviour.StallAdd && !Stop; wait += 5) {
			std::this_thread::sleep_for(5ms);
		}
	}
	std::lock_guard const lock(Lock);
	auto const entry = Table.find(outside);
	if (name == "GetSpecificPortMappingEntry") {
		if (!Behaviour.HasLookup) {
			return(fault(401));
		}
		if (entry == Table.end()) {
			return(fault(714));
		}
		return(answer(name, "<NewInternalPort>" + std::to_string(entry->second.Port) + "</NewInternalPort><NewInternalClient>" + entry->second.Client
			+ "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>x</NewPortMappingDescription><NewLeaseDuration>"
			+ std::to_string(entry->second.Lease) + "</NewLeaseDuration>"));
	}
	if (name == "DeletePortMapping") {
		++Removals;
		return(Table.erase(outside) != 0 ? answer(name, "") : fault(714));
	}
	if (name != "AddPortMapping") {
		return(fault(401));
	}
	++Adds;
	std::uint32_t const lease = static_cast<std::uint32_t>(std::atoi(Between(request, "NewLeaseDuration").c_str()));
	if (Behaviour.AddError != 0) {
		return(fault(Behaviour.AddError));
	}
	if (entry != Table.end() && entry->second.Client != Between(request, "NewInternalClient")) {
		return(fault(718));
	}
	++Grants;
	Table[outside] = {Between(request, "NewInternalClient"), static_cast<std::uint16_t>(std::atoi(Between(request, "NewInternalPort").c_str())),
		Behaviour.IsForever ? 0 : (Behaviour.Lifetime != 0 ? Behaviour.Lifetime : lease)};
	return(answer(name, ""));
}


void RouterClass::On_Http(void)
{
	SOCKET const peer = accept(Http, nullptr, nullptr);
	auto const start = std::chrono::steady_clock::now();
	DWORD const timeout = 200;
	setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char const *>(&timeout), sizeof(timeout));
	std::string request;
	char buffer[4096];
	for (;;) {
		std::size_t const end = request.find("\r\n\r\n");
		std::size_t const length = request.find("Content-Length: ");
		if (end != std::string::npos && (length == std::string::npos || request.size() >= end + 4 + static_cast<std::size_t>(std::atoi(request.c_str() + length + 16)))) {
			break;
		}
		int const size = recv(peer, buffer, sizeof(buffer), 0);
		if (size <= 0) {
			break;
		}
		request.append(buffer, static_cast<std::size_t>(size));
	}
	auto const say = [peer](std::string const & text) {
		return(send(peer, text.data(), static_cast<int>(text.size()), 0) > 0);
	};
	std::string body;
	std::string status = "200 OK";
	if (request.starts_with("GET /root.xml ")) {
		++Downloads;
		body = Description();
	} else if (request.starts_with("POST /control ")) {
		body = Soap(request);
		if (body[0] != '<') {
			body.erase(0, 3);
			status = "500 Internal Server Error";
		}
	} else {
		status = "404 Not Found";
	}
	std::string const head = "HTTP/1.1 " + status + "\r\nContent-Type: text/xml\r\n";
	switch (Behaviour.Http) {
		case HttpType::NORMAL:
			say(head + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
			break;

		case HttpType::CHUNKED:
			{
				std::string text = head + "Transfer-Encoding: chunked\r\n\r\n";
				for (std::size_t at = 0; at < body.size(); at += 50) {
					char size[16];
					std::snprintf(size, sizeof(size), "%zX\r\n", std::min<std::size_t>(50, body.size() - at));
					text += size + body.substr(at, 50) + "\r\n";
				}
				text += "0\r\n\r\n";
				say(text.substr(0, 300));
				std::this_thread::sleep_for(3ms);
				say(text.substr(std::min<std::size_t>(300, text.size())));
			}
			break;

		case HttpType::STALL:
			while (!Stop && recv(peer, buffer, sizeof(buffer), 0) < 0 && WSAGetLastError() == WSAETIMEDOUT) {
			}
			break;

		case HttpType::DRIP:
			while (!Stop && say("H")) {
				std::this_thread::sleep_for(2ms);
			}
			break;

		case HttpType::ENDLESS:
			say(head + "\r\n");
			while (!Stop && say(std::string(4096, ' '))) {
			}
			break;

		case HttpType::CLAIM:
			say(head + "Content-Length: 4294967295\r\n\r\n" + body);
			break;
	}
	shutdown(peer, SD_SEND);
	closesocket(peer);
	LongestVisit = std::max<long long>(LongestVisit, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
	++Visits;
}


template<class FUNCTION>
auto Timed(FUNCTION function)
{
	struct TimerType
	{
		std::chrono::steady_clock::time_point Start = std::chrono::steady_clock::now();
		~TimerType(void)
		{
			long long const time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - Start).count();
			long long longest = LongestCall;
			while (time > longest && !LongestCall.compare_exchange_weak(longest, time)) {
			}
		}
	} const timer;
	return(function());
}


std::unique_ptr<PortMapperInterface> Start(RouterClass const & router, std::uint16_t port = GAME_PORT)
{
	PortMapperSetupType setup;
	setup.Gateway = Endpoint(ROUTER, router.MapPort);
	setup.Own = Endpoint(OWN, 0);
	setup.Discovery = Endpoint(ROUTER, router.SearchPort);
	setup.Patience = PATIENCE;
	setup.LeaseSecond = LEASE_SECOND;
	setup.May_Contact = [](EndpointType const & to) {
		++Contacts;
		bool const good = !to.IsV6 && to.Address[0] == 127;
		Outside += good ? 0 : 1;
		return(good);
	};
	std::unique_ptr<PortMapperInterface> mapper = Make_Port_Mapper(setup);
	Timed([&] {mapper->Open(port, 0);});
	return(mapper);
}


template<class FUNCTION>
bool Wait(FUNCTION function, std::chrono::milliseconds limit = 10s)
{
	auto const until = std::chrono::steady_clock::now() + limit;
	while (!function()) {
		if (std::chrono::steady_clock::now() >= until) {
			return(false);
		}
		std::this_thread::sleep_for(2ms);
	}
	return(true);
}


bool Is_Mapped(PortMapperInterface & mapper)
{
	return(Timed([&] {mapper.Tick(0); return(mapper.External().Is_Set());}));
}


void Finish(std::unique_ptr<PortMapperInterface> & mapper, char const * name)
{
	Timed([&] {mapper.reset();});
	Check(Finish_Port_Mappers(5000), name, "the thread ends soon after closing");
}


void Mapping_Scenario(char const * name, BehaviourType const & behaviour, std::uint16_t outside)
{
	RouterClass router(behaviour);
	std::unique_ptr<PortMapperInterface> mapper = Start(router);
	Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "the port is opened");
	Check(mapper->External() == Endpoint("203.0.113.7", outside), name, "address and port are the router's");
	std::map<std::uint16_t, MappingType> const table = router.Mappings();
	Check(table.size() == 1 && table.contains(outside) && table.at(outside).Port == GAME_PORT && table.at(outside).Client == OWN, name, "the router holds one mapping");
	Check(table.contains(outside) && table.at(outside).Lease > 0 && table.at(outside).Lease <= 3600, name, "at most an hour");
	Finish(mapper, name);
	Check(router.Mappings().empty(), name, "the mapping is removed");
}


void Expect_Mapping(char const * name, BehaviourType const & behaviour, std::uint16_t outside)
{
	Scenarios.emplace_back([=] {Mapping_Scenario(name, behaviour, outside);});
}


// The router must have been asked, nothing may be reported and nothing of ours may stay open.
template<class FUNCTION>
void Nothing_Scenario(char const * name, BehaviourType const & behaviour, FUNCTION reached)
{
	RouterClass router(behaviour);
	std::unique_ptr<PortMapperInterface> mapper = Start(router);
	bool mapped = false;
	Check(Wait([&] {mapped |= Is_Mapped(*mapper); return(reached(router));}), name, "the test got as far as intended");
	for (int step = 0; step < 100; ++step) {
		std::this_thread::sleep_for(2ms);
		mapped |= Is_Mapped(*mapper);
	}
	Check(!mapped, name, "no mapping is reported");
	Finish(mapper, name);
	Check(router.Mappings().empty(), name, "nothing stays open");
	Check(router.StrangerVisits == 0, name, "the stranger is not visited");
}


template<class FUNCTION>
void Expect_Nothing(char const * name, BehaviourType const & behaviour, FUNCTION reached)
{
	Scenarios.emplace_back([=] {Nothing_Scenario(name, behaviour, reached);});
}


void Join_Scenarios(void)
{
	for (std::thread & scenario : Scenarios) {
		scenario.join();
	}
	Scenarios.clear();
}


void Test_Grants(void)
{
	BehaviourType pcp;
	pcp.Pcp = WayType::GRANT;
	Expect_Mapping("PCP", pcp, GAME_PORT);
	pcp.OtherPort = 50505;
	Expect_Mapping("PCP, another port", pcp, 50505);

	BehaviourType pmp;
	pmp.Pmp = WayType::GRANT;
	Expect_Mapping("NAT-PMP", pmp, GAME_PORT);
	pmp.Pcp = WayType::SILENT;
	pmp.OtherPort = 50506;
	Expect_Mapping("NAT-PMP after a silent PCP, another port", pmp, 50506);
	pmp.Pcp = WayType::WRONG_KEY;
	Expect_Mapping("NAT-PMP after a lying PCP", pmp, 50506);

	BehaviourType upnp;
	upnp.Upnp = true;
	Expect_Mapping("UPnP", upnp, GAME_PORT);
	upnp.Http = HttpType::CHUNKED;
	upnp.Control = "control";
	Expect_Mapping("UPnP, chunked, relative path", upnp, GAME_PORT);
	upnp.Pcp = WayType::REFUSE;
	upnp.Pmp = WayType::REFUSE;
	Expect_Mapping("UPnP after two refusals", upnp, GAME_PORT);
	upnp.Pcp = WayType::SILENT;
	upnp.Pmp = WayType::OVERSIZED;
	Expect_Mapping("UPnP after silence and oversized replies", upnp, GAME_PORT);
}


void Test_Refusals(void)
{
	auto const searched = [](RouterClass & router) {return(router.Searches >= 6);};
	auto const added = [](RouterClass & router) {return(router.Adds >= 1);};
	auto const loaded = [](RouterClass & router) {return(router.Downloads >= 1);};

	BehaviourType behaviour;
	Expect_Nothing("nothing offered", behaviour, searched);
	behaviour.Pcp = behaviour.Pmp = WayType::SILENT;
	Expect_Nothing("silent", behaviour, searched);
	behaviour.Pcp = behaviour.Pmp = WayType::REFUSE;
	Expect_Nothing("refused", behaviour, searched);
	behaviour.Pcp = behaviour.Pmp = WayType::WRONG_KEY;
	Expect_Nothing("answers to other questions", behaviour, searched);
	behaviour.Pcp = behaviour.Pmp = WayType::OVERSIZED;
	Expect_Nothing("oversized datagrams", behaviour, searched);

	// The played router notes these grants, so only what the mapper reports is looked at.
	{
		BehaviourType stranger;
		stranger.Pcp = stranger.Pmp = WayType::ONLY_STRANGER;
		Expect_Nothing("answers from a stranger", stranger, searched);
	}
	for (std::uint32_t lifetime : {86400u, 0xFFFFFFFFu, 5u}) {
		BehaviourType lease;
		lease.Pcp = lease.Pmp = WayType::GRANT;
		lease.Upnp = true;
		lease.Lifetime = lifetime;
		if (lifetime == 5) {
			Expect_Nothing("a lease too short", lease, added);
		} else {
			Expect_Nothing("a lease too long", lease, added);
		}
	}
	{
		BehaviourType port;
		port.Pcp = port.Pmp = WayType::GRANT;
		port.OtherPort = 1234;
		Expect_Nothing("the LAN lobby's port", port, searched);
	}

	BehaviourType upnp;
	upnp.Upnp = true;
	upnp.AddError = 725;
	Expect_Nothing("UPnP, only for good", upnp, added);
	upnp.AddError = 0;
	upnp.IsForever = true;
	Expect_Nothing("UPnP, for good without saying so", upnp, added);
	upnp.IsForever = false;
	upnp.HasLookup = false;
	Expect_Nothing("UPnP, lease cannot be checked", upnp, added);
	upnp.HasLookup = true;

	for (LocationType location : {LocationType::STRANGER, LocationType::NAME, LocationType::FROM_STRANGER}) {
		BehaviourType elsewhere = upnp;
		elsewhere.Location = location;
		Expect_Nothing("UPnP, description elsewhere", elsewhere, [](RouterClass & router) {return(router.Searches >= 6 && router.Downloads == 0);});
	}
	for (char const * control : {"http://127.0.0.3:80/control", "http://127.0.0.2@127.0.0.3/control", "http://localhost/control", "https://127.0.0.2/control", "//127.0.0.3/control"}) {
		BehaviourType elsewhere = upnp;
		elsewhere.Control = control;
		Expect_Nothing("UPnP, control elsewhere", elsewhere, loaded);
	}
	{
		BehaviourType elsewhere = upnp;
		elsewhere.Base = "http://127.0.0.3:80/";
		Expect_Nothing("UPnP, base elsewhere", elsewhere, loaded);
	}
	for (HttpType http : {HttpType::STALL, HttpType::DRIP, HttpType::ENDLESS, HttpType::CLAIM}) {
		BehaviourType bad = upnp;
		bad.Http = http;
		Expect_Nothing("UPnP, bad web server", bad, [](RouterClass & router) {return(router.Visits >= 1 && router.LongestVisit < 1500);});
	}
}


void Test_Forbidden_Ports(void)
{
	char const * const name = "forbidden ports";
	BehaviourType behaviour;
	behaviour.Pcp = WayType::GRANT;
	RouterClass router(behaviour);
	int const before = Contacts;
	for (std::uint16_t port : {std::uint16_t(1234), std::uint16_t(0), std::uint16_t(80)}) {
		std::unique_ptr<PortMapperInterface> mapper = Start(router, port);
		std::this_thread::sleep_for(60ms);
		Check(!Is_Mapped(*mapper), name, "not opened");
		Finish(mapper, name);
	}
	Check(router.MapRequests == 0 && Contacts == before, name, "the router is not even asked");
}


void Test_Renewal(void)
{
	for (int way = 0; way < 3; ++way) {
		char const * const name = way == 0 ? "PCP renewal" : (way == 1 ? "NAT-PMP renewal" : "UPnP renewal");
		BehaviourType behaviour;
		behaviour.Pcp = way == 0 ? WayType::GRANT : WayType::NONE;
		behaviour.Pmp = way == 1 ? WayType::GRANT : WayType::NONE;
		behaviour.Upnp = way == 2;
		behaviour.Lifetime = 60;
		RouterClass router(behaviour);
		std::unique_ptr<PortMapperInterface> mapper = Start(router);
		Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened");
		bool lost = false;
		Check(Wait([&] {lost |= !Is_Mapped(*mapper); return(router.Grants >= 4);}), name, "renewed again and again");
		Check(!lost, name, "never lost in between");
		Finish(mapper, name);
		Check(router.Mappings().empty(), name, "removed");
	}
}


// A router that dies: the mapping may not be reported for longer than its lease.
void Test_Expiry(void)
{
	char const * const name = "router gone";
	BehaviourType behaviour;
	behaviour.Pcp = WayType::GRANT;
	behaviour.Lifetime = 60;
	auto router = std::make_unique<RouterClass>(behaviour);
	std::unique_ptr<PortMapperInterface> mapper = Start(*router);
	Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened");
	router.reset();
	auto const start = std::chrono::steady_clock::now();
	Check(Wait([&] {return(!Is_Mapped(*mapper));}), name, "ends");
	Check(std::chrono::steady_clock::now() - start < 60 * LEASE_SECOND * 1ms + 300ms, name, "ends with its lease");
	Finish(mapper, name);
}


void Test_Occupied(void)
{
	char const * const name = "port in use";
	for (MappingType const & other : {MappingType{"127.0.0.9", GAME_PORT, 0}, MappingType{OWN, GAME_PORT, 0}, MappingType{OWN, 500, 100}}) {
		BehaviourType behaviour;
		behaviour.Upnp = true;
		RouterClass router(behaviour);
		router.Add(GAME_PORT, other);
		std::unique_ptr<PortMapperInterface> mapper = Start(router);
		Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened at another port");
		Check(mapper->External().Port != GAME_PORT, name, "not at the port in use");
		Finish(mapper, name);
		std::map<std::uint16_t, MappingType> const table = router.Mappings();
		Check(table.size() == 1 && table.contains(GAME_PORT) && table.at(GAME_PORT) == other, name, "the other mapping is left alone");
	}

	BehaviourType behaviour;
	behaviour.Upnp = true;
	RouterClass router(behaviour);
	router.Add(GAME_PORT, {OWN, GAME_PORT, 1800});
	std::unique_ptr<PortMapperInterface> mapper = Start(router);
	Check(Wait([&] {return(Is_Mapped(*mapper));}) && mapper->External().Port == GAME_PORT, "left by a crash", "taken over");
	Finish(mapper, "left by a crash");
	Check(router.Mappings().empty(), "left by a crash", "removed");

	MappingType const other = {"127.0.0.9", GAME_PORT, 100};
	mapper = Start(router);
	Check(Wait([&] {return(Is_Mapped(*mapper));}), "taken by another", "opened");
	router.Add(GAME_PORT, other);
	Finish(mapper, "taken by another");
	Check(router.Mappings().size() == 1 && router.Mappings().at(GAME_PORT) == other, "taken by another", "left alone");
}


// Closed while the router is still thinking: it says yes afterwards, and that has to go again.
void Test_Close_While_Asking(void)
{
	char const * const name = "closed while asking";
	BehaviourType behaviour;
	behaviour.Upnp = true;
	behaviour.StallAdd = 100;
	RouterClass router(behaviour);
	std::unique_ptr<PortMapperInterface> mapper = Start(router);
	Check(Wait([&] {return(router.Adds >= 1);}), name, "asked");
	Finish(mapper, name);
	Check(router.Grants >= 1 && router.Mappings().empty(), name, "granted late and removed");
}


void Test_Reopen(void)
{
	char const * const name = "closed and opened again";
	for (int way = 0; way < 2; ++way) {
		BehaviourType behaviour;
		behaviour.Pcp = way == 0 ? WayType::GRANT : WayType::NONE;
		behaviour.Upnp = way == 1;
		RouterClass router(behaviour);
		std::unique_ptr<PortMapperInterface> mapper = Start(router);
		Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened");
		Timed([&] {mapper->Close();});
		Check(!Is_Mapped(*mapper), name, "closed at once");
		Timed([&] {mapper->Open(GAME_PORT, 0);});
		Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened again");
		Check(router.Mappings().size() == 1 && router.Removals >= 1, name, "the old removal did not hit the new mapping");
		Timed([&] {mapper->Open(GAME_PORT + 1, 0);});
		Check(Wait([&] {return(Is_Mapped(*mapper));}), name, "opened for another port");
		std::map<std::uint16_t, MappingType> const table = router.Mappings();
		Check(table.size() == 1 && table.begin()->second.Port == GAME_PORT + 1, name, "only the new port is open");
		Finish(mapper, name);
		Check(router.Mappings().empty(), name, "removed");
	}
}


void Test_Readers(void)
{
	char const * const name = "readers";
	EndpointType const gateway = Endpoint("192.168.1.1", 5351);

	std::optional<RouterUrlType> url = Read_Router_Url("http://192.168.1.1:5000/a/b?c", gateway);
	Check(url && url->Server == Endpoint("192.168.1.1", 5000) && url->Path == "/a/b?c", name, "address with a port");
	url = Read_Router_Url("HTTP://192.168.1.1", gateway);
	Check(url && url->Server.Port == 80 && url->Path == "/", name, "address without port and path");
	for (char const * bad : {"", "http://", "http://192.168.1.10/", "http://192.168.1.1.evil/", "http://192.168.1.1@8.8.8.8/", "http://192.168.1.1:80@8.8.8.8/",
		"http://192.168.1.1:0/", "http://192.168.1.1:65536/", "http://192.168.1.1:/", "http://192.168.001.1/", "https://192.168.1.1/", "http://192.168.1.2/",
		"http://192.168.1.1/a b", "http://192.168.1.1/a\r\nX: y", "http://[::1]/", "//192.168.1.1/", "ftp://192.168.1.1/"}) {
		Check(!Read_Router_Url(bad, gateway), name, bad);
	}
	Check(!Read_Router_Url("http://192.168.1.1/" + std::string(200, 'a'), gateway), name, "address too long");
	Check(!Read_Search_Reply("HTTP/1.", gateway) && !Read_Search_Reply("HTTP/1.1 404 No\r\nLocation: http://192.168.1.1/\r\n\r\n", gateway), name, "no search reply");

	HttpReplyType reply;
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabcd", false, reply) == HttpState::DONE && reply.Status == 200 && reply.Body == "abc", name, "length");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabcd", false, reply) == HttpState::MORE, name, "not all there");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabcd", true, reply) == HttpState::BAD, name, "cut short");
	Check(Read_Http_Reply("HTTP/1.0 200 OK\n\nabcd", true, reply) == HttpState::DONE && reply.Body == "abcd", name, "until the end");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3;x=y\r\nabc\r\n1\r\nd\r\n0\r\n\r\n", false, reply) == HttpState::DONE && reply.Body == "abcd", name, "chunks");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nFFFFFFFF\r\nabc", false, reply) == HttpState::BAD, name, "a chunk too large");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nContent-Length: 4294967299\r\n\r\nabc", false, reply) == HttpState::BAD, name, "a length too large");
	Check(Read_Http_Reply("HTTP/1.1 200 OK\r\nContent-Length: 65537\r\n\r\nabc", false, reply) == HttpState::BAD, name, "a length over the limit");
	Check(Read_Http_Reply(std::string(9000, 'a'), false, reply) == HttpState::BAD, name, "headers without an end");

	// Damaged on purpose: nothing may crash, and no address but the gateway's may come out.
	std::string const service = "<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>http://192.168.1.1:80/c</controlURL></service>";
	std::string const xml = "<?xml version=\"1.0\"?><!-- x --><root a=\"b\"><URLBase>http://192.168.1.1:80/</URLBase><![CDATA[x]]>" + service + service + "</root>";
	RouterUrlType const from = *Read_Router_Url("http://192.168.1.1:80/root", gateway);
	Check(Read_Router_Description(xml, from, gateway).size() == 2, name, "description");
	std::mt19937 random(7101);
	std::string const texts[] = {
		xml,
		"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 12\r\n\r\n3;x=y\r\nabc\r\n1\r\nd\r\n0\r\n\r\n",
		"HTTP/1.1 200 OK\r\nLocation: http://192.168.1.1:80/root\r\n\r\n"
	};
	for (int run = 0; run < 60000; ++run) {
		std::string text = texts[run % 3];
		for (unsigned count = random() % 4; count != 0; --count) {
			std::size_t const at = random() % text.size();
			switch (random() % 4) {
				case 0: text[at] = static_cast<char>(random()); break;
				case 1: text.erase(at, random() % 20 + 1); break;
				case 2: text.insert(at, text.substr(random() % text.size(), random() % 200)); break;
				default: text[at] = "<>/='\" :\r\n.0"[random() % 12]; break;
			}
			if (text.empty()) {
				text = "<";
			}
		}
		// An exact copy on the heap, so that a read past the end is seen by AddressSanitizer.
		std::vector<char> const exact(text.begin(), text.end());
		std::string_view const view(exact.data(), exact.size());
		for (RouterControlType const & control : Read_Router_Description(view, from, gateway)) {
			Check(control.Url.Server.Address == gateway.Address, name, "damaged description stays at the gateway");
		}
		std::optional<RouterUrlType> const location = Read_Search_Reply(view, gateway);
		Check(!location || location->Server.Address == gateway.Address, name, "damaged search reply stays at the gateway");
		NameValueParserData values;
		ParseNameValue(view.data(), static_cast<int>(view.size()), &values);
		ClearNameValueList(&values);
		Read_Http_Reply(view, run % 2 == 0, reply);
		Check(reply.Body.size() <= HTTP_REPLY_MAX, name, "damaged reply stays bounded");
	}
}


// Only looks into this machine's routing table.
void Test_Gateway(void)
{
	EndpointType gateway;
	EndpointType own;
	if (Find_Gateway(gateway, own)) {
		std::uint8_t const one = gateway.Address[0];
		Check(one == 10 || one == 172 || one == 192, "gateway", "a private address");
		Check(own.Address[0] != 0 && own.Address != gateway.Address, "gateway", "own address differs from it");
	} else {
		std::printf("no private default gateway on this machine\n");
	}
	Check(Make_Port_Mapper() != nullptr, "gateway", "the game's own mapper, never opened here");
}

}	// namespace


int main(void)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		return(1);
	}
	Test_Readers();
	Test_Gateway();
	Test_Grants();
	Test_Refusals();
	Join_Scenarios();
	Test_Forbidden_Ports();
	Test_Renewal();
	Test_Expiry();
	Test_Occupied();
	Test_Close_While_Asking();
	Test_Reopen();

	Check(Contacts > 100, "all", "every destination was checked");
	Check(Outside == 0, "all", "nothing outside 127.0.0.0/8");
	Check(LongestCall < 100, "all", "no call waits for the network");
	WSACleanup();
	std::printf("%s: %d destinations checked, longest call %lld ms\n", Failures == 0 ? "PASSED" : "FAILED", Contacts.load(), LongestCall.load());
	return(Failures == 0 ? 0 : 1);
}
