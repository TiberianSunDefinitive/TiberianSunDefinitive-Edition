/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


// What an invite to a friends' room holds, the meeting places on the note servers that follow from
// it, and the padding that makes all notes look the same size.

#pragma once

#include "p2ptypes.h"

#include <optional>
#include <string>
#include <string_view>

namespace P2P {

using RoomSecretType = std::array<std::uint8_t, 16>;

struct InviteType
{
	static constexpr std::size_t MAX_SERVERS = 5;
	static constexpr std::size_t MAX_CUSTOM = 29;

	KeyType HostKey{};
	RoomSecretType Secret{};
	std::uint32_t Build = 0;
	std::uint32_t Rules = 0;
	std::vector<std::uint8_t> ServerIds;	// Permanent numbers above zero, each once, from low to high.
	std::string CustomServer;				// "host", "host:port" or either with a path, reached over TLS; lower case.

	bool operator == (InviteType const &) const = default;
};

// The invite follows the other join secrets: "TSJ1", the kind and a dash, here with the rest as one
// base64url text. Discord takes at most 128 characters.
char const KIND_FRIENDS = 'P';
std::size_t const MAX_INVITE = 128;

enum class InviteKind {DIRECT, EPIC};

// Empty if the invite breaks one of the limits above.
std::string Format_Invite(InviteType const & invite, InviteKind kind = InviteKind::DIRECT);

// Only the exact text Format_Invite makes is taken.
std::optional<InviteType> Parse_Invite(std::string_view text, InviteKind kind = InviteKind::DIRECT);

// Private Play and Discord require a usable built-in server and nonzero invitation keys.
std::optional<InviteType> Parse_Private_Invite(std::string_view text);

// The room's part in the handshake with its host.
KeyType Room_Shared_Secret(RoomSecretType const & secret);

// Where the room's notes meet: 64 hex digits, and an event kind from 20000 to 29999 without those
// that servers are known to refuse.
std::string Room_Tag(RoomSecretType const & secret);
std::uint16_t Room_Kind(RoomSecretType const & secret);

// Where two friends who share a secret meet on a day, counted in UTC since 1970. Without the secret
// the tags of two days cannot be linked.
std::string Pair_Tag(KeyType const & secret, std::uint32_t day);

// The size of every note once sealed. Its base64 text has 1364 characters, which leaves 684 of the
// 2 KB for what a note server needs around it.
std::size_t const NOTE_SIZE = 1023;
std::size_t const NOTE_LENGTH_SIZE = 2;

// Fills the text so that it has NOTE_SIZE bytes after a seal that adds the given overhead. Empty if
// it does not fit.
BytesType Pad_Note(ViewType plain, std::size_t seal_overhead);

// Takes what was opened, not what arrived.
std::optional<BytesType> Unpad_Note(ViewType padded);

}
