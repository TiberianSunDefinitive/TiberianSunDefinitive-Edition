/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// XWIS lobby client: line parsing, the sign-in state machine, the lobby model, saved sign-ins,
// the spawner file, and the socket client against a listener on 127.0.0.1 inside this process.

#include "xwisclient.h"
#include "xwislobby.h"
#include "xwisproto.h"
#include "xwissecret.h"
#include "xwisspawn.h"

#include <windows.h>
#include <winsock.h>

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "wsock32.lib")


namespace {

using namespace Xwis;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


LineType L(char const * text)
{
	LineType line;
	Parse_Line(text, line);
	return(line);
}


void Test_Parse_And_Format(void)
{
	LineType line;
	Check(Parse_Line(":srv.example 001 Nick :Welcome to the net", line), "parses a prefixed line");
	Check(line.Prefix == "srv.example" && line.Command == "001" && line.Params.size() == 2, "prefix, command, two params");
	Check(line.Params[1] == "Welcome to the net", "trailing text keeps its spaces");

	Check(Parse_Line("PING :abc", line) && line.Prefix.empty() && line.Params[0] == "abc", "line without prefix");
	Check(Parse_Line("JOIN #a b", line) && line.Params.size() == 2, "plain params");
	Check(Parse_Line("PRIVMSG #a :", line) && line.Params.size() == 2 && line.Params[1].empty(), "empty trailing");
	Check(!Parse_Line("", line), "empty line refused");
	Check(!Parse_Line(":onlyprefix", line), "prefix without command refused");

	Check(Format_Line("NICK", {"Bob"}) == "NICK Bob", "plain format");
	Check(Format_Line("PRIVMSG", {"#a", "hi there"}) == "PRIVMSG #a :hi there", "trailing quoted");
	Check(Format_Line("PASS", {"a b"}) == "PASS :a b", "password with a space");
	Check(Format_Line("X", {"a b", "c"}).empty(), "space in a middle param refused");
	Check(Format_Line("PRIVMSG", {"#a", "line\r\nQUIT"}).empty(), "line break refused");
	Check(Format_Line("PRIVMSG", {"#a", std::string(600, 'x')}).empty(), "overlong refused");
	Check(Format_Line("PRIVMSG", {"#a", "\x01" "ACTION waves\x01"}) == "PRIVMSG #a :\x01" "ACTION waves\x01", "action framing kept");
	Check(Format_Line("LIST", {}) == "LIST", "no params");
	Check(Format_Line("PRIVMSG", {"#a", ":x"}) == "PRIVMSG #a ::x", "leading colon kept");

	Check(Prefix_Nick("Bob!u@h") == "Bob" && Prefix_Nick("srv") == "srv", "nick from prefix");
	Check(Same_Nick("BoB", "bOb") && !Same_Nick("Bob", "Bo"), "nick compare ignores case");
	Check(Is_Valid_Nick("Player") && Is_Valid_Nick("NineChars") && !Is_Valid_Nick("TenLetters"), "nick length 9");
	Check(!Is_Valid_Nick("") && !Is_Valid_Nick("a b") && !Is_Valid_Nick("a,b") && !Is_Valid_Nick("#a"), "nick characters");
	Check(Is_Valid_Password("12345678") && !Is_Valid_Password("123456789") && !Is_Valid_Password(""), "password length 8");
	Check(Is_Web_Address("https://example.test/x") && Is_Web_Address("http://a") && !Is_Web_Address("file:///c:/x") &&
		!Is_Web_Address("javascript:1") && !Is_Web_Address("https://a b") && !Is_Web_Address("http://"), "only web addresses open");
}


void Test_Wipe(void)
{
	std::string text = "secret";
	char const * where = text.data();
	Wipe(text);
	Check(text.empty() && where[0] == 0, "wipe zeroes the buffer before emptying it");
}


void Test_Errors(void)
{
	Check(Error_From_Numeric(433) == XE_NICK_IN_USE, "433 nick in use");
	Check(Error_From_Numeric(464) == XE_BAD_PASSWORD, "464 bad password");
	Check(Error_From_Numeric(465) == XE_BANNED, "465 banned");
	Check(Error_From_Numeric(999) == XE_NONE, "other numerics unmapped");
	bool all = true;
	for (int error = XE_NOT_CONFIGURED; error < XE_COUNT; error++) {
		if (Error_Message((ErrorType)error)[0] == '\0') all = false;
	}
	Check(all, "every error has a plain message");
	Check(Error_Advice(XE_BAD_PASSWORD) == XA_FIX_LOGIN && Error_Advice(XE_NICK_UNKNOWN) == XA_CREATE_ACCOUNT &&
		Error_Advice(XE_BANNED) == XA_CONTACT_SERVICE && Error_Advice(XE_TIMEOUT) == XA_RETRY &&
		Error_Advice(XE_NOT_CONFIGURED) == XA_CHECK_SETTINGS, "advice per error");
	int unfinished = 0;
	for (WireStepType const & step : Wire_Steps()) if (Is_Unfinished(step.Status)) unfinished++;
	Check(unfinished >= 6, "unfinished wire steps are listed");
}


void Test_Sign_In_Success(void)
{
	SignInMachine machine;
	machine.Begin("Player", "pw123456", 1000);
	Check(machine.State() == XS_CONNECTING && machine.Has_Password(), "begins connecting");
	std::vector<std::string> lines = machine.On_Connected(1100);
	Check(lines.size() == 3 && lines[0] == "PASS pw123456" && lines[1] == "NICK Player", "registration lines");
	Check(!machine.Has_Password(), "password dropped once its line is made");
	Check(machine.State() == XS_AUTHENTICATING, "waits for welcome");
	std::vector<std::string> pong = machine.On_Line(L("PING :t1"), 1200);
	Check(pong.size() == 1 && pong[0] == "PONG t1", "answers PING while waiting");
	machine.On_Line(L(":srv NOTICE * :hello"), 1300);
	Check(machine.State() == XS_AUTHENTICATING, "notice does not sign in");
	machine.On_Line(L(":srv 001 Player :Welcome"), 1400);
	Check(machine.State() == XS_SIGNED_IN && machine.Error() == XE_NONE, "001 signs in");
	machine.On_Line(L(":srv 433 * Player :in use"), 1500);
	Check(machine.State() == XS_SIGNED_IN, "later refusals do not undo the sign-in");
	std::vector<std::string> quit = machine.Sign_Out();
	Check(quit.size() == 1 && quit[0].compare(0, 4, "QUIT") == 0 && machine.State() == XS_SIGNED_OUT, "sign out sends QUIT");
}


void Test_Sign_In_Failures(void)
{
	struct Case { char const * Reply; ErrorType Expect; char const * Name; };
	Case const cases[] = {
		{":srv 433 * Player :Nickname in use", XE_NICK_IN_USE, "nickname taken"},
		{":srv 464 Player :Password incorrect", XE_BAD_PASSWORD, "wrong password"},
		{":srv 465 Player :You are banned", XE_BANNED, "banned"},
		{":srv 432 * Player :Erroneous nickname", XE_NICK_INVALID, "bad nickname"},
		{":srv 481 Player :Something new", XE_REFUSED, "unknown refusal"},
		{"ERROR :Closing link", XE_REFUSED, "error line"},
	};
	for (Case const & test : cases) {
		SignInMachine machine;
		machine.Begin("Player", "pw123456", 0);
		machine.On_Connected(0);
		machine.On_Line(L(test.Reply), 10);
		std::string name = std::string("failure: ") + test.Name;
		Check(machine.State() == XS_FAILED && machine.Error() == test.Expect, name.c_str());
		Check(std::string(Error_Message(machine.Error())).find("pw123456") == std::string::npos, "message never holds the password");
	}

	SignInMachine timeout;
	timeout.Begin("Player", "pw123456", 5000);
	timeout.On_Tick(5000 + SIGNIN_TIMEOUT_MS - 1);
	Check(timeout.State() == XS_CONNECTING, "not yet timed out");
	timeout.On_Tick(5000 + SIGNIN_TIMEOUT_MS);
	Check(timeout.State() == XS_FAILED && timeout.Error() == XE_TIMEOUT && !timeout.Has_Password(), "timeout fails and wipes");

	SignInMachine dropped;
	dropped.Begin("Player", "pw123456", 0);
	dropped.On_Connected(0);
	dropped.On_Closed();
	Check(dropped.State() == XS_FAILED && dropped.Error() == XE_DROPPED, "closed before welcome");

	SignInMachine refused;
	refused.Begin("Player", "pw123456", 0);
	refused.On_Connect_Failed(XE_UNREACHABLE);
	Check(refused.State() == XS_FAILED && refused.Error() == XE_UNREACHABLE && !refused.Has_Password(), "unreachable");

	SignInMachine cancelled;
	cancelled.Begin("Player", "pw123456", 0);
	cancelled.Cancel();
	Check(cancelled.State() == XS_IDLE && !cancelled.Has_Password(), "cancel wipes");

	SignInMachine bad;
	bad.Begin("Al ex", "pw123456", 0);
	Check(bad.On_Connected(0).empty() && bad.Error() == XE_NICK_INVALID, "unframeable nickname refused before sending");

	SignInMachine out;
	out.Begin("Player", "pw123456", 0);
	out.On_Connected(0);
	out.On_Line(L(":srv 001 Player :W"), 1);
	out.On_Closed();
	Check(out.State() == XS_SIGNED_OUT && out.Error() == XE_DROPPED, "lost connection after sign-in");
}


void Test_Lobby(void)
{
	LobbyModelType lobby;
	lobby.Reset("Player");
	lobby.Begin_List();
	lobby.Apply(L(":s 322 Player Lob_18_1 12 :Lobby 1"));
	lobby.Apply(L(":s 322 Player #Lob_18_2 3 :"));
	lobby.Apply(L(":s 322 Player #Bobs_game 2 :1,2,3"));
	Check(lobby.Listing() && lobby.Channels().empty(), "list is held until its end");
	lobby.Apply(L(":s 323 Player :End of list"));
	Check(!lobby.Listing() && lobby.Channels().size() == 3, "list ends");
	Check(lobby.Channels()[0].Lobby && lobby.Channels()[1].Lobby && !lobby.Channels()[2].Lobby, "lobbies told from games");
	Check(lobby.Channels()[0].Users == 12 && lobby.Channels()[2].Topic == "1,2,3", "counts and topics");

	lobby.Apply(L(":Player!a@h JOIN #Bobs_game"));
	Check(lobby.Joined() == "#Bobs_game" && lobby.Is_In_Game(), "joined a game");
	lobby.Apply(L(":s 353 Player = #Bobs_game :@Bob +Player Cy"));
	lobby.Apply(L(":s 366 Player #Bobs_game :End"));
	Check(lobby.Users().size() == 3 && lobby.Users()[0].Owner && !lobby.Users()[1].Owner, "names with owner marks");
	Check(!lobby.Is_Owner(), "not the owner");
	lobby.Apply(L(":Dee!d@h JOIN #Bobs_game"));
	Check(lobby.Users().size() == 4, "another joins");
	lobby.Apply(L(":Cy!c@h PART #Bobs_game"));
	lobby.Apply(L(":Bob!b@h QUIT :bye"));
	Check(lobby.Users().size() == 2, "part and quit remove users");

	lobby.Apply(L(":Dee!d@h PRIVMSG #Bobs_game :hello all"));
	lobby.Apply(L(":Dee!d@h PRIVMSG #Bobs_game :\x01" "ACTION waves\x01"));
	lobby.Apply(L(":Dee!d@h PRIVMSG Player :psst"));
	Check(lobby.Chat().size() == 3 && lobby.Chat()[1].Action && lobby.Chat()[1].Text == "waves" && lobby.Chat()[2].Private, "chat, action, private");
	for (int index = 0; index < 400; index++) lobby.Apply(L(":Dee!d@h PRIVMSG #Bobs_game :x"));
	Check(lobby.Chat().size() == LobbyModelType::CHAT_LIMIT, "chat is capped");

	GameStartType start;
	Check(!lobby.Take_Game_Start(start), "no start yet");
	lobby.Apply(L(":s GAMESTART #Bobs_game 77 :Player=10.0.0.5,Dee=10.0.0.6"));
	Check(lobby.Take_Game_Start(start) && start.GameID == 77 && start.Players.size() == 2 && start.Players[1].Address == "10.0.0.6", "start message");
	Check(!lobby.Take_Game_Start(start), "start taken once");
	lobby.Apply(L(":s GAMESTART #Bobs_game 78 :Player=10.0.0.5,Dee=not.an.ip"));
	Check(!lobby.Take_Game_Start(start), "bad address in a start message refused");
	lobby.Apply(L(":s GAMESTART #Bobs_game 79 :Player=10.0.0.5"));
	Check(!lobby.Take_Game_Start(start), "a start with one player refused");
	lobby.Apply(L(":s GAMESTART #Other_game 80 :Player=10.0.0.5,Dee=10.0.0.6"));
	Check(!lobby.Take_Game_Start(start), "a start for another channel refused");

	LobbyModelType flood;
	flood.Reset("Player");
	flood.Begin_List();
	for (size_t index = 0; index < LobbyModelType::CHANNEL_LIMIT + 50; index++) flood.Apply(L((":s 322 Player #g" + std::to_string(index) + " 1 :").c_str()));
	flood.Apply(L(":s 323 Player :End"));
	Check(flood.Channels().size() == LobbyModelType::CHANNEL_LIMIT, "channel list is capped");
	flood.Apply(L(":Player!a@h JOIN #g1"));
	for (size_t index = 0; index < LobbyModelType::USER_LIMIT + 50; index++) flood.Apply(L((":u" + std::to_string(index) + "!u@h JOIN #g1").c_str()));
	Check(flood.Users().size() == LobbyModelType::USER_LIMIT, "user list is capped");
	flood.Apply(L(":Player!a@h PART #g1"));
	flood.Apply(L(":s GAMESTART #g1 81 :Player=10.0.0.5,Dee=10.0.0.6"));
	Check(!flood.Take_Game_Start(start), "no start outside a game");

	lobby.Apply(L(":Player!a@h PART #Bobs_game"));
	Check(lobby.Joined().empty() && lobby.Users().empty(), "left the game");
	Check(Is_Dotted_Address("1.2.3.4") && !Is_Dotted_Address("1.2.3") && !Is_Dotted_Address("1.2.3.256") && !Is_Dotted_Address("a.b.c.d"), "dotted address check");
}


class MemoryProtector : public ProtectorType
{
	public:
		bool Protect(std::string const & plain, std::string const & binding, BlobType & blob) override
		{
			blob.clear();
			for (size_t index = 0; index < plain.size(); index++) blob.push_back((uint8_t)(plain[index] ^ 0x5A ^ binding[0]));
			return(true);
		}
		bool Unprotect(BlobType const & blob, std::string const & binding, std::string & plain) override
		{
			plain.clear();
			for (uint8_t byte : blob) plain.push_back((char)(byte ^ 0x5A ^ binding[0]));
			return(true);
		}
};

class MemoryStore : public StoreType
{
	public:
		std::vector<std::string> Read_Order(void) override {return(Order);}
		void Write_Order(std::vector<std::string> const & nicks) override {Order = nicks;}
		bool Read_Blob(std::string const & nick, BlobType & blob) override
		{
			auto found = Blobs.find(nick);
			if (found == Blobs.end()) return(false);
			blob = found->second;
			return(true);
		}
		bool Write_Blob(std::string const & nick, BlobType const & blob) override {Blobs[nick] = blob; return(true);}
		void Delete_Blob(std::string const & nick) override {Blobs.erase(nick);}
		std::vector<std::string> Order;
		std::map<std::string, BlobType> Blobs;
};


void Test_Saved_Logins(void)
{
	MemoryProtector protector;
	MemoryStore store;
	SavedLoginsType saved(protector, store);
	Check(saved.Remember("Player", "pw123456"), "remember");
	std::string password;
	Check(saved.Recall("player", password) && password == "pw123456", "recall by nickname, any case");

	bool plain = false;
	for (auto const & entry : store.Blobs) {
		std::string text(entry.second.begin(), entry.second.end());
		if (text.find("pw123456") != std::string::npos) plain = true;
	}
	Check(!plain, "the store holds no plain password");

	saved.Remember("Bob", "abcdefgh");
	saved.Remember("PLAYER", "newpass1");
	Check(saved.Nicks().size() == 2 && saved.Nicks()[0] == "player", "most recent first, no duplicate");
	Check(saved.Recall("Player", password) && password == "newpass1", "replaced password");
	Check(!saved.Remember("Player", "waytoolongpass"), "bad password not stored");
	Check(!saved.Recall("Nobody", password), "unknown nickname");

	saved.Forget("Player");
	Check(!saved.Recall("Player", password) && saved.Nicks().size() == 1, "forget one");
	saved.Forget_All();
	Check(saved.Nicks().empty() && store.Blobs.empty(), "forget all");

	for (int index = 0; index < 40; index++) saved.Remember("n" + std::to_string(index), "abcdefgh");
	Check(saved.Nicks().size() == SavedLoginsType::SLOTS && store.Blobs.size() == SavedLoginsType::SLOTS, "capped at 32 slots");
}


void Test_Spawn(void)
{
	SpawnRoomType room;
	room.Self = "Player";
	room.Host = true;
	room.GameID = 5;
	room.Seed = 99;
	room.MapName = "Test map";
	SpawnPlayerType a;
	a.Name = "Player"; a.Color = 1; a.Side = 0;
	SpawnPlayerType b;
	b.Name = "Bob"; b.Color = 0; b.Side = 1; b.Address = "10.0.0.2"; b.Port = 1234;
	room.Players = {a, b};

	std::string ini, fault;
	Check(Build_Spawn_Ini(room, ini, fault), "builds");
	Check(ini.find("[Settings]\nName=Player\n") == 0 && ini.find("Host=Yes") != std::string::npos, "settings and host");
	Check(ini.find("[Other1]\nName=Bob\nSide=1\nColor=0\nIp=10.0.0.2\nPort=1234") != std::string::npos, "other player with address");
	Check(ini.find("[Tunnel]") == std::string::npos, "peer to peer, no tunnel");
	Check(ini.find("PlayerCount=2") != std::string::npos, "player count");
	Check(ini.find("HostName=") == std::string::npos, "no host's name when it is not known");
	SpawnRoomType guest = room;
	guest.Host = false;
	guest.HostName = "Bob";
	Check(Build_Spawn_Ini(guest, ini, fault) && ini.find("Host=No\nHostName=Bob\n") != std::string::npos, "the host's seat by name");

	SpawnRoomType alone = room;
	alone.Players = {a};
	Check(!Build_Spawn_Ini(alone, ini, fault) && ini.empty(), "one player refused");
	SpawnRoomType noself = room;
	noself.Self = "Zed";
	Check(!Build_Spawn_Ini(noself, ini, fault), "local player missing refused");
	SpawnRoomType badaddr = room;
	badaddr.Players[1].Address = "bob";
	Check(!Build_Spawn_Ini(badaddr, ini, fault) && fault.find("Bob") != std::string::npos, "bad address refused");
	SpawnRoomType badport = room;
	badport.Players[1].Port = 80;
	Check(!Build_Spawn_Ini(badport, ini, fault), "bad port refused");
}


// A one-connection server on 127.0.0.1 that plays a script, for the socket client.
struct FakeServer
{
	SOCKET Listener = INVALID_SOCKET;
	int Port = 0;
	std::thread Worker;
	mutable std::mutex Lock;
	std::condition_variable Cv;
	std::string Received;
	std::atomic<bool> StopRequested{false};
	std::atomic<bool> Done{false};

	bool Open(void)
	{
		Listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		sockaddr_in where = {};
		where.sin_family = AF_INET;
		where.sin_addr.s_addr = inet_addr("127.0.0.1");
		where.sin_port = 0;
		if (bind(Listener, (sockaddr *)&where, sizeof(where)) != 0 || listen(Listener, 1) != 0) return(false);
		int size = sizeof(where);
		getsockname(Listener, (sockaddr *)&where, &size);
		Port = ntohs(where.sin_port);
		return(true);
	}

	void Close_Listener(void)
	{
		if (Listener != INVALID_SOCKET) closesocket(Listener);
		Listener = INVALID_SOCKET;
	}

	bool Has_Received(char const * marker) const
	{
		std::lock_guard<std::mutex> hold(Lock);
		return(Received.find(marker) != std::string::npos);
	}

	bool Wait_Received(char const * marker, int milliseconds)
	{
		std::unique_lock<std::mutex> hold(Lock);
		return(Cv.wait_for(hold, std::chrono::milliseconds(milliseconds), [&]() {
			return(Received.find(marker) != std::string::npos || Done.load() || StopRequested.load());
		}) && Received.find(marker) != std::string::npos);
	}

	std::string Snapshot_Received(void) const
	{
		std::lock_guard<std::mutex> hold(Lock);
		return(Received);
	}

	// reply: what to send once the USER line has arrived.
	void Serve(std::string reply, bool expect_quit)
	{
		Worker = std::thread([this, reply, expect_quit]() {
			SOCKET client = accept(Listener, nullptr, nullptr);
			if (client == INVALID_SOCKET) {
				Done = true;
				Cv.notify_all();
				return;
			}
			auto read_until = [&](char const * marker, int milliseconds) {
				DWORD start = GetTickCount();
				while (!StopRequested.load() && GetTickCount() - start < (DWORD)milliseconds) {
					{
						std::lock_guard<std::mutex> hold(Lock);
						if (Received.find(marker) != std::string::npos) {
							return(true);
						}
					}
					fd_set readable;
					FD_ZERO(&readable);
					FD_SET(client, &readable);
					timeval wait = {0, 20000};
					if (select(0, &readable, nullptr, nullptr, &wait) > 0) {
						char buffer[512];
						int count = recv(client, buffer, sizeof(buffer), 0);
						if (count <= 0) {
							Cv.notify_all();
							return(false);
						}
						{
							std::lock_guard<std::mutex> hold(Lock);
							Received.append(buffer, (size_t)count);
						}
						Cv.notify_all();
					}
				}
				return(Has_Received(marker));
			};
			read_until("USER ", 5000);
			if (!reply.empty()) {
				send(client, reply.data(), (int)reply.size(), 0);
			}
			if (expect_quit) {
				send(client, "PING :tick\r\n", 12, 0);
				read_until("PONG tick", 5000);
				read_until("PRIVMSG #Lob_18_1 hi", 5000);
				read_until("QUIT", 5000);
			} else {
				// Half-close the write direction (1 == SD_SEND in winsock.h) so the client gets clean EOF after reading the reply, then wait briefly for client close.
				shutdown(client, 1);
				DWORD start = GetTickCount();
				while (!StopRequested.load() && GetTickCount() - start < 2000) {
					fd_set readable;
					FD_ZERO(&readable);
					FD_SET(client, &readable);
					timeval wait = {0, 20000};
					if (select(0, &readable, nullptr, nullptr, &wait) > 0) {
						char buffer[256];
						if (recv(client, buffer, sizeof(buffer), 0) <= 0) break;
					}
				}
			}
			closesocket(client);
			Done = true;
			Cv.notify_all();
		});
	}

	~FakeServer(void)
	{
		StopRequested = true;
		Cv.notify_all();
		Close_Listener();
		if (Worker.joinable()) Worker.join();
	}
};


template <typename Pred>
bool Wait_Until(int milliseconds, Pred && pred)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < (DWORD)milliseconds) {
		if (pred()) return(true);
		Sleep(15);
	}
	return(pred());
}


bool Wait_For(Xwis::ClientType & client, StateType want, int milliseconds)
{
	return(Wait_Until(milliseconds, [&]() { return(client.State() == want); }));
}


void Test_Client_Loopback(void)
{
	WSADATA data;
	WSAStartup(0x0101, &data);

	{
		FakeServer server;
		Check(server.Open(), "loopback listener opens");
		server.Serve(":srv 001 Player :Welcome\r\n:srv 322 Player #Lob_18_1 4 :Lobby\r\n:srv 323 Player :End\r\n:Player!a@h JOIN #Lob_18_1\r\n", true);
		ClientType client;
		std::string password = "pw123456";
		Check(client.Start("127.0.0.1", server.Port, "Player", password), "client starts");
		Check(password.empty(), "caller's password wiped on start");
		Check(Wait_For(client, XS_SIGNED_IN, 5000), "signs in over the socket");
		Check(Wait_Until(5000, [&]() {
			auto const lobby = client.Lobby();
			return(client.State() == XS_SIGNED_IN && lobby.Channels().size() == 1 && lobby.Joined() == "#Lob_18_1");
		}), "lobby model follows the lines");
		Check(server.Wait_Received("PONG tick", 5000), "server received PONG tick");
		client.Say("hi", false);
		Check(server.Wait_Received("PRIVMSG #Lob_18_1 hi", 5000), "server received PRIVMSG before sign out");
		client.Stop();
		Check(client.State() == XS_SIGNED_OUT, "sign out");
		if (server.Worker.joinable()) server.Worker.join();
		std::string const received = server.Snapshot_Received();
		Check(received.find("PASS pw123456\r\n") != std::string::npos && received.find("NICK Player\r\n") != std::string::npos, "server saw the registration lines");
		Check(received.find("PONG tick") != std::string::npos, "client answered PING");
		Check(received.find("PRIVMSG #Lob_18_1 hi") != std::string::npos, "chat line sent");
		Check(received.find("QUIT") != std::string::npos, "QUIT sent on sign out");
	}

	{
		FakeServer server;
		server.Open();
		server.Serve(":srv 464 Player :Password incorrect\r\n", false);
		ClientType client;
		std::string password = "wrongpw1";
		client.Start("127.0.0.1", server.Port, "Player", password);
		Check(Wait_For(client, XS_FAILED, 5000) && client.Error() == XE_BAD_PASSWORD, "wrong password over the socket");
		client.Stop();
	}

	{
		FakeServer server;
		server.Open();
		int port = server.Port;
		server.Close_Listener();
		ClientType client;
		std::string password = "pw123456";
		client.Start("127.0.0.1", port, "Player", password);
		Check(Wait_For(client, XS_FAILED, 5000) && client.Error() == XE_UNREACHABLE, "unreachable server");
	}

	{
		ClientType client;
		std::string password = "pw123456";
		Check(!client.Start("", 0, "Player", password) && client.Error() == XE_NOT_CONFIGURED && password.empty(), "no server configured");
		Check(!client.Start("127.0.0.1", 6667, "Al ex", password) && client.Error() == XE_NICK_INVALID, "bad nickname never connects");
	}

	{
		FakeServer server;
		server.Open();
		server.Serve("", false);
		ClientType client;
		std::string password = "pw123456";
		client.Start("127.0.0.1", server.Port, "Player", password);
		Check(Wait_For(client, XS_FAILED, 5000) && client.Error() == XE_DROPPED, "server closing before the welcome");
	}

	WSACleanup();
}

}


int main(void)
{
	Test_Parse_And_Format();
	Test_Wipe();
	Test_Errors();
	Test_Sign_In_Success();
	Test_Sign_In_Failures();
	Test_Lobby();
	Test_Saved_Logins();
	Test_Spawn();
	Test_Client_Loopback();
	std::printf("%s (%d failures)\n", Failures == 0 ? "ALL OK" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
