/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwisclient.h"

#include <windows.h>
#include <winsock.h>

#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

#pragma comment(lib, "wsock32.lib")


namespace Xwis {

unsigned Tick_Count(void)
{
	return((unsigned)GetTickCount());
}


struct ClientSharedType
{
	mutable std::mutex Lock;
	std::atomic<bool> Stopping{false};
	std::atomic<SOCKET> Socket{INVALID_SOCKET};
	SignInMachine Machine;
	LobbyModelType Model;
	std::deque<std::string> Outbox;
	std::string Host;
	int Port = 0;
	std::thread Worker;
};


namespace {

void Close_Socket(ClientSharedType & shared)
{
	SOCKET socket_id = shared.Socket.exchange(INVALID_SOCKET);
	if (socket_id != INVALID_SOCKET) {
		shutdown(socket_id, 2);
		closesocket(socket_id);
	}
}


// Sends the line and wipes it, so a password line leaves no copy behind.
bool Send_All(SOCKET socket_id, std::string & line)
{
	line += "\r\n";
	size_t sent = 0;
	bool ok = true;
	while (sent < line.size()) {
		int count = send(socket_id, line.data() + sent, (int)(line.size() - sent), 0);
		if (count <= 0) {
			ok = false;
			break;
		}
		sent += (size_t)count;
	}
	Wipe(line);
	return(ok);
}


void Run(std::shared_ptr<ClientSharedType> shared)
{
	WSADATA data;
	if (WSAStartup(0x0101, &data) != 0) {
		std::lock_guard<std::mutex> hold(shared->Lock);
		shared->Machine.On_Connect_Failed(XE_UNREACHABLE);
		return;
	}

	SOCKET socket_id = INVALID_SOCKET;
	ErrorType failure = XE_NONE;
	unsigned long address = inet_addr(shared->Host.c_str());
	if (address == INADDR_NONE) {
		hostent * entry = gethostbyname(shared->Host.c_str());
		if (entry == nullptr || entry->h_addrtype != AF_INET || entry->h_addr_list[0] == nullptr) {
			failure = XE_LOOKUP;
		} else {
			std::memcpy(&address, entry->h_addr_list[0], sizeof(address));
		}
	}
	if (failure == XE_NONE) {
		socket_id = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		sockaddr_in where = {};
		where.sin_family = AF_INET;
		where.sin_addr.s_addr = address;
		where.sin_port = htons((unsigned short)shared->Port);
		// Connect without blocking so Cancel and the sign-in timeout are not held up by the OS connect timeout.
		bool connected = false;
		if (socket_id != INVALID_SOCKET) {
			u_long nonblocking = 1;
			ioctlsocket(socket_id, FIONBIO, &nonblocking);
			if (connect(socket_id, (sockaddr *)&where, sizeof(where)) == 0) {
				connected = true;
			} else if (WSAGetLastError() == WSAEWOULDBLOCK) {
				unsigned begun = Tick_Count();
				failure = XE_TIMEOUT;
				while (!shared->Stopping && Tick_Count() - begun < SIGNIN_TIMEOUT_MS) {
					fd_set writable;
					fd_set failed;
					FD_ZERO(&writable);
					FD_ZERO(&failed);
					FD_SET(socket_id, &writable);
					FD_SET(socket_id, &failed);
					timeval wait = {0, 100000};
					int ready = select(0, nullptr, &writable, &failed, &wait);
					if (ready < 0 || (ready > 0 && !FD_ISSET(socket_id, &writable))) {
						failure = XE_UNREACHABLE;
						break;
					}
					if (ready > 0) {
						connected = true;
						failure = XE_NONE;
						break;
					}
				}
				if (shared->Stopping && !connected) failure = XE_NONE;
			}
			nonblocking = 0;
			ioctlsocket(socket_id, FIONBIO, &nonblocking);
		}
		if (!connected) {
			if (failure == XE_NONE && !shared->Stopping) failure = XE_UNREACHABLE;
			if (socket_id != INVALID_SOCKET) closesocket(socket_id);
			socket_id = INVALID_SOCKET;
		}
	}

	if (failure != XE_NONE || shared->Stopping) {
		if (socket_id != INVALID_SOCKET) closesocket(socket_id);
		if (failure != XE_NONE) {
			std::lock_guard<std::mutex> hold(shared->Lock);
			shared->Machine.On_Connect_Failed(failure);
		}
		WSACleanup();
		return;
	}
	shared->Socket = socket_id;

	std::vector<std::string> first;
	{
		std::lock_guard<std::mutex> hold(shared->Lock);
		first = shared->Machine.On_Connected(Tick_Count());
	}
	bool alive = true;
	for (std::string & line : first) {
		if (alive) alive = Send_All(socket_id, line);
		else Wipe(line);
	}

	std::string pending;
	while (alive && !shared->Stopping) {
		fd_set readable;
		FD_ZERO(&readable);
		FD_SET(socket_id, &readable);
		timeval wait = {0, 100000};
		int ready = select(0, &readable, nullptr, nullptr, &wait);
		if (ready < 0) break;
		if (ready > 0) {
			char buffer[1024];
			int count = recv(socket_id, buffer, sizeof(buffer), 0);
			if (count <= 0) break;
			pending.append(buffer, (size_t)count);
			size_t end;
			while ((end = pending.find('\n')) != std::string::npos) {
				std::string text = pending.substr(0, end);
				pending.erase(0, end + 1);
				if (!text.empty() && text.back() == '\r') text.pop_back();
				LineType line;
				if (!Parse_Line(text, line)) continue;
				std::vector<std::string> reply;
				{
					std::lock_guard<std::mutex> hold(shared->Lock);
					reply = shared->Machine.On_Line(line, Tick_Count());
					if (shared->Machine.State() == XS_SIGNED_IN) shared->Model.Apply(line);
				}
				for (std::string & out : reply) if (alive) alive = Send_All(socket_id, out);
			}
			if (pending.size() > 4096) break;
		}

		std::deque<std::string> outgoing;
		{
			std::lock_guard<std::mutex> hold(shared->Lock);
			shared->Machine.On_Tick(Tick_Count());
			if (shared->Machine.State() == XS_FAILED) break;
			if (shared->Machine.State() == XS_SIGNED_IN) outgoing.swap(shared->Outbox);
		}
		for (std::string & out : outgoing) if (alive) alive = Send_All(socket_id, out);
	}

	if (!shared->Stopping) {
		std::lock_guard<std::mutex> hold(shared->Lock);
		shared->Machine.On_Closed();
	}
	Close_Socket(*shared);
	WSACleanup();
}

}


ClientType::ClientType(void) : Shared(std::make_shared<ClientSharedType>())
{
}


ClientType::~ClientType(void)
{
	Stop();
}


bool ClientType::Start(std::string const & host, int port, std::string const & nick, std::string & password)
{
	Stop();
	Shared = std::make_shared<ClientSharedType>();
	std::lock_guard<std::mutex> hold(Shared->Lock);
	Shared->Machine.Begin(nick, password, Tick_Count());
	Wipe(password);
	Shared->Model.Reset(nick);
	if (host.empty() || port < 1 || port > 65535) {
		Shared->Machine.On_Connect_Failed(XE_NOT_CONFIGURED);
		return(false);
	}
	if (!Is_Valid_Nick(nick)) {
		Shared->Machine.On_Connect_Failed(XE_NICK_INVALID);
		return(false);
	}
	Shared->Host = host;
	Shared->Port = port;
	Shared->Worker = std::thread(Run, Shared);
	return(true);
}


void ClientType::Stop(void)
{
	if (!Shared) return;
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		Shared->Stopping = true;
		if (Shared->Machine.State() == XS_SIGNED_IN) {
			SOCKET socket_id = Shared->Socket;
			for (std::string & line : Shared->Machine.Sign_Out()) {
				if (socket_id != INVALID_SOCKET) Send_All(socket_id, line);
			}
		} else {
			Shared->Machine.Cancel();
		}
	}
	if (Shared->Worker.joinable()) Shared->Worker.join();
}


StateType ClientType::State(void) const
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	return(Shared->Machine.State());
}


ErrorType ClientType::Error(void) const
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	return(Shared->Machine.Error());
}


std::string ClientType::Server_Text(void) const
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	return(Shared->Machine.Server_Text());
}


std::string ClientType::Nick(void) const
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	return(Shared->Machine.Nick());
}


LobbyModelType ClientType::Lobby(void) const
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	return(Shared->Model);
}


bool ClientType::Take_Game_Start(GameStartType & start, bool & owner)
{
	std::lock_guard<std::mutex> hold(Shared->Lock);
	owner = Shared->Model.Is_Owner();
	return(Shared->Model.Take_Game_Start(start));
}


void ClientType::Queue(std::string const & line)
{
	if (line.empty()) return;
	std::lock_guard<std::mutex> hold(Shared->Lock);
	if (Shared->Machine.State() == XS_SIGNED_IN) Shared->Outbox.push_back(line);
}


void ClientType::Refresh_List(void)
{
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		Shared->Model.Begin_List();
	}
	Queue(Format_Line("LIST", {}));
}


void ClientType::Join(std::string const & channel, std::string const & key)
{
	if (key.empty()) Queue(Format_Line("JOIN", {channel}));
	else Queue(Format_Line("JOIN", {channel, key}));
	Queue(Format_Line("NAMES", {channel}));
}


void ClientType::Leave(void)
{
	std::string joined;
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		joined = Shared->Model.Joined();
	}
	if (!joined.empty()) Queue(Format_Line("PART", {joined}));
}


void ClientType::Say(std::string const & text, bool action)
{
	std::string joined;
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		joined = Shared->Model.Joined();
		if (joined.empty() || text.empty()) return;
		Shared->Model.Local_Say(text, action);
	}
	std::string body = action ? std::string("\x01") + "ACTION " + text + "\x01" : text;
	Queue(Format_Line("PRIVMSG", {joined, body}));
}


void ClientType::Create_Game(std::string const & channel, int max_players, std::string const & key)
{
	Join(channel, key);
	Queue(Format_Line("MODE", {channel, "+l", std::to_string(max_players)}));
}


void ClientType::Send_Game_Options(std::string const & options)
{
	std::string joined;
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		joined = Shared->Model.Joined();
	}
	if (!joined.empty()) Queue(Format_Line("GAMEOPTIONS", {joined, options}));
}


void ClientType::Start_Game(void)
{
	std::string joined;
	{
		std::lock_guard<std::mutex> hold(Shared->Lock);
		joined = Shared->Model.Joined();
	}
	if (!joined.empty()) Queue(Format_Line("GAMESTART", {joined}));
}

}
