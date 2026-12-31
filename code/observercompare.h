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
#include <array>


namespace ObserverCompare
{
	enum View { OVERVIEW, ARMY, PRODUCTION };
	constexpr int PAGE_SIZE = 8;
	constexpr int WINDOW = 60;

	struct History
	{
		struct Sample
		{
			int Time = -1;
			unsigned Harvest = 0;
			unsigned Spent = 0;
			int Army = 0;
		};

		std::array<Sample, WINDOW + 1> Points{};
		int Last = -1;
		int Income = -1;
		int Spending = -1;

		void Record(int second, unsigned harvest, unsigned spent, int army)
		{
			if (second == Last) return;
			if (second < Last) *this = {};
			Last = second;
			Points[second % Points.size()] = {second, harvest, spent, army};
			Income = Spending = -1;
			for (int age = std::min(WINDOW, second); age >= 5; --age) {
				auto const & first = Points[(second - age) % Points.size()];
				if (first.Time != second - age) continue;
				auto rate = [age](long long gain) {
					return int(std::clamp(gain * 60 / age, 0LL, 2147483647LL));
				};
				Income = rate((long long)harvest - first.Harvest);
				Spending = rate((long long)spent - first.Spent);
				break;
			}
		}

		int Value(int second) const
		{
			if (second < 0) return -1;
			auto const & sample = Points[second % Points.size()];
			return(sample.Time == second ? sample.Army : -1);
		}
	};


	template<int Size>
	struct Pins
	{
		int Slot[2] = {-1, -1};
		int Group[Size] = {};
		int Order[Size] = {};	// The players by team, then by number.
		int Count = 0;
		bool Teams = false;
		bool CanGroup = false;

		// Only complete mutual alliances can be compared without overlapping teams.
		template<typename Allied>
		void Refresh(int count, Allied allied)
		{
			Count = std::clamp(count, 0, Size);
			int teams = 0;
			bool consistent = true;
			for (int i = 0; i < Count; ++i) {
				Group[i] = i;
				for (int j = 0; j < i; ++j) {
					if (allied(i, j)) {
						Group[i] = Group[j];
						break;
					}
				}
				teams += Group[i] == i;
				for (int j = 0; j < i; ++j) {
					if (allied(i, j) != (Group[i] == Group[j])) consistent = false;
				}
			}
			CanGroup = consistent && teams >= 2 && teams < Count;
			if (!CanGroup) Teams = false;
			for (int & slot : Slot) {
				if (slot >= Count) slot = -1;
			}
			int placed = 0;
			for (int lead = 0; lead < Count; ++lead) {
				for (int i = lead; i < Count; ++i) {
					if (i == lead ? !CanGroup || Group[i] == i : CanGroup && Group[i] == lead) Order[placed++] = i;
				}
			}
		}

		int Place(int slot) const
		{
			for (int place = 0; place < Count; ++place) {
				if (Order[place] == slot) return place;
			}
			return -1;
		}

		// Does another team start at this place of the order?
		bool Break(int place) const
		{
			return(CanGroup && place > 0 && place < Count && Group[Order[place]] != Group[Order[place - 1]]);
		}

		int Key(int slot) const
		{
			return(Teams && slot >= 0 && slot < Count ? Group[slot] : slot);
		}

		int Side(int slot) const
		{
			if (slot < 0 || slot >= Count) return -1;
			return(Key(slot) == Key(Slot[0]) ? 0 : Key(slot) == Key(Slot[1]) ? 1 : -1);
		}

		void Step(int side, int direction)
		{
			int const old = Key(Slot[side]);
			for (int n = 1; n <= Count; ++n) {
				int const slot = (old + direction * n + Count) % Count;
				if (Key(slot) == slot && Key(Slot[1 - side]) != slot) {
					Slot[side] = slot;
					return;
				}
			}
		}

		bool Select(int focus)
		{
			if (Count < 2) return false;
			if (focus >= 0 && focus < Count && Side(focus) < 0) Slot[0] = focus;
			if (Slot[0] < 0) Step(0, 1);
			if (Slot[1] < 0 || Key(Slot[1]) == Key(Slot[0])) Step(1, 1);
			return(Slot[0] >= 0 && Slot[1] >= 0 && Key(Slot[0]) != Key(Slot[1]));
		}
	};


	// The sidebar below the radar, in design units: the players' row, the tabs, the list, comparison or build
	// grid, then the superweapon timers and the activity list.
	enum Face { LIST, COMPARE, PLAYER };

	constexpr int BAR_TOP = 578;
	constexpr int BAR_HEIGHT = 68;
	constexpr int BAR_ONE_ROW = 8;			// More players than this stand in two rows.
	constexpr int BAR_ROW = 52;
	constexpr int GAP = 6;
	constexpr int TAB_HEIGHT = 82;
	constexpr int FOOT = 2142;				// The casing's opening ends here.
	constexpr int TEAM_GAP = 12;
	constexpr int ROW_GAP = 8;				// Below each player of the list.
	constexpr int HEADING = 50;
	constexpr int EVENT = 72;
	constexpr int TIMER = 40;
	constexpr int ITEMS_TOP = 152;			// In the comparison, from the tabs down.
	constexpr int ITEM = 100;
	constexpr int PAGER_TOP = ITEMS_TOP + PAGE_SIZE * ITEM + 2;
	constexpr int PAGER_HEIGHT = 48;
	constexpr int COMPARE_FOOT = PAGER_TOP + PAGER_HEIGHT;

	struct Layout
	{
		int BarHeight = BAR_HEIGHT;
		int Tabs = 0;
		int Body = 0;
		int GridFoot = 1728;
		int Pitch = 126;		// From one player of the list to the next.
		int Lines = 3;			// The lines of text each of them has room for, two or three.
		int Activity = 0;
		int ActivityFoot = FOOT;
		int Timers = 0;
		int Events = 0;

		int Activity_Height() const
		{
			return(Timers * TIMER + HEADING + Events * EVENT - GAP);
		}
	};


	inline Layout Arrange(Face face, int count, int breaks, int timers, bool teams)
	{
		Layout at;
		if (count > BAR_ONE_ROW) at.BarHeight = BAR_ROW * 2 + GAP;
		at.Tabs = BAR_TOP + at.BarHeight + 2;
		at.Body = at.Tabs + TAB_HEIGHT + 2;
		int const least = HEADING + (timers > 0 ? 2 : 3) * EVENT - GAP;
		if (face == PLAYER) {
			at.Events = 3;
			at.Timers = std::min(timers, 6);
			at.GridFoot -= at.Timers * TIMER;
			at.Activity = at.GridFoot + GAP;
			at.ActivityFoot = 2004;
			return at;
		}
		if (face == LIST) {
			int const rest = GAP + least + std::min(timers, 2) * TIMER - ROW_GAP + breaks * TEAM_GAP;
			at.Pitch = std::clamp((FOOT - at.Body - rest) / std::max(count, 1), 1, at.Pitch);
			at.Lines = at.Pitch >= 110 ? 3 : 2;
			at.Activity = at.Body + count * at.Pitch - ROW_GAP + breaks * TEAM_GAP + GAP;
		} else {
			at.Activity = at.Body + COMPARE_FOOT + GAP + (teams ? PAGER_HEIGHT + GAP : 0);
		}
		int const room = FOOT - at.Activity;
		at.Timers = std::clamp((room - least) / TIMER, 0, timers);
		at.Events = std::max(0, (room - at.Timers * TIMER - HEADING + GAP) / EVENT);
		return at;
	}
}
