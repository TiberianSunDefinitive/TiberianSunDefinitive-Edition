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

	return(Failures == 0 ? 0 : 1);
}
