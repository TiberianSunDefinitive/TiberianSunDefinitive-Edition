/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#include "p2pinvite.h"

#include "p2pseal.h"
#include "p2pservers.h"

#include <algorithm>

namespace P2P {

namespace {

constexpr std::string_view PREFIX = "TSJ1P-";
constexpr std::string_view EPIC_PREFIX = "TSJ1E-";
static_assert(PREFIX.size() == EPIC_PREFIX.size());
// A mistyped prefix must never turn a private invitation into a direct one.
constexpr std::uint8_t EPIC_FLAG = 0x80;
static_assert(InviteType::MAX_SERVERS < EPIC_FLAG);
constexpr std::string_view BASE64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

// Key, secret, build, rules and the number of servers.
std::size_t const FIXED_SIZE = 32 + 16 + 4 + 4 + 1;

static_assert(PREFIX.size() + ((FIXED_SIZE + InviteType::MAX_SERVERS + InviteType::MAX_CUSTOM) * 8 + 5) / 6 == MAX_INVITE);


void Put_32(BytesType & out, std::uint32_t value)
{
	for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}


std::uint32_t Get_32(std::uint8_t const * bytes)
{
	return(bytes[0] | (std::uint32_t(bytes[1]) << 8) | (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24));
}


// "host", "host:port" or either with a path. The host is made of letters, digits, dots and dashes.
bool Is_Server_Name(std::string_view text)
{
	auto const plain = [](char c) {return((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-');};
	std::size_t at = 0;
	while (at < text.size() && plain(text[at])) at++;
	if (at == 0 || text[0] == '.' || text[0] == '-') return(false);

	if (at < text.size() && text[at] == ':') {
		unsigned port = 0;
		std::size_t const start = ++at;
		while (at < text.size() && at - start < 5 && text[at] >= '0' && text[at] <= '9') port = port * 10 + (text[at++] - '0');
		if (at == start || text[start] == '0' || port > 65535) return(false);
	}
	if (at < text.size() && text[at] != '/') return(false);
	return(std::ranges::all_of(text.substr(at), [&](char c) {return(plain(c) || c == '/' || c == '_');}));
}


std::string Hex_Text(KeyType const & key)
{
	std::string text;
	for (std::uint8_t byte : key) {
		text.push_back("0123456789abcdef"[byte >> 4]);
		text.push_back("0123456789abcdef"[byte & 15]);
	}
	return(text);
}

}


std::string Format_Invite(InviteType const & invite, InviteKind kind)
{
	if (kind == InviteKind::EPIC && (invite.ServerIds.empty() || !invite.CustomServer.empty())) return(std::string());
	if (invite.ServerIds.size() > InviteType::MAX_SERVERS || invite.CustomServer.size() > InviteType::MAX_CUSTOM) return(std::string());
	if (std::ranges::adjacent_find(invite.ServerIds, std::ranges::greater_equal()) != invite.ServerIds.end()) return(std::string());
	if (!invite.ServerIds.empty() && invite.ServerIds.front() == 0) return(std::string());
	if (!invite.CustomServer.empty() && !Is_Server_Name(invite.CustomServer)) return(std::string());

	BytesType bytes(invite.HostKey.begin(), invite.HostKey.end());
	bytes.insert(bytes.end(), invite.Secret.begin(), invite.Secret.end());
	Put_32(bytes, invite.Build);
	Put_32(bytes, invite.Rules);
	bytes.push_back(static_cast<std::uint8_t>(invite.ServerIds.size() | (kind == InviteKind::EPIC ? EPIC_FLAG : 0)));
	bytes.insert(bytes.end(), invite.ServerIds.begin(), invite.ServerIds.end());
	bytes.insert(bytes.end(), invite.CustomServer.begin(), invite.CustomServer.end());

	std::string text(kind == InviteKind::EPIC ? EPIC_PREFIX : PREFIX);
	for (std::size_t bit = 0; bit < bytes.size() * 8; bit += 6) {
		std::size_t const at = bit / 8;
		unsigned const pair = (bytes[at] << 8) | (at + 1 < bytes.size() ? bytes[at + 1] : 0);
		text.push_back(BASE64[(pair >> (10 - bit % 8)) & 63]);
	}
	return(text);
}


std::optional<InviteType> Parse_Invite(std::string_view text, InviteKind kind)
{
	if (text.size() > MAX_INVITE || !text.starts_with(kind == InviteKind::EPIC ? EPIC_PREFIX : PREFIX)) return(std::nullopt);

	BytesType bytes;
	unsigned bits = 0;
	int count = 0;
	for (char c : text.substr(PREFIX.size())) {
		std::size_t const digit = BASE64.find(c);
		if (digit == std::string_view::npos) return(std::nullopt);
		bits = ((bits << 6) | static_cast<unsigned>(digit)) & 0xFFFF;
		count += 6;
		if (count >= 8) {
			count -= 8;
			bytes.push_back(static_cast<std::uint8_t>(bits >> count));
		}
	}

	if (bytes.size() < FIXED_SIZE) return(std::nullopt);
	std::uint8_t const server_count = bytes[FIXED_SIZE - 1];
	if (bool(server_count & EPIC_FLAG) != (kind == InviteKind::EPIC)) return(std::nullopt);
	std::size_t const servers = server_count & ~EPIC_FLAG;
	if (servers > InviteType::MAX_SERVERS || bytes.size() < FIXED_SIZE + servers) return(std::nullopt);

	InviteType invite;
	std::copy_n(bytes.begin(), invite.HostKey.size(), invite.HostKey.begin());
	std::copy_n(bytes.begin() + 32, invite.Secret.size(), invite.Secret.begin());
	invite.Build = Get_32(&bytes[48]);
	invite.Rules = Get_32(&bytes[52]);
	auto const custom = bytes.begin() + FIXED_SIZE + servers;
	invite.ServerIds.assign(bytes.begin() + FIXED_SIZE, custom);
	invite.CustomServer.assign(custom, bytes.end());

	// This also refuses what the limits forbid and loose bits at the end of the text.
	if (Format_Invite(invite, kind) != text) return(std::nullopt);
	return(invite);
}


std::optional<InviteType> Parse_Private_Invite(std::string_view text)
{
	auto invite = Parse_Invite(text, InviteKind::EPIC);
	if (!invite || invite->HostKey == KeyType{} || invite->Secret == RoomSecretType{}) return(std::nullopt);
	for (auto const & server : Note_Server_List()) {
		if (std::ranges::binary_search(invite->ServerIds, server.Id)) return(invite);
	}
	return(std::nullopt);
}


KeyType Room_Shared_Secret(RoomSecretType const & secret)
{
	return(Derive_Key(secret, "OpenTS room shared secret"));
}


std::string Room_Tag(RoomSecretType const & secret)
{
	return(Hex_Text(Derive_Key(secret, "OpenTS room tag")));
}


std::uint16_t Room_Kind(RoomSecretType const & secret)
{
	unsigned kind = 20000 + Get_32(Derive_Key(secret, "OpenTS room kind").data()) % 8999;
	if (kind > 20000) kind++;
	if (kind >= 22000) kind += 1000;
	return(static_cast<std::uint16_t>(kind));
}


std::string Pair_Tag(KeyType const & secret, std::uint32_t day)
{
	BytesType context;
	Put_32(context, day);
	return(Hex_Text(Derive_Key(secret, "OpenTS pair tag", context)));
}


BytesType Pad_Note(ViewType plain, std::size_t seal_overhead)
{
	if (seal_overhead > NOTE_SIZE - NOTE_LENGTH_SIZE || plain.size() > NOTE_SIZE - seal_overhead - NOTE_LENGTH_SIZE) return(BytesType());

	BytesType note(NOTE_SIZE - seal_overhead);
	note[0] = static_cast<std::uint8_t>(plain.size());
	note[1] = static_cast<std::uint8_t>(plain.size() >> 8);
	std::ranges::copy(plain, note.begin() + NOTE_LENGTH_SIZE);
	return(note);
}


std::optional<BytesType> Unpad_Note(ViewType padded)
{
	if (padded.size() < NOTE_LENGTH_SIZE || padded.size() > NOTE_SIZE) return(std::nullopt);

	std::size_t const size = padded[0] | (padded[1] << 8);
	ViewType const rest = padded.subspan(NOTE_LENGTH_SIZE);
	if (size > rest.size() || std::ranges::any_of(rest.subspan(size), [](std::uint8_t byte) {return(byte != 0);})) return(std::nullopt);
	return(BytesType(rest.begin(), rest.begin() + size));
}

}
