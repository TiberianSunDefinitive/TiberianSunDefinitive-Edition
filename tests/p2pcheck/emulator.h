/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Puts real programs on the simulated internet of netsim.h. Every endpoint that the simulation
// shows to the outside has a socket of its own here, on a 127.x address. A program sends to that
// socket, and receives from the socket of the endpoint its peer's router shows. Nothing leaves
// this PC.

#pragma once

#include "netsim.h"

#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#undef STRICT

#include <chrono>
#include <cstring>
#include <string>

#pragma comment(lib, "ws2_32.lib")


class EmulatorClass
{
	public:
		NetSim::NetClass Net;

		explicit EmulatorClass(std::uint64_t seed) : Net(seed), Start(std::chrono::steady_clock::now()) {}

		~EmulatorClass(void)
		{
			for (WSAPOLLFD const & poll : Polls) {
				closesocket(poll.fd);
			}
		}

		EmulatorClass(EmulatorClass const &) = delete;
		EmulatorClass & operator = (EmulatorClass const &) = delete;


		// The text is what a program is told: the port is one Windows had free.
		std::string Add_Address_Server(P2P::EndpointType const & shown)
		{
			NetSim::HostType host;
			host.V4 = shown;
			int const index = Net.Add(host);
			Reals.push_back({});
			Net.Hosts[index].Receive = [this, index](P2P::EndpointType const & from, P2P::ViewType data) {
				if (data.size() >= 20 && data[0] == 0 && data[1] == 1) {
					Net.Send(index, from, NetSim::Make_Stun_Reply(data, Doors[Door(from)].Real));
				}
			};
			P2P::EndpointType const & real = Doors[Door(shown)].Real;
			std::string text;
			for (int i = 0; i < 4; i++) {
				text += std::to_string(real.Address[i]) + (i < 3 ? "." : ":");
			}
			return(text + std::to_string(real.Port));
		}


		// The program has to use this address; its port is learned from what it sends.
		int Add_Program(NetSim::HostType const & host, P2P::EndpointType const & address)
		{
			int const index = Net.Add(host);
			Reals.push_back(address);
			Net.Hosts[index].Receive = [this, index](P2P::EndpointType const & from, P2P::ViewType data) {
				sockaddr_in const to = To_Sockaddr(Reals[index]);
				sendto(Polls[Door(from)].fd, reinterpret_cast<char const *>(data.data()), static_cast<int>(data.size()), 0,
					reinterpret_cast<sockaddr const *>(&to), sizeof(to));
			};
			return(index);
		}


		// Waits a moment for something to arrive, and lets the simulation catch up with the clock.
		void Run(void)
		{
			WSAPoll(Polls.data(), static_cast<ULONG>(Polls.size()), 2);
			Catch_Up();
			for (std::size_t door = 0; door < Polls.size(); door++) {
				if ((Polls[door].revents & POLLRDNORM) == 0) {
					continue;
				}
				for (;;) {
					std::uint8_t buffer[2048];
					sockaddr_in address{};
					int length = sizeof(address);
					int const size = recvfrom(Polls[door].fd, reinterpret_cast<char *>(buffer), sizeof(buffer), 0, reinterpret_cast<sockaddr *>(&address), &length);
					if (size == SOCKET_ERROR) {
						break;
					}
					P2P::EndpointType from;
					std::memcpy(from.Address.data(), &address.sin_addr, 4);
					for (std::size_t i = 0; i < Reals.size(); i++) {
						if (Reals[i].Address == from.Address) {
							Reals[i].Port = ntohs(address.sin_port);
							Net.Send(static_cast<int>(i), Doors[door].Shown, P2P::ViewType(buffer, static_cast<std::size_t>(size)));
						}
					}
				}
			}
			Catch_Up();
		}

	private:
		struct DoorType
		{
			P2P::EndpointType Shown;	// In the simulation.
			P2P::EndpointType Real;		// The same address, with a port that was free.
		};


		static sockaddr_in To_Sockaddr(P2P::EndpointType const & endpoint)
		{
			sockaddr_in address{};
			address.sin_family = AF_INET;
			std::memcpy(&address.sin_addr, endpoint.Address.data(), 4);
			address.sin_port = htons(endpoint.Port);
			return(address);
		}


		void Catch_Up(void)
		{
			Net.Run_Until(1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - Start).count());
		}


		std::size_t Door(P2P::EndpointType const & shown)
		{
			for (std::size_t i = 0; i < Doors.size(); i++) {
				if (Doors[i].Shown == shown) {
					return(i);
				}
			}
			P2P::EndpointType real = shown;
			real.Port = 0;
			sockaddr_in address = To_Sockaddr(real);
			int length = sizeof(address);
			SOCKET const handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
			u_long nonblocking = 1;
			BOOL report = FALSE;
			DWORD size = 0;
			ioctlsocket(handle, FIONBIO, &nonblocking);
			WSAIoctl(handle, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &size, nullptr, nullptr);
			if (bind(handle, reinterpret_cast<sockaddr *>(&address), length) != 0 || getsockname(handle, reinterpret_cast<sockaddr *>(&address), &length) != 0) {
				std::printf("no socket for the emulator, error %d\n", WSAGetLastError());
				std::exit(1);
			}
			real.Port = ntohs(address.sin_port);
			Doors.push_back({shown, real});
			Polls.push_back({handle, POLLRDNORM, 0});
			return(Doors.size() - 1);
		}


		std::chrono::steady_clock::time_point Start;
		std::vector<DoorType> Doors;
		std::vector<WSAPOLLFD> Polls;				// In the order of Doors.
		std::vector<P2P::EndpointType> Reals;		// In the order of Net.Hosts.
};
