/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define HTOL_PURE_ONLY
#include "htol.h"
#include "padlimit.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace HTOL;

	// DIR_S (128): +Y south forward, -X west lateral-right.
	double const south_rad = Dir256_To_Radian(128);
	double fx = 0.0, fy = 0.0, rx = 0.0, ry = 0.0;
	Runway_Axes_Rad(south_rad, fx, fy, rx, ry);
	Check(std::abs(fx) < 1e-3 && std::abs(fy - 1.0) < 1e-3, "DIR_S forward axis points south (+Y)");
	Check(std::abs(rx + 1.0) < 1e-3 && std::abs(ry) < 1e-3, "DIR_S right lateral axis points west (-X)");

	// DIR_E (64): +X east forward, +Y south lateral-right.
	double const east_rad = Dir256_To_Radian(64);
	Runway_Axes_Rad(east_rad, fx, fy, rx, ry);
	Check(std::abs(fx - 1.0) < 1e-3 && std::abs(fy) < 1e-3, "DIR_E forward axis points east (+X)");
	Check(std::abs(rx) < 1e-3 && std::abs(ry - 1.0) < 1e-3, "DIR_E right lateral axis points south (+Y)");

	// Waypoint layout for GAAIRS (RunwayFacing=S, RunwayThresholdOffset=-160, flight_level=240).
	Vec3 const pad{2000, 3000, 100};
	PureWaypoints const wp_right = Compute_Runway_Waypoints_Pure(pad, south_rad, -160, 240, false);
	Check(std::abs(wp_right.Threshold.X - pad.X) <= 1 && wp_right.Threshold.Y == pad.Y - 160 && wp_right.Threshold.Z == pad.Z,
		"threshold sits RunwayThresholdOffset=-160 leptons behind pad along DIR_S");
	Check(std::abs(wp_right.TakeoffExit.X - pad.X) <= 1 && wp_right.TakeoffExit.Y == pad.Y + TAKEOFF_ROLL_LEPTONS,
		"takeoff roll exit extends TAKEOFF_ROLL_LEPTONS forward along DIR_S");
	Check(std::abs(wp_right.FinalEntry.X - pad.X) <= 1 && wp_right.FinalEntry.Y == wp_right.Threshold.Y - PATTERN_FINAL_LEPTONS,
		"final approach entry aligns on centerline behind threshold");
	Check(wp_right.BasePoint.X == pad.X - PATTERN_DOWNWIND_OFFSET && wp_right.BasePoint.Y == wp_right.FinalEntry.Y,
		"right traffic pattern places base point -X (west) abeam FinalEntry");
	Check(wp_right.DownwindPoint.X == pad.X - PATTERN_DOWNWIND_OFFSET && wp_right.DownwindPoint.Y == pad.Y,
		"right traffic pattern places downwind point abeam pad");

	// Near-side pattern choice avoids crossing runway centerline.
	Vec3 const from_east{pad.X + 900, pad.Y + 400, pad.Z + 240};
	Vec3 const from_west{pad.X - 900, pad.Y + 400, pad.Z + 240};
	Check(Choose_Pattern_Side_Pure(from_east, pad, south_rad) == true, "aircraft east of DIR_S runway enters left traffic pattern");
	Check(Choose_Pattern_Side_Pure(from_west, pad, south_rad) == false, "aircraft west of DIR_S runway enters right traffic pattern");

	// Glide slope descends linearly from entry_agl at FinalEntry down to 0 at Threshold.
	int const entry_agl = 160;
	int const h_start = Final_Glide_Height_Pure(wp_right.FinalEntry, pad, south_rad, -160, entry_agl);
	Vec3 const mid{(wp_right.FinalEntry.X + wp_right.Threshold.X) / 2, (wp_right.FinalEntry.Y + wp_right.Threshold.Y) / 2, pad.Z};
	int const h_mid = Final_Glide_Height_Pure(mid, pad, south_rad, -160, entry_agl);
	int const h_end = Final_Glide_Height_Pure(wp_right.Threshold, pad, south_rad, -160, entry_agl);
	int const h_rollout = Final_Glide_Height_Pure(pad, pad, south_rad, -160, entry_agl);
	Check(h_start == entry_agl, "final glide starts at entry AGL");
	Check(h_mid >= entry_agl / 2 - 1 && h_mid <= entry_agl / 2 + 1, "final glide reaches half entry AGL at midpoint");
	Check(h_end == 0 && h_rollout == 0, "final glide reaches 0 AGL at threshold and stays grounded through rollout");

	// Holding orbit traces a steady circle around anchor without converging to land.
	Vec3 const anchor{4096, 4096, 200};
	Vec3 cur{anchor.X + ORBIT_RADIUS_LEPTONS, anchor.Y, anchor.Z + 240};
	bool orbit_ok = true;
	for (int step = 0; step < 36; step++) {
		cur = Next_Orbit_Waypoint_Pure(cur, anchor, 240, ORBIT_RADIUS_LEPTONS);
		double const r = std::hypot((double)(cur.X - anchor.X), (double)(cur.Y - anchor.Y));
		if (std::abs(r - (double)ORBIT_RADIUS_LEPTONS) > 2.0 || cur.Z != anchor.Z + 240) {
			orbit_ok = false;
		}
	}
	Check(orbit_ok, "holding orbit preserves constant radius and flight altitude");

	// Separate helipad and airstrip slot pools remain mutually independent under PadLimit.
	int const helipads = 1;
	int const airstrips = 2;
	Check(PadLimit::Is_Full(helipads, 1, 0) && !PadLimit::Is_Full(airstrips, 0, 0),
		"full helipad pool does not block empty airstrip pool");
	Check(!PadLimit::Is_Full(airstrips, 1, 0) && PadLimit::Is_Full(airstrips, 2, 0),
		"airstrip pool tracks one aircraft per airstrip independently");
	Check(PadLimit::Excess_Queued(0, 0, 2) == 2,
		"losing all airstrips trims excess queued airstrip aircraft");

	// Foundation=4x3 turnaround airstrip: RunwayFacing=E, RunwayDockOffset=(-256, 128),
	// RunwayThresholdOffset=+640. Center_Coord() sits at (512, 384) leptons from (0,0);
	// RunwayDockOffset places dock at (256, 512) -> NW circular pad center (1.0, 2.0) cells.
	// Takeoff rolls east across +640 leptons onto SE threshold ramp (3.5, 2.0);
	// landing approaches reciprocal DIR_W from SE FinalEntry down onto Threshold (3.5, 2.0)
	// before rolling back west to the circular turnaround pad.
	Vec3 const origin_4x3{4096, 4096, 100};
	Vec3 const center_4x3{origin_4x3.X + 512, origin_4x3.Y + 384, origin_4x3.Z};
	Vec3 const dock_4x3{center_4x3.X - 256, center_4x3.Y + 128, center_4x3.Z};
	PureWaypoints const wp_4x3 = Compute_Runway_Waypoints_Pure(dock_4x3, east_rad, 640, 240, false);
	Check(dock_4x3.X == origin_4x3.X + 256 && dock_4x3.Y == origin_4x3.Y + 512,
		"RunwayDockOffset=(-256,128) places 4x3 dock on NW circular turnaround pad center");
	Check(wp_4x3.Threshold.X == dock_4x3.X + 640 && wp_4x3.Threshold.Y == dock_4x3.Y,
		"turnaround threshold sits +640 leptons east on SE threshold ramp");
	Check(wp_4x3.FinalEntry.X == wp_4x3.Threshold.X + PATTERN_FINAL_LEPTONS && wp_4x3.FinalEntry.Y == dock_4x3.Y,
		"turnaround final approach enters from reciprocal DIR_W east of SE threshold");
	Check(wp_4x3.TakeoffExit.X == dock_4x3.X + 640 && wp_4x3.TakeoffExit.Y == dock_4x3.Y &&
		Takeoff_Roll_For(640) == 640 && Takeoff_Roll_For(-160) == TAKEOFF_ROLL_LEPTONS,
		"takeoff roll clears turnaround runway length to SE threshold ramp");
	Vec3 const mid_4x3{(wp_4x3.FinalEntry.X + wp_4x3.Threshold.X) / 2, dock_4x3.Y, dock_4x3.Z};
	Check(Final_Glide_Height_Pure(wp_4x3.FinalEntry, dock_4x3, east_rad, 640, entry_agl) == entry_agl &&
		Final_Glide_Height_Pure(mid_4x3, dock_4x3, east_rad, 640, entry_agl) == entry_agl / 2 &&
		Final_Glide_Height_Pure(wp_4x3.Threshold, dock_4x3, east_rad, 640, entry_agl) == 0 &&
		Final_Glide_Height_Pure(dock_4x3, dock_4x3, east_rad, 640, entry_agl) == 0,
		"turnaround final glide descends linearly from SE FinalEntry down to 0 AGL at SE threshold");

	// 10x5 dedicated taxiway polyline and nose-out parking orientation.
	Check(Stand_Parking_Facing_Dir256(64) == 128, "DIR_E runway parks aircraft nose-out facing DIR_S (128)");
	Vec3 const rwy_105{4000 - 898, 4000 + 435, 0};
	Vec3 const bay4_105{4000 + 756, 4000 - 309, 0};
	TaxiwayRoute const dep_105 = Taxiway_Waypoints_Pure(bay4_105, rwy_105, east_rad, true);
	TaxiwayRoute const arr_105 = Taxiway_Waypoints_Pure(bay4_105, rwy_105, east_rad, false);
	Check(dep_105.Count == 4 && dep_105.Points[0].X == bay4_105.X && dep_105.Points[0].Y == bay4_105.Y &&
		dep_105.Points[1].X == bay4_105.X && dep_105.Points[1].Y > bay4_105.Y && dep_105.Points[1].Y < rwy_105.Y &&
		dep_105.Points[2].X == rwy_105.X && dep_105.Points[2].Y == dep_105.Points[1].Y &&
		dep_105.Points[3].X == rwy_105.X && dep_105.Points[3].Y == rwy_105.Y,
		"10x5 departure route pulls straight onto taxiway, runs west, then turns onto runway");
	Check(arr_105.Count == 4 && arr_105.Points[0].X == rwy_105.X && arr_105.Points[0].Y == rwy_105.Y &&
		arr_105.Points[3].X == bay4_105.X && arr_105.Points[3].Y == bay4_105.Y &&
		arr_105.Points[1].Y == dep_105.Points[2].Y && arr_105.Points[2].Y == dep_105.Points[1].Y,
		"10x5 arrival route reverses departure polyline back into bay stand");
	Vec3 const next_d1 = Taxiway_Next_Waypoint_Pure(bay4_105, -744.0, 1654.0, rwy_105, east_rad, true);
	Vec3 const next_d2 = Taxiway_Next_Waypoint_Pure(dep_105.Points[1], -744.0, 1654.0, rwy_105, east_rad, true);
	Vec3 const next_d3 = Taxiway_Next_Waypoint_Pure(dep_105.Points[2], -744.0, 1654.0, rwy_105, east_rad, true);
	Check(next_d1.X == bay4_105.X && next_d1.Y == dep_105.Points[1].Y &&
		next_d2.X == rwy_105.X && next_d2.Y == dep_105.Points[2].Y &&
		next_d3.X == rwy_105.X && next_d3.Y == rwy_105.Y,
		"10x5 stateless departure stepper visits stand -> taxiway -> threshold in order");
	Vec3 const next_a1 = Taxiway_Next_Waypoint_Pure(rwy_105, -744.0, 1654.0, rwy_105, east_rad, false);
	Vec3 const next_a2 = Taxiway_Next_Waypoint_Pure(arr_105.Points[1], -744.0, 1654.0, rwy_105, east_rad, false);
	Vec3 const next_a3 = Taxiway_Next_Waypoint_Pure(arr_105.Points[2], -744.0, 1654.0, rwy_105, east_rad, false);
	Check(next_a1.X == rwy_105.X && next_a1.Y == arr_105.Points[1].Y &&
		next_a2.X == bay4_105.X && next_a2.Y == arr_105.Points[2].Y &&
		next_a3.X == bay4_105.X && next_a3.Y == bay4_105.Y,
		"10x5 stateless arrival stepper visits threshold -> taxiway -> stand in order");

	// Air-to-air deterministic integer arithmetic: bounds, pursuit lead, break-off and re-engagement.
	Check(Isqrt64(0) == 0 && Isqrt64(1) == 1 && Isqrt64(65536) == 256 && Isqrt64(100000000LL) == 10000,
		"Isqrt64 returns exact integer roots across combat distances");

	PlayBounds const bounds = Make_Play_Bounds(101, 2, 4, 97, 95, 3);
	Check(bounds.Valid, "Make_Play_Bounds builds a valid diamond on standard skirmish map");
	Vec3 const inside{26112, 26112, 600};
	Vec3 const inside_c = Clamp_To_Bounds(inside, bounds);
	Check(inside_c.X == inside.X && inside_c.Y == inside.Y && inside_c.Z == inside.Z,
		"Clamp_To_Bounds leaves an interior waypoint untouched");
	Vec3 const outside{45000, 45000, 600};
	Vec3 const outside_c = Clamp_To_Bounds(outside, bounds);
	Check(outside_c.X + outside_c.Y <= bounds.SumMax && outside_c.X + outside_c.Y >= bounds.SumMin &&
		outside_c.X - outside_c.Y <= bounds.DiffMax && outside_c.X - outside_c.Y >= bounds.DiffMin,
		"Clamp_To_Bounds pulls an out-of-bounds waypoint back inside the diamond");

	Check(Air_Breakoff_Distance(0) == AIR_BREAKOFF_MIN_LEPTONS &&
		Air_Breakoff_Distance(120) > Air_Breakoff_Distance(40) &&
		Air_Breakoff_Distance(500) == AIR_BREAKOFF_MAX_LEPTONS,
		"Air_Breakoff_Distance scales with closing speed within min and max bounds");

	// Head-on at 61 lep/tick each (closing ~122) breaks off before collision; tail chase presses its advantage.
	Vec3 const jet_a{26000, 26000, 600};
	Vec3 const jet_b_headon{26000 + 600, 26000, 600};
	Check(Should_Break_Off(jet_a, 61 * 256, 0, 4096, 0, jet_b_headon, -61 * 256, 0, -4096, 0, 100, 101, 4),
		"head-on HTOL fighters closing at high speed break off before ramming");
	Vec3 const jet_b_tail{26000 + 500, 26000, 600};
	AirGeometry const g_tail = Compute_Air_Geometry(jet_a, 66 * 256, 0, 4096, 0, jet_b_tail, 61 * 256, 0, 4096, 0);
	Check(Has_Tail_Advantage(g_tail),
		"fighter behind enemy 3/9 line pointing at target holds tail advantage");
	Check(!Should_Break_Off(jet_a, 66 * 256, 0, 4096, 0, jet_b_tail, 61 * 256, 0, 4096, 0, 100, 101, 4),
		"tail-chasing HTOL fighter presses its advantage instead of breaking off at medium range");
	Vec3 const jet_b_tailpipe{26000 + 180, 26000, 600};
	Check(Should_Break_Off(jet_a, 66 * 256, 0, 4096, 0, jet_b_tailpipe, 61 * 256, 0, 4096, 0, 100, 101, 4),
		"tail chaser still pulls off inside the tail collision floor");
	Vec3 const jet_b_behind{26000 - 500, 26000, 600};
	Check(!Should_Break_Off(jet_a, 61 * 256, 0, 4096, 0, jet_b_behind, -61 * 256, 0, -4096, 0, 100, 101, 4),
		"target already astern does not trigger break-off beyond hard floor");
	Vec3 const jet_b_hard{26000 - 200, 26000, 600};
	Check(Should_Break_Off(jet_a, 61 * 256, 0, 4096, 0, jet_b_hard, 0, 0, 4096, 0, 100, 101, 4),
		"target inside hard collision floor always triggers break-off");

	// Lead pursuit aims ahead of a crossing target, directly at a hoverer, and stays inside bounds.
	Vec3 const crossing_tgt{26000, 24000, 600};
	Vec3 const lead_cross = Air_Pursuit_Point(jet_a, 61, crossing_tgt, 61 * 256, 0, 89, 1664, bounds);
	Check(lead_cross.X > crossing_tgt.X && lead_cross.Y == crossing_tgt.Y,
		"Air_Pursuit_Point leads ahead of a target crossing to the east");
	Vec3 const lead_hover = Air_Pursuit_Point(jet_a, 61, crossing_tgt, 0, 0, 89, 1664, bounds);
	Check(lead_hover.X == crossing_tgt.X && lead_hover.Y == crossing_tgt.Y,
		"Air_Pursuit_Point aims directly at a hovering target");

	// Symmetric head-on break-off splits into complementary roles (short tight hook vs long shallow slash), never mirrored.
	uint32_t const ph_a = Air_Pair_Hash(jet_a, jet_b_headon, 100, 101, 4);
	uint32_t const ph_b = Air_Pair_Hash(jet_b_headon, jet_a, 101, 100, 4);
	Check(ph_a == ph_b && Air_Pair_Role(100, 101, ph_a) != Air_Pair_Role(101, 100, ph_b),
		"symmetric head-on pair shares hash and takes opposite hook/extend roles");
	Vec3 const bp_a = Air_Breakoff_Point(jet_a, 4096, 0, jet_b_headon, -61 * 256, 0, -4096, 0, 100, 101, 4, bounds);
	Vec3 const bp_b = Air_Breakoff_Point(jet_b_headon, -4096, 0, jet_a, 61 * 256, 0, 4096, 0, 101, 100, 4, bounds);
	int const da = Isqrt64(int64_t(bp_a.X - jet_a.X) * (bp_a.X - jet_a.X) + int64_t(bp_a.Y - jet_a.Y) * (bp_a.Y - jet_a.Y));
	int const db = Isqrt64(int64_t(bp_b.X - jet_b_headon.X) * (bp_b.X - jet_b_headon.X) + int64_t(bp_b.Y - jet_b_headon.Y) * (bp_b.Y - jet_b_headon.Y));
	Check(std::abs(da - db) >= 512,
		"symmetric head-on break-off assigns distinctly different leg lengths (hook vs slash)");
	// Crossing geometry: jet behind target flying south across its nose hooks south onto its tail; jet ahead extends away.
	Vec3 const cross_tgt{26000 + 600, 26000 + 200, 600};
	Vec3 const bp_hook_tail = Air_Breakoff_Point(jet_a, 4096, 0, cross_tgt, 0, 61 * 256, 0, 4096, 100, 101, 4, bounds);
	Check(bp_hook_tail.Y > jet_a.Y,
		"crossing fighter behind target turns into target's flight direction to get on its tail");
	Vec3 const tgt_on_right{26000 + 600, 26000 + 300, 600};
	Vec3 const bp_away = Air_Breakoff_Point(jet_a, 4096, 0, tgt_on_right, 0, 0, 4096, 0, 100, 101, 4, bounds);
	Check(bp_away.Y < jet_a.Y,
		"break-off turns away from a hovering target offset to starboard");

	// Re-engagement lets long slash legs finish, ends at anchor or far separation, and snaps back when cleanly behind target.
	Vec3 const anchor_far{26000 + 1800, 26000 + 1000, 600};
	Check(!Should_End_Breakoff(jet_a, 4096, 0, anchor_far, jet_b_headon, -4096, 0),
		"break-off continues while still close to enemy and short of break-off anchor");
	Vec3 const at_anchor{anchor_far.X - 100, anchor_far.Y, 600};
	Check(Should_End_Breakoff(at_anchor, 4096, 0, anchor_far, at_anchor, -4096, 0),
		"break-off ends upon reaching the break-off anchor");
	Vec3 const enemy_far{26000 + AIR_REENGAGE_DIST_LEPTONS + 100, 26000, 600};
	Check(Should_End_Breakoff(jet_a, 4096, 0, anchor_far, enemy_far, -4096, 0),
		"break-off ends once clear beyond far re-engagement distance");
	Vec3 const enemy_ahead_same{26000 + 900, 26000, 600};
	Check(Should_End_Breakoff(jet_a, 4096, 0, anchor_far, enemy_ahead_same, 4096, 0),
		"break-off snaps back to pursuit once cleanly behind enemy 3/9 line at safe distance");

	return(Failures == 0 ? 0 : 1);
}
