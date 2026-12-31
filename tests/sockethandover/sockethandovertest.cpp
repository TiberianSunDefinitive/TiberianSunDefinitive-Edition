/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Without arguments: hands a socket from a lobby process to a game process while a third process,
// the other player, asks every millisecond and notes what is answered.
//   game <Game.exe> <folder> <seconds> <arguments>   starts the real game the same way and reports

#include "sockethandover.h"

#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace P2P;

namespace {

std::atomic<int> Failures = 0;

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
			Failures++; \
		} \
	} while (false)


// What the processes of one scenario tell each other, in shared memory. Times are Clock_Now, which
// is one clock for the whole machine.
struct BoardType
{
	std::atomic<unsigned> PlayerPort;
	std::atomic<unsigned> LobbyPort;
	std::atomic<int> Stop;				// 1 ends the player, 2 everyone.
	std::atomic<int> Result;			// The game's SocketHolderClass result plus one.
	std::atomic<int> LobbyState;		// The lobby's final state plus one, or -1 when it starts its hand-over.
	std::atomic<int> LobbyHasSocket;
	std::atomic<unsigned> Asked;
	std::atomic<unsigned> Answered;
	std::atomic<unsigned> Doubled;
	std::atomic<unsigned> Unknown;		// Datagrams from any other address.
	std::atomic<unsigned> HeardAsks;
	std::atomic<unsigned long long> LongestSilence;
	std::atomic<unsigned long long> LastAnswer;
};

KeepAliveClass::PeerType const TEMPLATE = {{}, {7, 1, 0, 1, 9, 8, 7, 6, 5, 4, 3, 2, 1, 1, 2, 3}};
constexpr unsigned ASK_MAX = 400000;


EndpointType Loopback(unsigned port)
{
	EndpointType endpoint;
	endpoint.Address = {127, 0, 0, 1};
	endpoint.Port = std::uint16_t(port);
	return(endpoint);
}


SocketType Open_Socket(unsigned & port)
{
	SocketType const socket = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0, WSA_FLAG_OVERLAPPED);
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_port = htons(std::uint16_t(port));
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int size = sizeof(address);
	u_long nonblocking = 1;
	if (bind(socket, reinterpret_cast<sockaddr *>(&address), size) != 0
			|| getsockname(socket, reinterpret_cast<sockaddr *>(&address), &size) != 0
			|| ioctlsocket(socket, FIONBIO, &nonblocking) != 0) {
		return(NO_SOCKET);
	}
	port = ntohs(address.sin_port);
	return(socket);
}


std::wstring Self(void)
{
	wchar_t path[MAX_PATH] = L"";
	GetModuleFileNameW(nullptr, path, MAX_PATH);
	return(path);
}


HANDLE Launch(std::wstring const & arguments, bool inherit = false)
{
	std::wstring command = L"\"" + Self() + L"\" " + arguments;
	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process = {};
	if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, inherit, 0, nullptr, nullptr, &startup, &process)) {
		return(nullptr);
	}
	CloseHandle(process.hThread);
	return(process.hProcess);
}


BoardType * Open_Board(std::wstring const & name)
{
	HANDLE const mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(BoardType), name.c_str());
	return(static_cast<BoardType *>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(BoardType))));
}


template <typename Condition> bool Wait_For(Condition condition, TimeType limit)
{
	TimeType const deadline = Clock_Now() + limit;
	while (!condition()) {
		if (Clock_Now() >= deadline) return(false);
		Sleep(1);
	}
	return(true);
}


int Player(BoardType & board)
{
	timeBeginPeriod(1);
	unsigned port = 0;
	SocketType const socket = Open_Socket(port);
	board.PlayerPort = port;
	Wait_For([&] {return(board.LobbyPort != 0 || board.Stop != 0);}, 5000);

	EndpointType const lobby = Loopback(board.LobbyPort);
	std::vector<bool> answered(ASK_MAX);
	std::array<std::uint8_t, 2048> buffer;
	TimeType last = 0;
	unsigned next = 0;
	TimeType quiet = 0;
	while (quiet == 0 || Clock_Now() < quiet) {
		if (board.Stop != 0 && quiet == 0) {
			quiet = Clock_Now() + 100;
		}
		if (quiet == 0 && next < ASK_MAX) {
			std::array<std::uint8_t, KeepAliveClass::MESSAGE_SIZE> ask = {KeepAliveClass::ASK};
			std::copy(TEMPLATE.Token.begin(), TEMPLATE.Token.end(), ask.begin() + 1);
			std::uint64_t const number = next++;
			std::memcpy(&ask[17], &number, sizeof(number));
			Send_Datagram(socket, lobby, ask);
			board.Asked = next;
		}
		EndpointType from;
		std::size_t size;
		while (Receive_Datagram(socket, from, buffer, size)) {
			if (from != lobby || size != KeepAliveClass::MESSAGE_SIZE) {
				board.Unknown++;
				continue;
			}
			if (buffer[0] == KeepAliveClass::ASK) {
				board.HeardAsks++;
				continue;
			}
			std::uint64_t number;
			std::memcpy(&number, &buffer[17], sizeof(number));
			if (number >= next || answered[std::size_t(number)]) {
				board.Doubled++;
				continue;
			}
			answered[std::size_t(number)] = true;
			board.Answered++;
			TimeType const now = Clock_Now();
			if (last != 0 && now - last > board.LongestSilence) {
				board.LongestSilence = now - last;
			}
			last = now;
			board.LastAnswer = now;
		}
		Sleep(1);
	}
	return(0);
}


// The lobby: runs the link, starts the game, hands over. With "dies" set to "early" it ends without
// a word once the game is ready.
int Lobby(BoardType & board, std::wstring const & self_arguments, std::wstring const & mode, std::wstring const & dies)
{
	timeBeginPeriod(1);
	unsigned port = 0;
	SocketType socket = Open_Socket(port);
	KeepAliveClass::PeerType peer = TEMPLATE;
	peer.Endpoint = Loopback(board.PlayerPort);
	KeepAliveClass link({peer}, [&](EndpointType const & to, ViewType datagram) {return(Send_Datagram(socket, to, datagram));});
	board.LobbyPort = port;

	std::array<std::uint8_t, 2048> buffer;
	auto const service = [&] {
		EndpointType from;
		std::size_t size;
		while (Receive_Datagram(socket, from, buffer, size)) {
			link.Receive(from, ViewType(buffer.data(), size), Clock_Now());
		}
		link.Tick(Clock_Now());
		Sleep(1);
	};
	for (TimeType const until = Clock_Now() + 200; Clock_Now() < until;) service();

	SocketGiverClass giver;
	giver.StartWait = 2500;
	bool snapped = false;
	board.LobbyState = -1;
	SocketGiverClass::StateType state = SocketGiverClass::StateType::FAILED;
	if (giver.Start(Self(), L"-SPAWN " + self_arguments + L" child " + mode, L"")) {
		do {
			service();
			state = giver.Poll(socket, [&] {
				if (dies == L"early") TerminateProcess(GetCurrentProcess(), 9);
				snapped = true;
				return(mode == L"badstate" ? BytesType(5) : KeepAliveClass::Pack({peer}));
			});
		} while (state == SocketGiverClass::StateType::WAITING);
	}
	if (giver.Was_Offered() != snapped) state = SocketGiverClass::StateType(99);
	board.LobbyHasSocket = socket != NO_SOCKET ? 1 : 0;
	board.LobbyState = int(state) + 1;
	while (socket != NO_SOCKET && board.Stop < 2) service();
	return(0);
}


// The game. Every mode but the plain one has a fault of its own.
int Child(BoardType & board, std::wstring const & mode, std::wstring const & self_arguments)
{
	std::string command;
	for (wchar_t const * at = GetCommandLineW(); *at != 0; at++) command.push_back(char(*at));
	std::uintptr_t const pipe = Find_Pipe_Argument(command);

	if (mode == L"quits") {
		return(1);
	}
	if (mode == L"silent") {
		Sleep(20000);
		return(1);
	}
	if (mode == L"shuts") {
		CloseHandle(reinterpret_cast<HANDLE>(pipe));
		Sleep(20000);
		return(1);
	}
	if (mode == L"stub") {
		// Starts the real game and leaves, so the lobby's socket cannot be duplicated for it.
		Launch(L"-SPAWN " + self_arguments + L" child plain -LINKPIPE=" + std::to_wstring(pipe), true);
		return(0);
	}
	if (mode == L"slow") {
		Sleep(1300);
	}

	SocketHolderClass holder;
	SocketHolderClass::ResultType const result = holder.Take(pipe, [&](ViewType state, SendType send) -> std::unique_ptr<LinkInterface> {
		if (mode == L"diesafter") TerminateProcess(GetCurrentProcess(), 9);
		if (mode == L"hangs") Sleep(20000);
		ULONG lobby = 0;
		if (mode == L"orphan" && GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(pipe), &lobby)) {
			HANDLE const process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, lobby);
			TerminateProcess(process, 9);
			WaitForSingleObject(process, 2000);
			CloseHandle(process);
		}
		return(KeepAliveClass::Unpack(state, std::move(send)));
	});

	if (mode == L"loads") {
		Sleep(300);
		CHECK(holder.Received() > 0);
		// With another user of Winsock in the process, the end of the holder's own use closes no socket.
		WSADATA other;
		CHECK(WSAStartup(MAKEWORD(2, 2), &other) == 0);
		holder.Close();
	}

	// The game asks for the old Winsock later on, and must still get it.
	WSADATA data;
	int const old = WSAStartup(MAKEWORD(1, 1), &data) == 0 && data.wVersion == MAKEWORD(1, 1) ? 0 : 50;
	if (mode == L"loads") {
		unsigned port = board.LobbyPort;
		SocketType const again = Open_Socket(port);
		CHECK(again != NO_SOCKET);
		closesocket(again);
	}
	board.Result = int(result) + 1 + old + Failures;
	if (mode == L"loads") {
		Sleep(2000);
		return(0);
	}
	while (board.Stop < 2) Sleep(5);
	return(0);
}


struct ScenarioType
{
	char const * Name;
	wchar_t const * Mode;
	wchar_t const * Dies;
	int Result;				// SocketHolderClass::ResultType + 1; 0 when the game never says.
	int LobbyState;			// SocketGiverClass::StateType + 1; -1 when the lobby died.
	int LobbyHasSocket;
	bool Answers;			// Someone still answers for the port at the end.
	bool Lossless;
	TimeType SilenceMax;	// 0 for no limit.
};


void Run_Scenario(ScenarioType const & scenario, int number)
{
	std::wstring const name = L"Local\\OpenTSHandover-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(number);
	BoardType & board = *Open_Board(name);
	HANDLE const player = Launch(L"board " + name + L" player");
	CHECK(Wait_For([&] {return(board.PlayerPort != 0);}, 5000));
	HANDLE const lobby = Launch(L"board " + name + L" lobby " + scenario.Mode + L" " + scenario.Dies);

	bool const lobby_dies = scenario.LobbyState == -1;
	CHECK(Wait_For([&] {return((lobby_dies ? WaitForSingleObject(lobby, 0) == WAIT_OBJECT_0 : board.LobbyState > 0)
		&& (scenario.Result == 0 || board.Result != 0));}, 9000));

	// Long enough for the new holder to be seen working, and for its own keep-alive to come round.
	Sleep(400);
	TimeType const now = Clock_Now();
	bool const answers = board.LastAnswer != 0 && now - board.LastAnswer < 100;
	board.Stop = 1;
	CHECK(WaitForSingleObject(player, 5000) == WAIT_OBJECT_0);
	board.Stop = 2;
	WaitForSingleObject(lobby, 5000);

	unsigned const lost = board.Asked - board.Answered;
	std::printf("%-34s silence %4llu ms, asked %5u, lost %4u, doubled %u, foreign %u\n", scenario.Name,
		board.LongestSilence.load(), board.Asked.load(), lost, board.Doubled.load(), board.Unknown.load());
	if (board.Result != scenario.Result || board.LobbyState != scenario.LobbyState) {
		std::printf("FAILED %s: game %d, lobby %d\n", scenario.Name, board.Result.load(), board.LobbyState.load());
		Failures++;
	}
	CHECK(board.LobbyHasSocket == scenario.LobbyHasSocket);
	CHECK(answers == scenario.Answers);
	CHECK(board.Answered > 10);
	CHECK(board.Doubled == 0);
	CHECK(board.Unknown == 0);
	CHECK(board.HeardAsks > 0);
	CHECK(!scenario.Lossless || lost == 0);
	CHECK(scenario.SilenceMax == 0 || board.LongestSilence <= scenario.SilenceMax);
	CloseHandle(player);
	CloseHandle(lobby);
}


// An IPv6 socket carries both families, and an IPv4 address looks the same on either kind.
void Test_Addresses(void)
{
	for (bool const mapped : {false, true}) {
		SOCKET const socket = WSASocketW(AF_INET6, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0, WSA_FLAG_OVERLAPPED);
		DWORD const only = mapped ? 0 : 1;
		setsockopt(socket, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<char const *>(&only), sizeof(only));
		sockaddr_in6 address = {};
		address.sin6_family = AF_INET6;
		InetPtonW(AF_INET6, mapped ? L"::ffff:127.0.0.1" : L"::1", &address.sin6_addr);
		int size = sizeof(address);
		CHECK(bind(socket, reinterpret_cast<sockaddr *>(&address), size) == 0);
		getsockname(socket, reinterpret_cast<sockaddr *>(&address), &size);

		EndpointType self = Loopback(ntohs(address.sin6_port));
		if (!mapped) {
			self.Address = {};
			self.Address[15] = 1;
			self.IsV6 = true;
		}
		BytesType const hello = {1, 2, 3};
		CHECK(Send_Datagram(socket, self, hello));
		EndpointType from;
		std::array<std::uint8_t, 64> buffer;
		std::size_t length = 0;
		CHECK(Receive_Datagram(socket, from, buffer, length));
		CHECK(from == self);
		CHECK(length == hello.size() && std::equal(hello.begin(), hello.end(), buffer.begin()));
		closesocket(socket);
	}
}


void Test_Rules(void)
{
	CHECK(Find_Pipe_Argument("\"C:\\a b\\Game.exe\" -SPAWN -LINKPIPE=1234") == 1234);
	CHECK(Find_Pipe_Argument("Game.exe -LINKPIPE=88 -SPAWN") == 88);
	CHECK(Find_Pipe_Argument("Game.exe -SPAWN") == 0);
	CHECK(Find_Pipe_Argument("Game.exe -LINKPIPE=88") == 0);
	CHECK(Find_Pipe_Argument("Game.exe -SPAWN -LINKPIPE=") == 0);
	CHECK(Find_Pipe_Argument("Game.exe -SPAWN -LINKPIPE=-4") == 0);
	CHECK(Find_Pipe_Argument("Game.exe -SPAWN -LINKPIPE=12x") == 0);
	CHECK(Find_Pipe_Argument("Game.exe -SPAWN -LINKPIPE=99999999999999999999999") == 0);

	// A number that is no pipe is refused without waiting.
	SocketHolderClass holder;
	TimeType const before = Clock_Now();
	CHECK(holder.Take(0x7FFFFFF0, KeepAliveClass::Unpack) == SocketHolderClass::ResultType::NONE);
	HANDLE const event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	CHECK(holder.Take(reinterpret_cast<std::uintptr_t>(event), KeepAliveClass::Unpack) == SocketHolderClass::ResultType::NONE);
	CloseHandle(event);
	CHECK(Clock_Now() - before < 500);

	KeepAliveClass::PeerType peer = TEMPLATE;
	peer.Endpoint = Loopback(4000);
	std::vector<BytesType> sent;
	SendType const send = [&](EndpointType const &, ViewType datagram) {
		sent.emplace_back(datagram.begin(), datagram.end());
		return(true);
	};
	BytesType const state = KeepAliveClass::Pack({peer});
	CHECK(KeepAliveClass::Unpack({}, send) == nullptr);
	CHECK(KeepAliveClass::Unpack(ViewType(state).first(state.size() - 1), send) == nullptr);
	CHECK(KeepAliveClass::Unpack(BytesType(state.size() * (KeepAliveClass::PEER_MAX + 1)), send) == nullptr);
	std::unique_ptr<LinkInterface> const link = KeepAliveClass::Unpack(state, send);
	CHECK(link != nullptr);
	if (link == nullptr) return;

	link->Tick(1000);
	link->Tick(1000 + KeepAliveClass::INTERVAL - 1);
	CHECK(sent.size() == 1);
	link->Tick(1000 + KeepAliveClass::INTERVAL);
	CHECK(sent.size() == 2);
	if (sent.empty()) return;

	BytesType ask = sent[0];
	sent.clear();
	link->Receive(peer.Endpoint, ask, 1);
	CHECK(sent.size() == 1 && sent[0].size() == ask.size() && sent[0][0] == KeepAliveClass::ANSWER);
	sent.clear();
	link->Receive(Loopback(4001), ask, 1);								// Another address.
	link->Receive(peer.Endpoint, ViewType(ask).first(ask.size() - 1), 1);	// Cut short.
	link->Receive(peer.Endpoint, ViewType(), 1);
	ask[5] ^= 1;
	link->Receive(peer.Endpoint, ask, 1);								// Another token.
	ask[5] ^= 1;
	ask[0] = KeepAliveClass::ANSWER;
	link->Receive(peer.Endpoint, ask, 1);								// An answer is not answered.
	CHECK(sent.empty());
}


// Starts the real game with a link and reports how long the link stayed silent. The harness of the
// private desktop runs this; it is no part of the automated test.
int Game(std::wstring const & exe, std::wstring const & folder, int seconds, std::wstring const & arguments)
{
	std::wstring const name = L"Local\\OpenTSHandover-" + std::to_wstring(GetCurrentProcessId()) + L"-game";
	BoardType & board = *Open_Board(name);
	HANDLE const player = Launch(L"board " + name + L" player");
	if (!Wait_For([&] {return(board.PlayerPort != 0);}, 5000)) return(2);

	timeBeginPeriod(1);
	unsigned port = 0;
	SocketType socket = Open_Socket(port);
	KeepAliveClass::PeerType peer = TEMPLATE;
	peer.Endpoint = Loopback(board.PlayerPort);
	KeepAliveClass link({peer}, [&](EndpointType const & to, ViewType datagram) {return(Send_Datagram(socket, to, datagram));});
	board.LobbyPort = port;

	SocketGiverClass giver;
	TimeType const start = Clock_Now();
	if (!giver.Start(exe, arguments, folder)) {
		std::printf("HANDOVER could not start the game\n");
		board.Stop = 1;
		return(2);
	}
	HANDLE const game = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, giver.Process_ID());
	TimeType offered = 0;
	SocketGiverClass::StateType state;
	std::array<std::uint8_t, 2048> buffer;
	do {
		EndpointType from;
		std::size_t size;
		while (Receive_Datagram(socket, from, buffer, size)) {
			link.Receive(from, ViewType(buffer.data(), size), Clock_Now());
		}
		link.Tick(Clock_Now());
		Sleep(1);
		state = giver.Poll(socket, [&] {
			offered = Clock_Now();
			return(KeepAliveClass::Pack({peer}));
		});
	} while (state == SocketGiverClass::StateType::WAITING);
	TimeType const done = Clock_Now();
	bool const taken = state == SocketGiverClass::StateType::DONE;
	std::printf("HANDOVER %s, game ready after %llu ms, exchange took %llu ms\n", taken ? "done" : "FAILED",
		offered != 0 ? offered - start : 0, offered != 0 ? done - offered : 0);
	std::fflush(stdout);

	// The game answers until it has loaded; the first silent second marks the end of that.
	bool loaded = false;
	bool gone = false;
	if (taken) {
		Wait_For([&] {
			gone = WaitForSingleObject(game, 0) == WAIT_OBJECT_0;
			loaded = Clock_Now() - std::max<TimeType>(board.LastAnswer, done) > 1000;
			return(gone || loaded);
		}, TimeType(seconds) * 1000);
	}
	unsigned long long const held = board.LastAnswer > done ? board.LastAnswer - done : 0;
	std::printf("HANDOVER held for %llu ms after the exchange, closed while the game ran: %s, longest silence %llu ms, asked %u, doubled %u, foreign %u\n",
		held, loaded && !gone ? "yes" : "no", board.LongestSilence.load(), board.Asked.load(), board.Doubled.load(), board.Unknown.load());
	board.Stop = 1;
	WaitForSingleObject(player, 3000);

	// The match goes on without the link until its own end.
	TimeType const used = Clock_Now() - start;
	TimeType const limit = TimeType(seconds) * 1000;
	DWORD code = 1;
	if (WaitForSingleObject(game, used < limit ? DWORD(limit - used) : 0) != WAIT_OBJECT_0) {
		std::printf("HANDOVER the game did not end by itself\n");
		TerminateProcess(game, 1);
	} else {
		GetExitCodeProcess(game, &code);
	}
	std::printf("HANDOVER game exit code %lu\n", code);
	return(taken && loaded && !gone && held > 0 && code == 0 && board.Doubled == 0 && board.Unknown == 0 ? 0 : 1);
}

}


int wmain(int argc, wchar_t ** argv)
{
	// Ties this process to the desktop it was started on, so that whoever runs it can check which one that is.
	IsGUIThread(TRUE);

	WSADATA data;
	int at = 1;
	if (at < argc && std::wcscmp(argv[at], L"-SPAWN") == 0) at++;
	std::wstring const command = at < argc ? argv[at] : L"";

	if (command == L"board" && at + 2 < argc) {
		BoardType & board = *Open_Board(argv[at + 1]);
		std::wstring const role = argv[at + 2];
		std::wstring const base = std::wstring(L"board ") + argv[at + 1];
		std::wstring const mode = at + 3 < argc ? argv[at + 3] : L"plain";
		if (role == L"child") return(Child(board, mode, base));
		if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return(2);
		if (role == L"player") return(Player(board));
		return(Lobby(board, base, mode, at + 4 < argc ? argv[at + 4] : L"-"));
	}

	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return(2);
	if (command == L"game") {
		if (argc < 6) return(2);
		return(Game(argv[2], argv[3], _wtoi(argv[4]), argv[5]));
	}

	Test_Rules();
	Test_Addresses();

	ScenarioType const scenarios[] = {
		{"plain",							L"plain",		L"-",		2, 2, 0, true, true, 1000},
		{"game slow to start",				L"slow",		L"-",		2, 2, 0, true, true, 1000},
		{"game closes the link",			L"loads",		L"-",		2, 2, 0, false, false, 0},
		{"game never confirms",				L"silent",		L"-",		0, 3, 1, true, true, 1000},
		{"game hangs with the offer",		L"hangs",		L"-",		0, 3, 1, true, false, 0},
		{"game dies at once",				L"quits",		L"-",		0, 3, 1, true, true, 1000},
		{"game dies with the offer",		L"diesafter",	L"-",		0, 3, 1, true, false, 0},
		{"pipe broken",						L"shuts",		L"-",		0, 3, 1, true, true, 1000},
		{"link state refused",				L"badstate",	L"-",		0, 3, 1, true, false, 0},
		{"socket not duplicated, bound again", L"stub",		L"-",		3, 2, 0, true, false, 1000},
		{"lobby dies before the offer",		L"plain",		L"early",	1, -1, 0, false, false, 0},
		{"lobby dies after the offer",		L"orphan",		L"-",		2, -1, 0, true, true, 1000},
	};
	// The first two are timed on their own; the others may run side by side.
	std::vector<std::jthread> threads;
	int number = 0;
	for (ScenarioType const & scenario : scenarios) {
		if (number < 2) {
			Run_Scenario(scenario, number);
		} else {
			threads.emplace_back([&scenario, number] {Run_Scenario(scenario, number);});
		}
		number++;
	}
	threads.clear();

	std::printf("%s\n", Failures == 0 ? "socket hand-over: all passed" : "socket hand-over: FAILED");
	return(Failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
}
