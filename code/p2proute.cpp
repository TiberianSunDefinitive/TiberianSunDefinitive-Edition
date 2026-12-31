/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2proute.h"

#include "p2pseal.h"

#include <algorithm>
#include <utility>


namespace P2P {

namespace {

enum MessageType : std::uint8_t
{
	MESSAGE_PING = 1,
	MESSAGE_PONG = 2,
	MESSAGE_DATA = 3
};

// Type, flags, counter, token.
constexpr std::size_t CONTROL_SIZE = 18;
constexpr std::uint8_t FLAG_ROUTE = 0x80;		// The sender uses this path; the other bits hold its kind.

constexpr std::size_t MAX_DATAGRAM = 1500;
constexpr std::size_t MAX_PATHS = 16;
constexpr std::uint16_t FIRST_USER_PORT = 1024;

constexpr TimeType SEARCH_TIME = 10000;
constexpr TimeType SEARCH_PING_TIME = 200;
constexpr TimeType SETTLE_TIME = 400;			// Lets a better path answer after the first one did.
constexpr TimeType ROUTE_PING_TIME = 250;
constexpr TimeType KEEP_PING_TIME = 5000;		// Some routers forget a silent port after less than half a minute.
constexpr TimeType GUESS_TIME = 20000;
constexpr TimeType BETTER_TIME = 20000;			// The peer may learn our side of it much later than we do.
constexpr TimeType TRIGGER_TIME = 100;
constexpr TimeType QUIET_TIME = 600;			// The route may be left for one that does answer.
constexpr TimeType DEAD_TIME = 2500;


enum class ScopeType : std::uint8_t
{
	UNUSABLE,
	HOME,
	WORLD
};


ScopeType Scope(EndpointType const & endpoint, bool loopback)
{
	std::uint8_t const a = endpoint.Address[0];
	std::uint8_t const b = endpoint.Address[1];

	if (!endpoint.Is_Set()) {
		return(ScopeType::UNUSABLE);
	}
	if (endpoint.IsV6) {
		if ((a & 0xE0) == 0x20) {
			return(ScopeType::WORLD);
		}
		return((a & 0xFE) == 0xFC ? ScopeType::HOME : ScopeType::UNUSABLE);
	}
	if (a == 127) {
		return(loopback ? ScopeType::WORLD : ScopeType::UNUSABLE);
	}
	if (a == 0 || a >= 224) {
		return(ScopeType::UNUSABLE);
	}
	if (a == 10 || (a == 172 && (b & 0xF0) == 16) || (a == 192 && b == 168)
		|| (a == 169 && b == 254) || (a == 100 && (b & 0xC0) == 64)) {
		return(ScopeType::HOME);
	}
	return(ScopeType::WORLD);
}


// A candidate from outside must be what it claims, and never one of a server's well-known ports.
bool Is_Sound(CandidateType const & candidate, bool loopback)
{
	ScopeType const scope = Scope(candidate.Endpoint, loopback);
	if (candidate.Endpoint.Port < FIRST_USER_PORT) {
		return(false);
	}
	switch (candidate.Kind) {
		case CandidateKind::IPV6:
			return(candidate.Endpoint.IsV6 && scope == ScopeType::WORLD);
		case CandidateKind::HOME:
			return(scope == ScopeType::HOME);
		case CandidateKind::MAPPED:
		case CandidateKind::PUBLIC:
			return(!candidate.Endpoint.IsV6 && scope == ScopeType::WORLD);
	}
	return(false);
}


bool Shows_Address(std::span<CandidateType const> candidates, EndpointType const & seen)
{
	return(seen.Is_Set() && std::any_of(candidates.begin(), candidates.end(), [&](CandidateType const & candidate) {
		return(candidate.Kind == CandidateKind::PUBLIC && candidate.Endpoint.IsV6 == seen.IsV6
			&& candidate.Endpoint.Address == seen.Address);
	}));
}


void Put_64(BytesType & out, std::uint64_t value)
{
	for (int shift = 56; shift >= 0; shift -= 8) {
		out.push_back(static_cast<std::uint8_t>(value >> shift));
	}
}


std::uint64_t Read_64(ViewType data)
{
	std::uint64_t value = 0;
	for (std::size_t i = 0; i < 8; i++) {
		value = value << 8 | data[i];
	}
	return(value);
}


// The role keeps a peer from handing our own commitment back to us.
KeyType Commit_Address(KeyType const & secret, bool leads, EndpointType const & seen)
{
	BytesType context = {static_cast<std::uint8_t>(leads), static_cast<std::uint8_t>(seen.IsV6)};
	context.insert(context.end(), seen.Address.begin(), seen.Address.end());
	return(Derive_Key(secret, "OpenTS public address", context));
}

}	// namespace


HomeProofClass::HomeProofClass(bool leads, RandomType const & random) :
	Leads(leads)
{
	random(Secret);
}


void HomeProofClass::Commit(EndpointType const & seen)
{
	if (!OwnCommitment) {
		Own = seen;
		OwnCommitment = Commit_Address(Secret, Leads, seen);
	}
}


std::optional<KeyType> HomeProofClass::Opening(void) const
{
	return(OwnCommitment && PeerCommitment ? std::optional(Secret) : std::nullopt);
}


void HomeProofClass::Take_Commitment(KeyType const & commitment)
{
	if (!PeerCommitment) {
		PeerCommitment = commitment;
	}
}


void HomeProofClass::Take_Opening(KeyType const & opening)
{
	Shared |= Own.Is_Set() && OwnCommitment && PeerCommitment && Commit_Address(opening, !Leads, Own) == *PeerCommitment;
}


bool HomeProofClass::Is_Shared(EndpointType const & seen) const
{
	return(Shared && seen.Is_Set() && seen.IsV6 == Own.IsV6 && seen.Address == Own.Address);
}


std::optional<std::vector<CandidateType>> Offer_Candidates(OwnNetworkType const & own, HomeProofClass const & proof)
{
	if (!proof.Opening()) {
		return(std::nullopt);
	}
	std::vector<CandidateType> offer;
	if (own.IPv6.Is_Set() && !own.OnlyPublic) {
		offer.push_back({CandidateKind::IPV6, own.IPv6});
	}
	if (!own.Public.Is_Set()) {
		return(offer);
	}

	// A mapped port at any other address is behind a second router, or gives away what a VPN hides.
	if (own.Mapped.Is_Set() && own.Mapped.Address == own.Public.Address && !own.OnlyPublic) {
		offer.push_back({CandidateKind::MAPPED, own.Mapped});
	}
	offer.push_back({CandidateKind::PUBLIC, own.Public});
	if (!own.OnlyPublic && proof.Is_Shared(own.Public)) {
		for (EndpointType const & home : std::span(own.Home).first(std::min(own.Home.size(), MAX_HOME_TARGETS))) {
			offer.push_back({CandidateKind::HOME, home});
		}
	}
	return(offer);
}


RouteProbeClass::RouteProbeClass(bool leads, SealerInterface & sealer, SendType send, RandomType random, DeliverType deliver, bool loopback) :
	Leads(leads),
	Sealer(sealer),
	Send(std::move(send)),
	Random(std::move(random)),
	Deliver(std::move(deliver)),
	Loopback(loopback)
{
}


void RouteProbeClass::Set_Candidates(std::span<CandidateType const> own, std::span<CandidateType const> remote, TimeType now)
{
	MayV6 = false;
	MayHome = false;
	MayPublic = false;
	for (CandidateType const & candidate : own) {
		MayV6 |= candidate.Kind == CandidateKind::IPV6;
		MayPublic |= candidate.Kind == CandidateKind::PUBLIC;
		MayHome |= candidate.Kind == CandidateKind::PUBLIC && Shows_Address(remote, candidate.Endpoint);
	}
	MayHome &= std::any_of(own.begin(), own.end(), [](CandidateType const & candidate) {
		return(candidate.Kind == CandidateKind::HOME);
	});

	std::erase_if(Paths, [&](PathType const & path) {
		return(!May_Contact(path.Remote) || (path.Listed && path.Remote != Route));
	});
	for (CandidateType const & candidate : remote.first(std::min(remote.size(), MAX_CANDIDATES))) {
		if (!Is_Sound(candidate, Loopback) || !May_Contact(candidate.Endpoint) || !Admit_Home(candidate.Endpoint)) {
			continue;
		}
		PathType * path = Find(candidate.Endpoint);
		if (path == nullptr) {
			path = &Learn(candidate.Endpoint);
		}
		path->Kind = std::min(path->Kind, candidate.Kind);
		path->Listed = true;
		path->NextPing = std::min(path->NextPing, now);
	}
	BetterEnd = now + BETTER_TIME;
	if (Find(Route) == nullptr) {
		Drop_Route(now);
		SearchEnd = now + SEARCH_TIME;
		Searching = true;
	}
}


void RouteProbeClass::Receive(EndpointType const & from, ViewType datagram, TimeType now)
{
	BytesType plain;
	if (datagram.size() > MAX_DATAGRAM || !May_Contact(from) || !Sealer.Open(datagram, plain) || plain.empty()) {
		return;
	}
	ViewType const message = plain;
	if (message[0] == MESSAGE_DATA) {
		Deliver(message.subspan(1));
		return;
	}
	if (message.size() != CONTROL_SIZE) {
		return;
	}
	std::uint64_t const counter = Read_64(message.subspan(2));
	std::uint64_t const token = Read_64(message.subspan(10));
	if (message[0] == MESSAGE_PING) {
		On_Ping(from, message[1], counter, token, now);
	} else if (message[0] == MESSAGE_PONG) {
		On_Pong(message[1], token, now);
	}
}


void RouteProbeClass::Tick(TimeType now)
{
	if (Route.Is_Set()) {
		PathType const * const path = Find(Route);
		TimeType const silence = now - path->LastAnswer;
		if (silence >= DEAD_TIME || (!Agreed && now - RouteSince >= DEAD_TIME)) {
			if (Agreed) {
				SearchEnd = now + SEARCH_TIME;
			}
			Drop_Route(now);
		} else if (Leads) {
			PathType const * const other = Best_Path(now, QUIET_TIME);
			if (other != nullptr && (silence >= QUIET_TIME || Is_Better(*other, now))) {
				Use(*other, now);
			}
		}
	} else if (Leads && FirstAnswer != 0 && now - FirstAnswer >= SETTLE_TIME) {
		if (PathType const * const best = Best_Path(now, DEAD_TIME)) {
			Use(*best, now);
		}
	}

	Searching = now < SearchEnd;
	for (PathType & path : Paths) {
		if (now >= path.NextPing && Ping_Interval(path, now) != 0) {
			Ping(path, now);
		}
	}
}


bool RouteProbeClass::Send_Data(ViewType data)
{
	if (State() != RouteState::CONNECTED) {
		return(false);
	}
	BytesType plain = {MESSAGE_DATA};
	plain.insert(plain.end(), data.begin(), data.end());
	BytesType sealed;
	return(Sealer.Seal(plain, sealed) && Send(Route, sealed));
}


RouteState RouteProbeClass::State(void) const
{
	if (Route.Is_Set() && Agreed) {
		return(RouteState::CONNECTED);
	}
	if (Searching) {
		return(HadRoute ? RouteState::LOST : RouteState::PROBING);
	}
	return(SearchEnd == 0 ? RouteState::IDLE : RouteState::FAILED);
}


CandidateKind RouteProbeClass::Kind(void) const
{
	PathType const * const path = Find(Route);
	return(path != nullptr ? path->Kind : CandidateKind::PUBLIC);
}


TimeType RouteProbeClass::Round_Trip(void) const
{
	PathType const * const path = Find(Route);
	return(path != nullptr ? path->RoundTrip : 0);
}


bool RouteProbeClass::May_Contact(EndpointType const & endpoint) const
{
	switch (Scope(endpoint, Loopback)) {
		case ScopeType::HOME:
			return(MayHome);
		case ScopeType::WORLD:
			return(endpoint.IsV6 ? MayV6 : MayPublic);
		case ScopeType::UNUSABLE:
			break;
	}
	return(false);
}


// False for one address inside our network too many. They count for good, or a peer could have the
// whole network asked bit by bit.
bool RouteProbeClass::Admit_Home(EndpointType const & endpoint)
{
	if (Scope(endpoint, Loopback) != ScopeType::HOME || std::find(HomeTargets.begin(), HomeTargets.end(), endpoint) != HomeTargets.end()) {
		return(true);
	}
	if (HomeTargets.size() >= MAX_HOME_TARGETS) {
		return(false);
	}
	HomeTargets.push_back(endpoint);
	return(true);
}


bool RouteProbeClass::Is_Better(PathType const & path, TimeType now) const
{
	return(now < BetterEnd && path.Listed && path.Kind < Kind());
}


// Zero for a path that is not to be asked.
TimeType RouteProbeClass::Ping_Interval(PathType const & path, TimeType now) const
{
	if (!Route.Is_Set()) {
		return(Searching ? SEARCH_PING_TIME : 0);
	}
	if (path.Remote == Route) {
		return(ROUTE_PING_TIME);
	}
	if (Is_Better(path, now)) {
		return(SEARCH_PING_TIME);
	}

	// While the opener is unknown, any path that was used so far may be it.
	bool const maybe = Agreed && now < GuessEnd && !SamePort && !Opener.Is_Set() && (path.Listed || path.Answered);
	return(path.Remote == Opener || maybe ? KEEP_PING_TIME : 0);
}


RouteProbeClass::PathType * RouteProbeClass::Find(EndpointType const & remote)
{
	return(const_cast<PathType *>(std::as_const(*this).Find(remote)));
}


RouteProbeClass::PathType const * RouteProbeClass::Find(EndpointType const & remote) const
{
	auto const found = std::find_if(Paths.begin(), Paths.end(), [&](PathType const & path) {
		return(path.Remote == remote);
	});
	return(found != Paths.end() ? &*found : nullptr);
}


// May move the other paths, so pointers to them end here.
RouteProbeClass::PathType & RouteProbeClass::Learn(EndpointType const & remote)
{
	if (Paths.size() >= MAX_PATHS) {
		auto oldest = Paths.end();
		for (auto path = Paths.begin(); path != Paths.end(); ++path) {
			if (!path->Listed && path->Remote != Route && path->Remote != Opener && (oldest == Paths.end() || path->Heard < oldest->Heard)) {
				oldest = path;
			}
		}
		Paths.erase(oldest);
	}
	PathType path;
	path.Remote = remote;
	if (Scope(remote, Loopback) == ScopeType::HOME) {
		path.Kind = CandidateKind::HOME;
	} else if (remote.IsV6) {
		path.Kind = CandidateKind::IPV6;
	}
	Paths.push_back(path);
	return(Paths.back());
}


RouteProbeClass::PathType * RouteProbeClass::Best_Path(TimeType now, TimeType limit)
{
	PathType * best = nullptr;
	for (PathType & path : Paths) {
		if (path.Answered && now - path.LastAnswer < limit && (best == nullptr || path.Kind < best->Kind)) {
			best = &path;
		}
	}
	return(best);
}


void RouteProbeClass::Ping(PathType & path, TimeType now)
{
	std::array<std::uint8_t, 8> bytes{};
	Random(bytes);
	std::uint64_t const token = Read_64(bytes);
	path.Tokens[path.NextToken++ % path.Tokens.size()] = {token, now, true};
	path.LastPing = now;
	path.NextPing = now + std::max(Ping_Interval(path, now), SEARCH_PING_TIME);
	Send_Control(MESSAGE_PING, path, token);
}


void RouteProbeClass::Send_Control(std::uint8_t type, PathType const & path, std::uint64_t token)
{
	std::uint8_t const mark = path.Remote == Route ? FLAG_ROUTE : 0;
	BytesType plain = {type, static_cast<std::uint8_t>(mark | static_cast<std::uint8_t>(path.Kind))};
	Put_64(plain, ++Counter);
	Put_64(plain, token);
	BytesType sealed;
	if (Sealer.Seal(plain, sealed)) {
		Send(path.Remote, sealed);
	}
}


void RouteProbeClass::On_Ping(EndpointType const & from, std::uint8_t flags, std::uint64_t counter, std::uint64_t token, TimeType now)
{
	bool const newer = counter > NewestCounter;
	NewestCounter = std::max(NewestCounter, counter);

	PathType * path = Find(from);
	if (path == nullptr) {
		if (!newer || !Admit_Home(from)) {
			return;
		}
		path = &Learn(from);
	}
	path->Heard = now;
	if (Leads && newer && from == Route && path->Answered && (flags & FLAG_ROUTE) != 0) {
		Agreed = true;
		HadRoute = true;
	}
	if (path->Kind == CandidateKind::PUBLIC && (flags & ~FLAG_ROUTE) == static_cast<int>(CandidateKind::MAPPED)) {
		path->Kind = CandidateKind::MAPPED;
	}

	bool const picked = !Leads && (flags & FLAG_ROUTE) != 0 && counter > NewestPick;
	bool const fresh = path->Answered && now - path->LastAnswer < QUIET_TIME;
	if (picked) {
		NewestPick = counter;
		Wanted = from;
		if (fresh) {
			Use(*path, now);
		}
	}
	Send_Control(MESSAGE_PONG, *path, token);

	// With a healthy route only the leading end's pick is worth a check: two strict routers would
	// otherwise show each other a new port at every answer, for ever.
	PathType const * const route = Find(Route);
	bool const healthy = route != nullptr && now - route->LastAnswer < QUIET_TIME;
	if (!fresh && (picked || !healthy) && now - path->LastPing >= TRIGGER_TIME) {
		Ping(*path, now);
	}
}


void RouteProbeClass::On_Pong(std::uint8_t flags, std::uint64_t token, TimeType now)
{
	for (PathType & path : Paths) {
		for (TokenType & sent : path.Tokens) {
			if (!sent.Waiting || sent.Value != token) {
				continue;
			}
			TimeType const trip = now - sent.Sent;
			sent = {};
			path.RoundTrip = path.Answered ? (path.RoundTrip * 7 + trip) / 8 : trip;
			path.Answered = true;
			path.LastAnswer = now;
			if (FirstAnswer == 0) {
				FirstAnswer = now;
			}
			if (Leads) {
				Agreed |= path.Remote == Route && (flags & FLAG_ROUTE) != 0;
			} else if (path.Remote == Wanted) {
				Use(path, now);
			}
			HadRoute |= Agreed;
			Note_Use(path, (flags & FLAG_ROUTE) != 0, now);
			return;
		}
	}
}


// The peer marks its answer when it came by the port that it uses to reach us.
void RouteProbeClass::Note_Use(PathType const & path, bool used, TimeType now)
{
	bool const route = path.Remote == Route;
	if (used && (route || !SamePort)) {
		SamePort = route;
		Opener = route ? EndpointType{} : path.Remote;
	} else if (!used && (route ? SamePort : path.Remote == Opener)) {
		SamePort = false;
		Opener = {};
		GuessEnd = now + GUESS_TIME;
	}
}


void RouteProbeClass::Use(PathType const & path, TimeType now)
{
	if (Route != path.Remote) {
		Route = path.Remote;
		RouteSince = now;
		GuessEnd = now + GUESS_TIME;
		Opener = {};
		SamePort = false;
	}
	Agreed |= !Leads;
	HadRoute |= Agreed;
}


void RouteProbeClass::Drop_Route(TimeType now)
{
	Route = {};
	Wanted = {};
	Opener = {};
	SamePort = false;
	Agreed = false;
	FirstAnswer = 0;
	for (PathType & path : Paths) {
		path.Answered = false;
		path.NextPing = now;
	}
}

}
