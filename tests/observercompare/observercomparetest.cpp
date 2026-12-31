/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "observercompare.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <initializer_list>


namespace
{
	using namespace ObserverCompare;
	int Failures = 0;

	void Check(bool ok, char const * message)
	{
		if (!ok) {
			std::fprintf(stderr, "FAIL: %s\n", message);
			++Failures;
		}
	}


	void Test_Players()
	{
		Pins<4> pins;
		auto solo = [](int a, int b) { return a == b; };
		pins.Refresh(1, solo);
		Check(!pins.Select(0), "a lone player cannot be compared");
		pins.Refresh(5, solo);
		Check(pins.Count == 4 && !pins.CanGroup, "free-for-all roster is bounded");
		Check(pins.Select(2) && pins.Side(2) == 0 && pins.Side(0) == 1, "start with the watched player");
		Check(pins.Side(-1) == -1 && pins.Side(4) == -1, "ignore invalid slots");
		Check(pins.Select(0) && pins.Side(2) == 0, "watching the right side does not swap pins");
		pins.Step(1, -1);
		Check(pins.Side(3) == 1, "backward wrap");
		pins.Step(0, 1);
		Check(pins.Side(0) == 0 && pins.Side(3) == 1, "forward wrap skips the other pin");
		pins.Refresh(2, solo);
		Check(pins.Slot[1] == -1 && pins.Select(-1) && pins.Side(1) == 1, "replace a missing pin");
		pins.Step(0, 1);
		Check(pins.Side(0) == 0 && pins.Side(1) == 1, "one opponent keeps distinct pins");
	}


	void Test_Teams()
	{
		Pins<6> pins;
		pins.Refresh(6, [](int a, int b) { return a % 3 == b % 3; });
		Check(pins.CanGroup && pins.Select(3) && pins.Side(0) == 1, "two players from one team start pinned");
		pins.Teams = true;
		Check(pins.Select(-1) && pins.Side(0) == 0 && pins.Side(3) == 0, "collapse allied pins");
		Check(pins.Side(1) == 1 && pins.Side(4) == 1 && pins.Side(5) == -1, "compare disjoint sets");
		pins.Step(1, -1);
		Check(pins.Side(2) == 1 && pins.Side(5) == 1, "step one team, skipping the other side and duplicates");
		pins.Refresh(4, [](int a, int b) { return a == b || a == 1 || b == 1; });
		Check(!pins.CanGroup && !pins.Teams, "overlapping alliances restore player mode");
		pins.Refresh(4, [](int, int) { return true; });
		Check(!pins.CanGroup, "a single team has no opponent");
	}


	void Test_Order()
	{
		Pins<6> pins;
		auto listed = [&](std::initializer_list<int> order) {
			return(std::equal(order.begin(), order.end(), pins.Order, pins.Order + pins.Count));
		};
		pins.Refresh(6, [](int a, int b) { return a % 3 == b % 3; });
		Check(listed({0, 3, 1, 4, 2, 5}), "by team, then by number");
		Check(!pins.Break(0) && !pins.Break(1) && pins.Break(2) && !pins.Break(3) && pins.Break(4) && !pins.Break(6), "a gap before each further team");
		Check(pins.Place(3) == 1 && pins.Place(-1) == -1, "find a player's place");
		pins.Refresh(4, [](int a, int b) { return a == b; });
		Check(listed({0, 1, 2, 3}) && !pins.Break(1), "numbers alone without teams");
		pins.Refresh(4, [](int a, int b) { return a == b || a == 1 || b == 1; });
		Check(listed({0, 1, 2, 3}) && !pins.Break(2), "numbers alone with overlapping alliances");
	}


	void Test_Layout()
	{
		struct { int Count, Breaks, Pitch, Lines, Events; } const lists[] = {
			{2, 0, 126, 3, 15}, {4, 0, 126, 3, 12}, {4, 1, 126, 3, 11}, {7, 0, 126, 3, 6}, {8, 0, 126, 3, 5},
			{8, 1, 126, 3, 4}, {9, 0, 123, 3, 3}, {16, 0, 69, 2, 3}, {16, 1, 68, 2, 3}, {16, 7, 64, 2, 3}
		};
		for (auto const & row : lists) {
			Layout const at = Arrange(LIST, row.Count, row.Breaks, 0, row.Breaks > 0);
			Check(at.Pitch == row.Pitch && at.Lines == row.Lines && at.Events == row.Events, "player list");
			Check(at.Body == (row.Count > 8 ? 774 : 732), "two rows of players move the list down");
		}
		for (int count = 0; count <= 16; ++count) {
			for (int breaks = 0; breaks <= std::max(0, count / 2 - 1); ++breaks) {
				for (int timers = 0; timers <= 40; ++timers) {
					for (Face face : {LIST, COMPARE, PLAYER}) {
						Layout const at = Arrange(face, count, breaks, timers, breaks > 0);
						Check(at.Activity + at.Activity_Height() <= at.ActivityFoot, "the activity list ends above the foot");
						Check(at.Events >= (timers ? 2 : 3), "events are always listed");
						Check(at.Timers >= std::min(timers, 2), "two timers always have a row");
						Check(at.Pitch >= 63, "every player keeps the figures");
					}
				}
			}
		}
		Check(Arrange(COMPARE, 4, 0, 0, false).Events == 4 && Arrange(COMPARE, 16, 1, 0, true).Events == 3, "comparison");
		Check(Arrange(PLAYER, 4, 0, 0, false).Activity == 1734 && Arrange(PLAYER, 4, 0, 3, false).GridFoot == 1608, "timers shorten the build grid");
	}


	void Test_History()
	{
		History history;
		history.Record(0, 1000, 100, 500);
		history.Record(4, 1200, 200, 700);
		Check(history.Income == -1 && history.Spending == -1, "wait for five seconds of samples");
		history.Record(5, 1500, 300, 800);
		history.Record(5, 1900, 350, 900);
		Check(history.Value(5) == 800 && history.Income == 6000 && history.Spending == 2400, "one sample per second");
		history.Record(60, 2100, 1100, 1300);
		Check(history.Income == 1100 && history.Spending == 1000, "full minute totals");
		history.Record(61, 3100, 1150, 0);
		Check(history.Value(0) == -1 && history.Value(61) == 0, "ring distinguishes overwritten and zero values");
		Check(history.Income == 2000 && history.Spending == 1000, "use the longest available window after a gap");
		history.Record(180, 3600, 2100, 1400);
		Check(history.Income == -1 && history.Value(119) == -1, "stale samples cannot alias missing seconds");
		history.Record(3, 500, 100, 400);
		Check(history.Value(5) == -1 && history.Value(-1) == -1 && history.Spending == -1, "rewind clears history");
		history.Record(8, 0, UINT_MAX, 400);
		Check(history.Income == 0 && history.Spending == INT_MAX, "bound reset and extreme counter deltas");
	}
}


int main()
{
	Test_Players();
	Test_Teams();
	Test_Order();
	Test_Layout();
	Test_History();
	return(Failures == 0 ? 0 : 1);
}
