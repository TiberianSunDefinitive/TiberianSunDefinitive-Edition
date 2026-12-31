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
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class CCINIClass;

// The list of random maps a bench run builds one after another, without a match (rmgbench.cpp):
//
//	[Bench] RandomMap0..63=<theater>:<width>:<height>:<players>:<seed>[:<setting>=<value>,...]
//
// The settings have the names of the files of saved map settings. What is not given is a middling value. With
// RandomMapThenPlay=yes the match of the launch follows.

namespace RMGBench
{
	constexpr int MOST = 64;

	inline char const * const THEATERS[] = {"Tundra", "Taiga", "Temperate", "Desert", "Mutated", "PacificNW", "Tokyo", "Badlands"};
	constexpr int THEATER_COUNT = 8;

	struct Entry
	{
		int Theater = -1;		// a BiomeType
		int Width = 0;
		int Height = 0;
		int Players = 2;
		int Seed = 0;
		std::vector<std::pair<std::string, int>> Settings;
	};

	inline bool Is_Same(std::string_view a, std::string_view b)
	{
		if (a.size() != b.size()) return(false);
		for (size_t i = 0; i < a.size(); i++) {
			if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return(false);
		}
		return(true);
	}

	inline std::string Trimmed(std::string_view text)
	{
		while (!text.empty() && std::isspace((unsigned char)text.front())) text.remove_prefix(1);
		while (!text.empty() && std::isspace((unsigned char)text.back())) text.remove_suffix(1);
		return(std::string(text));
	}

	// A whole number, or yes and no for one and zero.
	inline bool Read_Number(std::string const & text, int & value)
	{
		if (Is_Same(text, "yes") || Is_Same(text, "true")) {
			value = 1;
			return(true);
		}
		if (Is_Same(text, "no") || Is_Same(text, "false")) {
			value = 0;
			return(true);
		}
		if (text.empty()) return(false);
		char * end = nullptr;
		long const number = std::strtol(text.c_str(), &end, 10);
		if (*end != '\0' || number < -1000000 || number > 1000000) return(false);
		value = (int)number;
		return(true);
	}

	inline std::vector<std::string> Split(std::string_view text, char mark, int most = 1000)
	{
		std::vector<std::string> parts;
		while ((int)parts.size() + 1 < most) {
			size_t const at = text.find(mark);
			if (at == std::string_view::npos) break;
			parts.push_back(Trimmed(text.substr(0, at)));
			text.remove_prefix(at + 1);
		}
		parts.push_back(Trimmed(text));
		return(parts);
	}

	// Reads one entry. A fault says what cannot be read; an entry with one is not built.
	inline bool Read_Entry(std::string_view text, Entry & entry, std::string & fault)
	{
		entry = Entry();
		std::vector<std::string> const parts = Split(text, ':', 6);
		if (parts.size() < 5) {
			fault = "needs theater:width:height:players:seed";
			return(false);
		}
		for (int i = 0; i < THEATER_COUNT; i++) {
			if (Is_Same(parts[0], THEATERS[i])) entry.Theater = i;
		}
		if (entry.Theater < 0 && (!Read_Number(parts[0], entry.Theater) || entry.Theater < 0 || entry.Theater >= THEATER_COUNT)) {
			fault = "unknown theater " + parts[0];
			return(false);
		}
		int * const numbers[] = {&entry.Width, &entry.Height, &entry.Players, &entry.Seed};
		for (int i = 0; i < 4; i++) {
			if (!Read_Number(parts[i + 1], *numbers[i])) {
				fault = "not a number: " + parts[i + 1];
				return(false);
			}
		}
		if (parts.size() > 5 && !parts[5].empty()) {
			for (std::string const & setting : Split(parts[5], ',')) {
				std::vector<std::string> const pair = Split(setting, '=');
				int value = 0;
				if (pair.size() != 2 || pair[0].empty() || !Read_Number(pair[1], value)) {
					fault = "not a setting: " + setting;
					return(false);
				}
				entry.Settings.emplace_back(pair[0], value);
			}
		}
		return(true);
	}

	// Builds the maps of the list. Returns whether the launch ends with it, without a match.
	bool Run(CCINIClass const & ini);
}
