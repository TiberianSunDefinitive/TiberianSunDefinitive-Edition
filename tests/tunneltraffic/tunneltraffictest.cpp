/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tunneltraffic.h"

#include <algorithm>
#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

} // namespace


int main()
{
	// 1. Hot-Springs-style 2-lane bidirectional tunnel geometry.
	TunnelTraffic::TubeEndpoints const west_to_east_a{10, 20, 18, 20};
	TunnelTraffic::TubeEndpoints const west_to_east_b{10, 21, 18, 21};
	TunnelTraffic::TubeEndpoints const east_to_west_a{18, 20, 10, 20};
	TunnelTraffic::TubeEndpoints const east_to_west_b{18, 21, 10, 21};
	TunnelTraffic::TubeEndpoints const distant_tube{40, 40, 48, 40};
	TunnelTraffic::TubeEndpoints const zero_span{10, 20, 10, 20};

	Check(TunnelTraffic::Are_Sibling_Tubes(west_to_east_a, west_to_east_b),
		"Parallel same-direction lanes are detected as sibling tubes");
	Check(!TunnelTraffic::Are_Sibling_Tubes(west_to_east_a, east_to_west_a)
		&& !TunnelTraffic::Are_Sibling_Tubes(west_to_east_a, east_to_west_b),
		"Opposing-direction lanes are never treated as siblings");
	Check(!TunnelTraffic::Are_Sibling_Tubes(west_to_east_a, distant_tube)
		&& !TunnelTraffic::Are_Sibling_Tubes(west_to_east_a, zero_span),
		"Distant and degenerate zero-span tubes are not siblings");

	Check(TunnelTraffic::Are_Counterflow_Tubes(west_to_east_a, east_to_west_a)
		&& TunnelTraffic::Are_Counterflow_Tubes(west_to_east_a, east_to_west_b),
		"Opposing lanes between the same mouth pair are detected as counterflow");
	Check(!TunnelTraffic::Are_Counterflow_Tubes(west_to_east_a, west_to_east_b)
		&& !TunnelTraffic::Are_Counterflow_Tubes(west_to_east_a, distant_tube),
		"Parallel same-way and distant tubes are not counterflow");

	// 2. Exiting-beats-entering yield gate prevents head-on mouth jams without deadlocking.
	Check(TunnelTraffic::Should_Yield_Entrance(10, 20, false, 10, 20, false, 0),
		"Unit outside mouth yields to unit exiting at same entrance cell");
	Check(TunnelTraffic::Should_Yield_Entrance(10, 20, false, 10, 21, false, 2),
		"Unit outside mouth yields when opposing unit is <= 2 steps from adjacent exit");
	Check(!TunnelTraffic::Should_Yield_Entrance(10, 20, false, 10, 21, false, 4),
		"Unit outside mouth does not yield while opposing unit is still deep underground");
	Check(!TunnelTraffic::Should_Yield_Entrance(10, 20, false, 10, 20, true, 1),
		"Units following inside the same one-way lane do not yield on same tube");
	Check(!TunnelTraffic::Should_Yield_Entrance(10, 20, true, 10, 20, false, 0),
		"Unit already standing on exact exit cell enters instead of deadlocking exit");
	Check(TunnelTraffic::Should_Yield_Entrance(10, 20, true, 10, 21, false, 0),
		"Unit waiting on neighboring entrance yields to unit exiting adjacent lane");

	// 3. A* congestion/counterflow pricing guides traffic onto clear sibling lanes and reroutes harvesters.
	float const free_cost = TunnelTraffic::Edge_Traffic_Penalty(0, false, 0, false);
	float const busy_same_cost = TunnelTraffic::Edge_Traffic_Penalty(2, false, 0, false);
	float const stalled_cost = TunnelTraffic::Edge_Traffic_Penalty(1, true, 0, false);
	float const counterflow_cost = TunnelTraffic::Edge_Traffic_Penalty(0, false, 1, true);
	float const queued_cost = TunnelTraffic::Edge_Traffic_Penalty(0, false, 0, false, 3, false);
	float const harv_queued_cost = TunnelTraffic::Edge_Traffic_Penalty(0, false, 0, false, 3, true);
	float const harv_stalled_cost = TunnelTraffic::Edge_Traffic_Penalty(1, true, 0, false, 2, true);
	Check(free_cost == 0.0f && busy_same_cost > free_cost && stalled_cost > busy_same_cost && counterflow_cost > busy_same_cost,
		"Edge_Traffic_Penalty ranks free < trailing < stalled/counterflow lanes");
	Check(queued_cost == 15.0f && harv_queued_cost == 45.0f && harv_stalled_cost > harv_queued_cost + 60.0f,
		"Surface mouth queue penalty and harvester multiplier/surcharge scale jammed tunnels");

	// 4. Deterministic non-RNG tunnel scatter order visits all 8 unique directions outward.
	bool seen[8] = {};
	bool unique = true;
	for (int i = 0; i < 8; i++) {
		int const d = TunnelTraffic::Next_Tunnel_Scatter_Dir(i, 2);
		if (d < 0 || d >= 8 || seen[d]) {
			unique = false;
			break;
		}
		seen[d] = true;
	}
	Check(unique && TunnelTraffic::Next_Tunnel_Scatter_Dir(0, 2) == 2
		&& TunnelTraffic::Next_Tunnel_Scatter_Dir(7, 2) == 6,
		"Deterministic tunnel scatter fans outward from preferred facing across all 8 dirs");

	// 4b. Perpendicular-first lateral yield order clears mover's corridor across all 8 dirs.
	bool yield_seen[8] = {};
	bool yield_unique = true;
	int const expected_yield[8] = {4, 0, 5, 7, 3, 1, 6, 2};
	for (int i = 0; i < 8; i++) {
		int const d = TunnelTraffic::Pick_Lateral_Yield_Dir(2, i);
		if (d < 0 || d >= 8 || yield_seen[d] || d != expected_yield[i]) {
			yield_unique = false;
			break;
		}
		yield_seen[d] = true;
	}
	Check(yield_unique && TunnelTraffic::Pick_Lateral_Yield_Dir(-1, 0) == 1,
		"Pick_Lateral_Yield_Dir orders perpendicular(+2,-2) before diagonal and corridor");

	// 5. Tunnel walking animation state progression pauses only at blocked exit or invalid step.
	Check(TunnelTraffic::Should_Advance_Tunnel_Anim(false, true),
		"Walking animation continues while moving through valid tunnel segments");
	Check(!TunnelTraffic::Should_Advance_Tunnel_Anim(true, false)
		&& !TunnelTraffic::Should_Advance_Tunnel_Anim(false, false),
		"Walking animation pauses when finished/stalled at exit or step is invalid");

	// 6. One lane of a mouth joins the zones, however many it has.
	bool is_one = true;
	for (int lanes = 1; lanes <= 3; lanes++) {
		int joining = 0;
		for (int lane = 0; lane < lanes; lane++) {
			int const before = std::min(lane, 2);
			int const after = std::min(lanes - 1 - lane, 2);
			joining += TunnelTraffic::Is_Joining_Lane(before, after) || before + after == 0 ? 1 : 0;
		}
		is_one = is_one && joining == 1;
	}
	Check(is_one && TunnelTraffic::Is_Joining_Lane(1, 1) && !TunnelTraffic::Is_Joining_Lane(0, 2),
		"One lane speaks for a mouth of one, two or three lanes, the middle one of three");

	/*
	**	One lane between the rocks: who goes in at the near mouth waits for those who come out of it, for those under
	**	the hill who come this way, and for those who go in at the far mouth, and for nobody who goes the same way.
	*/
	Check(TunnelTraffic::Is_Against(true, false, false, false, false), "A one-lane tunnel is taken by who comes through it");
	Check(!TunnelTraffic::Is_Against(false, true, false, true, false) && TunnelTraffic::Is_Against(false, true, false, false, false),
		"At the near mouth those who go in are followed, and those who come out are waited for");
	Check(TunnelTraffic::Is_Against(false, false, true, true, false) && !TunnelTraffic::Is_Against(false, false, true, false, false),
		"At the far mouth those who go in are waited for, and those who left the tunnel are not");
	Check(TunnelTraffic::Is_Against(false, false, true, false, true), "One who looks for a way at the far mouth may go in");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
