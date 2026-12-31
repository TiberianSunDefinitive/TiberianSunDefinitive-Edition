/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Hands the lobby's UDP socket, and the link that runs on it, to the game process the lobby starts.
// Both processes must be the same build. The link's keys and addresses travel only through a private
// pipe whose handle the new process inherits.

#pragma once

#include "p2ptypes.h"

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace P2P {

using SocketType = std::uintptr_t;					// A Winsock SOCKET.
inline constexpr SocketType NO_SOCKET = ~SocketType(0);

// The largest link state that can be handed over.
inline constexpr std::size_t STATE_MAX = 4096;


// The rules of a link, driven by whoever owns its socket.
class LinkInterface
{
	public:
		virtual ~LinkInterface(void) = default;
		virtual void Receive(EndpointType const & from, ViewType datagram, TimeType now) = 0;
		virtual void Tick(TimeType now) = 0;
};


// Holds the routes to known peers open. It is not a secure link: a peer is known only by its address
// and a token that travels in the clear, so nothing else may rest on it.
class KeepAliveClass : public LinkInterface
{
	public:
		struct PeerType
		{
			EndpointType Endpoint;
			std::array<std::uint8_t, 16> Token{};
		};

		static constexpr std::size_t PEER_MAX = 16;
		static constexpr std::size_t MESSAGE_SIZE = 25;		// Kind, token, counter.
		static constexpr std::uint8_t ASK = 'Q';
		static constexpr std::uint8_t ANSWER = 'A';
		static constexpr TimeType INTERVAL = 2000;

		KeepAliveClass(std::vector<PeerType> peers, SendType send);

		static BytesType Pack(std::vector<PeerType> const & peers);
		static std::unique_ptr<LinkInterface> Unpack(ViewType state, SendType send);	// Null if the state is not valid.

		void Receive(EndpointType const & from, ViewType datagram, TimeType now) override;
		void Tick(TimeType now) override;

	private:
		std::vector<PeerType> Peers;
		SendType Send;
		std::uint64_t Counter = 0;
		TimeType NextAsk = 0;
};


TimeType Clock_Now(void);
bool Send_Datagram(SocketType socket, EndpointType const & to, ViewType datagram);

// Reads one waiting datagram from a non-blocking socket. False when nothing usable is waiting.
bool Receive_Datagram(SocketType socket, EndpointType & from, std::span<std::uint8_t> buffer, std::size_t & size);

// The pipe handle a "-SPAWN" command line names, or 0.
std::uintptr_t Find_Pipe_Argument(std::string_view command);


// The lobby's side.
class SocketGiverClass
{
	public:
		enum class StateType {
			WAITING,	// The new process is starting. Keep the link running.
			DONE,		// The new process has the link, and the lobby's socket is closed.
			FAILED		// The new process is ended. The socket is still the caller's unless it is NO_SOCKET.
		};

		SocketGiverClass(void) = default;
		~SocketGiverClass(void);
		SocketGiverClass(SocketGiverClass const &) = delete;
		SocketGiverClass & operator = (SocketGiverClass const &) = delete;

		// Starts the program with the arguments and the name of the pipe.
		bool Start(std::wstring const & exe, std::wstring const & arguments, std::wstring const & directory);

		// Call often until the state is not WAITING. When the new process is ready this calls snapshot once
		// and settles the matter within a few seconds. From that call on the link belongs to the new
		// process: the caller must never seal with the same keys again, even after a failure.
		StateType Poll(SocketType & socket, std::function<BytesType()> const & snapshot);

		bool Was_Offered(void) const {return(Offered);}
		unsigned long Process_ID(void) const {return(ProcessID);}

		TimeType StartWait = 15000;

	private:
		StateType Offer(SocketType & socket, ViewType state);
		StateType Fail(void);
		void Close(void);

		void * Pipe = nullptr;
		void * Process = nullptr;
		unsigned long ProcessID = 0;
		TimeType Deadline = 0;
		bool Offered = false;
		StateType State = StateType::FAILED;
};


// The new process's side. A thread of its own drives the link until Close.
class SocketHolderClass
{
	public:
		enum class ResultType {
			NONE,		// No link was handed over.
			TAKEN,		// The lobby's own socket.
			REBOUND		// A new socket on the same port; what arrived in between is lost.
		};

		using MakeType = std::function<std::unique_ptr<LinkInterface>(ViewType state, SendType send)>;

		SocketHolderClass(void) = default;
		~SocketHolderClass(void) {Close();}
		SocketHolderClass(SocketHolderClass const &) = delete;
		SocketHolderClass & operator = (SocketHolderClass const &) = delete;

		// Takes the link offered through the pipe and closes the pipe. Returns within a few seconds.
		ResultType Take(std::uintptr_t pipe, MakeType const & make);
		void Close(void);

		unsigned Received(void) const {return(Count);}

	private:
		ResultType Take_From(void * pipe, MakeType const & make);
		void Run(std::stop_token stop);

		SocketType Socket = NO_SOCKET;
		std::unique_ptr<LinkInterface> Link;
		std::jthread Thread;
		std::atomic<unsigned> Count = 0;
		bool IsStarted = false;
};

}
