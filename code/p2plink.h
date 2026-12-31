/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A direct link between two players for the game's own screens: the steps that tools/p2pcheck
// runs in a loop of its own (note servers, invite, handshakes, address checks, the route), driven
// here one Tick at a time from the shell, without waiting on the network. It also hands the
// link's socket to the match it starts, and runs the connection check without a friend.
//
// Nothing in this header names a socket, a Windows type or an address, so a screen can include it
// after <windows.h> without the clashes the other p2p headers have (NetworkType::STRICT).

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace P2P {

enum class LinkPhase : std::uint8_t
{
	IDLE,
	CHOOSING,		// Host: testing the note servers before the invite can be made.
	WAITING,		// Host: the invite is ready; waiting for the friend.
	ASKING,			// Guest: asking the host's window for an answer through the note servers.
	SEARCHING,		// Both: the friend is there; looking for a direct route.
	CONNECTED,
	LOST,			// The route broke and is searched for again.
	HANDING_OVER,	// The match is starting and takes the link over.
	HANDED_OVER,	// The match has the link; nothing here sends any more.
	FAILED
};

enum class LinkError : std::uint8_t
{
	NONE,
	NO_RANDOM,		// Windows gave no random bytes for the keys.
	NO_SOCKET,		// Windows gave no network port.
	NO_NOTE_SERVER,	// No note server works from here.
	BAD_INVITE,		// The text is no invite.
	OTHER_VERSION,	// The invite is for another build or other rules.
	NO_ANSWER,		// The host did not answer in time.
	NO_ROUTE,		// Both ends searched and found no direct route.
	LINK_LOST,		// The route broke and did not come back.
	HAND_OVER		// The match could not take the link; its keys are spent.
};

// What the public address servers make of this machine's router (NetworkType of p2pstun.h).
enum class LinkNetwork : std::uint8_t
{
	UNKNOWN,
	OPEN,
	OWN_ADDRESS,
	NORMAL,
	NAT_STRICT,
	BLOCKED
};

// The kind of address the route uses (CandidateKind of p2proute.h), or NONE without a route.
enum class LinkRoute : std::uint8_t
{
	NONE,
	IPV6,
	HOME,
	MAPPED,
	PUBLIC
};

struct LinkSetupType
{
	std::uint32_t Build = 0;	// Both ends must agree on these; an invite carries the host's.
	std::uint32_t Rules = 0;
	bool MapPort = true;		// Ask the router to open the link's port.
};

struct LinkStatusType
{
	LinkPhase Phase = LinkPhase::IDLE;
	LinkError Error = LinkError::NONE;
	bool IsHost = false;
	std::string Invite;						// Host: set once WAITING.
	LinkNetwork Network = LinkNetwork::UNKNOWN;
	LinkNetwork PeerNetwork = LinkNetwork::UNKNOWN;
	bool PortMapped = false;
	bool HasIPv6 = false;
	bool PeerJoined = false;				// The handshake through the note servers is done.
	LinkRoute Route = LinkRoute::NONE;
	std::uint32_t RoundTrip = 0;			// Milliseconds, while connected.
	int Breaks = 0;
	int ServersWorking = 0;
	int ServersFailed = 0;
	std::uint32_t PhaseSeconds = 0;			// How long the phase has lasted.
};

struct CheckStatusType
{
	bool Running = false;
	bool Done = false;
	bool HasSocket = false;
	LinkNetwork Network = LinkNetwork::UNKNOWN;
	bool AddressDone = false;				// The address servers have answered or timed out.
	bool PortMapped = false;
	bool PortAsked = false;
	bool HasIPv6 = false;
	bool OnlyPublic = false;				// A VPN or split adapters: only the public address is offered.
	bool ServersDone = false;
	int ServersWorking = 0;
	int ServersFailed = 0;
	std::uint32_t Seconds = 0;
};

char const * Link_Network_Name(LinkNetwork network);
char const * Link_Route_Name(LinkRoute route);
char const * Link_Error_Text(LinkError error);

// Whether a direct route is likely, from both ends' kinds of network.
bool Link_Network_Hopeful(LinkNetwork own, LinkNetwork peer);


class DirectLinkClass
{
	public:
		explicit DirectLinkClass(LinkSetupType const & setup);
		~DirectLinkClass(void);
		DirectLinkClass(DirectLinkClass const &) = delete;
		DirectLinkClass & operator = (DirectLinkClass const &) = delete;

		// Each works once, from IDLE. False with Status().Error set when it cannot begin.
		bool Host(void);
		bool Join(std::string_view invite);

		// Call often, at least every few tens of milliseconds. Never waits for the network.
		void Tick(void);

		LinkStatusType const & Status(void) const;

		// Starts the program with the arguments and hands it the link's socket once it is ready, through
		// sockethandover.h. Only while CONNECTED. False, and still CONNECTED, if the program did not start.
		bool Hand_Over(std::wstring const & exe, std::wstring const & arguments, std::wstring const & directory);

		// Checks an invite without starting anything: NONE, BAD_INVITE or OTHER_VERSION.
		static LinkError Check_Invite(std::string_view invite, LinkSetupType const & setup);

	private:
		struct ImplType;
		std::unique_ptr<ImplType> Impl;
};


// The connection check without a friend: the router's kind of network, the opened port, IPv6 and
// the note servers, all from the port a link would use.
class ConnectionCheckClass
{
	public:
		explicit ConnectionCheckClass(bool map_port);
		~ConnectionCheckClass(void);
		ConnectionCheckClass(ConnectionCheckClass const &) = delete;
		ConnectionCheckClass & operator = (ConnectionCheckClass const &) = delete;

		void Tick(void);
		CheckStatusType const & Status(void) const;

	private:
		struct ImplType;
		std::unique_ptr<ImplType> Impl;
};

}
