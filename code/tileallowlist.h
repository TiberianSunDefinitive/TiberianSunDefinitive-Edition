/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <string>
#include <string_view>

namespace TileAllowlist {

inline bool Is_Ascii_Space(char c)
{
	return(std::isspace(static_cast<unsigned char>(c)) != 0);
}

inline std::string_view Trim(std::string_view view)
{
	while (!view.empty() && Is_Ascii_Space(view.front())) {
		view.remove_prefix(1);
	}
	while (!view.empty() && Is_Ascii_Space(view.back())) {
		view.remove_suffix(1);
	}
	return(view);
}

inline bool Equals_Case_Insensitive(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t i = 0; i < a.size(); i++) {
		unsigned char const ca = static_cast<unsigned char>(a[i]);
		unsigned char const cb = static_cast<unsigned char>(b[i]);
		if (std::tolower(ca) != std::tolower(cb)) {
			return(false);
		}
	}
	return(true);
}

// Splits on commas, trims ASCII whitespace, drops empty entries, and rejoins with commas.
inline std::string Normalize_List(std::string_view raw)
{
	std::string out;
	size_t pos = 0;
	while (pos <= raw.size()) {
		size_t const comma = raw.find(',', pos);
		std::string_view const part = (comma == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos);
		std::string_view const trimmed = Trim(part);
		if (!trimmed.empty()) {
			if (!out.empty()) {
				out.push_back(',');
			}
			out.append(trimmed);
		}
		if (comma == std::string_view::npos) {
			break;
		}
		pos = comma + 1;
	}
	return(out);
}

inline bool Has_Entries(std::string_view raw)
{
	for (char c : raw) {
		if (c != ',' && !Is_Ascii_Space(c)) {
			return(true);
		}
	}
	return(false);
}

// Empty list allows everything. Non-empty list requires a non-empty case-insensitive exact token match.
inline bool Allows_Name(std::string_view raw, std::string_view candidate)
{
	if (!Has_Entries(raw)) {
		return(true);
	}
	std::string_view const target = Trim(candidate);
	if (target.empty()) {
		return(false);
	}
	size_t pos = 0;
	while (pos <= raw.size()) {
		size_t const comma = raw.find(',', pos);
		std::string_view const part = (comma == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos);
		std::string_view const token = Trim(part);
		if (!token.empty() && Equals_Case_Insensitive(token, target)) {
			return(true);
		}
		if (comma == std::string_view::npos) {
			break;
		}
		pos = comma + 1;
	}
	return(false);
}

constexpr int Fallback_Tile_Index(int ittype, int tile_count, int fallback_first)
{
	if (ittype >= fallback_first && ittype < tile_count) {
		return(ittype);
	}
	if (fallback_first >= 0 && fallback_first < tile_count) {
		return(fallback_first);
	}
	return(-1);
}

}
