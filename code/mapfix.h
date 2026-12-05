/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Corrections to authoring errors in the stock campaign maps. Each entry replaces one line of a
// map's INI as it is read, and only while that line still holds the stock text, so an edited or
// modded map is left alone.

#pragma once

#include <cctype>
#include <cstring>

namespace MapFix {

struct EntryType
{
	char const * Map;			// The map file, "FSNOD09.MAP".
	char const * Section;
	char const * Key;
	char const * Stock;			// The line as the stock map has it.
	char const * Fixed;
};

inline constexpr EntryType Entries[] = {
	// Nod 09 "Core of the Problem", trigger "Make enemy 3" (house Cabal, time 900): its action is
	// "make ally" with Nod (37) where its three siblings for Cabal2, Cabal3 and Cabal_Air, and the
	// GDI twin of the map, make the house an enemy (38). It turned CABAL's cyborgs into Nod's allies.
	{"FSNOD09.MAP", "Actions", "0B0487C0", "1,37,0,1,0,0,0,0,A", "1,38,0,1,0,0,0,0,A"},
};

// Does the scenario file named (a bare name or a path, any case) name the entry's map?
inline bool Map_Matches(char const * entry_map, char const * scenario_name)
{
	if (entry_map == nullptr || scenario_name == nullptr) {
		return(false);
	}

	char const * name = scenario_name;
	for (char const * at = scenario_name; *at != '\0'; at++) {
		if (*at == '\\' || *at == '/' || *at == ':') {
			name = at + 1;
		}
	}

	size_t index = 0;
	for (; entry_map[index] != '\0' && name[index] != '\0'; index++) {
		if (std::toupper((unsigned char)entry_map[index]) != std::toupper((unsigned char)name[index])) {
			return(false);
		}
	}
	return(entry_map[index] == '\0' && name[index] == '\0');
}

// Should the line read from the map be replaced? Only the exact stock text is.
inline bool Applies(EntryType const & entry, char const * scenario_name, char const * section, char const * key, char const * value)
{
	return(Map_Matches(entry.Map, scenario_name)
		&& section != nullptr && _stricmp(entry.Section, section) == 0
		&& key != nullptr && _stricmp(entry.Key, key) == 0
		&& value != nullptr && std::strcmp(entry.Stock, value) == 0);
}

}
