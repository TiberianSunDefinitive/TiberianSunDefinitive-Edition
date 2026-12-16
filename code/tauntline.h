/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

// One entry of Taunts\TAUNTS.INI (taunt.h): "n=category,file,words" or "n=category,file,words|label|icon". The words
// may hold commas, so the optional tag follows the first '|' after the second comma: the short label and, after the
// second '|', the name of the icon (hudicon.h) that the taunt's slot in the arch shows. The tag is shown on this
// machine only and is not part of the table's fingerprint, so tables with and without tags match. Pure functions, no engine state.
namespace TauntLine
{
	int const WORDS_MAX = 96;			// The most characters of a taunt's words that are kept.
	int const TAG_PARTS = 2;
	int const TAG_PART_MAX = 16;		// The most characters of the label, and of the icon's name.


	// Plain printable text with the ends trimmed, cut to max characters; anything else becomes '?'.
	inline std::string Clean(std::string const & from, int max)
	{
		std::string out;
		for (size_t at = 0; at < from.size(); at++) {
			unsigned char const chr = (unsigned char)from[at];
			if (out.empty() && chr == ' ') {
				continue;
			}
			out += (chr >= ' ' && chr < 127) ? (char)chr : '?';
		}
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
		if (max >= 0 && out.size() > (size_t)max) {
			out.resize((size_t)max);
		}
		return(out);
	}


	// A raw tag as kept: at most TAG_PARTS parts of at most TAG_PART_MAX characters, cleaned, joined by '|'; empty ones
	// are dropped.
	inline std::string Clean_Tag(std::string const & raw)
	{
		std::string out;
		int parts = 0;
		size_t at = 0;
		while (at <= raw.size() && parts < TAG_PARTS) {
			size_t bar = raw.find('|', at);
			if (bar == std::string::npos) {
				bar = raw.size();
			}
			std::string const part = Clean(raw.substr(at, bar - at), TAG_PART_MAX);
			if (!part.empty()) {
				out += (parts > 0) ? "|" + part : part;
				parts++;
			}
			at = bar + 1;
		}
		return(out);
	}


	// Part 0 of a cleaned tag is the label, part 1 the icon's name (hudicon.h); empty when there is none.
	inline std::string Tag_Part(std::string const & tag, int part)
	{
		size_t const bar = tag.find('|');
		if (part == 0) {
			return(tag.substr(0, bar));
		}
		return((part == 1 && bar != std::string::npos) ? tag.substr(bar + 1) : std::string());
	}


	// Splits the value of an entry (what follows "n="). Returns false for a line that is not an entry (fewer than two
	// commas, such as Count=). Category and file are kept as written; words and tag are cleaned separately, so a tag
	// never shortens the words.
	inline bool Split_Entry(std::string const & value, std::string & category, std::string & file, std::string & words, std::string & tag)
	{
		size_t const c1 = value.find(',');
		size_t const c2 = (c1 == std::string::npos) ? c1 : value.find(',', c1 + 1);
		if (c2 == std::string::npos) {
			return(false);
		}
		category = value.substr(0, c1);
		file = value.substr(c1 + 1, c2 - c1 - 1);
		std::string const rest = value.substr(c2 + 1);
		size_t const bar = rest.find('|');
		words = Clean(rest.substr(0, bar), WORDS_MAX);
		tag = (bar == std::string::npos) ? std::string() : Clean_Tag(rest.substr(bar + 1));
		return(true);
	}


	// The text of one entry that the table's fingerprint hashes; the tag is left out.
	inline std::string Fingerprint_Key(char const * side, std::string const & category, std::string const & file, std::string const & words)
	{
		return(std::string(side) + "|" + category + "|" + file + "|" + words + "\n");
	}
}
