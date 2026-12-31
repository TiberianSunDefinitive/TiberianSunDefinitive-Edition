/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicfriendsopents.h"

#include "cncnetinvite.h"
#include "epicpipe.h"
#include "shellcncnet.h"
#include "spawner.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <memory>
#include <string_view>

namespace OpenTSEpic {
namespace {

constexpr ULONGLONG RETRY_TIME = 60000;
constexpr ULONGLONG ANSWER_TIME = 2000;
constexpr char SIGN_IN_NOTE[] = "Sign in to Epic Games to invite or join a friend.";


class ClientClass
{
	public:
		void Open(bool sign_in);
		void Close(char const * note);
		void Tick(void);
		std::string Poll(void);
		bool Respond(std::string const & ticket, bool accept);
		bool Send(std::string const & id, std::string const & code);

		std::string Note = SIGN_IN_NOTE;
		std::vector<Friend> Roster;
		bool Online = false;
		bool Asking = false;		// The player is signing in in a browser.
		bool Active(void) const {return(Pipe != nullptr);}

	private:
		void Parse(std::string_view line);
		void Read_Roster(std::string_view text);
		void Fail(std::string_view error);

		std::unique_ptr<P2P::ProfilePipeInterface> Pipe;
		bool Sending = false;
		bool Stopped = false;		// Only the player can help; do not try again unasked.
		ULONGLONG RetryAt = 0;
		unsigned Number = 0;		// The invitation on offer, as the helper counts them.
		std::string Ticket;
		bool Shown = false;
		unsigned Accepting = 0;
		bool Joined = false;
};


ClientClass & Client(void)
{
	static ClientClass client;
	return(client);
}


bool Take_Number(std::string_view text, unsigned & number)
{
	auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	return(error == std::errc() && end == text.data() + text.size());
}


void ClientClass::Open(bool sign_in)
{
	Close(sign_in ? "Finish signing in in your browser." : "Signing in to Epic Games...");
	Stopped = false;
	Asking = sign_in;
	Pipe = P2P::Open_Epic_Friends(sign_in);
}


void ClientClass::Close(char const * note)
{
	Pipe.reset();
	Note = note;
	Roster.clear();
	Online = Asking = Sending = Shown = false;
	Number = Accepting = 0;
	Ticket.clear();
}


void ClientClass::Fail(std::string_view error)
{
	bool const asked = Asking;
	bool const network = error.find("NoConnection") != error.npos || error.find("TimedOut") != error.npos;
	std::string note = "Lost the connection to Epic Games. Trying again soon.";
	Stopped = true;
	if (error == "ERROR CONFIG") note = "Epic Games is not set up for this game.";
	else if (error == "ERROR SDK") note = "Epic Games support could not start.";
	else if (error.starts_with("ERROR LINK")) note = "This PC already uses another Epic account. Sign in with that one.";
	else if (error.starts_with("ERROR FRIENDS")) note = "Epic did not share your friends list. Sign in and allow it.";
	else if (error.starts_with("ERROR SIGNIN") && !network) note = asked ? "Epic sign-in was cancelled or failed." : SIGN_IN_NOTE;
	else if (asked) note = "Could not reach Epic Games. Try again.";
	else Stopped = false;
	// Epic's own code helps to tell a wrong setup from a cancelled sign-in.
	auto const code = error.find("EOS_");
	if (asked && code != error.npos) note += " (" + std::string(error.substr(code)) + ")";
	Close(note.c_str());
	RetryAt = GetTickCount64() + RETRY_TIME;
}


// Each entry is account ID and hex UTF-8 name, with optional :online:hex-status fields.
void ClientClass::Read_Roster(std::string_view text)
{
	Roster.clear();
	auto const unhex = [](std::string_view hex, std::string & out) {
		if (hex.size() % 2 != 0) return(false);
		auto const nibble = [](char ch) {
			if (ch >= '0' && ch <= '9') return(ch - '0');
			if (ch >= 'a' && ch <= 'f') return(ch - 'a' + 10);
			if (ch >= 'A' && ch <= 'F') return(ch - 'A' + 10);
			return(-1);
		};
		out.clear();
		out.reserve(hex.size() / 2);
		for (std::size_t i = 0; i < hex.size(); i += 2) {
			int const hi = nibble(hex[i]);
			int const lo = nibble(hex[i + 1]);
			if (hi < 0 || lo < 0) return(false);
			out += static_cast<char>(hi * 16 + lo);
		}
		return(true);
	};
	while (!text.empty()) {
		std::string_view entry = text.substr(0, text.find(' '));
		text.remove_prefix(std::min(text.size(), entry.size() + 1));
		auto const take = [&entry](std::string_view & part) {
			auto const split = entry.find(':');
			if (split == entry.npos) {
				part = entry;
				entry = {};
				return(false);
			}
			part = entry.substr(0, split);
			entry.remove_prefix(split + 1);
			return(true);
		};
		std::string_view id;
		std::string_view hex_name;
		if (!take(id)) continue;
		bool const more = take(hex_name);
		Friend item;
		item.Id = id;
		if (item.Id.empty() || !unhex(hex_name, item.Name) || item.Name.empty()) continue;
		if (more) {
			std::string_view flag;
			if (take(flag)) {
				item.Online = flag == "1";
				std::string status;
				if (unhex(entry, status)) item.Status = std::move(status);
			}
		}
		Roster.push_back(std::move(item));
	}
	Online = true;
	Asking = false;
	if (!Sending) Note = Roster.empty() ? "No Epic friends have signed in to this game yet." : "Choose an Epic friend.";
}


void ClientClass::Parse(std::string_view line)
{
	auto const space = line.find(' ');
	std::string_view const verb = line.substr(0, space);
	std::string_view const text = space == line.npos ? std::string_view() : line.substr(space + 1);
	unsigned number = 0;
	if (verb == "ERROR") return(Fail(line));
	if (verb == "READY") {
		Note = "Loading Epic friends...";
	} else if (verb == "FRIENDS") {
		Read_Roster(text);
	} else if (verb == "SENT" || verb == "UNSENT") {
		Sending = false;
		Note = verb == "SENT" ? "Epic invitation sent." : "Epic could not send the invitation. Try again.";
	} else if (verb == "OFFER") {
		auto const split = text.find(' ');
		if (split == text.npos || !Take_Number(text.substr(0, split), number)) return;
		Number = number;
		Ticket = text.substr(split + 1);
		Shown = false;
		if (!CnCNetInvite::Parse(Ticket)) {
			Pipe->Send("DECLINE " + std::to_string(Number));
			Number = 0;
		}
	} else if ((verb == "WITHDRAWN" || verb == "LOST" || verb == "JOIN") && Take_Number(text, number)) {
		if (verb != "WITHDRAWN" && number == Accepting) {
			Accepting = 0;
			Joined = verb == "JOIN";
		}
		if (number == Number) Number = 0;
	}
}


void ClientClass::Tick(void)
{
	if (!Pipe) {
		if (!CnCNet_Settings().EpicInvites || Stopped || GetTickCount64() < RetryAt || !Available()) return;
		Open(false);
	}
	Pipe->Tick();
	std::string line;
	while (Pipe && Pipe->Receive(line)) Parse(line);
	if (Pipe && Pipe->Failed()) Fail("ERROR LOST");
}


std::string ClientClass::Poll(void)
{
	Tick();
	if (!Number || Shown) return {};
	Shown = true;
	return(Ticket);
}


bool ClientClass::Respond(std::string const & ticket, bool accept)
{
	Tick();
	if (!Number || !Shown || ticket != Ticket) return(false);
	unsigned const number = Number;
	Number = 0;
	if (!Pipe->Send((accept ? "ACCEPT " : "DECLINE ") + std::to_string(number))) return(false);
	if (!accept) return(false);
	// The helper answers from memory, so this is over within a frame or two.
	Accepting = number;
	Joined = false;
	ULONGLONG const deadline = GetTickCount64() + ANSWER_TIME;
	while (Pipe && Accepting && GetTickCount64() < deadline) {
		Tick();
		if (Accepting) Sleep(2);
	}
	Accepting = 0;
	return(Joined);
}


bool ClientClass::Send(std::string const & id, std::string const & code)
{
	if (!Online || Sending || !CnCNetInvite::Parse(code) || !Pipe->Send("INVITE " + id + " " + code)) return(false);
	Sending = true;
	Note = "Sending Epic invitation...";
	return(true);
}

}


bool Available(void)
{
	return(!Spawner_Background() && P2P::Epic_Profile_Available());
}


void Connect(void)
{
	auto & client = Client();
	// A second press opens the page again, in case the player closed it.
	if (!Available() || client.Online || (client.Active() && !client.Asking)) return;
	auto & settings = CnCNet_Settings();
	if (!settings.EpicInvites) {
		settings.EpicInvites = true;
		CnCNet_Save_Settings();
	}
	// Lets the browser come to the front of the game.
	AllowSetForegroundWindow(ASFW_ANY);
	client.Open(true);
}


void Disconnect(void)
{
	auto & settings = CnCNet_Settings();
	if (settings.EpicInvites) {
		settings.EpicInvites = false;
		CnCNet_Save_Settings();
	}
	Client().Close(SIGN_IN_NOTE);
}


bool Connected(void)
{
	return(Client().Online);
}


std::string Status(void)
{
	return(Client().Note);
}


std::vector<Friend> Friends(void)
{
	return(Client().Roster);
}


bool Invite(std::string const & id, std::string const & code)
{
	return(Available() && Client().Send(id, code));
}


void Tick(void)
{
	if (!Spawner_Background()) Client().Tick();
}


std::string Poll_Invite(void)
{
	if (Spawner_Background()) return {};
	return(Client().Poll());
}


bool Respond(std::string const & ticket, bool accept)
{
	return(!Spawner_Background() && Client().Respond(ticket, accept));
}

}
