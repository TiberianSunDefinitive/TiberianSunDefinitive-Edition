/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "p2ptypes.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace P2P {

enum class RelayError {NONE, UNAVAILABLE, CONFIG, LOGIN, POLICY, LOST, PROTOCOL, SDK, SIGN_IN, LINK};	// SIGN_IN: the player has to sign in to Epic himself. LINK: with the account this PC already uses.

class RelayInterface
{
	public:
		virtual ~RelayInterface(void) = default;

		// Pump both queues from the shell. Any error ends the session.
		virtual void Tick(void) = 0;
		virtual RelayError Error(void) const = 0;
		virtual std::string_view Local_Id(void) const = 0;

		// Pair once after login. The relay must confirm the route before any data can pass.
		virtual bool Pair(std::string_view peer, std::string_view socket) = 0;
		virtual bool Connected(void) const = 0;
		virtual bool Send(ViewType data) = 0;
		virtual bool Receive(BytesType & data) = 0;

		// A room in place of a pair, for up to sixteen. The bridge opens by itself and carries everything, and the helper is
		// told who the others are and the numbers their datagrams go by. Two whose connection fails reach each other through a third.
		virtual bool Open_Room(std::string_view host, std::string_view socket) = 0;
		virtual bool Add_Player(std::string_view id, std::uint32_t lobby, std::uint32_t match) = 0;
		virtual bool Drop_Player(std::string_view id) = 0;
		virtual bool Reaches(std::string_view id) const = 0;	// Without another player's help.

		// Has the helper open a port of this PC that carries a room and its match as CnCNet's version 3 relays do.
		virtual bool Open_Bridge(void) = 0;
		virtual int Bridge_Port(void) const = 0;	// 0 until the port is open.

		// Leaves the helper to the match in another process, with which it closes. Waits a moment for its answer.
		virtual bool Hand_Over(unsigned long process) = 0;
};

// The same helper signed in with the player's Epic account, which also lists the games at Epic and keeps the one he is in.
class LobbyRelayInterface : public RelayInterface
{
	public:
		// The lines about games, which EpicLobbyClass writes and reads.
		virtual bool Tell(std::string_view line) = 0;
		virtual bool Hear(std::string & line) = 0;

		// Out of the room and the game, back to the list. Another room can be opened right after it.
		virtual bool Leave_Room(void) = 0;
};

// Checks for the helper beside the game without starting it.
bool Epic_Relay_Available(void);
std::unique_ptr<RelayInterface> Open_Epic_Relay(void);
// Only with sign_in may the helper open a browser for the player to sign in to Epic.
std::unique_ptr<LobbyRelayInterface> Open_Epic_Lobby(bool sign_in);

class ProfilePipeInterface
{
	public:
		virtual ~ProfilePipeInterface(void) = default;
		virtual void Tick(void) = 0;
		// On disconnect, completed replies remain readable before Failed becomes true.
		virtual bool Failed(void) const = 0;
		// Each line holds 1 to 32,776 printable ASCII characters without the newline.
		virtual bool Send(std::string_view line) = 0;
		virtual bool Receive(std::string & line) = 0;
};

bool Epic_Profile_Available(void);
// Only with sign_in may the helper open a browser for the player to sign in to Epic.
std::unique_ptr<ProfilePipeInterface> Open_Epic_Profile(bool sign_in = false);
// The same helper, serving the player's Epic friends and invitations instead of the backup.
std::unique_ptr<ProfilePipeInterface> Open_Epic_Friends(bool sign_in = false);

}
