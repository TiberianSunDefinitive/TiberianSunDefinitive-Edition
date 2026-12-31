/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicpipe.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using namespace P2P;

constexpr std::string_view OWN = "0123456789abcdef0123456789abcdef";
constexpr std::string_view PEER = "1123456789abcdef0123456789abcdef";
constexpr std::string_view SOCKET_NAME = "22222222222222222222222222222222";


void Check(bool pass, char const * test)
{
	if (!pass) {
		std::fprintf(stderr, "FAILED %s\n", test);
		std::exit(1);
	}
}


template<typename Predicate>
void Pump(RelayInterface & relay, Predicate done)
{
	ULONGLONG const deadline = GetTickCount64() + 3000;
	while (GetTickCount64() < deadline) {
		relay.Tick();
		if (relay.Error() != RelayError::NONE || done()) return;
		Sleep(1);
	}
	Check(false, "helper deadline");
}


std::unique_ptr<RelayInterface> Open(char const * mode)
{
	Check(SetEnvironmentVariableA("OPENTS_PIPE_CASE", mode) != FALSE, "set up test");
	auto relay = Open_Epic_Relay();
	Check(!relay->Pair(PEER, SOCKET_NAME) && !relay->Send(BytesType{1}), "no data or pair before login");
	Pump(*relay, [&]() {return(!relay->Local_Id().empty());});
	if (relay->Error() == RelayError::NONE) {
		Check(relay->Local_Id() == OWN, "split READY");
		Check(!relay->Pair(OWN, SOCKET_NAME), "no self pairing");
		Check(!relay->Pair(PEER, "bad\ncommand") && !relay->Pair("bad\ncommand", SOCKET_NAME), "validate both IDs");
		Check(relay->Pair(PEER, SOCKET_NAME) && !relay->Pair(PEER, SOCKET_NAME), "only one pair");
		Check(!relay->Connected() && !relay->Send(BytesType{1}), "no data before RELAY");
	}
	return(relay);
}


void Failure(char const * mode, RelayError expected)
{
	auto relay = Open(mode);
	Pump(*relay, []() {return(false);});
	BytesType packet;
	Check(relay->Error() == expected, mode);
	Check(!relay->Connected() && relay->Local_Id().empty() && !relay->Receive(packet) && !relay->Send(BytesType{1}), "failure closes both directions");
}


void Round_Trip(void)
{
	auto relay = Open("echo");
	Pump(*relay, [&]() {return(relay->Connected());});
	Check(relay->Connected(), "confirmed relay");
	Check(!relay->Send(BytesType()) && !relay->Send(BytesType(1101)), "size limit");
	BytesType const first = {0, 0x0a, 0x0d, 0x7f, 0xff};
	BytesType const second(1100, 0xfe);
	Check(relay->Send(first) && relay->Send(second), "queue two packets");
	BytesType packet;
	Pump(*relay, [&]() {return(relay->Receive(packet));});
	Check(packet == first, "binary payload");
	Pump(*relay, [&]() {return(relay->Receive(packet));});
	Check(packet == second, "full-size payload");
}


void Bridge(void)
{
	auto relay = Open("echo");
	Check(!relay->Open_Bridge() && !relay->Hand_Over(1), "no bridge before the relay");
	Pump(*relay, [&]() {return(relay->Connected());});
	Check(!relay->Hand_Over(1), "nothing to hand over yet");
	Check(relay->Open_Bridge() && !relay->Open_Bridge() && !relay->Bridge_Port(), "one bridge");
	Pump(*relay, [&]() {return(relay->Bridge_Port() != 0);});
	Check(relay->Bridge_Port() == 4321, "bridge port");
	BytesType const data = {1, 2};
	BytesType packet;
	Check(relay->Send(data), "the link goes on beside the bridge");
	Pump(*relay, [&]() {return(relay->Receive(packet));});
	Check(packet == data, "data beside the bridge");
	HANDLE const alive = CreateEventA(nullptr, TRUE, FALSE, "Local\\OpenTSPipeTest");
	Check(relay->Hand_Over(GetCurrentProcessId()), "handed over");
	Check(!relay->Connected() && !relay->Bridge_Port() && !relay->Send(data) && !relay->Hand_Over(1), "nothing is left here");
	relay.reset();
	Check(WaitForSingleObject(alive, 3000) == WAIT_OBJECT_0, "the helper outlives the game that started it");
	CloseHandle(alive);

	relay = Open("bad-port");
	Pump(*relay, [&]() {return(relay->Connected());});
	Check(relay->Open_Bridge(), "ask for a bridge");
	Pump(*relay, []() {return(false);});
	Check(relay->Error() == RelayError::PROTOCOL && !relay->Bridge_Port(), "no such port");
}


void Room(void)
{
	constexpr std::string_view OTHER = "33333333333333333333333333333333";
	Check(SetEnvironmentVariableA("OPENTS_PIPE_CASE", "room") != FALSE, "set up test");
	auto relay = Open_Epic_Relay();
	Check(!relay->Open_Room(OWN, SOCKET_NAME) && !relay->Add_Player(PEER, 2, 3), "no room before login");
	Pump(*relay, [&]() {return(!relay->Local_Id().empty());});
	Check(!relay->Open_Room("host", SOCKET_NAME) && !relay->Open_Room(OWN, "name") && !relay->Add_Player(PEER, 2, 3), "validate both IDs");
	Check(relay->Open_Room(OWN, SOCKET_NAME) && !relay->Open_Room(OWN, SOCKET_NAME) && !relay->Pair(PEER, SOCKET_NAME), "one room and no pair");
	Pump(*relay, [&]() {return(relay->Bridge_Port() != 0);});
	Check(relay->Bridge_Port() == 4321, "the room's port");
	Check(relay->Add_Player(PEER, 0x40000002, 3) && !relay->Add_Player(PEER, 6, 7) && !relay->Add_Player("nobody", 6, 7), "each player once");
	Check(!relay->Reaches(PEER) && !relay->Send(BytesType{1}), "nothing goes by the pipe");
	Pump(*relay, [&]() {return(relay->Reaches(PEER));});
	Check(relay->Reaches(PEER) && relay->Add_Player(OTHER, 4, 5), "a player is there");
	Pump(*relay, [&]() {return(!relay->Reaches(PEER));});
	Check(relay->Drop_Player(OTHER) && !relay->Drop_Player(OTHER), "a player leaves");
	Pump(*relay, [&]() {return(relay->Reaches(PEER));});
	Check(!relay->Reaches(OTHER) && relay->Error() == RelayError::NONE, "late news of him does not count");
	Check(relay->Hand_Over(GetCurrentProcessId()) && !relay->Add_Player(OTHER, 4, 5), "the match has the room");
}


std::string Next_Line(LobbyRelayInterface & relay)
{
	std::string line;
	Pump(relay, [&]() {return(relay.Hear(line));});
	return(line);
}


void Lobby(bool sign_in)
{
	Check(SetEnvironmentVariableA("OPENTS_PIPE_CASE", "lobby") != FALSE, "set up test");
	auto relay = Open_Epic_Lobby(sign_in);
	Check(!relay->Tell("SEARCH") && !relay->Leave_Room(), "nothing before login");
	Check(!sign_in || Next_Line(*relay) == "SIGNIN", "the browser is open");
	Check(Next_Line(*relay) == "ME 416e6e61" && Next_Line(*relay) == "REGION NA" && relay->Local_Id() == OWN && !relay->Pair(PEER, SOCKET_NAME), "signed in, for rooms only");
	Check(relay->Tell("SEARCH") && !relay->Tell("bad\ncommand"), "one line at a time");
	for (int game = 0; game < 200; game++) {
		Check(Next_Line(*relay) == "GAME " + std::to_string(game) + " " + std::string(PEER) + " 1 0 " + std::string(1000, '~'), "a long list");
		Check(Next_Line(*relay) == "GAMEREGION " + std::to_string(game) + " EU", "each game's region");
	}
	Check(Next_Line(*relay) == "LISTED 200", "the end of the list");

	Check(relay->Open_Room(OWN, SOCKET_NAME) && relay->Tell("HOST 5 " + std::string(128, 'a') + " a game"), "a game");
	Pump(*relay, [&]() {return(relay->Bridge_Port() != 0);});
	Check(relay->Bridge_Port() == 4321 && relay->Add_Player(PEER, 2, 3), "its room");
	Pump(*relay, [&]() {return(relay->Reaches(PEER));});
	constexpr std::string_view OTHER = "33333333333333333333333333333333";
	Check(relay->Leave_Room() && !relay->Bridge_Port() && !relay->Reaches(PEER) && !relay->Add_Player(PEER, 4, 5), "out of it at once");
	Check(relay->Open_Room(PEER, OTHER), "a second room");
	Check(Next_Line(*relay) == "ME 426f62" && Next_Line(*relay) == "UNLISTED EOS_TimedOut", "no word about the old game");
	Pump(*relay, [&]() {return(relay->Bridge_Port() != 0);});
	Check(relay->Bridge_Port() == 5432 && relay->Add_Player(PEER, 4, 5) && !relay->Reaches(PEER), "the second room's port");
	Check(Next_Line(*relay) == "CLOSED KICKED" && relay->Reaches(PEER) && relay->Error() == RelayError::NONE, "news of the second game");

	HANDLE const alive = CreateEventA(nullptr, TRUE, FALSE, "Local\\OpenTSPipeTest");
	ULONGLONG const start = GetTickCount64();
	relay.reset();
	Check(GetTickCount64() - start < 500, "the menu does not wait");
	Check(WaitForSingleObject(alive, 3000) == WAIT_OBJECT_0, "the helper has time to leave the game");
	CloseHandle(alive);
}


void Lobby_Failure(char const * mode, RelayError expected)
{
	Check(SetEnvironmentVariableA("OPENTS_PIPE_CASE", mode) != FALSE, "set up test");
	auto relay = Open_Epic_Lobby(false);
	Pump(*relay, []() {return(false);});
	std::string line;
	Check(relay->Error() == expected && !relay->Hear(line) && !relay->Tell("SEARCH") && !relay->Leave_Room(), mode);
}


void Stalled_Helper(void)
{
	auto relay = Open("stall");
	Pump(*relay, [&]() {return(relay->Connected());});
	Check(relay->Connected(), "stall setup");
	ULONGLONG const start = GetTickCount64();
	BytesType const packet(1100, 0xff);
	int sent = 0;
	while (sent < 512 && relay->Send(packet)) {
		sent++;
		relay->Tick();
	}
	Check(sent > 0 && sent < 512 && relay->Connected(), "bounded queue while helper does not read");
	relay.reset();
	Check(GetTickCount64() - start < 3000, "bounded writes and shutdown");
}

}


int Run_Profile_Pipe_Tests(bool unconfigured);


int main(int argc, char ** argv)
{
	if (argc == 2 && std::string_view(argv[1]) == "--profile") return(Run_Profile_Pipe_Tests(false));
	if (argc == 2 && std::string_view(argv[1]) == "--profile-unconfigured") return(Run_Profile_Pipe_Tests(true));
	Check(Epic_Relay_Available(), "fixture installed");
	if (argc == 2 && std::string_view(argv[1]) == "--unconfigured") {
		Check(SetEnvironmentVariableA("OPENTS_EOS_PRODUCT_ID", "") != FALSE, "clear product ID");
		auto relay = Open_Epic_Relay();
		Pump(*relay, []() {return(false);});
		Check(relay->Error() == RelayError::CONFIG && !relay->Connected(), "real helper requires configuration");
		std::puts("Unconfigured helper stopped before login");
		return(0);
	}
	Check(argc == 1, "unknown argument");
	Round_Trip();
	Failure("config", RelayError::CONFIG);
	Failure("exit", RelayError::LOST);
	Failure("overflow", RelayError::PROTOCOL);
	Failure("bad-id", RelayError::PROTOCOL);
	Failure("early-data", RelayError::PROTOCOL);
	Failure("duplicate", RelayError::PROTOCOL);
	Failure("odd", RelayError::PROTOCOL);
	Failure("policy", RelayError::POLICY);
	Bridge();
	Room();
	Failure("list", RelayError::PROTOCOL);
	Lobby(false);
	Lobby(true);
	Lobby_Failure("no-sign-in", RelayError::SIGN_IN);
	Lobby_Failure("no-link", RelayError::LINK);
	Lobby_Failure("no-network", RelayError::LOST);
	Lobby_Failure("stray", RelayError::PROTOCOL);
	HANDLE const alive = CreateEventA(nullptr, TRUE, FALSE, "Local\\OpenTSPipeTest");
	Lobby_Failure("trouble", RelayError::SDK);
	Check(WaitForSingleObject(alive, 3000) == WAIT_OBJECT_0, "it leaves the game after an error too");
	CloseHandle(alive);
	Stalled_Helper();
	std::puts("epicpipe passed");
	return(0);
}
