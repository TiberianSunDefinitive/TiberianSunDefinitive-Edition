/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "updater/update_config.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace UpdateConfig {

namespace {

State GlobalState;

bool Equal_Ignore_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return(false);
	}
	return(_stricmp(a, b) == 0);
}

bool Starts_With_Ignore_Case(std::string const & text, char const * prefix)
{
	size_t const len = std::strlen(prefix);
	if (text.size() < len) {
		return(false);
	}
	return(_strnicmp(text.c_str(), prefix, len) == 0);
}

bool Parse_Bool_Text(char const * raw, bool fallback)
{
	std::string const text = Trim_Ascii(raw);
	if (text.empty()) {
		return(fallback);
	}
	if (Equal_Ignore_Case(text.c_str(), "1")
		|| Equal_Ignore_Case(text.c_str(), "yes")
		|| Equal_Ignore_Case(text.c_str(), "true")
		|| Equal_Ignore_Case(text.c_str(), "on")) {
		return(true);
	}
	if (Equal_Ignore_Case(text.c_str(), "0")
		|| Equal_Ignore_Case(text.c_str(), "no")
		|| Equal_Ignore_Case(text.c_str(), "false")
		|| Equal_Ignore_Case(text.c_str(), "off")) {
		return(false);
	}
	return(fallback);
}

std::string Strip_Surrounding_Quotes(char const * raw)
{
	if (raw == nullptr) {
		return {};
	}
	std::string out;
	for (char const * p = raw; *p != '\0'; ++p) {
		if (*p != '"') {
			out.push_back(*p);
		}
	}
	return(out);
}

bool Is_Safe_Relaunch_Prefix(std::string const & arg)
{
	return(Starts_With_Ignore_Case(arg, "-DATADIR=")
		|| Starts_With_Ignore_Case(arg, "-USERDIR=")
		|| Starts_With_Ignore_Case(arg, "-PROFILE=")
		|| Starts_With_Ignore_Case(arg, "-UPDATEURL=")
		|| Starts_With_Ignore_Case(arg, "--UPDATE-URL=")
		|| Starts_With_Ignore_Case(arg, "-UPDATEPUBKEY=")
		|| Starts_With_Ignore_Case(arg, "--UPDATE-PUBKEY=")
		|| Starts_With_Ignore_Case(arg, "-UPDATECHANNEL=")
		|| Starts_With_Ignore_Case(arg, "--UPDATE-CHANNEL=")
		|| Starts_With_Ignore_Case(arg, "-UPDATETARGET=")
		|| Starts_With_Ignore_Case(arg, "--UPDATE-TARGET="));
}

bool Is_Safe_Relaunch_Flag(std::string const & arg)
{
	return(Equal_Ignore_Case(arg.c_str(), "-WIN")
		|| Equal_Ignore_Case(arg.c_str(), "-MULTIINSTANCE")
		|| Equal_Ignore_Case(arg.c_str(), "--NO-UPDATE-CHECK")
		|| Equal_Ignore_Case(arg.c_str(), "-NOUPDATECHECK"));
}

bool Is_Safe_Relaunch_Value_Flag(std::string const & arg)
{
	return(Equal_Ignore_Case(arg.c_str(), "-UPDATEURL")
		|| Equal_Ignore_Case(arg.c_str(), "--UPDATE-URL")
		|| Equal_Ignore_Case(arg.c_str(), "-UPDATEPUBKEY")
		|| Equal_Ignore_Case(arg.c_str(), "--UPDATE-PUBKEY")
		|| Equal_Ignore_Case(arg.c_str(), "-UPDATECHANNEL")
		|| Equal_Ignore_Case(arg.c_str(), "--UPDATE-CHANNEL")
		|| Equal_Ignore_Case(arg.c_str(), "-UPDATETARGET")
		|| Equal_Ignore_Case(arg.c_str(), "--UPDATE-TARGET"));
}

} // namespace


std::string Trim_Ascii(char const * text)
{
	if (text == nullptr) {
		return {};
	}
	std::string s(text);
	size_t first = 0;
	while (first < s.size() && std::isspace(static_cast<unsigned char>(s[first])) != 0) {
		++first;
	}
	size_t last = s.size();
	while (last > first && std::isspace(static_cast<unsigned char>(s[last - 1])) != 0) {
		--last;
	}
	return(s.substr(first, last - first));
}


std::string Sanitize_Feed_Url(char const * raw)
{
	std::string out = Trim_Ascii(raw);
	out.erase(std::remove_if(out.begin(), out.end(), [](unsigned char ch) {
		return(ch < 0x20u || ch == 0x7Fu);
	}), out.end());
	if (out.size() > 2048) {
		out.resize(2048);
	}
	return(out);
}


std::string Sanitize_Channel(char const * raw)
{
	std::string out = Trim_Ascii(raw);
	std::transform(out.begin(), out.end(), out.begin(), [](unsigned char ch) {
		return(static_cast<char>(std::tolower(ch)));
	});
	if (out == "auto" || out.empty()) {
		return {};
	}
	if (out == "public" || out == "public-overlay" || out == "full" || out == "full-offline") {
		return(out);
	}
	return {};
}


std::string Sanitize_Release_Id(char const * raw)
{
	std::string const trimmed = Trim_Ascii(raw);
	std::string out;
	out.reserve(std::min<size_t>(trimmed.size(), 64));
	for (unsigned char ch : trimmed) {
		if (std::isalnum(ch) != 0 || ch == '.' || ch == '-' || ch == '_') {
			out.push_back(static_cast<char>(ch));
			if (out.size() >= 64) {
				break;
			}
		}
	}
	if (out.find("..") != std::string::npos) {
		return {};
	}
	return(out);
}


std::string Sanitize_Pubkey_Spec(char const * raw)
{
	// Accepts either "<64hex>" or "<key_id>:<64hex>".
	std::string const trimmed = Trim_Ascii(raw);
	if (trimmed.empty() || trimmed.size() > 160) {
		return {};
	}
	for (unsigned char ch : trimmed) {
		if (ch < 0x21u || ch > 0x7Eu) {
			return {};
		}
	}
	return(trimmed);
}


std::string Quote_Windows_Arg(std::string const & arg)
{
	if (arg.empty()) {
		return("\"\"");
	}
	bool needs_quotes = false;
	for (char ch : arg) {
		if (ch == ' ' || ch == '\t' || ch == '"') {
			needs_quotes = true;
			break;
		}
	}
	if (!needs_quotes) {
		return(arg);
	}
	std::string out;
	out.push_back('"');
	size_t backslashes = 0;
	for (char ch : arg) {
		if (ch == '\\') {
			++backslashes;
		} else if (ch == '"') {
			out.append(backslashes * 2 + 1, '\\');
			out.push_back('"');
			backslashes = 0;
		} else {
			if (backslashes > 0) {
				out.append(backslashes, '\\');
				backslashes = 0;
			}
			out.push_back(ch);
		}
	}
	if (backslashes > 0) {
		out.append(backslashes * 2, '\\');
	}
	out.push_back('"');
	return(out);
}


std::string Format_Byte_Size(uint64_t bytes)
{
	char buf[64] = {};
	if (bytes < 1024ull) {
		std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
	} else if (bytes < 1024ull * 1024ull) {
		double const kb = static_cast<double>(bytes) / 1024.0;
		std::snprintf(buf, sizeof(buf), "%.1f KB", kb);
	} else if (bytes < 1024ull * 1024ull * 1024ull) {
		double const mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
		std::snprintf(buf, sizeof(buf), "%.1f MB", mb);
	} else {
		double const gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
		std::snprintf(buf, sizeof(buf), "%.2f GB", gb);
	}
	return(std::string(buf));
}


std::string Format_Download_Summary(uint64_t download_bytes, uint64_t file_count)
{
	char buf[128] = {};
	std::string const size_text = Format_Byte_Size(download_bytes);
	std::snprintf(buf, sizeof(buf), "%s (%llu %s)",
		size_text.c_str(),
		static_cast<unsigned long long>(file_count),
		file_count == 1 ? "file" : "files");
	return(std::string(buf));
}


void State::Reset(void)
{
	*this = State{};
}


std::string State::Effective_Feed_Url(void) const
{
	if (!cli_feed_url.empty()) {
		return(cli_feed_url);
	}
	if (!user_feed_url.empty()) {
		return(user_feed_url);
	}
	if (!deployment_feed_url.empty()) {
		return(deployment_feed_url);
	}
	return(DEFAULT_FEED_URL);
}


bool State::Effective_Auto_Check(void) const
{
	if (cli_no_update_check) {
		return(false);
	}
	if (has_user_auto_check) {
		return(user_auto_check);
	}
	if (has_deployment_auto_check) {
		return(deployment_auto_check);
	}
	return(true);
}


std::string State::Effective_Channel(void) const
{
	if (!cli_channel.empty()) {
		return(cli_channel);
	}
	if (!user_channel.empty()) {
		return(user_channel);
	}
	if (!deployment_channel.empty()) {
		return(deployment_channel);
	}
	return {};
}


std::string State::Effective_Dismissed_Version(void) const
{
	if (!user_dismissed_version.empty()) {
		return(user_dismissed_version);
	}
	return(deployment_dismissed_version);
}


std::string State::Effective_Test_Pubkey_Hex(void) const
{
	return(cli_pubkey_hex);
}


std::string State::Effective_Target_Dir(void) const
{
	return(cli_target_dir);
}


std::string State::Build_Relaunch_Args_String(void) const
{
	std::string out;
	for (std::string const & arg : relaunch_args) {
		if (!out.empty()) {
			out.push_back(' ');
		}
		out += Quote_Windows_Arg(arg);
	}
	return(out);
}


bool State::Try_Parse_Cli_Arg(int & index, int argc, char const * const * argv)
{
	if (argv == nullptr || index < 0 || index >= argc || argv[index] == nullptr) {
		return(false);
	}

	std::string const cleaned = Strip_Surrounding_Quotes(argv[index]);
	auto consume_value = [&](char const * prefix_eq, char const * flag_exact, std::string & out_val) -> bool {
		if (Starts_With_Ignore_Case(cleaned, prefix_eq)) {
			out_val = cleaned.substr(std::strlen(prefix_eq));
			return(true);
		}
		if (Equal_Ignore_Case(cleaned.c_str(), flag_exact) && index + 1 < argc && argv[index + 1] != nullptr) {
			++index;
			out_val = Strip_Surrounding_Quotes(argv[index]);
			return(true);
		}
		return(false);
	};

	std::string val;
	if (consume_value("-UPDATEURL=", "-UPDATEURL", val)
		|| consume_value("--UPDATE-URL=", "--UPDATE-URL", val)) {
		cli_feed_url = Sanitize_Feed_Url(val.c_str());
		return(true);
	}

	if (consume_value("--UPDATE-PUBKEY=", "--UPDATE-PUBKEY", val)
		|| consume_value("-UPDATEPUBKEY=", "-UPDATEPUBKEY", val)) {
		cli_pubkey_hex = Sanitize_Pubkey_Spec(val.c_str());
		return(true);
	}

	if (consume_value("--UPDATE-CHANNEL=", "--UPDATE-CHANNEL", val)
		|| consume_value("-UPDATECHANNEL=", "-UPDATECHANNEL", val)) {
		cli_channel = Sanitize_Channel(val.c_str());
		return(true);
	}

	if (consume_value("--UPDATE-TARGET=", "--UPDATE-TARGET", val)
		|| consume_value("-UPDATETARGET=", "-UPDATETARGET", val)) {
		cli_target_dir = Trim_Ascii(val.c_str());
		return(true);
	}

	if (Equal_Ignore_Case(cleaned.c_str(), "--NO-UPDATE-CHECK")
		|| Equal_Ignore_Case(cleaned.c_str(), "-NOUPDATECHECK")) {
		cli_no_update_check = true;
		return(true);
	}

	return(false);
}


void State::Capture_Relaunch_Args(int argc, char const * const * argv)
{
	relaunch_args.clear();
	if (argv == nullptr || argc <= 1) {
		return;
	}
	for (int i = 1; i < argc; ++i) {
		if (argv[i] == nullptr) {
			continue;
		}
		std::string const cleaned = Strip_Surrounding_Quotes(argv[i]);
		if (Is_Safe_Relaunch_Prefix(cleaned) || Is_Safe_Relaunch_Flag(cleaned)) {
			relaunch_args.push_back(cleaned);
		} else if (Is_Safe_Relaunch_Value_Flag(cleaned) && i + 1 < argc && argv[i + 1] != nullptr) {
			relaunch_args.push_back(cleaned);
			relaunch_args.push_back(Strip_Surrounding_Quotes(argv[++i]));
		}
	}
}


void State::Apply_Deployment_Key(char const * key, char const * value)
{
	if (key == nullptr || value == nullptr) {
		return;
	}
	if (Equal_Ignore_Case(key, KEY_FEED_URL)) {
		deployment_feed_url = Sanitize_Feed_Url(value);
	} else if (Equal_Ignore_Case(key, KEY_AUTO_CHECK)) {
		has_deployment_auto_check = true;
		deployment_auto_check = Parse_Bool_Text(value, true);
	} else if (Equal_Ignore_Case(key, KEY_DISMISSED_VERSION)) {
		deployment_dismissed_version = Sanitize_Release_Id(value);
	} else if (Equal_Ignore_Case(key, KEY_CHANNEL)) {
		deployment_channel = Sanitize_Channel(value);
	}
}


void State::Apply_User_Key(char const * key, char const * value)
{
	if (key == nullptr || value == nullptr) {
		return;
	}
	if (Equal_Ignore_Case(key, KEY_FEED_URL)) {
		user_feed_url = Sanitize_Feed_Url(value);
	} else if (Equal_Ignore_Case(key, KEY_AUTO_CHECK)) {
		has_user_auto_check = true;
		user_auto_check = Parse_Bool_Text(value, true);
	} else if (Equal_Ignore_Case(key, KEY_DISMISSED_VERSION)) {
		user_dismissed_version = Sanitize_Release_Id(value);
	} else if (Equal_Ignore_Case(key, KEY_CHANNEL)) {
		user_channel = Sanitize_Channel(value);
	}
}


State & Global(void)
{
	return(GlobalState);
}

} // namespace UpdateConfig
