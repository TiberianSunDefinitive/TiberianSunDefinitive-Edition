/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "discordjoin.h"

#include "cncnetinvite.h"
#include "p2pinvite.h"
#include "p2pseal.h"

#include <utility>

namespace DiscordJoin {

namespace {

constexpr uint64_t EVENT_SPACING_MS = 2000;
constexpr uint64_t OFFER_LIFE_MS = 120000;
constexpr uint64_t RESOLVE_MS = 30000;


std::string Private_Id(P2P::InviteType const & invite)
{
	// The public party ID must reveal neither the room secret nor the note server tag.
	auto const hash = P2P::Derive_Key(invite.Secret, "OpenTS Discord private party", invite.HostKey);
	constexpr char digits[] = "0123456789abcdef";
	std::string id = "tse-";
	for (int i = 0; i < 12; ++i) {
		id += digits[hash[i] >> 4];
		id += digits[hash[i] & 15];
	}
	return(id);
}


bool Discord_Id(std::string_view id)
{
	return(!id.empty() && id.size() <= 20 && id.find_first_not_of("0123456789") == id.npos);
}

}


PartyType Private_Party(std::string_view ticket, uint32_t build, uint32_t rules)
{
	auto const invite = P2P::Parse_Private_Invite(ticket);
	if (!invite || invite->Build != build || invite->Rules != rules) return(PartyType{});
	return(PartyType{true, Private_Id(*invite), 1, 2, std::string(ticket)});
}


bool Valid_Private_Party(PartyType const & party)
{
	if (!party.Active || party.Size != 1 || party.Max != 2) return(false);
	auto const invite = P2P::Parse_Private_Invite(party.Secret);
	return(invite && party.Id == Private_Id(*invite));
}


bool Valid_Social_Party(PartyType const & party)
{
	if (!party.Id.starts_with("tsc-")) return(Valid_Private_Party(party));
	auto const room = CnCNetInvite::Parse(party.Secret);
	return(party.Active && room && room->Party_Id() == party.Id && party.Size >= 1
		&& party.Size < party.Max && party.Max <= 16);
}


std::string Party_Json(PartyType const & party)
{
	if (!Valid_Private_Party(party)) return(std::string());
	return(",\"party\":{\"id\":\"" + party.Id + "\",\"size\":[1,2],\"privacy\":0},\"secrets\":{\"join\":\"" + party.Secret + "\"}");
}


std::string Activity_Json(bool show, std::string_view details, std::string_view state, long long started, PartyType const & party)
{
	if (!show) return("null");
	std::string out = "{\"details\":\"" + Json_Escape(details) + "\"";
	if (!state.empty()) out += ",\"state\":\"" + Json_Escape(state) + "\"";
	if (started > 0) out += ",\"timestamps\":{\"start\":" + std::to_string(started) + "}";
	out += Party_Json(party);
	out += "}";
	return(out);
}


void JoinMachine::Set_Local(uint32_t build, uint32_t rules)
{
	if (build != LocalBuild || rules != LocalRules) Cancel();
	LocalBuild = build;
	LocalRules = rules;
}


bool JoinMachine::On_Invitation(std::string_view key, std::string_view user, std::string_view party, uint64_t now)
{
	Tick(now);
	if ((Current != JoinStage::None && Current != JoinStage::Refused) || !Discord_Id(user) || !key.starts_with(user) || key.size() <= user.size()
		|| key[user.size()] != ':' || !Discord_Id(key.substr(user.size() + 1))
		|| !(party.starts_with("tse-") || party.starts_with("tsc-"))
		|| party.size() != 28 || party.substr(4).find_first_not_of("0123456789abcdef") != party.npos) return(false);
	Party = party;
	Key = key;
	User = user;
	Current = JoinStage::Invitation;
	Since = now;
	Text = Is_CnCNet() ? "A friend invited you to a CnCNet room." : "A friend invited you to Private Play through Discord.";
	return(true);
}


bool JoinMachine::Request_Secret(uint64_t now)
{
	Tick(now);
	if (Current != JoinStage::Invitation) return(false);
	Current = JoinStage::Resolving;
	Since = now;
	Text = "Waiting for Discord to return the invitation...";
	return(true);
}


bool JoinMachine::On_Join_Event(std::string_view secret, uint64_t now, std::string_view party)
{
	Tick(now);
	auto dropped = [this]() {++DroppedCount; return(false);};
	if (Current == JoinStage::Opening || Current == JoinStage::Offer || (HadEvent && now - LastEvent < EVENT_SPACING_MS)) {
		return(dropped());
	}

	auto const room = CnCNetInvite::Parse(secret);
	auto const invite = P2P::Parse_Private_Invite(secret);
	if (!invite && !room) return(dropped());
	auto const id = room ? room->Party_Id() : Private_Id(*invite);
	if (Current == JoinStage::Invitation && Party != id) return(dropped());
	if (!party.empty() && (Current != JoinStage::Resolving || id != party)) return(dropped());
	if (Current == JoinStage::Resolving && id != Party) return(dropped());

	Cancel();
	HadEvent = true;
	LastEvent = now;
	Since = now;
	Party = id;
	if ((room ? room->Secret.Build : invite->Build) != LocalBuild || (room ? room->Secret.Rules : invite->Rules) != LocalRules) {
		Current = JoinStage::Refused;
		Text = "You need the same game version and rules as your friend.";
	} else {
		Current = JoinStage::Offer;
		Text = room ? "Join your friend's CnCNet room." : "Review a private game over Epic.";
		Ticket = secret;
	}
	return(true);
}


bool JoinMachine::Accept_Offer(uint64_t now)
{
	Tick(now);
	if (Current != JoinStage::Offer) return(false);
	Current = JoinStage::Opening;
	return(true);
}


std::string JoinMachine::Take_Private_Invite(uint64_t now)
{
	Tick(now);
	if (Current != JoinStage::Opening || Is_CnCNet()) return(std::string());
	auto ticket = std::move(Ticket);
	Cancel();
	return(ticket);
}


std::string JoinMachine::Take_CnCNet_Invite(uint64_t now)
{
	Tick(now);
	if (Current != JoinStage::Opening || !Is_CnCNet()) return(std::string());
	auto ticket = std::move(Ticket);
	Cancel();
	return(ticket);
}


void JoinMachine::Cancel(void)
{
	Current = JoinStage::None;
	Key.clear();
	User.clear();
	Party.clear();
	Ticket.clear();
	Text.clear();
}


void JoinMachine::Tick(uint64_t now)
{
	if (Current == JoinStage::Resolving && now - Since >= RESOLVE_MS) {
		Key.clear();
		User.clear();
		Current = JoinStage::Refused;
		Text = "Discord could not retrieve the invitation. Ask your friend for a new one.";
		Since = now;
	} else if (Current != JoinStage::None && now - Since >= OFFER_LIFE_MS) {
		Cancel();
	}
}

}
