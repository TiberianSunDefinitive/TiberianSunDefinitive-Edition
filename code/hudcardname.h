/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The title of a cameo: the name in capitals, at the one letter size of its layout. A name without the room gives way to a
// short name, never to smaller letters. The table knows the English names of the game's own rules; a type that a map, a mod
// or a translation names otherwise is shortened by the abbreviations below it and only then cut. Whether a title fits is
// asked of the caller, so nothing here needs a canvas.

#pragma once

#include <windows.h>

#include <string>
#include <string_view>

namespace HudCardName {

// Short stands in where Name has no room, Shorter where Short has none either. Both sides have the names marked ALWAYS, and
// one of the two does not fit with its side in front, so neither shows it.
enum UseType {
	ROOM,
	ALWAYS
};

struct ShortNameType {
	std::string_view Name;
	std::string_view Short;
	std::string_view Shorter = {};
	UseType Use = ROOM;
};

inline constexpr ShortNameType SHORT_NAMES[] = {
	// Structures.
	{"GDI POWER PLANT", "POWER PLANT", {}, ALWAYS},
	{"NOD POWER PLANT", "POWER PLANT", {}, ALWAYS},
	{"GDI WAR FACTORY", "WAR FACTORY", {}, ALWAYS},
	{"NOD WAR FACTORY", "WAR FACTORY", {}, ALWAYS},
	{"GDI TECH CENTER", "TECH CENTER", {}, ALWAYS},
	{"NOD TECH CENTER", "TECH CENTER", {}, ALWAYS},
	{"GDI HELIPORT", "HELIPORT", {}, ALWAYS},
	{"NOD HELIPORT", "HELIPORT", {}, ALWAYS},
	{"NOD RADAR", "RADAR", {}, ALWAYS},
	{"ADVANCED POWER PLANT", "ADV POWER PLANT", "ADV POWER"},
	{"CIVILIAN HELIPAD", "CIV HELIPAD"},
	{"POWER TURBINE", "TURBINE"},
	{"TIBERIUM REFINERY", "TIB REFINERY", "REFINERY"},
	{"TIBERIUM SILO", "TIB SILO"},
	{"TIBERIUM WASTE FACILITY", "WASTE FACILITY", "WASTE PLANT"},
	{"GDI UPGRADE CENTER", "UPGRADE CENTER", "UPGRADE CTR"},
	{"THREAT RATING NODE", "THREAT NODE"},
	{"SEEKER CONTROL", "SEEKER CTRL"},
	{"ION CANNON UPLINK", "ION UPLINK"},
	{"COMPONENT TOWER", "COMP TOWER"},
	{"VULCAN CANNON", "VULCAN"},
	{"CONCRETE WALL", "WALL"},
	{"FIRE STORM GENERATOR", "FIRESTORM GEN", "FIRESTORM"},
	{"FIRESTORM WALL SECTION", "FIRESTORM WALL", "FS WALL"},
	{"LASER FENCE POST", "LASER FENCE"},
	{"OBELISK OF LIGHT", "OBELISK"},
	{"STEALTH GENERATOR", "STEALTH GEN"},

	// Vehicles and aircraft.
	{"MOBILE CONSTRUCTION VEHICLE", "MCV"},
	{"MOBILE SENSOR ARRAY", "SENSOR ARRAY"},
	{"MOBILE REPAIR VEHICLE", "REPAIR VEHICLE", "REPAIR VEH"},
	{"MOBILE STEALTH GENERATOR", "MOBILE STEALTH", "MOB STEALTH"},
	{"MOBILE WAR FACTORY", "MOBILE FACTORY", "MOB FACTORY"},
	{"MOBILE EM-PULSE", "MOBILE EMP"},
	{"MOBILE EM-PULSE (CHARGED)", "MOBILE EMP"},
	{"MOBILE RADAR JAMMER", "RADAR JAMMER"},
	{"AMPHIBIOUS APC", "AMPHIB APC"},
	{"SUBTERRANEAN APC", "SUB APC"},
	{"CYBORG REAPER", "REAPER"},
	{"JUGGERNAUT", "JUGG"},
	{"MISSILE LAUNCHER", "LAUNCHER"},
	{"RECREATIONAL VEHICLE", "RV"},
	{"GDI HUNTER-SEEKER", "HUNTER-SEEKER", "SEEKER"},
	{"NOD HUNTER-SEEKER", "HUNTER-SEEKER", "SEEKER"},
	{"FIELD ARTILLERY", "FIELD ARTY"},
	{"M923 SUPPLY TRUCK", "SUPPLY TRUCK"},
	{"M548 MINELAYER", "MINELAYER"},
	{"AH-64D LONGBOW", "LONGBOW"},
	{"CH-47D CHINOOK", "CHINOOK"},
	{"ORCA HARVESTER", "ORCA HARV"},
	{"DREDGE AMALGAM", "DREDGE"},

	// Soldiers.
	{"LIGHT INFANTRY", "LIGHT INF"},
	{"ROCKET INFANTRY", "ROCKET INF"},
	{"JUMPJET INFANTRY", "JUMPJET INF", "JUMPJET"},
	{"CYBORG COMMANDO", "CYB COMMANDO", "COMMANDO"},
	{"CHAMELEON SPY", "SPY"},
	{"CHEM SPRAY INFANTRY", "CHEM SPRAY INF", "CHEM SPRAY"},
	{"MUTANT HIJACKER", "HIJACKER"},
	{"MUTANT SERGEANT", "MUTANT SGT"},
	{"HUEY THE INFECTED CYBORG", "HUEY"},
	{"FORGOTTEN MEDIC", "MUTANT MEDIC"},

	// Powers.
	{"FIRESTORM DEFENSE", "FIRESTORM"},
	{"HUNTER SEEKER", "SEEKER"},
	{"CHEMICAL MISSILE", "CHEM MISSILE"},
	{"ORBITAL MECH DROP", "MECH DROP"},
	{"ELITE ORBITAL CAPSULE", "ELITE CAPSULE"},
};

struct WordType {
	std::string_view Word;
	std::string_view Short;
};

// For names outside the table, in the order in which they are tried.
inline constexpr WordType SHORT_WORDS[] = {
	{"ADVANCED", "ADV"},
	{"TIBERIUM", "TIB"},
	{"GENERATOR", "GEN"},
	{"MOBILE", "MOB"},
	{"SUBTERRANEAN", "SUB"},
	{"AMPHIBIOUS", "AMPHIB"},
	{"CONSTRUCTION", "CONST"},
	{"EXPERIMENTAL", "EXP"},
	{"DEPLOYED", "DEP"},
	{"INFANTRY", "INF"},
	{"VEHICLE", "VEH"},
	{"ARTILLERY", "ARTY"},
	{"TRANSPORT", "TRANS"},
	{"CHEMICAL", "CHEM"},
	{"COMPONENT", "COMP"},
	{"DEFENSE", "DEF"},
	{"DEFENCE", "DEF"},
	{"CONTROL", "CTRL"},
	{"CENTER", "CTR"},
	{"CENTRE", "CTR"},
};


// In UTF-8, which the canvas draws. A name in a file is UTF-8 or in the machine's code page.
inline std::string Upper(char const * text)
{
	if (text == nullptr || *text == '\0') {
		return("");
	}
	UINT page = CP_UTF8;
	int length = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
	if (length <= 0) {
		page = CP_ACP;
		length = MultiByteToWideChar(page, 0, text, -1, nullptr, 0);
	}
	if (length <= 1) {
		return("");
	}
	std::wstring wide((size_t)length, L'\0');
	MultiByteToWideChar(page, 0, text, -1, wide.data(), length);
	std::wstring upper((size_t)length, L'\0');
	if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, wide.c_str(), length, upper.data(), length, nullptr, nullptr, 0) != length) {
		upper = wide;
	}
	int const size = WideCharToMultiByte(CP_UTF8, 0, upper.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string out((size_t)size, '\0');
	WideCharToMultiByte(CP_UTF8, 0, upper.c_str(), -1, out.data(), size, nullptr, nullptr);
	out.resize((size_t)size - 1);
	return(out);
}


// For the bitmap fonts, which hold the machine's code page.
inline std::string To_Code_Page(std::string const & text)
{
	int const length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
	if (length <= 1) {
		return("");
	}
	std::wstring wide((size_t)length, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), length);
	int const size = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string out((size_t)size, '\0');
	WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, out.data(), size, nullptr, nullptr);
	out.resize((size_t)size - 1);
	return(out);
}


// The old sidebar has a small bitmap font and two lines: does a text fit there, broken at a space or a hyphen?
template<typename Fits>
bool Fits_Two_Lines(std::string const & text, Fits fits)
{
	if (fits(text)) {
		return(true);
	}
	for (size_t at = 1; at + 1 < text.size(); at++) {
		if (text[at] == ' ' && fits(text.substr(0, at)) && fits(text.substr(at + 1))) return(true);
		if (text[at] == '-' && fits(text.substr(0, at + 1)) && fits(text.substr(at + 1))) return(true);
	}
	return(false);
}


inline std::string Replace_Word(std::string const & text, WordType const & word)
{
	for (size_t at = text.find(word.Word); at != std::string::npos; at = text.find(word.Word, at + 1)) {
		size_t const end = at + word.Word.size();
		if ((at == 0 || text[at - 1] == ' ') && (end == text.size() || text[end] == ' ')) {
			return(text.substr(0, at) + std::string(word.Short) + text.substr(end));
		}
	}
	return(text);
}


// The last resort: as much as fits with dots behind it, ending at a word where that keeps most of it.
template<typename Fits>
std::string Cut(std::string const & text, Fits fits)
{
	size_t keep = text.size();
	while (keep > 0) {
		do {
			keep--;
		} while (keep > 0 && ((unsigned char)text[keep] & 0xC0) == 0x80);
		std::string shown = text.substr(0, keep);
		if (!fits((shown + "...").c_str())) {
			continue;
		}
		size_t const space = (text[keep] == ' ') ? keep : shown.rfind(' ');
		if (space != std::string::npos && space * 4 >= keep * 3) {
			shown.resize(space);
		}
		while (!shown.empty() && (shown.back() == ' ' || shown.back() == '-' || shown.back() == ',')) {
			shown.pop_back();
		}
		return(shown.empty() ? shown : shown + "...");
	}
	return("");
}


/// <summary>
/// Gives the title that stands under a cameo.
/// </summary>
/// <param name="name">The type's name as the rules give it.</param>
/// <param name="fits">Called with a title; returns whether the layout has the room for it.</param>
template<typename Fits>
std::string Title(char const * name, Fits fits)
{
	std::string text = Upper(name);
	for (ShortNameType const & entry : SHORT_NAMES) {
		if (text != entry.Name) continue;
		if (entry.Use == ALWAYS) {
			text = entry.Short;
		} else if (!fits(text.c_str())) {
			text = entry.Short;
			if (!entry.Shorter.empty() && !fits(text.c_str())) text = entry.Shorter;
		}
		break;
	}
	if (fits(text.c_str())) {
		return(text);
	}
	for (WordType const & word : SHORT_WORDS) {
		std::string const shorter = Replace_Word(text, word);
		if (shorter == text) continue;
		text = shorter;
		if (fits(text.c_str())) return(text);
	}
	return(Cut(text, fits));
}

}
