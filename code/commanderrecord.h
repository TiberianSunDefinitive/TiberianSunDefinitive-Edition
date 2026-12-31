/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "commander.h"
#include "epicpipe.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace Commander {

struct Record
{
	std::map<std::string, int> Ranks;
	std::set<std::string> Medals;
	// Played, won, units killed, wins as GDI and wins as Nod. All five EOS stats use MAX.
	std::array<int, 5> Totals{};

	bool operator == (Record const &) const = default;
	Summary Describe(void) const;
	void Merge(Record const & other);
	bool Valid(void) const;
};

bool Stock_Medal(std::string_view id);
int Mission_Campaign(std::string_view map);
std::string Encode(Record const & record, std::string_view token);
std::optional<Record> Decode(std::string_view wire, std::string_view token);
// The token a record from the cloud was written with, or empty.
std::string Record_Token(std::string_view wire);

struct Services
{
	std::string Directory;
	std::string Name;
	std::function<bool()> Active;
	std::function<bool(Record &)> Capture;
	std::function<bool(Record const &)> Restore;
	std::function<std::unique_ptr<P2P::ProfilePipeInterface>(bool sign_in)> Open;
	std::function<std::uint64_t()> Now;
	std::string SavesDirectory;
	std::function<std::string(std::string const &)> Title;	// The name the player gave a save file.
	std::function<void(bool)> Account;		// Told at each sign-in whether it was with an Epic account.
};

}
