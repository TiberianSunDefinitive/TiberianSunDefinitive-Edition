/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The WinHTTP connection and the note carrier on top of it, against noteserver.mjs on loopback.

#include "p2pwebsocket.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>
#include <thread>

using namespace P2P;
using StateType = WebSocketInterface::StateType;

namespace {

int Failures = 0;
std::string Base;


void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


TimeType Clock(void)
{
	return(static_cast<TimeType>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()));
}


// Runs until the condition holds, at most for the time given.
template<typename CONDITION>
bool Wait(TimeType limit, CONDITION condition)
{
	for (TimeType end = Clock() + limit; Clock() < end; std::this_thread::sleep_for(std::chrono::milliseconds(2))) {
		if (condition()) return(true);
	}
	return(false);
}


bool Settles(std::string const & url, StateType wanted, TimeType limit = 3000)
{
	std::unique_ptr<WebSocketInterface> socket = Open_Web_Socket(url);
	return(socket ? Wait(limit, [&]() {return(socket->State() == wanted);}) : wanted == StateType::CLOSED);
}


void Test_Url(void)
{
	std::optional<SocketUrlType> url = Parse_Socket_Url("wss://a-b.example.org:8443/x/y");
	Check(url && url->IsSecure && url->Host == "a-b.example.org" && url->Port == 8443 && url->Path == "/x/y", "an address with port and path");
	url = Parse_Socket_Url("wss://example.org");
	Check(url && url->Port == 443 && url->Path == "/", "an address without them");
	Check(Parse_Socket_Url("ws://127.0.0.1:81") && Parse_Socket_Url("ws://127.8.0.2"), "unencrypted to this PC");
	bool is_strict = true;
	for (char const * bad : {"", "wss://", "http://a.org", "ws://a.org", "ws://192.168.1.1", "ws://127.evil.org", "ws://127.0.0.1.evil.org", "wss://a.org:0", "wss://a.org:65536", "wss://a.org:", "wss://a.org:1x",
		"wss://u@a.org", "wss://a.org/?q", "wss://a.org/ b", "wss://a.org\r\nX: y", "wss://A.org", "wss://a.org/\x80", "wss://.org", "wss://[::1]/"}) {
		if (Parse_Socket_Url(bad)) is_strict = false;
	}
	Check(is_strict && !Parse_Socket_Url("wss://" + std::string(300, 'a')) && !Open_Web_Socket("ws://a.org"), "other addresses are refused");
}


void Test_Socket(void)
{
	std::unique_ptr<WebSocketInterface> socket = Open_Web_Socket(Base + "/plain");
	Check(socket && !socket->Send("early") && Wait(3000, [&]() {return(socket->State() == StateType::OPEN);}), "it opens");
	Check(std::abs(socket->Server_Seconds() - static_cast<std::int64_t>(std::time(nullptr))) <= 2, "the server's time is read");
	std::unique_ptr<WebSocketInterface> timeless = Open_Web_Socket(Base + "/nodate");
	Check(Wait(3000, [&]() {return(timeless->State() == StateType::OPEN);}) && timeless->Server_Seconds() == 0, "a server without the time");

	socket->Send("[\"FLOOD\",3000]");
	int next = 0;
	bool is_ordered = true;
	std::string text;
	Wait(5000, [&]() {
		while (socket->Receive(text)) {
			if (!text.starts_with("[" + std::to_string(next) + ",") || text.size() < 1000) is_ordered = false;
			next++;
		}
		return(next == 3000);
	});
	Check(next == 3000 && is_ordered, "3000 messages at once arrive whole and in order");

	Check(Settles(Base + "/refuse", StateType::CLOSED), "a refusal closes it");
	Check(Settles(Base + "/redirect", StateType::CLOSED), "it does not follow a server elsewhere");
	Check(Settles(Base + "/wrongkey", StateType::CLOSED), "a reply to another request is refused");
	Check(!Settles(Base + "/silent", StateType::OPEN, 300), "a server that never answers");

	for (int round = 0; round < 100; round++) {
		std::unique_ptr<WebSocketInterface> hasty = Open_Web_Socket(Base + "/plain");
		if (!hasty) continue;
		std::this_thread::sleep_for(std::chrono::microseconds(round * 100));
		hasty->Send("[\"FLOOD\",10]");
	}
	Check(true, "100 connections destroyed at any moment");
}


void Test_Carrier(void)
{
	std::vector<NoteServerType> list;
	for (char const * path : {"/plain", "/parts", "/big", "/refuse", "/redirect", "/vanish", "/goodbye", "/wrongkey"}) {
		list.push_back({static_cast<std::uint8_t>(list.size() + 1), 0, Base + path});
	}
	std::mt19937 engine(4);
	RandomType random = [&engine](std::span<std::uint8_t> out) {
		for (std::uint8_t & byte : out) byte = static_cast<std::uint8_t>(engine());
	};
	std::string const TAG(64, 'd');
	std::vector<NoteType> got;
	NoteCarrierClass host(Open_Web_Socket, random, 23456, [&got](NoteType const & note) {got.push_back(note);});
	NoteCarrierClass guest(Open_Web_Socket, random, 23456, [](NoteType const &) {});
	host.Listen({TAG});
	host.Choose(list);
	Wait(8000, [&]() {
		host.Tick(Clock());
		return(!host.Is_Choosing());
	});
	int working = 0;
	for (NoteServerReportType const & entry : host.Report()) {
		if (entry.IsWorking && entry.Id <= 3) working++;
		if (entry.IsWorking && entry.Id > 3) working = -100;
	}
	Check(working == 3, "the carrier finds the three servers that work");

	guest.Use({list[0], list[1], list[2]});
	BytesType note(1023);
	random(note);
	for (int count = 0; count < 3; count++) {
		guest.Post(TAG, note);
	}
	bool is_done = Wait(8000, [&]() {
		host.Tick(Clock());
		guest.Tick(Clock());
		return(got.size() >= 3);
	});
	Wait(300, [&]() {
		host.Tick(Clock());
		return(false);
	});
	Check(is_done && got.size() == 3 && std::all_of(got.begin(), got.end(), [&note](NoteType const & one) {return(one.Bytes == note);}), "three notes arrive once each");
}

}


int main(int argc, char * * argv)
{
	if (argc != 2) return(2);
	Base = std::string("ws://127.0.0.1:") + argv[1];
	Test_Url();
	Test_Socket();
	Test_Carrier();
	std::printf("%s\n", Failures == 0 ? "All passed." : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
