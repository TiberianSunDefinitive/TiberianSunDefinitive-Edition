/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "discordjoin.h"

#include <optional>

namespace CnCNetInvite {

constexpr uint64_t LIFETIME = 300000;
constexpr uint64_t LOOKUP = 45000;

// The invitation identifies a listed room and authorizes the holder to request its key.
struct Ticket
{
	DiscordJoin::SecretType Secret;
	std::string Digits;
	std::string HostTag;

	bool Matches(std::string_view host, std::string_view channel) const;
	std::string Party_Id(void) const;
};

std::string Make(DiscordJoin::SecretType const & secret, std::string_view host, std::string_view channel);
std::optional<Ticket> Parse(std::string_view text);

// Only the invited game and the host know the ticket. CnCNet still handles the normal JOIN.
std::string Request(Ticket const & ticket, std::string_view guest, DiscordJoin::TokenType const & challenge);
std::string Answer(Ticket const & ticket, std::string_view guest, std::string_view request, std::string_view password,
	DiscordJoin::TokenType const & random);
std::optional<std::string> Read_Answer(Ticket const & ticket, std::string_view guest, std::string_view request,
	std::string_view answer);

}
