#include "bridge.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <mswsock.h>

#include <algorithm>
#include <cstring>

namespace {

constexpr int QUEUE = 1 << 20;


std::uint32_t Read_Id(std::uint8_t const * bytes)
{
	std::uint32_t id;
	std::memcpy(&id, bytes, sizeof(id));
	return(id);
}

}


std::uint32_t BridgeClass::Sender(std::span<std::uint8_t const> datagram)
{
	return(Read_Id(datagram.data()));
}


std::uint32_t BridgeClass::Receiver(std::span<std::uint8_t const> datagram)
{
	return(Read_Id(datagram.data() + 4));
}


void BridgeClass::Set_Receiver(std::span<std::uint8_t> datagram, std::uint32_t id)
{
	std::memcpy(datagram.data() + 4, &id, sizeof(id));
}


void BridgeClass::Close(void)
{
	if (Match) CloseHandle(Match);
	if (Socket != INVALID_SOCKET) {
		closesocket(Socket);
		WSACleanup();
	}
	Match = nullptr;
	Socket = INVALID_SOCKET;
	Number = 0;
	Seats = {};
}


bool BridgeClass::Open(void)
{
	if (Number) return(false);
	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return(false);
	Socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (Socket == INVALID_SOCKET) {
		WSACleanup();
		return(false);
	}

	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int size = sizeof(address);
	u_long nonblocking = 1;
	// The lobby closes its port before the match opens another, and that must not end up as an error on this one.
	BOOL reset = FALSE;
	DWORD unused = 0;
	if (bind(Socket, reinterpret_cast<sockaddr const *>(&address), sizeof(address)) != 0
		|| getsockname(Socket, reinterpret_cast<sockaddr *>(&address), &size) != 0
		|| ioctlsocket(Socket, FIONBIO, &nonblocking) != 0
		|| WSAIoctl(Socket, SIO_UDP_CONNRESET, &reset, sizeof(reset), nullptr, 0, &unused, nullptr, nullptr) != 0) return(false);
	setsockopt(Socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char const *>(&QUEUE), sizeof(QUEUE));
	setsockopt(Socket, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<char const *>(&QUEUE), sizeof(QUEUE));
	Number = ntohs(address.sin_port);
	return(true);
}


BridgeClass::SeatType * BridgeClass::Seat(std::uint32_t id)
{
	auto const found = std::find_if(Seats.begin(), Seats.end(), [id](SeatType const & seat) {return(seat.Id == id);});
	return(found != Seats.end() ? &*found : nullptr);
}


std::size_t BridgeClass::Take(std::span<std::uint8_t> buffer)
{
	if (!Number) return(0);
	// Registrations and refused datagrams are passed over, but only so many at once.
	for (int count = 0; count < 64; ++count) {
		sockaddr_in from{};
		int length = sizeof(from);
		int const size = recvfrom(Socket, reinterpret_cast<char *>(buffer.data()), static_cast<int>(buffer.size()), 0,
			reinterpret_cast<sockaddr *>(&from), &length);
		if (size == SOCKET_ERROR) {
			if (WSAGetLastError() == WSAEWOULDBLOCK) return(0);
			continue;
		}
		if (size < static_cast<int>(HEADER)) continue;
		std::uint32_t const sender = Sender(buffer);
		std::uint32_t const receiver = Receiver(buffer);
		if (!sender) continue;
		SeatType * seat = Seat(sender);
		if (!seat) seat = Seat(0);
		if (!seat) continue;
		*seat = {sender, from.sin_port};
		if (receiver && size > static_cast<int>(HEADER)) return(static_cast<std::size_t>(size));
	}
	return(0);
}


void BridgeClass::Deliver(std::span<std::uint8_t const> datagram)
{
	if (!Number || datagram.size() <= HEADER) return;
	std::uint32_t const receiver = Receiver(datagram);
	SeatType const * const seat = receiver ? Seat(receiver) : nullptr;
	if (!seat) return;
	sockaddr_in to{};
	to.sin_family = AF_INET;
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	to.sin_port = seat->Port;
	sendto(Socket, reinterpret_cast<char const *>(datagram.data()), static_cast<int>(datagram.size()), 0,
		reinterpret_cast<sockaddr const *>(&to), sizeof(to));
}


bool BridgeClass::Follow(unsigned long process)
{
	if (!Number || Match) return(false);
	Match = OpenProcess(SYNCHRONIZE, FALSE, process);
	return(Match != nullptr);
}


bool BridgeClass::Match_Over(void) const
{
	return(Match && WaitForSingleObject(Match, 0) != WAIT_TIMEOUT);
}
