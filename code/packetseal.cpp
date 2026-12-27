/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "packetseal.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <cstring>
#include <utility>

#pragma comment(lib, "bcrypt.lib")

namespace PacketSeal {

namespace {

char const * const VARIABLE = "OPENTS_MATCH_KEYS";

std::uint32_t TakenGame = 0;
std::vector<PeerType> TakenPeers;


bool Make_Tag(KeyType const & key, std::span<unsigned char const> text, unsigned char * tag)
{
	unsigned char digest[32];
	if (BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), const_cast<PUCHAR>(text.data()), static_cast<ULONG>(text.size()), digest, sizeof(digest)) != 0) {
		return(false);
	}
	std::memcpy(tag, digest, TAG_SIZE);
	return(true);
}


bool Same_Tag(unsigned char const * a, unsigned char const * b)
{
	unsigned char different = 0;
	for (std::size_t at = 0; at < TAG_SIZE; at++) different |= a[at] ^ b[at];
	return(different == 0);
}


void Put_Hex(std::string & out, KeyType const & key)
{
	static char const _digits[] = "0123456789abcdef";
	for (unsigned char const byte : key) {
		out.push_back(_digits[byte >> 4]);
		out.push_back(_digits[byte & 15]);
	}
}


bool Read_Hex(std::string_view text, KeyType & key)
{
	if (text.size() != key.size() * 2) return(false);
	for (std::size_t at = 0; at < text.size(); at++) {
		char const ch = text[at];
		int const digit = ch >= '0' && ch <= '9' ? ch - '0' : (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1);
		if (digit < 0) return(false);
		key[at / 2] = static_cast<unsigned char>(at % 2 == 0 ? digit << 4 : key[at / 2] | digit);
	}
	return(true);
}


// The text up to the separator, which is taken off with it.
std::string_view Next_Part(std::string_view & text, char separator)
{
	std::size_t const end = text.find(separator);
	std::string_view const part = text.substr(0, end);
	text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
	return(part);
}


bool Read_Number(std::string_view text, std::uint32_t most, std::uint32_t & value)
{
	if (text.empty() || text.size() > 10) return(false);
	std::uint64_t sum = 0;
	for (char const ch : text) {
		if (ch < '0' || ch > '9') return(false);
		sum = sum * 10 + static_cast<std::uint64_t>(ch - '0');
	}
	value = static_cast<std::uint32_t>(sum);
	return(sum <= most);
}


std::uint16_t Swap_Port(std::uint16_t port)
{
	return(static_cast<std::uint16_t>((port >> 8) | (port << 8)));
}


// The running number of a datagram that is longer than its trailer.
std::uint32_t Read_Counter(std::span<unsigned char const> datagram)
{
	std::uint32_t counter = 0;
	std::memcpy(&counter, datagram.data() + datagram.size() - TRAILER_SIZE, COUNTER_SIZE);
	return(counter);
}

}


std::string Format_Hand_Over(std::uint32_t game, std::vector<PeerType> const & peers)
{
	std::string text = "1;" + std::to_string(game);
	for (PeerType const & peer : peers) {
		unsigned char part[4];
		std::memcpy(part, &peer.Address, sizeof(part));
		char head[32];
		std::snprintf(head, sizeof(head), ";%u.%u.%u.%u:%u:", part[0], part[1], part[2], part[3], Swap_Port(peer.Port));
		text += head;
		Put_Hex(text, peer.Send);
		text += ":";
		Put_Hex(text, peer.Receive);
	}
	return(text);
}


bool Parse_Hand_Over(std::string_view text, std::uint32_t & game, std::vector<PeerType> & peers)
{
	peers.clear();
	if (Next_Part(text, ';') != "1" || !Read_Number(Next_Part(text, ';'), UINT32_MAX, game)) return(false);
	while (!text.empty()) {
		std::string_view entry = Next_Part(text, ';');
		PeerType peer;
		std::string_view address = Next_Part(entry, ':');
		unsigned char part[4];
		for (unsigned char & byte : part) {
			std::uint32_t value = 0;
			if (!Read_Number(Next_Part(address, '.'), 255, value)) return(false);
			byte = static_cast<unsigned char>(value);
		}
		std::memcpy(&peer.Address, part, sizeof(part));
		std::uint32_t port = 0;
		if (!address.empty() || !Read_Number(Next_Part(entry, ':'), 65535, port) || port == 0) return(false);
		peer.Port = Swap_Port(static_cast<std::uint16_t>(port));
		if (!Read_Hex(Next_Part(entry, ':'), peer.Send) || !Read_Hex(entry, peer.Receive) || peers.size() >= PEERS_MAX) return(false);
		peers.push_back(peer);
	}
	return(!peers.empty());
}


bool Hand_Over(std::uint32_t game, std::vector<PeerType> const & peers)
{
	std::string text = Format_Hand_Over(game, peers);
	bool const set = SetEnvironmentVariableA(VARIABLE, text.c_str()) != 0;
	SecureZeroMemory(text.data(), text.size());
	return(set);
}


void Withdraw(void)
{
	SetEnvironmentVariableA(VARIABLE, nullptr);
}


void Take_Over(void)
{
	char text[4096];
	DWORD const size = GetEnvironmentVariableA(VARIABLE, text, sizeof(text));
	Withdraw();
	if (size == 0 || size >= sizeof(text)) return;
	if (!Parse_Hand_Over(std::string_view(text, size), TakenGame, TakenPeers)) TakenPeers.clear();
	SecureZeroMemory(text, sizeof(text));
}


std::vector<PeerType> Keys_For(std::uint32_t game)
{
	return(game == TakenGame ? std::exchange(TakenPeers, {}) : std::vector<PeerType>());
}


void SealClass::Configure(std::vector<PeerType> const & peers)
{
	Peers.clear();
	for (PeerType const & peer : peers) {
		Peers.emplace_back();
		Peers.back().Peer = peer;
	}
}


bool SealClass::Knows(std::uint32_t address, std::uint16_t port) const
{
	for (ChannelType const & channel : Peers) {
		if (channel.Peer.Address == address && channel.Peer.Port == port) return(true);
	}
	return(false);
}


std::size_t SealClass::Seal(std::uint32_t address, std::uint16_t port, std::span<unsigned char> buffer, std::size_t length)
{
	for (ChannelType & channel : Peers) {
		if (channel.Peer.Address != address || channel.Peer.Port != port) continue;
		if (length == 0 || length > buffer.size() || buffer.size() - length < TRAILER_SIZE || channel.Sent == UINT32_MAX) return(0);
		std::uint32_t const counter = ++channel.Sent;
		std::memcpy(buffer.data() + length, &counter, COUNTER_SIZE);
		if (!Make_Tag(channel.Peer.Send, buffer.first(length + COUNTER_SIZE), buffer.data() + length + COUNTER_SIZE)) return(0);
		return(length + TRAILER_SIZE);
	}
	return(0);
}


std::size_t SealClass::Open(std::uint32_t & address, std::uint16_t & port, std::span<unsigned char const> datagram)
{
	if (datagram.size() <= TRAILER_SIZE) return(0);
	std::size_t const length = datagram.size() - TRAILER_SIZE;
	std::uint32_t const counter = Read_Counter(datagram);

	// The tag names the sender, not the address: a computer with two network cards may answer from
	// the other one. The peer known by the address is only tried first.
	for (int pass = 0; pass < 2; pass++) {
		for (ChannelType & channel : Peers) {
			bool const expected = channel.Peer.Address == address && channel.Peer.Port == port;
			if (expected != (pass == 0) || !channel.Received.Is_New(counter)) continue;
			unsigned char tag[TAG_SIZE];
			if (!Make_Tag(channel.Peer.Receive, datagram.first(length + COUNTER_SIZE), tag) || !Same_Tag(tag, datagram.data() + length + COUNTER_SIZE)) continue;
			channel.Received.Mark(counter);
			address = channel.Peer.Address;
			port = channel.Peer.Port;
			return(length);
		}
	}
	return(0);
}


bool SealClass::Is_Repeat(std::uint32_t address, std::uint16_t port, std::span<unsigned char const> datagram) const
{
	if (datagram.size() <= TRAILER_SIZE) return(false);
	std::uint32_t const counter = Read_Counter(datagram);
	for (ChannelType const & channel : Peers) {
		if (channel.Peer.Address == address && channel.Peer.Port == port) return(counter != 0 && !channel.Received.Is_New(counter));
	}
	return(false);
}

}
