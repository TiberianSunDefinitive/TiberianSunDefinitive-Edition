/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

/*
 * Tour challenges: the one optional objective a tour territory's battle carries (WDTRULES.INI
 * Challenge=<Type>[,<number>]), judged once when the battle is decided and kept in the tour record
 * ([Tour] Challenges=). Every type is judged from figures a saved game carries (the player's house
 * counters, the scenario clock, veterancy), so a battle saved and loaded part way is judged the same.
 * Header-only and free of engine types, so tests/wdtchallenge builds it alone.
 */

enum WDTChallengeKind {
	WDT_CHALLENGE_NONE = -1,
	WDT_CHALLENGE_BLITZ,
	WDT_CHALLENGE_IRONWALL,
	WDT_CHALLENGE_FEWLOSSES,
	WDT_CHALLENGE_KILLCOUNT,
	WDT_CHALLENGE_EXCHANGE,
	WDT_CHALLENGE_GROUNDWAR,
	WDT_CHALLENGE_NODEFENCES,
	WDT_CHALLENGE_FRUGAL,
	WDT_CHALLENGE_TYCOON,
	WDT_CHALLENGE_ELITE,

	WDT_CHALLENGE_COUNT
};

struct WDTChallengeInfoType
{
	char const * Name;			// As Challenge= spells it.
	char const * Text;			// Upper case; %d is the number.
	char const * Singular;		// The text when the number is 1, or nullptr.
	bool Number;				// Does Challenge= give a number?
	bool NeedsBases;			// Met trivially or never without a base.
	bool NeedsAircraft;			// Means nothing where no aircraft can be built.
};

inline constexpr WDTChallengeInfoType WDT_CHALLENGE_INFO[WDT_CHALLENGE_COUNT] = {
	{"Blitz", "WIN WITHIN %d MINUTES", "WIN WITHIN 1 MINUTE", true, false, false},
	{"IronWall", "LOSE NO STRUCTURE", nullptr, false, true, false},
	{"FewLosses", "LOSE NO MORE THAN %d UNITS", "LOSE NO MORE THAN 1 UNIT", true, false, false},
	{"KillCount", "DESTROY %d ENEMY UNITS", "DESTROY 1 ENEMY UNIT", true, false, false},
	{"Exchange", "DESTROY %d ENEMY UNITS FOR EACH ONE LOST", "DESTROY 1 ENEMY UNIT FOR EACH ONE LOST", true, false, false},
	{"GroundWar", "BUILD NO AIRCRAFT", nullptr, false, true, true},
	{"NoDefences", "BUILD NO BASE DEFENCES", nullptr, false, true, false},
	{"Frugal", "BUILD NO MORE THAN %d STRUCTURES", "BUILD NO MORE THAN 1 STRUCTURE", true, true, false},
	{"Tycoon", "HARVEST %d CREDITS", "HARVEST 1 CREDIT", true, true, false},
	{"Elite", "END WITH %d ELITE UNITS", "END WITH 1 ELITE UNIT", true, false, false},
};

int const WDT_CHALLENGE_NUMBER_MAX = 1000000;

struct WDTChallengeType
{
	int Kind = WDT_CHALLENGE_NONE;
	int Number = 0;

	bool Valid(void) const {return(Kind > WDT_CHALLENGE_NONE && Kind < WDT_CHALLENGE_COUNT);}
};

// What the judge reads of a battle, all of it as the game ends.
struct WDTChallengeFactsType
{
	bool Won = false;
	int Seconds = 0;			// The scenario clock (the HUD's T+), paused time left out.
	int StructuresLost = 0;		// Destroyed by enemy action (HouseClass::BuildingsLost).
	int UnitsLost = 0;			// Infantry, vehicles and aircraft (HouseClass::UnitsLost).
	int UnitsKilled = 0;		// Enemy infantry, vehicles and aircraft destroyed.
	int AircraftBuilt = 0;
	int DefencesBuilt = 0;		// Structures of an IsBaseDefense type.
	int StructuresBuilt = 0;	// Walls, pavement and upgrades left out.
	int Harvested = 0;			// Credits.
	int EliteUnits = 0;			// The player's units alive at the end that are elite.
};


inline bool WDT_Challenge_Equal_Name(char const * a, size_t la, char const * b)
{
	size_t const lb = std::strlen(b);
	if (la != lb) {
		return(false);
	}
	for (size_t i = 0; i < la; i++) {
		char ca = a[i];
		char cb = b[i];
		if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
		if (ca != cb) {
			return(false);
		}
	}
	return(true);
}


// "Type" or "Type,number", the type in any case, spaces allowed around either part. A type that takes a
// number needs one (1 to WDT_CHALLENGE_NUMBER_MAX); one that takes none must have none. Anything else is no challenge.
inline WDTChallengeType WDT_Parse_Challenge(char const * text)
{
	WDTChallengeType none;
	if (text == nullptr) {
		return(none);
	}
	std::string value = text;
	size_t const comma = value.find(',');
	std::string name = value.substr(0, comma);
	std::string number = comma == std::string::npos ? std::string() : value.substr(comma + 1);
	auto trim = [](std::string & s) {
		size_t a = s.find_first_not_of(" \t\r\n");
		size_t b = s.find_last_not_of(" \t\r\n");
		s = a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
	};
	trim(name);
	trim(number);
	for (int kind = 0; kind < WDT_CHALLENGE_COUNT; kind++) {
		WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[kind];
		if (!WDT_Challenge_Equal_Name(name.c_str(), name.size(), info.Name)) {
			continue;
		}
		WDTChallengeType c;
		c.Kind = kind;
		if (!info.Number) {
			return(comma == std::string::npos ? c : none);
		}
		if (number.empty() || number.size() > 7 || number.find_first_not_of("0123456789") != std::string::npos) {
			return(none);
		}
		c.Number = std::atoi(number.c_str());
		return(c.Number >= 1 && c.Number <= WDT_CHALLENGE_NUMBER_MAX ? c : none);
	}
	return(none);
}


// As Challenge= writes it: "Blitz,18", "IronWall"; empty for none.
inline std::string WDT_Format_Challenge(WDTChallengeType const & c)
{
	if (!c.Valid()) {
		return(std::string());
	}
	WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[c.Kind];
	return(info.Number ? std::string(info.Name) + "," + std::to_string(c.Number) : std::string(info.Name));
}


// Can the territory's rules give the challenge a fair test? Without a base the types that need one are met
// by any win or by none; where no aircraft can be built, building none is no test.
inline bool WDT_Challenge_Fits(WDTChallengeType const & c, bool bases, bool aircraft)
{
	if (!c.Valid()) {
		return(false);
	}
	WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[c.Kind];
	return((!info.NeedsBases || bases) && (!info.NeedsAircraft || (bases && aircraft)));
}


// "WIN WITHIN 18 MINUTES"; empty for none.
inline std::string WDT_Challenge_Text(WDTChallengeType const & c)
{
	if (!c.Valid()) {
		return(std::string());
	}
	WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[c.Kind];
	if (!info.Number) {
		return(info.Text);
	}
	if (c.Number == 1 && info.Singular != nullptr) {
		return(info.Singular);
	}
	char text[96];
	std::snprintf(text, sizeof(text), info.Text, c.Number);
	return(text);
}


// "Win within 18 minutes": the text in sentence case, for message lines.
inline std::string WDT_Challenge_Sentence(WDTChallengeType const & c)
{
	std::string text = WDT_Challenge_Text(c);
	for (size_t i = 1; i < text.size(); i++) {
		if (text[i] >= 'A' && text[i] <= 'Z') text[i] = (char)(text[i] - 'A' + 'a');
	}
	return(text);
}


// Only a win meets a challenge.
inline bool WDT_Challenge_Met(WDTChallengeType const & c, WDTChallengeFactsType const & f)
{
	if (!c.Valid() || !f.Won) {
		return(false);
	}
	long long const n = c.Number;
	switch (c.Kind) {
		case WDT_CHALLENGE_BLITZ: return(f.Seconds > 0 && f.Seconds <= n * 60);
		case WDT_CHALLENGE_IRONWALL: return(f.StructuresLost == 0);
		case WDT_CHALLENGE_FEWLOSSES: return(f.UnitsLost <= n);
		case WDT_CHALLENGE_KILLCOUNT: return(f.UnitsKilled >= n);
		case WDT_CHALLENGE_EXCHANGE: return(f.UnitsKilled >= 1 && f.UnitsKilled >= n * f.UnitsLost);
		case WDT_CHALLENGE_GROUNDWAR: return(f.AircraftBuilt == 0);
		case WDT_CHALLENGE_NODEFENCES: return(f.DefencesBuilt == 0);
		case WDT_CHALLENGE_FRUGAL: return(f.StructuresBuilt <= n);
		case WDT_CHALLENGE_TYCOON: return(f.Harvested >= n);
		case WDT_CHALLENGE_ELITE: return(f.EliteUnits >= n);
		default: return(false);
	}
}


// The figure the challenge was judged on, for the score screen: "12:41", "3 LOST", "25 DESTROYED, 4 LOST".
inline std::string WDT_Challenge_Figure(WDTChallengeType const & c, WDTChallengeFactsType const & f)
{
	char text[64] = "";
	switch (c.Kind) {
		case WDT_CHALLENGE_BLITZ: std::snprintf(text, sizeof(text), "%d:%02d", std::max(f.Seconds, 0) / 60, std::max(f.Seconds, 0) % 60); break;
		case WDT_CHALLENGE_IRONWALL: std::snprintf(text, sizeof(text), "%d LOST", f.StructuresLost); break;
		case WDT_CHALLENGE_FEWLOSSES: std::snprintf(text, sizeof(text), "%d LOST", f.UnitsLost); break;
		case WDT_CHALLENGE_KILLCOUNT: std::snprintf(text, sizeof(text), "%d DESTROYED", f.UnitsKilled); break;
		case WDT_CHALLENGE_EXCHANGE: std::snprintf(text, sizeof(text), "%d DESTROYED, %d LOST", f.UnitsKilled, f.UnitsLost); break;
		case WDT_CHALLENGE_GROUNDWAR: std::snprintf(text, sizeof(text), "%d BUILT", f.AircraftBuilt); break;
		case WDT_CHALLENGE_NODEFENCES: std::snprintf(text, sizeof(text), "%d BUILT", f.DefencesBuilt); break;
		case WDT_CHALLENGE_FRUGAL: std::snprintf(text, sizeof(text), "%d BUILT", f.StructuresBuilt); break;
		case WDT_CHALLENGE_TYCOON: std::snprintf(text, sizeof(text), "%d HARVESTED", f.Harvested); break;
		case WDT_CHALLENGE_ELITE: std::snprintf(text, sizeof(text), "%d ELITE", f.EliteUnits); break;
		default: break;
	}
	return(text);
}


// The score screen's line for a judged challenge, in two parts: "Challenge met" or "Challenge missed", and
// "Win within 18 minutes (12:41)". False, leaving both parts alone, unless the game in play is a tour battle and
// its challenge was judged: what an earlier tour battle left behind says nothing of a skirmish or a replay.
inline bool WDT_Challenge_Score_Line(bool tour_battle, bool judged, WDTChallengeType const & c, WDTChallengeFactsType const & f,
	bool met, std::string & head, std::string & rest)
{
	if (!tour_battle || !judged || !c.Valid()) {
		return(false);
	}
	head = met ? "Challenge met" : "Challenge missed";
	rest = WDT_Challenge_Sentence(c);
	rest += f.Won ? " (" + WDT_Challenge_Figure(c, f) + ")" : std::string(" (battle lost)");
	return(true);
}


// The facts as the debug log writes them, and back: "won=1 seconds=761 slost=0 ulost=3 kills=25 air=0 def=0
// built=9 harvested=12000 elite=2". Parsing finds the keys anywhere in a line; it fails when one is missing.
inline std::string WDT_Format_Challenge_Facts(WDTChallengeFactsType const & f)
{
	char text[192];
	std::snprintf(text, sizeof(text), "won=%d seconds=%d slost=%d ulost=%d kills=%d air=%d def=%d built=%d harvested=%d elite=%d",
		f.Won ? 1 : 0, f.Seconds, f.StructuresLost, f.UnitsLost, f.UnitsKilled, f.AircraftBuilt, f.DefencesBuilt,
		f.StructuresBuilt, f.Harvested, f.EliteUnits);
	return(text);
}


inline bool WDT_Parse_Challenge_Facts(char const * line, WDTChallengeFactsType & f)
{
	if (line == nullptr) {
		return(false);
	}
	std::string const text = line;
	auto read = [&](char const * key, int & value) {
		std::string const want = std::string(key) + "=";
		size_t at = 0;
		while ((at = text.find(want, at)) != std::string::npos) {
			if (at == 0 || text[at - 1] == ' ' || text[at - 1] == '\t') {
				char const * start = text.c_str() + at + want.size();
				char * end = nullptr;
				long const v = std::strtol(start, &end, 10);
				if (end == start) return(false);
				value = (int)std::clamp(v, -2000000000L, 2000000000L);
				return(true);
			}
			at += want.size();
		}
		return(false);
	};
	WDTChallengeFactsType out;
	int won = 0;
	bool ok = read("won", won) && read("seconds", out.Seconds) && read("slost", out.StructuresLost)
		&& read("ulost", out.UnitsLost) && read("kills", out.UnitsKilled) && read("air", out.AircraftBuilt)
		&& read("def", out.DefencesBuilt) && read("built", out.StructuresBuilt) && read("harvested", out.Harvested)
		&& read("elite", out.EliteUnits);
	if (!ok) {
		return(false);
	}
	out.Won = won != 0;
	f = out;
	return(true);
}


// [Tour] Challenges=: the slots whose challenge was met this cycle, ascending, comma separated. Pieces that are
// not a slot below `slots` are left out; doubles are kept once.
inline std::vector<int> WDT_Parse_Challenge_List(char const * text, int slots)
{
	std::vector<int> list;
	if (text == nullptr) {
		return(list);
	}
	std::string const value = text;
	size_t at = 0;
	while (at <= value.size()) {
		size_t const end = std::min(value.find(',', at), value.size());
		std::string piece = value.substr(at, end - at);
		size_t a = piece.find_first_not_of(" \t");
		size_t b = piece.find_last_not_of(" \t\r\n");
		piece = a == std::string::npos ? std::string() : piece.substr(a, b - a + 1);
		if (!piece.empty() && piece.size() <= 4 && piece.find_first_not_of("0123456789") == std::string::npos) {
			int const slot = std::atoi(piece.c_str());
			if (slot < slots) list.push_back(slot);
		}
		if (end == value.size()) break;
		at = end + 1;
	}
	std::sort(list.begin(), list.end());
	list.erase(std::unique(list.begin(), list.end()), list.end());
	return(list);
}


inline std::string WDT_Format_Challenge_List(std::vector<int> const & list)
{
	std::string out;
	for (int slot : list) {
		if (!out.empty()) out += ",";
		out += std::to_string(slot);
	}
	return(out);
}


inline std::vector<int> WDT_Challenge_List_Add(std::vector<int> list, int slot)
{
	if (slot >= 0 && std::find(list.begin(), list.end(), slot) == list.end()) {
		list.push_back(slot);
		std::sort(list.begin(), list.end());
	}
	return(list);
}


inline bool WDT_Challenge_List_Has(std::vector<int> const & list, int slot)
{
	return(std::binary_search(list.begin(), list.end(), slot));
}
