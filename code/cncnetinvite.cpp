/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cncnetinvite.h"

#include "monocypher.h"
#include "p2pseal.h"

#include <algorithm>

namespace CnCNetInvite {

namespace {

constexpr std::string_view PREFIX = "#cncnet-ts-game";
constexpr std::string_view HEX = "0123456789abcdef";


std::string Hex(P2P::ViewType bytes)
{
	std::string out;
	for (auto byte : bytes) {
		out += HEX[byte >> 4];
		out += HEX[byte & 15];
	}
	return(out);
}


P2P::BytesType Bytes(std::string_view hex)
{
	if (hex.size() % 2 || hex.find_first_not_of(HEX) != hex.npos) return {};
	P2P::BytesType out;
	for (size_t i = 0; i < hex.size(); i += 2) out.push_back(uint8_t(HEX.find(hex[i]) * 16 + HEX.find(hex[i + 1])));
	return(out);
}


P2P::KeyType Key(DiscordJoin::SecretType const & secret, std::string_view purpose, std::string const & context)
{
	return(P2P::Derive_Key(secret.Token.Bytes, purpose, {reinterpret_cast<uint8_t const *>(context.data()), context.size()}));
}


std::string Host_Tag(DiscordJoin::SecretType const & secret, std::string_view host, std::string_view digits)
{
	auto const key = Key(secret, "OpenTS CnCNet host", std::string(digits) + std::string(host));
	return(Hex({key.data(), 8}));
}


bool Valid_Digits(std::string_view digits)
{
	return(digits.size() == 7 && digits.front() != '0' && digits.find_first_not_of("0123456789") == digits.npos);
}


bool Valid_Password(std::string_view password)
{
	return(password.size() <= 40 && std::none_of(password.begin(), password.end(), [](unsigned char c) {
		return(c <= ' ' || c == 127 || c == ';');
	}));
}


P2P::KeyType Proof(Ticket const & ticket, std::string_view guest, std::string_view challenge)
{
	return(Key(ticket.Secret, "OpenTS CnCNet request", ticket.Party_Id() + std::string(challenge) + std::string(guest)));
}


P2P::KeyType Reply_Key(Ticket const & ticket, std::string_view guest, std::string_view request)
{
	return(Key(ticket.Secret, "OpenTS CnCNet response", ticket.Party_Id() + std::string(request) + std::string(guest)));
}

}


std::string Make(DiscordJoin::SecretType const & secret, std::string_view host, std::string_view channel)
{
	if (secret.Kind != DiscordJoin::KIND_CNCNET || secret.Token.Is_Zero() || host.empty() || !channel.starts_with(PREFIX)) return {};
	auto const digits = channel.substr(PREFIX.size());
	if (!Valid_Digits(digits)) return {};
	return("TSJ2C-" + DiscordJoin::Format_Secret(secret).substr(6) + "-" + std::string(digits) + "-" + Host_Tag(secret, host, digits));
}


std::optional<Ticket> Parse(std::string_view text)
{
	Ticket ticket;
	if (text.size() != 81 || !text.starts_with("TSJ2C-") || text[56] != '-' || text[64] != '-'
		|| !Valid_Digits(text.substr(57, 7)) || text.find_first_not_of(HEX, 65) != text.npos
		|| !DiscordJoin::Parse_Secret("TSJ1C-" + std::string(text.substr(6, 50)), ticket.Secret)) return(std::nullopt);
	ticket.Digits = text.substr(57, 7);
	ticket.HostTag = text.substr(65);
	return(ticket);
}


bool Ticket::Matches(std::string_view host, std::string_view channel) const
{
	return(channel.starts_with(PREFIX) && channel.substr(PREFIX.size()) == Digits && HostTag == Host_Tag(Secret, host, Digits));
}


std::string Ticket::Party_Id(void) const
{
	auto key = Key(Secret, "OpenTS CnCNet party", DiscordJoin::Format_Secret(Secret).substr(39) + Digits + HostTag);
	return("tsc-" + Hex({key.data(), 12}));
}


std::string Request(Ticket const & ticket, std::string_view guest, DiscordJoin::TokenType const & challenge)
{
	if (guest.empty() || challenge.Is_Zero()) return {};
	auto const nonce = Hex(challenge.Bytes);
	return(nonce + Hex(Proof(ticket, guest, nonce)));
}


std::string Answer(Ticket const & ticket, std::string_view guest, std::string_view request, std::string_view password,
	DiscordJoin::TokenType const & random)
{
	if (request.size() != 96 || guest.empty() || random.Is_Zero() || request.find_first_not_of(HEX) != request.npos
		|| !Valid_Password(password)) return {};
	auto const proof = Proof(ticket, guest, request.substr(0, 32));
	if (crypto_verify32(proof.data(), Bytes(request.substr(32)).data()) != 0) return {};

	// Each retry gets a new nonce, even for a duplicate request.
	uint8_t nonce[24] = {};
	std::copy_n(random.Bytes, 16, nonce);
	auto key = Reply_Key(ticket, guest, request);
	uint8_t tag[16];
	uint8_t cipher[40];
	crypto_aead_lock(cipher, tag, key.data(), nonce, nullptr, 0, reinterpret_cast<uint8_t const *>(password.data()), password.size());
	crypto_wipe(key.data(), key.size());
	return(Hex(random.Bytes) + Hex(tag) + Hex({cipher, password.size()}));
}


std::optional<std::string> Read_Answer(Ticket const & ticket, std::string_view guest, std::string_view request, std::string_view answer)
{
	if (request.size() != 96 || guest.empty() || answer.size() < 64 || answer.size() > 144) return(std::nullopt);
	auto const bytes = Bytes(answer);
	if (bytes.size() < 32) return(std::nullopt);
	uint8_t nonce[24] = {};
	std::copy_n(bytes.data(), 16, nonce);
	auto key = Reply_Key(ticket, guest, request);
	uint8_t plain[40];
	bool const ok = crypto_aead_unlock(plain, bytes.data() + 16, key.data(), nonce, nullptr, 0,
		bytes.data() + 32, bytes.size() - 32) == 0;
	crypto_wipe(key.data(), key.size());
	if (!ok) return(std::nullopt);
	std::string password(reinterpret_cast<char const *>(plain), bytes.size() - 32);
	crypto_wipe(plain, sizeof(plain));
	if (!Valid_Password(password)) return(std::nullopt);
	return(password);
}

}
