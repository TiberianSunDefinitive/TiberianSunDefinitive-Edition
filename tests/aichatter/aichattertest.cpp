/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aichatter.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>

namespace
{
	int Failures = 0;

	void Check(bool ok, char const * msg)
	{
		if (!ok) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			Failures++;
		}
	}

	void Test_Bank_Coverage_And_Length(void)
	{
		size_t count = 0;
		AIChatter::Line const * bank = AIChatter::Bank(count);
		Check(bank != nullptr && count >= 100, "bank has >= 100 distinct lines");

		std::set<int> ids;
		std::set<std::string> texts;
		bool seen_ev_gdi[AIChatter::EV_COUNT] = {};
		bool seen_ev_nod[AIChatter::EV_COUNT] = {};

		for (size_t i = 0; i < count; i++) {
			AIChatter::Line const & line = bank[i];
			Check(ids.insert(line.Id).second, "line IDs are unique");
			Check(line.Text != nullptr && line.Text[0] != '\0', "line text non-empty");
			Check(std::strlen(line.Text) <= (size_t)AIChatter::MAX_LINE_CHARS, "line fits MAX_LINE_CHARS");
			Check(texts.insert(line.Text).second, "line text is unique");
			if (line.Ev >= 0 && line.Ev < AIChatter::EV_COUNT) {
				if ((line.SideMask & AIChatter::SIDE_GDI) != 0) seen_ev_gdi[line.Ev] = true;
				if ((line.SideMask & AIChatter::SIDE_NOD) != 0) seen_ev_nod[line.Ev] = true;
			}
		}

		for (int ev = 0; ev < AIChatter::EV_COUNT; ev++) {
			Check(seen_ev_gdi[ev], "GDI has lines for every event");
			Check(seen_ev_nod[ev], "Nod has lines for every event");
		}
	}

	void Test_Cooldowns_GlobalGap_And_Cap(void)
	{
		AIChatter::MatchState state;
		AIChatter::Values val;
		val.Enabled = true;
		val.CooldownFrames = 2700;
		val.GlobalGap = 900;
		val.MaxPerHouse = 3;

		char const * l1 = AIChatter::Pick_Line(state, val, 100, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_OPENING);
		Check(l1 != nullptr, "first line allowed at frame 100");

		// Global gap blocks house 2 at frame 500 (< 100 + 900).
		char const * blocked_global = AIChatter::Pick_Line(state, val, 500, 2, AIChatter::SIDE_NOD, AIChatter::STYLE_RUSHER, AIChatter::EV_OPENING);
		Check(blocked_global == nullptr, "global gap blocks second house within 900 frames");

		// House 2 allowed at frame 1000 (>= 100 + 900).
		char const * l2 = AIChatter::Pick_Line(state, val, 1000, 2, AIChatter::SIDE_NOD, AIChatter::STYLE_RUSHER, AIChatter::EV_OPENING);
		Check(l2 != nullptr, "second house allowed after global gap");

		// Per-house cooldown blocks house 1 at frame 2000 (< 100 + 2700).
		char const * blocked_house = AIChatter::Pick_Line(state, val, 2000, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_BASE_FOUND);
		Check(blocked_house == nullptr, "per-house cooldown blocks within 2700 frames");

		// House 1 allowed at frame 2800 (>= 100 + 2700).
		char const * l3 = AIChatter::Pick_Line(state, val, 2800, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_BASE_FOUND);
		Check(l3 != nullptr, "house 1 allowed after cooldown");

		// 3rd line for house 1 at frame 6000 succeeds; 4th at frame 9000 hits MaxPerHouse=3.
		char const * l4 = AIChatter::Pick_Line(state, val, 6000, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_MAJOR_WAVE);
		Check(l4 != nullptr, "3rd line for house 1 allowed");
		char const * capped = AIChatter::Pick_Line(state, val, 9000, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_UNDER_ATTACK);
		Check(capped == nullptr, "per-house cap blocks 4th line");
	}

	void Test_NonRepetition_And_Disabled(void)
	{
		AIChatter::MatchState state;
		AIChatter::Values val;
		val.Enabled = true;
		val.CooldownFrames = 1;
		val.GlobalGap = 1;
		val.MaxPerHouse = 50;

		std::set<std::string> seen;
		for (int i = 0; i < 6; i++) {
			char const * line = AIChatter::Pick_Line(
				state, val, 100 + i * 10, 1, AIChatter::SIDE_NOD, AIChatter::STYLE_ANY, AIChatter::EV_MAJOR_WAVE);
			Check(line != nullptr, "line picked");
			Check(seen.insert(line).second, "consecutive picks do not repeat");
		}

		val.Enabled = false;
		char const * off = AIChatter::Pick_Line(state, val, 9999, 1, AIChatter::SIDE_GDI, AIChatter::STYLE_BALANCED, AIChatter::EV_OPENING);
		Check(off == nullptr, "disabled chatter returns nullptr");
	}
}

int main(void)
{
	Test_Bank_Coverage_And_Length();
	Test_Cooldowns_GlobalGap_And_Cap();
	Test_NonRepetition_And_Disabled();
	if (Failures > 0) {
		std::fprintf(stderr, "aichattertest: %d failure(s)\n", Failures);
		return(1);
	}
	std::printf("aichattertest: all checks passed\n");
	return(0);
}
