/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <charconv>
#include <cctype>
#include <string>
#include <string_view>

// Which theater a map asks for, read from the text of its file without loading it, and whether the files of a theater are all there.

namespace MapTheater
{
	inline bool Is_Same(std::string_view a, std::string_view b)
	{
		if (a.size() != b.size()) return(false);
		for (std::size_t i = 0; i < a.size(); i++) {
			if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return(false);
		}
		return(true);
	}


	inline std::string_view Trimmed(std::string_view text)
	{
		while (!text.empty() && std::isspace((unsigned char)text.front())) text.remove_prefix(1);
		while (!text.empty() && std::isspace((unsigned char)text.back())) text.remove_suffix(1);
		return(text);
	}


	/*
	 * The value of an entry in the text of an INI file, or an empty one. The last of several counts, as in the game's own reader.
	 */
	inline std::string_view Value_Of(std::string_view text, std::string_view section, std::string_view entry)
	{
		std::string_view found;
		bool is_here = false;
		while (!text.empty()) {
			std::size_t const end = text.find('\n');
			std::string_view line = text.substr(0, end);
			text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
			line = Trimmed(line.substr(0, line.find(';')));
			if (line.empty()) continue;
			if (line.front() == '[') {
				std::size_t const close = line.find(']');
				is_here = close != std::string_view::npos && Is_Same(Trimmed(line.substr(1, close - 1)), section);
				continue;
			}
			std::size_t const equals = is_here ? line.find('=') : std::string_view::npos;
			if (equals != std::string_view::npos && Is_Same(Trimmed(line.substr(0, equals)), entry)) {
				found = Trimmed(line.substr(equals + 1));
			}
		}
		return(found);
	}


	/*
	 * The biome in the text of a random map's settings, or -1.
	 */
	inline int Biome_Of(std::string_view text)
	{
		std::string_view const value = Value_Of(text, "RandomMap", "Biome");
		int biome = -1;
		std::from_chars(value.data(), value.data() + value.size(), biome);
		return(biome);
	}


	/*
	 * A theater's files: its control file and its three archives.
	 */
	template<class IsThere>
	bool Has_All_Files(std::string const & root, std::string const & iso_root, std::string const & suffix, IsThere && is_there)
	{
		return(is_there(root + ".INI") && is_there(root + ".MIX") && is_there(iso_root + ".MIX") && is_there(suffix + ".MIX"));
	}
}
