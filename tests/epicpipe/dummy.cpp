/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include <windows.h>

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

// The game's next line has to be this one.
void Expect(std::string_view wanted)
{
	std::string line;
	if (!std::getline(std::cin, line) || line != wanted) std::exit(1);
}


// It takes its time to leave the game at Epic.
int Leave(void)
{
	std::string line;
	if (std::getline(std::cin, line)) return(1);
	Sleep(1000);
	HANDLE const alive = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\OpenTSPipeTest");
	return(alive && SetEvent(alive) ? 0 : 1);
}


int Lobby(std::string const & mode)
{
	std::string const own = "0123456789abcdef0123456789abcdef";
	std::string const peer = "1123456789abcdef0123456789abcdef";
	std::string const key(128, 'a');
	if (mode == "--lobby-sign-in") std::cout << "SIGNIN\n";
	std::cout << "READY " << own << "\nME 416e6e61\nREGION NA\n" << std::flush;
	Expect("SEARCH");
	for (int game = 0; game < 200; game++) std::cout << "GAME " << game << ' ' << peer << " 1 0 " << std::string(1000, '~') << "\nGAMEREGION " << game << " EU\n";
	std::cout << "LISTED 200\n" << std::flush;

	Expect("ROOM " + own + " 22222222222222222222222222222222");
	Expect("HOST 5 " + key + " a game");
	std::cout << "LOBBY 1 " << own << "\nMEMBER " << peer << ' ' << key << "\nME 426f62\nBRIDGE 4321\n" << std::flush;
	Expect("PEER " + peer + " 00000002 00000003");
	std::cout << "UP " << peer << '\n' << std::flush;
	Expect("LEAVE");
	Expect("ROOM " + peer + " 33333333333333333333333333333333");
	std::cout << "UP " << peer << "\nDOWN " << peer << "\nBRIDGE 1111\nLOBBY 1 " << own << "\nREFUSED EOS_NotFound\nMEMBER " << peer << ' ' << key
		<< "\nNAME " << peer << " 42\nGONE " << peer << "\nCLOSED LOST\nLEFT\nUNLISTED EOS_TimedOut\nBRIDGE 5432\n" << std::flush;
	Expect("PEER " + peer + " 00000004 00000005");
	std::cout << "UP " << peer << "\nCLOSED KICKED\n" << std::flush;

	return(Leave());
}

}


int main(int argc, char ** argv)
{
	char mode[32]{};
	if (!GetEnvironmentVariableA("OPENTS_PIPE_CASE", mode, sizeof(mode))) return(1);
	std::string const test = mode;
	if (test == "exit") return(0);
	if (test == "config") {
		std::cout << "ERROR CONFIG\n";
		return(0);
	}
	if (test == "bad-id") {
		std::cout << "READY z123456789abcdef0123456789abcdef\n";
		return(0);
	}
	if (test == "overflow") {
		std::cout << std::string(2207, 'a');
		return(0);
	}
	if (test == "lobby") return(argc == 2 ? Lobby(argv[1]) : 1);
	if (test == "no-sign-in" || test == "no-network" || test == "no-link") {
		std::cout << (test == "no-sign-in" ? "ERROR SIGNIN EOS_InvalidAuth\n" : test == "no-link" ? "ERROR LINK EOS_InvalidUser\n" : "ERROR SIGNIN EOS_NoConnection\n");
		return(0);
	}
	if (test == "trouble") {
		std::cout << "READY 0123456789abcdef0123456789abcdef\nERROR SDK\n" << std::flush;
		return(Leave());
	}
	if (test == "stray") {
		std::cout << "READY 0123456789abcdef0123456789abcdef\nLEFT\n";
		return(0);
	}

	std::cout << "READY 0123456789" << std::flush;
	Sleep(10);
	std::cout << "abcdef0123456789abcdef\n" << std::flush;
	std::string line;
	if (test == "room") {
		if (!std::getline(std::cin, line) || line != "ROOM 0123456789abcdef0123456789abcdef 22222222222222222222222222222222") return(1);
		std::cout << "BRIDGE 4321\n" << std::flush;
		if (!std::getline(std::cin, line) || line != "PEER 1123456789abcdef0123456789abcdef 40000002 00000003") return(1);
		std::cout << "UP 1123456789abcdef0123456789abcdef\n" << std::flush;
		if (!std::getline(std::cin, line) || line != "PEER 33333333333333333333333333333333 00000004 00000005") return(1);
		std::cout << "DOWN 1123456789abcdef0123456789abcdef\n" << std::flush;
		if (!std::getline(std::cin, line) || line != "DROP 33333333333333333333333333333333") return(1);
		std::cout << "UP 33333333333333333333333333333333\nUP 1123456789abcdef0123456789abcdef\n" << std::flush;
		if (!std::getline(std::cin, line) || !line.starts_with("MATCH ")) return(1);
		std::cout << "MATCH\n" << std::flush;
		while (std::getline(std::cin, line)) {}
		return(0);
	}
	if (!std::getline(std::cin, line) || line != "PAIR 1123456789abcdef0123456789abcdef 22222222222222222222222222222222") return(1);
	if (test == "list") {
		std::cout << "LISTED 0\n";
		return(0);
	}
	if (test == "early-data") {
		std::cout << "DATA 0102\n";
		return(0);
	}
	std::cout << "RELAY\n" << std::flush;
	if (test == "stall") Sleep(20000);
	if (test == "odd") {
		std::cout << "DATA 123\n";
		return(0);
	}
	if (test == "duplicate") {
		std::cout << "RELAY\n";
		return(0);
	}
	if (test == "policy") {
		std::cout << "DATA 01\nERROR POLICY\n";
		return(0);
	}
	while (std::getline(std::cin, line)) {
		if (line == "BRIDGE") {
			std::cout << (test == "bad-port" ? "BRIDGE 65536\n" : "BRIDGE 4321\n") << std::flush;
			continue;
		}
		if (line.starts_with("MATCH ")) {
			// Stay on as the real helper does, and show it by an event the test waits for.
			std::cout << "MATCH\n" << std::flush;
			while (std::getline(std::cin, line)) {}
			Sleep(300);
			HANDLE const alive = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\OpenTSPipeTest");
			return(alive && SetEvent(alive) ? 0 : 1);
		}
		if (!line.starts_with("SEND ")) return(1);
		std::cout << "DATA " << line.substr(5) << '\n' << std::flush;
	}
	return(0);
}
