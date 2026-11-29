/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwisproto.h"

#include <cctype>
#include <cstdlib>
#include <cstring>


namespace Xwis {

bool Parse_Line(std::string const & text, LineType & line)
{
	line = LineType();
	size_t at = 0;
	size_t const size = text.size();
	auto skip_spaces = [&]() {while (at < size && text[at] == ' ') at++;};

	skip_spaces();
	if (at < size && text[at] == ':') {
		size_t end = text.find(' ', at);
		if (end == std::string::npos) return(false);
		line.Prefix = text.substr(at + 1, end - at - 1);
		at = end;
		skip_spaces();
	}
	size_t end = text.find(' ', at);
	if (end == std::string::npos) end = size;
	line.Command = text.substr(at, end - at);
	if (line.Command.empty()) return(false);
	at = end;

	while (true) {
		skip_spaces();
		if (at >= size) break;
		if (text[at] == ':') {
			line.Params.push_back(text.substr(at + 1));
			break;
		}
		end = text.find(' ', at);
		if (end == std::string::npos) end = size;
		line.Params.push_back(text.substr(at, end - at));
		at = end;
	}
	return(true);
}


std::string Format_Line(std::string const & command, std::vector<std::string> const & params)
{
	// 0x01 is let through because it frames a /me action (CTCP ACTION).
	auto clean = [](std::string const & part) {
		for (unsigned char c : part) if ((c < 32 && c != 1) || c == 127) return(false);
		return(true);
	};
	if (command.empty() || command.find(' ') != std::string::npos || !clean(command)) return(std::string());

	std::string out = command;
	for (size_t index = 0; index < params.size(); index++) {
		std::string const & param = params[index];
		if (!clean(param)) return(std::string());
		bool last = index + 1 == params.size();
		bool trailing = param.empty() || param.find(' ') != std::string::npos || param[0] == ':';
		if (trailing && !last) return(std::string());
		out += trailing ? " :" : " ";
		out += param;
	}
	if ((int)out.size() > LINE_MAX) return(std::string());
	return(out);
}


std::string Prefix_Nick(std::string const & prefix)
{
	return(prefix.substr(0, prefix.find('!')));
}


bool Same_Nick(std::string const & a, std::string const & b)
{
	if (a.size() != b.size()) return(false);
	for (size_t index = 0; index < a.size(); index++) {
		if (std::tolower((unsigned char)a[index]) != std::tolower((unsigned char)b[index])) return(false);
	}
	return(true);
}


bool Is_Valid_Nick(std::string const & nick)
{
	if (nick.empty() || (int)nick.size() > NICK_MAX) return(false);
	for (unsigned char c : nick) {
		if (c <= 32 || c >= 127 || std::strchr(",:#@!*?", c) != nullptr) return(false);
	}
	return(true);
}


bool Is_Valid_Password(std::string const & password)
{
	if (password.empty() || (int)password.size() > PASSWORD_MAX) return(false);
	for (unsigned char c : password) {
		if (c < 32 || c >= 127) return(false);
	}
	return(true);
}


void Wipe(std::string & text)
{
	volatile char * bytes = text.empty() ? nullptr : &text[0];
	for (size_t index = 0; index < text.size(); index++) bytes[index] = 0;
	text.clear();
}


bool Is_Web_Address(std::string const & address)
{
	auto starts = [&](char const * prefix) {
		size_t length = std::strlen(prefix);
		if (address.size() <= length) return(false);
		for (size_t index = 0; index < length; index++) {
			if (std::tolower((unsigned char)address[index]) != prefix[index]) return(false);
		}
		return(true);
	};
	if (!starts("http://") && !starts("https://")) return(false);
	for (unsigned char c : address) if (c <= 32 || c == 127) return(false);
	return(true);
}


char const * Error_Message(ErrorType error)
{
	switch (error) {
		case XE_NONE: return("");
		case XE_NOT_CONFIGURED: return("No XWIS server is set up yet. Add the server address to the [XWIS] section of SUN.INI.");
		case XE_LOOKUP: return("The XWIS server name could not be found. Check the address in [XWIS] and your internet connection.");
		case XE_UNREACHABLE: return("The XWIS server could not be reached. It may be down, or your network is blocking it.");
		case XE_TIMEOUT: return("The XWIS server did not answer in time. Try again in a moment.");
		case XE_DROPPED: return("The XWIS server closed the connection.");
		case XE_NICK_IN_USE: return("That nickname is already signed in. Wait a minute, or sign out of the other copy.");
		case XE_NICK_INVALID: return("The service does not accept that nickname.");
		case XE_BAD_PASSWORD: return("The password is wrong for that nickname.");
		case XE_NICK_UNKNOWN: return("There is no account with that nickname. Use Create account.");
		case XE_BANNED: return("This account or address is banned from the service.");
		case XE_DISABLED: return("This account has been disabled by the service.");
		case XE_SERIAL_BANNED: return("The serial number of this copy of the game is banned from the service.");
		case XE_SERIAL_DUPLICATE: return("Another player is using this serial number.");
		case XE_SERIAL_UNKNOWN: return("The service does not know the serial number of this copy of the game.");
		case XE_SERIAL_MISMATCH: return("The serial number belongs to a different game.");
		case XE_MUST_PATCH: return("The service wants a newer version of the game.");
		case XE_PROTOCOL: return("The service sent a reply this game does not understand.");
		case XE_REFUSED: return("The service refused the sign-in.");
		default: return("The sign-in failed.");
	}
}


ErrorAdviceType Error_Advice(ErrorType error)
{
	switch (error) {
		case XE_NONE: return(XA_NONE);
		case XE_NOT_CONFIGURED: case XE_LOOKUP: return(XA_CHECK_SETTINGS);
		case XE_UNREACHABLE: case XE_TIMEOUT: case XE_DROPPED: case XE_PROTOCOL: return(XA_RETRY);
		case XE_NICK_IN_USE: case XE_NICK_INVALID: case XE_BAD_PASSWORD: return(XA_FIX_LOGIN);
		case XE_NICK_UNKNOWN: return(XA_CREATE_ACCOUNT);
		default: return(XA_CONTACT_SERVICE);
	}
}


ErrorType Error_From_Numeric(int numeric)
{
	switch (numeric) {
		case 431: case 432: return(XE_NICK_INVALID);
		case 433: case 436: return(XE_NICK_IN_USE);
		case 464: return(XE_BAD_PASSWORD);
		case 465: case 474: return(XE_BANNED);
		default: return(XE_NONE);
	}
}


std::vector<WireStepType> const & Wire_Steps(void)
{
	static std::vector<WireStepType> const _steps = {
		{"Line framing (prefix, command, parameters, trailing text)", WIRE_STANDARD_IRC, "Plain IRC syntax."},
		{"Sign-in lines PASS, NICK, USER, welcome 001, PING/PONG", WIRE_STANDARD_IRC, "Plain IRC registration. Not confirmed against the service."},
		{"Refusal numerics 431-436, 464, 465, 474", WIRE_STANDARD_IRC, "RFC 1459 meanings."},
		{"Lobby, user and chat lines LIST, JOIN, PART, NAMES, PRIVMSG, QUIT", WIRE_STANDARD_IRC, "Plain IRC. Whether the service uses them unchanged is not confirmed."},
		{"Lobby channel names", WIRE_EVIDENCED, "The old client picked channels named Lob_18_<n>. Whether the wire adds a # is not known; both are accepted."},
		{"Which channels are games", WIRE_PLACEHOLDER, "Every channel that is not a lobby is listed as a game. The old client had a channel type field; its wire form is not known."},
		{"Password encoding", WIRE_UNKNOWN, "wolapi mangled a freshly typed password (RequestConnection domangle). The transform is not in the code; the password is sent as typed."},
		{"Serial number and game version in the sign-in", WIRE_UNKNOWN, "The old client sent a serial and version 0x1000B through wolapi. The lines are not known, so none are sent. Serial and version refusals cannot be recognised."},
		{"Refusals for disabled, serial and version", WIRE_UNKNOWN, "No numeric is known. They show as a generic refusal with the service's own text."},
		{"Server list service", WIRE_UNKNOWN, "The old client asked for it with the product login (TibSun). Request and reply formats are not known, so a chat host is set directly in [XWIS]."},
		{"Nickname registration in the game", WIRE_UNKNOWN, "The old client did it (RequestNewNick, with an age check). The messages are not known; the Create account step opens the web page instead."},
		{"Creating and joining a game channel", WIRE_PLACEHOLDER, "JOIN with a key and MODE +l is used. The old client's channel create call may add fields."},
		{"Game options message", WIRE_PLACEHOLDER, "The old client sent a comma list (unit count, tech level, credits ...). The command that carried it is not known; GAMEOPTIONS is a stand-in."},
		{"Game start message with player addresses", WIRE_PLACEHOLDER, "The old client received each player's address at start. The command is not known; GAMESTART is a stand-in."},
		{"Ladder and game results", WIRE_UNKNOWN, "Not built. Nothing sends results."},
	};
	return(_steps);
}


bool Is_Unfinished(WireStatusType status)
{
	return(status == WIRE_PLACEHOLDER || status == WIRE_UNKNOWN);
}


void SignInMachine::Begin(std::string const & nick, std::string const & password, unsigned now)
{
	Wipe(Password);
	Password = password;
	Nick_ = nick;
	ServerText.clear();
	Error_ = XE_NONE;
	State_ = XS_CONNECTING;
	Started = now;
}


void SignInMachine::Fail(ErrorType error, std::string const & text)
{
	Wipe(Password);
	Error_ = error;
	ServerText = text;
	State_ = XS_FAILED;
}


std::vector<std::string> SignInMachine::On_Connected(unsigned now)
{
	std::vector<std::string> lines;
	if (State_ != XS_CONNECTING) return(lines);
	lines.push_back(Format_Line("PASS", {Password}));
	lines.push_back(Format_Line("NICK", {Nick_}));
	lines.push_back(Format_Line("USER", {Nick_, "0", "*", Nick_}));
	Wipe(Password);
	if (lines[0].empty() || lines[1].empty() || lines[2].empty()) {
		lines.clear();
		Fail(XE_NICK_INVALID, std::string());
		return(lines);
	}
	State_ = XS_AUTHENTICATING;
	Started = now;
	return(lines);
}


void SignInMachine::On_Connect_Failed(ErrorType error)
{
	if (State_ == XS_CONNECTING || State_ == XS_AUTHENTICATING) Fail(error, std::string());
}


std::vector<std::string> SignInMachine::On_Line(LineType const & line, unsigned now)
{
	std::vector<std::string> reply;
	if (line.Command == "PING") {
		reply.push_back(Format_Line("PONG", line.Params));
		return(reply);
	}
	if (State_ != XS_AUTHENTICATING) return(reply);

	std::string text = line.Params.empty() ? std::string() : line.Params.back();
	if (line.Command == "001") {
		State_ = XS_SIGNED_IN;
		Started = now;
		return(reply);
	}
	if (line.Command == "ERROR") {
		Fail(XE_REFUSED, text);
		return(reply);
	}
	if (line.Command.size() == 3 && std::isdigit((unsigned char)line.Command[0])) {
		int numeric = std::atoi(line.Command.c_str());
		if (numeric >= 400 && numeric <= 599) {
			ErrorType error = Error_From_Numeric(numeric);
			Fail(error != XE_NONE ? error : XE_REFUSED, text);
		}
	}
	return(reply);
}


void SignInMachine::On_Closed(void)
{
	if (State_ == XS_CONNECTING || State_ == XS_AUTHENTICATING) {
		Fail(XE_DROPPED, std::string());
	} else if (State_ == XS_SIGNED_IN) {
		State_ = XS_SIGNED_OUT;
		Error_ = XE_DROPPED;
	}
}


void SignInMachine::On_Tick(unsigned now)
{
	if ((State_ == XS_CONNECTING || State_ == XS_AUTHENTICATING) && now - Started >= SIGNIN_TIMEOUT_MS) {
		Fail(XE_TIMEOUT, std::string());
	}
}


void SignInMachine::Cancel(void)
{
	Wipe(Password);
	if (State_ != XS_SIGNED_IN) State_ = XS_IDLE;
}


std::vector<std::string> SignInMachine::Sign_Out(void)
{
	std::vector<std::string> lines;
	Wipe(Password);
	if (State_ == XS_SIGNED_IN) lines.push_back(Format_Line("QUIT", {"Signed out"}));
	State_ = XS_SIGNED_OUT;
	Error_ = XE_NONE;
	return(lines);
}

}
