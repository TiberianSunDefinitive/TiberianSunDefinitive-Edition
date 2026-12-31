/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epiclobby.h"

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <set>
#include <string>

namespace {

using PhaseType = EpicLobbyClass::PhaseType;


void Check(bool pass, char const * test)
{
	if (!pass) {
		std::fprintf(stderr, "FAILED %s\n", test);
		std::exit(1);
	}
}


std::string Id(int number)
{
	char text[40];
	std::snprintf(text, sizeof(text), "%032x", number);
	return(text);
}


std::string New_Key(void)
{
	LanKeys::KeyPairClass keys;
	Check(keys.Create(), "keys");
	return(keys.Key());
}


class HelperClass final : public P2P::LobbyRelayInterface
{
	public:
		void Tick(void) override {}
		P2P::RelayError Error(void) const override {return(Failure);}
		std::string_view Local_Id(void) const override {return(Local);}
		bool Pair(std::string_view, std::string_view) override {return(false);}
		bool Connected(void) const override {return(false);}
		bool Send(P2P::ViewType) override {return(false);}
		bool Receive(P2P::BytesType &) override {return(false);}
		bool Open_Bridge(void) override {return(false);}
		int Bridge_Port(void) const override {return(Host.empty() ? 0 : 4321);}
		bool Hand_Over(unsigned long) override {return(true);}

		bool Open_Room(std::string_view host, std::string_view) override
		{
			Check(Host.empty(), "one room");
			Host = host;
			return(true);
		}

		bool Add_Player(std::string_view id, std::uint32_t, std::uint32_t) override {return(Players.emplace(id).second);}
		bool Drop_Player(std::string_view id) override {return(Players.erase(std::string(id)) > 0);}
		bool Reaches(std::string_view) const override {return(false);}

		bool Tell(std::string_view line) override
		{
			Told.emplace_back(line);
			return(true);
		}

		bool Hear(std::string & line) override
		{
			if (Lines.empty()) return(false);
			line = Lines.front();
			Lines.pop_front();
			return(true);
		}

		bool Leave_Room(void) override
		{
			Host.clear();
			Players.clear();
			Left++;
			return(true);
		}

		std::string Local;
		std::string Host;
		std::set<std::string> Players;
		std::deque<std::string> Lines;
		std::vector<std::string> Told;
		int Left = 0;
		P2P::RelayError Failure = P2P::RelayError::NONE;
};


struct SceneType
{
	std::shared_ptr<HelperClass> Helper = std::make_shared<HelperClass>();
	EpicLobbyClass Lobby{Helper};
	std::uint64_t Now = 1000;

	// What the lobby says to these lines.
	std::vector<std::string> Hear(std::initializer_list<std::string> lines)
	{
		Helper->Told.clear();
		Helper->Lines.assign(lines);
		Lobby.Tick(Now);
		return(Helper->Told);
	}

	void Sign_In(void)
	{
		Helper->Local = Id(1);
		Check(Hear({"ME 416e6e61"}) == std::vector<std::string>{"SEARCH"}, "the list is asked for");
	}
};


void Test_Sign_In(void)
{
	SceneType scene;
	Check(scene.Hear({}).empty() && scene.Lobby.Phase() == PhaseType::STARTING, "nothing before the sign-in");
	Check(scene.Hear({"SIGNIN"}).empty() && scene.Lobby.Phase() == PhaseType::BROWSER, "the browser is open");
	scene.Sign_In();
	Check(scene.Lobby.Phase() == PhaseType::READY && scene.Lobby.Own_Name() == "Anna" && scene.Lobby.Own_Region().empty(), "signed in");
	scene.Hear({"ME 4a6fc3ab6c", "ME 4", "ME zz", "ME", "REGION NA", "REGION MARS"});
	Check(scene.Lobby.Own_Name() == "Jo\xc3\xabl" && scene.Lobby.Own_Region() == "NA", "a new name and valid region");
	scene.Hear({"REGION -"});
	Check(scene.Lobby.Own_Region().empty(), "cleared region");
	scene.Helper->Failure = P2P::RelayError::SIGN_IN;
	Check(scene.Hear({}).empty() && scene.Lobby.Phase() == PhaseType::FAILED && scene.Lobby.Error() == P2P::RelayError::SIGN_IN, "Epic asks for a sign-in");
}


void Test_List(void)
{
	SceneType scene;
	EpicLobbyClass & lobby = scene.Lobby;
	scene.Sign_In();
	std::string const game = "GAME one " + Id(2) + " 3 1 R13;one two;%25%E4";
	Check(!lobby.Is_Listed() && scene.Hear({game}).empty() && lobby.Games().empty(), "a list is whole or not there");
	Check(scene.Hear({"GAME two " + Id(3) + " 1 0  x%2", "LISTED 2"}).empty() && lobby.Is_Listed() && !lobby.Is_Behind() && lobby.Revision() == 1, "a first list");
	Check(lobby.Games().size() == 2 && lobby.Games()[0] == EpicLobbyClass::GameType{"one", Id(2), 3, true, "R13;one two;%\xe4"}, "a game");
	Check(lobby.Games()[1] == EpicLobbyClass::GameType{"two", Id(3), 1, false, " x%2"}, "a text that does not decode");

	scene.Now += 9999;
	Check(scene.Hear({}).empty(), "not at once again");
	scene.Now++;
	Check(scene.Hear({}).size() == 1 && scene.Hear({}).empty(), "one search at a time");
	scene.Hear({game, "GAME two " + Id(3) + " 1 0  x%2", "LISTED 2"});
	Check(lobby.Revision() == 1, "the same list");
	lobby.Refresh();
	Check(scene.Hear({}).size() == 1, "asked for by the player");
	scene.Hear({"UNLISTED EOS_TimedOut"});
	Check(lobby.Is_Behind() && lobby.Games().size() == 2 && lobby.Revision() == 1, "the old list stays");
	lobby.Refresh();
	scene.Hear({});
	scene.Hear({"GAME", "GAME one", "GAME one " + Id(2), "GAME one " + Id(2) + " 3 1", "GAME one " + Id(2) + " 3 1 ", "GAME one x 3 1 a",
		"GAME one " + Id(2) + " many 1 a", "GAME one " + Id(2) + " -3 1 a", "GAME  " + Id(2) + " 3 1 a", "", " ", "NONSENSE", "MEMBER", "CLOSED KICKED", game, "LISTED"});
	Check(!lobby.Is_Behind() && lobby.Games().size() == 1 && lobby.Revision() == 2 && lobby.Closed().empty(), "bad lines do not count");
	lobby.Refresh();
	scene.Hear({});
	scene.Hear({"GAME one " + Id(2) + " 3 1 a%0Ab%00", "GAMEREGION one EU", "GAMEREGION one BAD", "GAMEREGION missing NA", "LISTED 1"});
	Check(lobby.Games()[0].Text == "a%0Ab%00" && lobby.Games()[0].Region == "EU" && lobby.Revision() == 3, "no control characters and valid region");
	lobby.Refresh();
	scene.Hear({});
	scene.Hear({"GAME one " + Id(2) + " 3 1 a%0Ab%00", "GAMEREGION one APAC", "LISTED 1"});
	Check(lobby.Games()[0].Region == "APAC" && lobby.Revision() == 4, "region change bumps revision");
}


void Test_Host(void)
{
	SceneType scene;
	EpicLobbyClass & lobby = scene.Lobby;
	scene.Sign_In();
	auto room = lobby.Host(4);
	Check(room && room->Host && room->Seats == 4 && room->Is_Open() && scene.Hear({"LISTED 0"}).empty(), "a room of one's own");
	scene.Now += 60000;
	room->Tick();
	Check(scene.Helper->Host == Id(1) && scene.Hear({}).empty(), "no list from within a game");

	std::string const key = room->Keys.Key();
	room->Announce(4, "50% \xe4\n;a~");
	Check(scene.Helper->Told == std::vector<std::string>{"HOST 5 " + key + " 50%25 %E4%0A;a~"}, "the game goes on the list");
	scene.Helper->Told.clear();
	room->Announce(4, "50% \xe4\n;a~");
	Check(scene.Helper->Told.empty(), "nothing new");
	room->Announce(4, std::string(998, 'a') + "%");
	room->Announce(4, "");
	Check(scene.Helper->Told.empty(), "too much for Epic, and nothing");
	room->Announce(16, std::string(997, 'a') + "%");
	room->Announce(0, "b");
	Check(scene.Helper->Told == std::vector<std::string>{"TELL 16 " + std::string(997, 'a') + "%25", "TELL 2 b"}, "news of it");

	std::string const other = New_Key();
	scene.Hear({"LOBBY one " + Id(1), "MEMBER " + Id(2) + " " + other, "MEMBER " + Id(1) + " " + key, "MEMBER " + Id(3) + " abc", "MEMBER x " + other,
		"NAME " + Id(2) + " 426f62", "NAME " + Id(4) + " 426f62", "GONE " + Id(4), "GONE"});
	room->Tick();
	Check(lobby.Members().size() == 2 && room->Others().size() == 1 && scene.Helper->Players == std::set{Id(2)}, "a guest comes in");
	EpicRoomClass::PlayerType const guest = room->Others().front();
	Check(room->Account(guest) == "Bob" && room->Account(*room->By_Lobby(room->Own_Lobby())) == "Anna" && room->Account({Id(4)}).empty(), "names at Epic");
	room->Put_Out(guest);
	Check(scene.Helper->Told == std::vector<std::string>{"KICK " + Id(2)}, "the host puts him out");
	Check(scene.Hear({"MEMBER " + Id(3) + " " + New_Key()}).empty(), "a second guest");
	Check(scene.Hear({"MEMBER " + Id(4) + " " + other, "MEMBER " + Id(5) + " " + key}) == std::vector<std::string>{"KICK " + Id(4), "KICK " + Id(5)}, "copied keys");
	scene.Hear({"GONE " + Id(2), "GONE " + Id(3), "GONE " + Id(4), "GONE " + Id(5)});
	room->Tick();
	Check(room->Others().empty() && scene.Helper->Players.empty() && room->Is_Open(), "he is gone");
	scene.Hear({"CLOSED LOST", "CLOSED CLOSED"});
	Check(!room->Is_Open() && lobby.Closed() == "Epic lost the connection to the game.", "the first reason counts");
	scene.Helper->Told.clear();
	room->Announce(4, "c");
	Check(scene.Helper->Told.empty(), "nothing to announce any more");

	lobby.Leave();
	Check(scene.Helper->Left == 1 && lobby.Closed().empty() && lobby.Members().empty(), "back to the list");
	room->Announce(4, "c");
	Check(scene.Helper->Told.empty() && scene.Hear({}) == std::vector<std::string>{"SEARCH"}, "which is asked for at once");
	room = lobby.Host(2);
	room->Announce(2, "c");
	Check(room->Keys.Key() != key && scene.Helper->Told.back() == "HOST 3 " + room->Keys.Key() + " c", "a second game");
	scene.Hear({"REFUSED EOS_LimitExceeded"});
	Check(!room->Is_Open() && lobby.Closed() == "Epic did not open the game. Try again.", "Epic refuses it");
	lobby.Leave();
	lobby.Leave();
	Check(scene.Helper->Left == 2, "left once");
}


void Test_Join(void)
{
	SceneType scene;
	EpicLobbyClass & lobby = scene.Lobby;
	scene.Sign_In();
	scene.Hear({"GAME one " + Id(2) + " 1 0 a", "LISTED 1"});
	scene.Helper->Told.clear();
	Check(!lobby.Join("two") && lobby.Closed() == "That game is no longer open." && scene.Helper->Told.empty(), "a game that is not listed");

	std::string const host = New_Key();
	auto const join = [&]() {
		auto room = lobby.Join("one");
		Check(room && !room->Host && room->Is_Open() && lobby.Closed().empty()
			&& scene.Helper->Told.back() == "JOIN one " + room->Keys.Key(), "a guest asks to come in");
		return(room);
	};
	auto const enter = [&]() {
		auto room = join();
		room->Tick();
		Check(scene.Helper->Host.empty(), "he waits for the host's key");
		scene.Hear({"LOBBY one " + Id(2), "MEMBER " + Id(2) + " " + host});
		room->Tick();
		Check(room->Is_Open() && scene.Helper->Host == Id(2) && scene.Helper->Players == std::set{Id(2)}
			&& room->HostKeyID == LanKeys::Key_ID(host), "he is in the host's room");
		scene.Helper->Told.clear();
		room->Announce(4, "a");
		room->Put_Out(room->Others().front());
		Check(scene.Helper->Told.empty(), "the host's business");
		return(room);
	};
	auto const over = [&](std::string const & line, char const * why) {
		scene.Hear({line});
		Check(lobby.Closed() == why, why);
		lobby.Leave();
	};
	join();
	over("REFUSED EOS_Lobby_TooManyPlayers", "The game is full.");
	join();
	over("REFUSED EOS_NotFound", "That game is no longer open.");
	join();
	over("REFUSED EOS_Lobby_NoPermission", "You cannot join this game.");
	join();
	over("REFUSED EOS_NoConnection", "Epic did not open the game. Try again.");
	enter();
	over("CLOSED KICKED", "The host removed you from the game.");
	enter();
	over("CLOSED CLOSED", "The host has closed the game.");
	auto const room = enter();
	over("GONE " + Id(2), "The host has closed the game.");
	room->Tick();
	Check(!room->Is_Open(), "and the room is over");
	auto const next = enter();
	Check(scene.Helper->Left == 7 && lobby.Members().size() == 1, "into the next game");
	scene.Helper->Failure = P2P::RelayError::LOST;
	Check(!next->Is_Open(), "without the helper there is no room");
}

}


int main(void)
{
	Test_Sign_In();
	Test_List();
	Test_Host();
	Test_Join();
	std::puts("epiclobby passed");
	return(0);
}
