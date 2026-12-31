/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Finding and keeping one direct route between two players. Both ends learn each other's
// candidates from outside, probe them at the same moment, and use the route the leading end
// picks. An address is believed only after it returned a fresh random token, so neither a
// repeated packet nor a false sender address can turn the traffic elsewhere.

#pragma once

#include "p2ptypes.h"

#include <optional>


namespace P2P {

class SealerInterface
{
	public:
		virtual ~SealerInterface(void) = default;

		// Both replace what out holds. Open fails for anything the peer did not seal and for repeats.
		virtual bool Seal(ViewType plain, BytesType & out) = 0;
		virtual bool Open(ViewType datagram, BytesType & out) = 0;
};


// In order of preference.
enum class CandidateKind : std::uint8_t
{
	IPV6,
	HOME,			// The address inside a home network that both share.
	MAPPED,			// A port opened on the router.
	PUBLIC			// What the public servers see.
};

struct CandidateType
{
	CandidateKind Kind = CandidateKind::PUBLIC;
	EndpointType Endpoint;

	bool operator == (CandidateType const &) const = default;
};

std::size_t const MAX_CANDIDATES = 8;

// How many addresses inside our own network one peer can ever have asked.
std::size_t const MAX_HOME_TARGETS = 4;


// Finds out whether both ends show the same public address without believing a peer that repeats
// what it was told. Each end commits itself to its address first, and tells it only to a peer that
// has done the same. A peer that knew our address from elsewhere can still claim it, so an invite
// that names a server of the host's own leaves no room for home addresses.
class HomeProofClass
{
	public:
		HomeProofClass(bool leads, RandomType const & random);

		// Only the first call counts, with the address of that moment. It may be unset.
		void Commit(EndpointType const & seen);

		// Nothing before Commit.
		std::optional<KeyType> Commitment(void) const {return(OwnCommitment);}

		// Nothing until the peer has committed itself too. Goes out with our candidates.
		std::optional<KeyType> Opening(void) const;

		// Only the peer's first commitment counts, and no opening before it.
		void Take_Commitment(KeyType const & commitment);
		void Take_Opening(KeyType const & opening);

		// True while our address is still the one that both were committed to.
		bool Is_Shared(EndpointType const & seen) const;

	private:
		bool Leads;
		KeyType Secret{};
		EndpointType Own;
		std::optional<KeyType> OwnCommitment;
		std::optional<KeyType> PeerCommitment;
		bool Shared = false;
};


struct OwnNetworkType
{
	EndpointType Public;				// IPv4, from NetworkProbeClass.
	EndpointType Mapped;				// From PortMapInterface.
	EndpointType IPv6;
	std::vector<EndpointType> Home;

	// Set for a VPN, and when IPv4 and IPv6 use different adapters. Only Public is offered then.
	bool OnlyPublic = false;
};

// The candidates a peer may be told: nothing at all until it has committed itself. Home addresses
// are among them only once the proof stands, so call it again when the peer's opening arrives.
std::optional<std::vector<CandidateType>> Offer_Candidates(OwnNetworkType const & own, HomeProofClass const & proof);


enum class RouteState : std::uint8_t
{
	IDLE,
	PROBING,
	CONNECTED,
	LOST,			// The route died and is searched for again; fresh candidates from both ends help.
	FAILED			// Nothing answered in time.
};


class RouteProbeClass
{
	public:
		using DeliverType = std::function<void(ViewType data)>;

		// Exactly one of the two ends leads. Loopback addresses are for tests on one machine.
		RouteProbeClass(bool leads, SealerInterface & sealer, SendType send, RandomType random, DeliverType deliver, bool loopback = false);

		// Starts the search, or renews it with what has changed. Own candidates decide what may be
		// contacted at all: nothing is sent to, or taken from, a kind of address not offered. While
		// connected, a better kind of address is tried for a while and the route moves if it answers.
		void Set_Candidates(std::span<CandidateType const> own, std::span<CandidateType const> remote, TimeType now);

		void Receive(EndpointType const & from, ViewType datagram, TimeType now);
		void Tick(TimeType now);

		// False without a route.
		bool Send_Data(ViewType data);

		RouteState State(void) const;

		// These three mean something only while connected.
		CandidateKind Kind(void) const;
		EndpointType const & Remote(void) const {return(Route);}
		TimeType Round_Trip(void) const;

	private:
		struct TokenType
		{
			std::uint64_t Value = 0;
			TimeType Sent = 0;
			bool Waiting = false;
		};

		struct PathType
		{
			EndpointType Remote;
			CandidateKind Kind = CandidateKind::PUBLIC;
			bool Listed = false;
			bool Answered = false;
			TimeType LastAnswer = 0;
			TimeType LastPing = 0;
			TimeType NextPing = 0;
			TimeType Heard = 0;
			TimeType RoundTrip = 0;
			std::array<TokenType, 16> Tokens;
			std::size_t NextToken = 0;
		};

		bool May_Contact(EndpointType const & endpoint) const;
		bool Admit_Home(EndpointType const & endpoint);
		bool Is_Better(PathType const & path, TimeType now) const;
		TimeType Ping_Interval(PathType const & path, TimeType now) const;
		PathType * Find(EndpointType const & remote);
		PathType const * Find(EndpointType const & remote) const;
		PathType & Learn(EndpointType const & remote);
		PathType * Best_Path(TimeType now, TimeType limit);
		void Ping(PathType & path, TimeType now);
		void Send_Control(std::uint8_t type, PathType const & path, std::uint64_t token);
		void On_Ping(EndpointType const & from, std::uint8_t flags, std::uint64_t counter, std::uint64_t token, TimeType now);
		void On_Pong(std::uint8_t flags, std::uint64_t token, TimeType now);
		void Note_Use(PathType const & path, bool used, TimeType now);
		void Use(PathType const & path, TimeType now);
		void Drop_Route(TimeType now);

		bool Leads;
		SealerInterface & Sealer;
		SendType Send;
		RandomType Random;
		DeliverType Deliver;
		bool Loopback;

		bool MayV6 = false;
		bool MayHome = false;
		bool MayPublic = false;

		std::vector<PathType> Paths;
		std::vector<EndpointType> HomeTargets;
		EndpointType Route;
		EndpointType Wanted;				// The leading end's pick, until it has answered us.

		// The peer may reach us through a port that our router opened for another destination than
		// Route. That one is asked now and then, or the router forgets the port.
		EndpointType Opener;
		bool SamePort = false;				// The peer uses the port that Route itself keeps open.
		TimeType GuessEnd = 0;				// Until then every path used so far may be the opener.

		bool Agreed = false;
		bool HadRoute = false;
		bool Searching = false;
		TimeType RouteSince = 0;
		TimeType SearchEnd = 0;
		TimeType FirstAnswer = 0;
		TimeType BetterEnd = 0;

		std::uint64_t Counter = 0;
		std::uint64_t NewestCounter = 0;
		std::uint64_t NewestPick = 0;
};

}
