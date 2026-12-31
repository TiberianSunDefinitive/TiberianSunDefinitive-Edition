/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "sockethandover.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstring>

namespace P2P {

namespace {

constexpr DWORD OFFER_WAIT = 5000;		// The new process waits this long for the lobby's next Poll.
constexpr DWORD CONFIRM_WAIT = 2000;
constexpr TimeType REBIND_WAIT = 1000;
constexpr DWORD IDLE_WAIT = 20;
constexpr std::size_t PEER_SIZE = 35;
constexpr std::string_view PIPE_ARGUMENT = " -LINKPIPE=";

enum MessageType : std::uint8_t {
	MSG_READY = 1,		// New process: started and waiting.
	MSG_OFFER,			// Lobby: socket and link state.
	MSG_TAKEN,			// New process: the link runs here.
	MSG_NO_SOCKET,		// New process: the offered socket could not be opened.
	MSG_RELEASED		// Lobby: the port is free, bind it again.
};

struct OfferType
{
	std::uint8_t Kind;
	std::uint8_t HasSocket;
	std::uint8_t IsV6Only;
	std::uint8_t Unused;
	std::uint32_t StateSize;
	sockaddr_storage Local;
	WSAPROTOCOL_INFOW Info;
	std::uint8_t State[STATE_MAX];
};


// One message, whole or not at all. A pending transfer is always finished or cancelled on return.
bool Transfer(HANDLE pipe, bool write, void * buffer, DWORD size, DWORD & moved, DWORD wait)
{
	moved = 0;
	OVERLAPPED overlapped = {};
	overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (overlapped.hEvent == nullptr) {
		return(false);
	}
	BOOL const now = write ? WriteFile(pipe, buffer, size, nullptr, &overlapped) : ReadFile(pipe, buffer, size, nullptr, &overlapped);
	bool good = now != FALSE || GetLastError() == ERROR_IO_PENDING;
	if (good) {
		if (WaitForSingleObject(overlapped.hEvent, wait) != WAIT_OBJECT_0) {
			CancelIoEx(pipe, &overlapped);
		}
		good = GetOverlappedResult(pipe, &overlapped, &moved, TRUE) != FALSE;
	}
	CloseHandle(overlapped.hEvent);
	return(good);
}


bool Say(HANDLE pipe, MessageType message)
{
	std::uint8_t byte = message;
	DWORD moved;
	return(Transfer(pipe, true, &byte, 1, moved, CONFIRM_WAIT) && moved == 1);
}


// The one-byte message that arrives, or 0.
std::uint8_t Hear(HANDLE pipe, DWORD wait)
{
	std::uint8_t byte = 0;
	DWORD moved;
	return(Transfer(pipe, false, &byte, 1, moved, wait) && moved == 1 ? byte : std::uint8_t(0));
}


sockaddr_storage Local_Address(SOCKET socket)
{
	sockaddr_storage local = {};
	int size = sizeof(local);
	if (getsockname(socket, reinterpret_cast<sockaddr *>(&local), &size) != 0) {
		return(sockaddr_storage{});
	}
	return(local);
}


SOCKET Bind_Again(OfferType const & offer)
{
	TimeType const deadline = Clock_Now() + REBIND_WAIT;
	int const size = offer.Local.ss_family == AF_INET6 ? int(sizeof(sockaddr_in6)) : int(sizeof(sockaddr_in));
	for (;;) {
		SOCKET const socket = WSASocketW(offer.Local.ss_family, SOCK_DGRAM, IPPROTO_UDP, nullptr, 0,
			WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
		if (socket == INVALID_SOCKET) {
			return(INVALID_SOCKET);
		}
		if (offer.Local.ss_family == AF_INET6) {
			DWORD const only = offer.IsV6Only;
			setsockopt(socket, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<char const *>(&only), sizeof(only));
		}
		if (bind(socket, reinterpret_cast<sockaddr const *>(&offer.Local), size) == 0) {
			return(socket);
		}
		closesocket(socket);
		if (Clock_Now() >= deadline) {
			return(INVALID_SOCKET);
		}
		Sleep(IDLE_WAIT);
	}
}

}


KeepAliveClass::KeepAliveClass(std::vector<PeerType> peers, SendType send) :
	Peers(std::move(peers)),
	Send(std::move(send))
{
}


BytesType KeepAliveClass::Pack(std::vector<PeerType> const & peers)
{
	BytesType state;
	for (PeerType const & peer : peers) {
		state.insert(state.end(), peer.Endpoint.Address.begin(), peer.Endpoint.Address.end());
		state.push_back(std::uint8_t(peer.Endpoint.Port >> 8));
		state.push_back(std::uint8_t(peer.Endpoint.Port));
		state.push_back(peer.Endpoint.IsV6 ? 1 : 0);
		state.insert(state.end(), peer.Token.begin(), peer.Token.end());
	}
	return(state);
}


std::unique_ptr<LinkInterface> KeepAliveClass::Unpack(ViewType state, SendType send)
{
	if (state.empty() || state.size() % PEER_SIZE != 0 || state.size() / PEER_SIZE > PEER_MAX) {
		return(nullptr);
	}
	std::vector<PeerType> peers;
	for (; !state.empty(); state = state.subspan(PEER_SIZE)) {
		PeerType peer;
		std::copy_n(state.begin(), 16, peer.Endpoint.Address.begin());
		peer.Endpoint.Port = std::uint16_t(state[16] << 8 | state[17]);
		peer.Endpoint.IsV6 = state[18] != 0;
		std::copy_n(state.begin() + 19, 16, peer.Token.begin());
		peers.push_back(peer);
	}
	return(std::make_unique<KeepAliveClass>(std::move(peers), std::move(send)));
}


void KeepAliveClass::Receive(EndpointType const & from, ViewType datagram, TimeType)
{
	if (datagram.size() != MESSAGE_SIZE || datagram[0] != ASK) {
		return;
	}
	for (PeerType const & peer : Peers) {
		if (peer.Endpoint == from && std::equal(peer.Token.begin(), peer.Token.end(), datagram.begin() + 1)) {
			std::array<std::uint8_t, MESSAGE_SIZE> answer;
			std::copy(datagram.begin(), datagram.end(), answer.begin());
			answer[0] = ANSWER;
			Send(from, answer);
			return;
		}
	}
}


void KeepAliveClass::Tick(TimeType now)
{
	if (now < NextAsk) {
		return;
	}
	NextAsk = now + INTERVAL;
	Counter++;
	for (PeerType const & peer : Peers) {
		std::array<std::uint8_t, MESSAGE_SIZE> ask;
		ask[0] = ASK;
		std::copy(peer.Token.begin(), peer.Token.end(), ask.begin() + 1);
		std::memcpy(&ask[17], &Counter, sizeof(Counter));
		Send(peer.Endpoint, ask);
	}
}


TimeType Clock_Now(void)
{
	return(TimeType(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()));
}


bool Send_Datagram(SocketType socket, EndpointType const & to, ViewType datagram)
{
	int const family = Local_Address(socket).ss_family;
	sockaddr_in v4 = {};
	sockaddr_in6 v6 = {};
	sockaddr const * address = reinterpret_cast<sockaddr const *>(&v6);
	int size = sizeof(v6);
	if (family == AF_INET && !to.IsV6) {
		v4.sin_family = AF_INET;
		v4.sin_port = htons(to.Port);
		std::memcpy(&v4.sin_addr, to.Address.data(), 4);
		address = reinterpret_cast<sockaddr const *>(&v4);
		size = sizeof(v4);
	} else if (family == AF_INET6) {
		v6.sin6_family = AF_INET6;
		v6.sin6_port = htons(to.Port);
		if (to.IsV6) {
			std::memcpy(&v6.sin6_addr, to.Address.data(), 16);
		} else {
			v6.sin6_addr.s6_addr[10] = v6.sin6_addr.s6_addr[11] = 0xFF;
			std::memcpy(&v6.sin6_addr.s6_addr[12], to.Address.data(), 4);
		}
	} else {
		return(false);
	}
	return(sendto(socket, reinterpret_cast<char const *>(datagram.data()), int(datagram.size()), 0, address, size) == int(datagram.size()));
}


bool Receive_Datagram(SocketType socket, EndpointType & from, std::span<std::uint8_t> buffer, std::size_t & size)
{
	for (int tries = 0; tries < 64; tries++) {
		sockaddr_storage source = {};
		int length = sizeof(source);
		int const got = recvfrom(socket, reinterpret_cast<char *>(buffer.data()), int(buffer.size()), 0, reinterpret_cast<sockaddr *>(&source), &length);
		if (got == SOCKET_ERROR) {
			// A refused earlier send and an oversized datagram are reported here too, and more may be waiting.
			int const error = WSAGetLastError();
			if (error == WSAECONNRESET || error == WSAENETRESET || error == WSAEMSGSIZE) {
				continue;
			}
			return(false);
		}
		from = EndpointType();
		if (source.ss_family == AF_INET) {
			sockaddr_in const & v4 = reinterpret_cast<sockaddr_in const &>(source);
			from.Port = ntohs(v4.sin_port);
			std::memcpy(from.Address.data(), &v4.sin_addr, 4);
		} else {
			sockaddr_in6 const & v6 = reinterpret_cast<sockaddr_in6 const &>(source);
			from.Port = ntohs(v6.sin6_port);
			from.IsV6 = !IN6_IS_ADDR_V4MAPPED(&v6.sin6_addr);
			std::memcpy(from.Address.data(), &v6.sin6_addr.s6_addr[from.IsV6 ? 0 : 12], from.IsV6 ? 16 : 4);
		}
		size = std::size_t(got);
		return(true);
	}
	return(false);
}


std::uintptr_t Find_Pipe_Argument(std::string_view command)
{
	std::size_t const at = command.find(PIPE_ARGUMENT);
	if (at == std::string_view::npos || command.find(" -SPAWN") == std::string_view::npos) {
		return(0);
	}
	char const * const end = command.data() + command.size();
	std::uintptr_t value = 0;
	auto const [stop, error] = std::from_chars(command.data() + at + PIPE_ARGUMENT.size(), end, value);
	return(error == std::errc() && (stop == end || *stop == ' ') ? value : 0);
}


SocketGiverClass::~SocketGiverClass(void)
{
	Close();
}


void SocketGiverClass::Close(void)
{
	if (Pipe != nullptr) CloseHandle(Pipe);
	if (Process != nullptr) CloseHandle(Process);
	Pipe = nullptr;
	Process = nullptr;
}


SocketGiverClass::StateType SocketGiverClass::Fail(void)
{
	// The new process may hold a copy of the socket, and only its end takes that away.
	if (Process != nullptr) {
		TerminateProcess(Process, EXIT_FAILURE);
		WaitForSingleObject(Process, CONFIRM_WAIT);
	}
	Close();
	State = StateType::FAILED;
	return(State);
}


bool SocketGiverClass::Start(std::wstring const & exe, std::wstring const & arguments, std::wstring const & directory)
{
	if (Pipe != nullptr) {
		return(false);
	}
	Offered = false;
	State = StateType::FAILED;

	static std::atomic<unsigned> _serial = 0;
	LARGE_INTEGER ticks;
	QueryPerformanceCounter(&ticks);
	std::wstring const name = L"\\\\.\\pipe\\OpenTS-link-" + std::to_wstring(GetCurrentProcessId()) + L"-"
		+ std::to_wstring(ticks.QuadPart) + L"-" + std::to_wstring(++_serial);

	// One instance, taken by our own second handle at once, so no other process can connect.
	HANDLE const pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
		PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 2 * sizeof(OfferType), 2 * sizeof(OfferType), 0, nullptr);
	if (pipe == INVALID_HANDLE_VALUE) {
		return(false);
	}
	Pipe = pipe;
	SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
	HANDLE theirs = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, &inherit, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
	if (theirs == INVALID_HANDLE_VALUE) {
		Close();
		return(false);
	}
	DWORD mode = PIPE_READMODE_MESSAGE;
	bool good = SetNamedPipeHandleState(theirs, &mode, nullptr, nullptr) != FALSE;

	// Sockets are inheritable by default, so the new process is given the pipe and nothing else.
	SIZE_T size = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
	std::vector<std::uint8_t> storage(size);
	auto const attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
	if (good && InitializeProcThreadAttributeList(attributes, 1, 0, &size)) {
		STARTUPINFOEXW startup = {};
		startup.StartupInfo.cb = sizeof(startup);
		startup.lpAttributeList = attributes;
		std::wstring command = L"\"" + exe + L"\" " + arguments + std::wstring(PIPE_ARGUMENT.begin(), PIPE_ARGUMENT.end()) + std::to_wstring(reinterpret_cast<std::uintptr_t>(theirs));
		PROCESS_INFORMATION process = {};
		good = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &theirs, sizeof(theirs), nullptr, nullptr)
			&& CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr,
				directory.empty() ? nullptr : directory.c_str(), &startup.StartupInfo, &process);
		DeleteProcThreadAttributeList(attributes);
		if (good) {
			CloseHandle(process.hThread);
			Process = process.hProcess;
			ProcessID = process.dwProcessId;
		}
	} else {
		good = false;
	}
	CloseHandle(theirs);
	if (!good) {
		Close();
		return(false);
	}
	Deadline = Clock_Now() + StartWait;
	State = StateType::WAITING;
	return(true);
}


SocketGiverClass::StateType SocketGiverClass::Poll(SocketType & socket, std::function<BytesType()> const & snapshot)
{
	if (State != StateType::WAITING) {
		return(State);
	}
	DWORD waiting = 0;
	if (!PeekNamedPipe(Pipe, nullptr, 0, nullptr, &waiting, nullptr)) {
		return(Fail());
	}
	if (waiting == 0) {
		return(Clock_Now() >= Deadline ? Fail() : State);
	}
	if (Hear(Pipe, 0) != MSG_READY) {
		return(Fail());
	}

	Offered = true;
	BytesType state = snapshot();
	StateType const result = state.size() <= STATE_MAX ? Offer(socket, state) : Fail();
	SecureZeroMemory(state.data(), state.size());
	return(result);
}


SocketGiverClass::StateType SocketGiverClass::Offer(SocketType & socket, ViewType state)
{
	OfferType offer = {};
	offer.Kind = MSG_OFFER;
	offer.StateSize = std::uint32_t(state.size());
	std::copy(state.begin(), state.end(), offer.State);
	offer.Local = Local_Address(socket);
	if (offer.Local.ss_family == AF_INET6) {
		DWORD only = 1;
		int length = sizeof(only);
		getsockopt(socket, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<char *>(&only), &length);
		offer.IsV6Only = only != 0;
	}
	offer.HasSocket = WSADuplicateSocketW(socket, ProcessID, &offer.Info) == 0;

	DWORD const bytes = DWORD(offsetof(OfferType, State) + state.size());
	DWORD moved;
	bool const sent = Transfer(Pipe, true, &offer, bytes, moved, CONFIRM_WAIT) && moved == bytes;
	SecureZeroMemory(&offer, sizeof(offer));
	if (!sent) {
		return(Fail());
	}

	std::uint8_t reply = Hear(Pipe, CONFIRM_WAIT);
	if (reply == MSG_NO_SOCKET) {
		closesocket(socket);
		socket = NO_SOCKET;
		reply = Say(Pipe, MSG_RELEASED) ? Hear(Pipe, CONFIRM_WAIT) : std::uint8_t(0);
	}
	if (reply != MSG_TAKEN) {
		return(Fail());
	}
	if (socket != NO_SOCKET) {
		closesocket(socket);
		socket = NO_SOCKET;
	}
	Close();
	State = StateType::DONE;
	return(State);
}


SocketHolderClass::ResultType SocketHolderClass::Take(std::uintptr_t pipe, MakeType const & make)
{
	HANDLE const handle = reinterpret_cast<HANDLE>(pipe);
	if (IsStarted || pipe == 0 || GetFileType(handle) != FILE_TYPE_PIPE) {
		return(ResultType::NONE);
	}
	SetHandleInformation(handle, HANDLE_FLAG_INHERIT, 0);
	WSADATA data;
	ResultType result = ResultType::NONE;
	if (WSAStartup(MAKEWORD(2, 2), &data) == 0) {
		IsStarted = true;
		try {
			result = Take_From(handle, make);
		} catch (...) {
			result = ResultType::NONE;
		}
		if (result == ResultType::NONE) {
			Close();
		}
	}
	CloseHandle(handle);
	return(result);
}


SocketHolderClass::ResultType SocketHolderClass::Take_From(void * pipe, MakeType const & make)
{
	if (!Say(pipe, MSG_READY)) {
		return(ResultType::NONE);
	}
	OfferType offer = {};
	struct WipeType
	{
		OfferType & Offer;
		~WipeType(void) {SecureZeroMemory(&Offer, sizeof(Offer));}
	} const wipe{offer};

	DWORD moved = 0;
	if (!Transfer(pipe, false, &offer, sizeof(offer), moved, OFFER_WAIT)
			|| moved < offsetof(OfferType, State)
			|| offer.Kind != MSG_OFFER
			|| offer.StateSize != moved - offsetof(OfferType, State)
			|| (offer.Local.ss_family != AF_INET && offer.Local.ss_family != AF_INET6)) {
		return(ResultType::NONE);
	}

	ResultType result = ResultType::TAKEN;
	SOCKET socket = INVALID_SOCKET;
	if (offer.HasSocket) {
		socket = WSASocketW(FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, &offer.Info, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
		// A socket made for another process opens here as whatever has that handle's number, so it is not closed either.
		sockaddr_storage const local = Local_Address(socket);
		if (std::memcmp(&local, &offer.Local, sizeof(local)) != 0) {
			socket = INVALID_SOCKET;
		}
	}
	if (socket == INVALID_SOCKET) {
		if (!Say(pipe, MSG_NO_SOCKET) || Hear(pipe, CONFIRM_WAIT) != MSG_RELEASED) {
			return(ResultType::NONE);
		}
		result = ResultType::REBOUND;
		socket = Bind_Again(offer);
		if (socket == INVALID_SOCKET) {
			return(ResultType::NONE);
		}
	}
	Socket = socket;

	u_long nonblocking = 1;
	BOOL report = FALSE;
	DWORD bytes;
	if (ioctlsocket(socket, FIONBIO, &nonblocking) != 0) {
		return(ResultType::NONE);
	}
	WSAIoctl(socket, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &bytes, nullptr, nullptr);

	Link = make(ViewType(offer.State, offer.StateSize), [this](EndpointType const & to, ViewType datagram) {
		return(Send_Datagram(Socket, to, datagram));
	});
	if (Link == nullptr) {
		return(ResultType::NONE);
	}
	Thread = std::jthread([this](std::stop_token stop) {Run(stop);});

	// The link runs here now. A lobby that is already gone cannot hear this and does not need to.
	Say(pipe, MSG_TAKEN);
	return(result);
}


void SocketHolderClass::Run(std::stop_token stop)
{
	std::array<std::uint8_t, 2048> buffer;
	while (!stop.stop_requested()) {
		fd_set readable;
		FD_ZERO(&readable);
		FD_SET(Socket, &readable);
		timeval const wait = {0, IDLE_WAIT * 1000};
		if (select(0, &readable, nullptr, nullptr, &wait) == SOCKET_ERROR) {
			Sleep(IDLE_WAIT);
		}
		try {
			EndpointType from;
			std::size_t size;
			for (int limit = 0; limit < 64 && Receive_Datagram(Socket, from, buffer, size); limit++) {
				Count++;
				Link->Receive(from, ViewType(buffer.data(), size), Clock_Now());
			}
			Link->Tick(Clock_Now());
		} catch (...) {
			// Out of memory: this round is lost, as a datagram can be.
		}
	}
}


void SocketHolderClass::Close(void)
{
	Thread = std::jthread();
	Link.reset();
	if (Socket != NO_SOCKET) {
		closesocket(Socket);
		Socket = NO_SOCKET;
	}
	if (IsStarted) {
		WSACleanup();
		IsStarted = false;
	}
}

}
