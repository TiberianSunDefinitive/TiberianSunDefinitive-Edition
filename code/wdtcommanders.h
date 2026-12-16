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
#include <vector>

/*
 * Who sits the computer seats of a tour battle: the territory's named commanders (WDTRULES.INI CommanderGDI= and
 * CommanderNod=) and its playing style (Style=). Header-only and free of engine types, so tests/wdtcommanders
 * builds it alone. Every choice is fixed by the territory: no random number is drawn.
 */

int const WDT_STYLE_COUNT = 6;				// AIP_COUNT (aipersonality.h)
int const WDT_STYLE_NONE = -1;				// AIP_DEFAULT: the session's setting
int const WDT_COMMANDER_GENERIC = -2;		// AIProfile::CMD_CHOICE_GENERIC
int const WDT_SEATS_MAX = 3;

// In AIPersonalityIndex order, spelled as AIPersonality::Name gives them.
inline char const * const WDT_STYLE_NAMES[WDT_STYLE_COUNT] = {"Balanced", "Rusher", "Turtle", "Guerrilla", "Steamroller", "Urbanist"};


// Equal ignoring case and spaces at either end of either name.
inline bool WDT_Same_Name(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return(false);
	}
	auto trim = [](char const * s, size_t & len) {
		while (*s == ' ' || *s == '\t') s++;
		len = 0;
		while (s[len] != '\0') len++;
		while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) len--;
		return(s);
	};
	size_t la = 0;
	size_t lb = 0;
	a = trim(a, la);
	b = trim(b, lb);
	if (la == 0 || la != lb) {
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


// The AIPersonalityIndex a Style= value names, or WDT_STYLE_NONE.
inline int WDT_Style_Index(char const * name)
{
	for (int i = 0; i < WDT_STYLE_COUNT; i++) {
		if (WDT_Same_Name(name, WDT_STYLE_NAMES[i])) {
			return(i);
		}
	}
	return(WDT_STYLE_NONE);
}


inline char const * WDT_Style_Name(int index)
{
	return(index >= 0 && index < WDT_STYLE_COUNT ? WDT_STYLE_NAMES[index] : "");
}


// Where `name` stands in a side's roster, or -1.
inline int WDT_Roster_Index(std::vector<std::string> const & roster, char const * name)
{
	for (size_t i = 0; i < roster.size(); i++) {
		if (WDT_Same_Name(roster[i].c_str(), name)) {
			return((int)i);
		}
	}
	return(-1);
}


// The territory's commander on one side: the one it names, else (a renamed roster, a rule file without the key) the
// roster entry its tour slot picks, so every territory still has its own fixed commander.
inline int WDT_Territory_Commander(std::vector<std::string> const & roster, char const * name, int slot)
{
	if (roster.empty()) {
		return(WDT_COMMANDER_GENERIC);
	}
	int const named = WDT_Roster_Index(roster, name);
	if (named >= 0) {
		return(named);
	}
	int const size = (int)roster.size();
	return(((slot % size) + size) % size);
}


struct WDTSeatPlanType
{
	int Count = 0;								// Computer seats: 1, or 3 for two against two.
	bool Ally[WDT_SEATS_MAX] = {};
	int Choice[WDT_SEATS_MAX] = {WDT_COMMANDER_GENERIC, WDT_COMMANDER_GENERIC, WDT_COMMANDER_GENERIC};	// Roster index on the seat's side.
	int Style[WDT_SEATS_MAX] = {WDT_STYLE_NONE, WDT_STYLE_NONE, WDT_STYLE_NONE};
};


/// Seats a tour battle's computers in WDT_Seat_Bots order: one enemy, or for two against two the ally and then two
/// enemies. The first enemy is the territory's commander of the enemy side, the second the next one in that roster,
/// the ally the territory's commander of the player's side; so the three are different commanders. The enemies play
/// the territory's style (WDT_STYLE_NONE leaves the session's), the ally the session's.
inline WDTSeatPlanType WDT_Plan_Seats(bool paired, std::vector<std::string> const & enemy_roster, char const * enemy_name,
	std::vector<std::string> const & ally_roster, char const * ally_name, int slot, int style)
{
	WDTSeatPlanType plan;
	if (style < 0 || style >= WDT_STYLE_COUNT) {
		style = WDT_STYLE_NONE;
	}
	int const first = WDT_Territory_Commander(enemy_roster, enemy_name, slot);
	if (!paired) {
		plan.Count = 1;
		plan.Choice[0] = first;
		plan.Style[0] = style;
		return(plan);
	}
	plan.Count = 3;
	plan.Ally[0] = true;
	plan.Choice[0] = WDT_Territory_Commander(ally_roster, ally_name, slot);
	plan.Choice[1] = first;
	plan.Choice[2] = (first >= 0 && enemy_roster.size() >= 2) ? (first + 1) % (int)enemy_roster.size() : WDT_COMMANDER_GENERIC;
	plan.Style[1] = style;
	plan.Style[2] = style;
	return(plan);
}


// The enemy commanders of a plan by name, "A" or "A and B"; empty when every enemy seat is generic.
inline std::string WDT_Opponent_Names(WDTSeatPlanType const & plan, std::vector<std::string> const & enemy_roster)
{
	std::string text;
	for (int i = 0; i < plan.Count && i < WDT_SEATS_MAX; i++) {
		int const c = plan.Choice[i];
		if (plan.Ally[i] || c < 0 || c >= (int)enemy_roster.size()) {
			continue;
		}
		if (!text.empty()) {
			text += " and ";
		}
		text += enemy_roster[(size_t)c];
	}
	return(text);
}
