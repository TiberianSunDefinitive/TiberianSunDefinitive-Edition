/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The seal on a match's datagrams. When the players' keys are known, every datagram between two of
// them ends in a running number and a tag only that pair can make, so a datagram counts by who made
// it and counts once. A match without keys sends and takes its datagrams as they are.

#pragma once

#include "netwindow.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace PacketSeal {

std::size_t constexpr KEY_SIZE = 32;
std::size_t constexpr COUNTER_SIZE = 4;		// Little endian, from 1, one count for each peer and direction.
std::size_t constexpr TAG_SIZE = 8;			// The start of the HMAC-SHA256 over all that stands before it.
std::size_t constexpr TRAILER_SIZE = COUNTER_SIZE + TAG_SIZE;
std::size_t constexpr PEERS_MAX = 15;

using KeyType = std::array<unsigned char, KEY_SIZE>;

struct PeerType
{
	std::uint32_t Address = 0;		// Address and port in network byte order.
	std::uint16_t Port = 0;
	KeyType Send{};
	KeyType Receive{};
};

// The keys go from the lobby to the game it starts in one environment variable of that process:
// "1;<game>" and for each peer ";<address>:<port>:<send>:<receive>", the keys in hex.
std::string Format_Hand_Over(std::uint32_t game, std::vector<PeerType> const & peers);
bool Parse_Hand_Over(std::string_view text, std::uint32_t & game, std::vector<PeerType> & peers);

// Leaves the keys for the game started next, or takes back what was left.
bool Hand_Over(std::uint32_t game, std::vector<PeerType> const & peers);
void Withdraw(void);

// Takes the keys this process was started with and clears the variable, so nothing it starts inherits them.
void Take_Over(void);

// The keys taken over, if they are for this match. They are given out once.
std::vector<PeerType> Keys_For(std::uint32_t game);


class SealClass
{
	public:
		void Configure(std::vector<PeerType> const & peers);
		bool Is_Active(void) const {return(!Peers.empty());}
		bool Knows(std::uint32_t address, std::uint16_t port) const;

		// Adds number and tag behind the first `length` bytes. Returns the new length, or 0 when the
		// address has no key or the buffer no room.
		std::size_t Seal(std::uint32_t address, std::uint16_t port, std::span<unsigned char> buffer, std::size_t length);

		// Checks number and tag. Returns the length in front of them, or 0 when no peer made this
		// datagram or it has come before. Address and port become the ones the peer is known by.
		std::size_t Open(std::uint32_t & address, std::uint16_t & port, std::span<unsigned char const> datagram);

		// Why Open refused a datagram, for the log only: its number has come from this address before.
		bool Is_Repeat(std::uint32_t address, std::uint16_t port, std::span<unsigned char const> datagram) const;

	private:
		struct ChannelType
		{
			PeerType Peer;
			std::uint32_t Sent = 0;
			NetWindow::CounterWindow Received;
		};

		std::vector<ChannelType> Peers;
};

}
