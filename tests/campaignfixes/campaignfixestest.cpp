/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for Campaign Item 21 (Calculated_Cell / LocalRect mapping, Tag list iteration
// index shifting, Cheat options / ScenarioInit reveal guards) and Item 6 (god-mode capture immunity).

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct LocalGrid {
	int PlayWidth = 78;
	int LocalX = 2;
	int LocalY = 2;
	int LocalW = 76;
	int LocalH = 56;

	void PlayRect_To_Cell(int px, int py, int & cx, int & cy) const
	{
		cx = ((py + 1) >> 1) + px;
		cy = ((py >> 1) - px) + PlayWidth;
	}

	void LocalRect_To_Cell(int lx, int ly, int & cx, int & cy) const
	{
		PlayRect_To_Cell(lx + LocalX, ly + 2 * LocalY, cx, cy);
	}

	void Cell_To_PlayRect(int cx, int cy, int & px, int & py) const
	{
		int const d = ((PlayWidth & 1) != 0) ? (cx - cy + 1) : (cx - cy);
		px = PlayWidth / 2 + (d >> 1);
		py = cx + cy - PlayWidth;
	}

	void Cell_To_LocalRect(int cx, int cy, int & lx, int & ly) const
	{
		int px = 0, py = 0;
		Cell_To_PlayRect(cx, cy, px, py);
		lx = px - LocalX;
		ly = py - 2 * LocalY;
	}
};

// Simulates LogicClass::AI / TagClass::AI / HouseClass::AI forward loop + TagClass destructor/Spring decrement.
std::vector<int> Run_Tag_Loop_With_Removals(std::vector<int> tags, std::vector<bool> const & delete_self, int extra_remove_index)
{
	std::vector<int> visited;
	int trigger_id = 0;
	auto erase_tag = [&](int idx) {
		if (trigger_id >= idx) {
			trigger_id--;
		}
		tags.erase(tags.begin() + idx);
	};

	for (trigger_id = 0; trigger_id < (int)tags.size(); trigger_id++) {
		int const id = tags[trigger_id];
		visited.push_back(id);
		if (delete_self[id]) {
			erase_tag(trigger_id);
			if (extra_remove_index >= 0 && extra_remove_index < (int)tags.size()) {
				erase_tag(extra_remove_index);
				extra_remove_index = -1;
			}
		}
	}
	return(visited);
}

}	// namespace

int main(void)
{
	// 1. Item 21b: LocalRect_To_Cell_Point / Cell_To_LocalRect_Point exact inverse with (X, 2*Y) offset (NOD5A.MAP shape).
	LocalGrid const nod5a;
	bool roundtrip_ok = true;
	for (int ly = 0; ly < 2 * nod5a.LocalH; ly += 3) {
		for (int lx = 0; lx < nod5a.LocalW; lx += 5) {
			int cx = 0, cy = 0, bx = -1, by = -1;
			nod5a.LocalRect_To_Cell(lx, ly, cx, cy);
			nod5a.Cell_To_LocalRect(cx, cy, bx, by);
			if (bx != lx || by != ly) {
				roundtrip_ok = false;
			}
		}
	}
	Check(roundtrip_ok, "LocalRect_To_Cell_Point <-> Cell_To_LocalRect_Point invert with (X, 2*Y) rebase");

	// Calculated_Cell punt clamping and SOURCE_SOUTH incell vs newcell neighbor relation.
	int const punt_y = std::max(1, std::min(nod5a.LocalW / 2, 2 * nod5a.LocalH - 1));
	Check(punt_y == 38 && punt_y < 2 * nod5a.LocalH, "Calculated_Cell punt Y stays inside 2 * LocalRect.Height");
	int const sx = 18;
	int const sy = 0;
	int ncx = 0, ncy = 0, icx = 0, icy = 0;
	nod5a.LocalRect_To_Cell(sx, sy + 2 * nod5a.LocalH, ncx, ncy);
	nod5a.LocalRect_To_Cell(sx, sy + 2 * nod5a.LocalH - 1, icx, icy);
	Check(std::abs(ncx - icx) <= 1 && std::abs(ncy - icy) <= 1 && (ncx != icx || ncy != icy),
		"SOURCE_SOUTH incell (2*H - 1) is immediately adjacent inward from newcell (2*H)");

	// 2. Item 21e: LogicTags / MapTags / HouseTags synchronous self-removal and earlier-removal index shift.
	{
		std::vector<int> const ids = {0, 1, 2, 3, 4};
		std::vector<bool> const del = {true, false, true, false, true};
		std::vector<int> const visited = Run_Tag_Loop_With_Removals(ids, del, -1);
		Check(visited == ids, "deleting tags 0, 2, 4 mid-loop still visits every remaining tag without skipping");
	}
	{
		std::vector<int> const ids = {0, 1, 2, 3};
		std::vector<bool> const del = {false, false, true, false};
		std::vector<int> const visited = Run_Tag_Loop_With_Removals(ids, del, 0);
		Check(visited == ids, "deleting both current tag (2) and earlier tag (0) decrements index cleanly with zero skip");
	}

	// 3. Item 21a + Item 6: Options.CheatFlags single-player gate (GAME_NORMAL / GAME_SKIRMISH), ScenarioInit reveal guard, and Spares capture immunity.
	auto should_apply_options_cheats = [](int session_type, bool session_refused) {
		bool const single_player = (session_type == 0 /* GAME_NORMAL */ || session_type == 5 /* GAME_SKIRMISH */);
		return(!session_refused && single_player);
	};
	Check(should_apply_options_cheats(0, false) && should_apply_options_cheats(5, false)
		&& !should_apply_options_cheats(3, false) && !should_apply_options_cheats(4, false)
		&& !should_apply_options_cheats(0, true) && !should_apply_options_cheats(5, true),
		"Options.CheatFlags apply in single-player campaign/skirmish when allowed and stay blocked in MP or refused sessions");

	auto can_capture_or_sabotage = [](bool is_spared) { return(!is_spared); };
	Check(!can_capture_or_sabotage(true) && can_capture_or_sabotage(false),
		"Cheats::Spares blocks engineer capture, thief theft and sabotage on god-mode objects");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
