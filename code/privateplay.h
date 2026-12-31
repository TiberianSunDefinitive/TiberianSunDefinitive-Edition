/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "epicpipe.h"
#include "p2plink.h"
#include "p2pnostr.h"

namespace P2P {

enum class PrivatePhase {IDLE, LOGIN, CHOOSING, WAITING, ASKING, APPROVAL, LINKING, CONNECTED, ROOM, FAILED};

struct PrivateServicesType
{
	std::function<std::unique_ptr<RelayInterface>()> OpenRelay;
	WebSocketMakerType OpenNotes;
	std::function<TimeType()> Now;
};


// One invitation and at most one approved peer. There is no direct route for this kind of link.
class PrivateLinkClass
{
	public:
		explicit PrivateLinkClass(LinkSetupType const & setup);
		PrivateLinkClass(LinkSetupType const & setup, PrivateServicesType services);
		~PrivateLinkClass(void);

		static bool Valid_Invite(std::string_view text, LinkSetupType const & setup);
		bool Host(void);
		bool Join(std::string_view invite);
		bool Accept(void);
		void Tick(void);

		PrivatePhase Phase(void) const;
		std::string const & Invite(void) const;
		std::string const & Confirmation(void) const;
		char const * Error_Text(void) const;

		// The shortest round trip to the other game and back in milliseconds, or -1 before the first reply.
		int Round_Trip(void) const;

		// Unreliable datagrams, authenticated and encrypted between the two players.
		static constexpr std::size_t MAX_DATA = 1075;
		bool Send(ViewType data);
		bool Receive(BytesType & data);

		// Moves on to a game room, which talks through a port of this PC from then on. Each side gives the key its lobby signs
		// with. The phase is ROOM once both sides have the other's key, and the link needs no regular Tick any more.
		static constexpr std::size_t ROOM_KEY_DIGITS = 128;
		bool Open_Room(std::string_view key);
		std::string const & Room_Key(void) const;	// The other lobby's, empty until it is known.
		int Room_Port(void) const;

		// Leaves the relay to the match running as this process. The link ends either way.
		bool Hand_Over(unsigned long process);

	private:
		struct ImplType;
		std::unique_ptr<ImplType> Impl;
};

}
