/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for aerial-capable wheeled harvesters (AirHarv policy, flight poses, and offshore rig docking).

#include "airharv.h"

#include <cmath>
#include <cstdio>
#include <set>
#include <utility>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Test_Takeoff_Policy()
{
	// Non-aerial harvester never triggers aerial flight.
	Check(!AirHarv::Should_Take_Off(false, false, true, false, 500, false), "non-aerial harvester stays grounded");

	// Short same-zone travel stays on six wheels for in-field harvesting.
	Check(!AirHarv::Should_Take_Off(true, false, false, true, 0, false), "zero-distance move stays on wheels");
	Check(!AirHarv::Should_Take_Off(true, false, false, true, AirHarv::AIR_TRANSIT_TENTHS, false), "within-field harvest move stays on wheels");

	// Long haul, cross-water/cliff, or heading to an offshore aerial refinery lifts off.
	Check(AirHarv::Should_Take_Off(true, false, false, true, AirHarv::AIR_TRANSIT_TENTHS + 1, false), "long haul beyond threshold lifts off");
	Check(AirHarv::Should_Take_Off(true, false, false, false, 30, false), "different movement zone (water/cliff) lifts off");
	Check(AirHarv::Should_Take_Off(true, false, true, true, 10, false), "docking at offshore aerial refinery lifts off");

	// Ion storm grounds a wheeled craft on land, but allows an already-airborne/perched craft to keep flying/clear.
	Check(!AirHarv::Should_Take_Off(true, false, true, false, 300, true), "ion storm keeps grounded craft on wheels");
	Check(AirHarv::Should_Take_Off(true, true, false, false, 30, true), "already airborne or perched craft stays on air loco");
}

void Test_Capture_Spawn_And_Dock_Pair()
{
	// Free unit spawns exactly once on first capture by an active non-passive house.
	Check(AirHarv::Can_Capture_Spawn_Free_Unit(true, true, false, false), "first active capture spawns free aerial harvester");
	Check(!AirHarv::Can_Capture_Spawn_Free_Unit(true, true, true, false), "recapture does not mint a second free harvester");
	Check(!AirHarv::Can_Capture_Spawn_Free_Unit(true, true, false, true), "capture by passive house does not spawn free harvester");
	Check(!AirHarv::Can_Capture_Spawn_Free_Unit(false, true, false, false), "missing FreeUnit does not spawn");
	Check(!AirHarv::Can_Capture_Spawn_Free_Unit(true, false, false, false), "FreeUnitOnCapture=no does not spawn on capture");

	// Initial placement spawn for civilian aerial harvesters on offshore aerial refineries.
	Check(AirHarv::Can_Spawn_Initial_Aerial_Unit(true, true, true, false, false, false), "initial offshore rig placement spawns civilian aerial harvester");
	Check(!AirHarv::Can_Spawn_Initial_Aerial_Unit(true, true, true, false, true, false), "already-spawned rig does not spawn a second harvester");
	Check(!AirHarv::Can_Spawn_Initial_Aerial_Unit(true, true, true, true, false, false), "FreeUnitOnCapture=yes defers spawn to capture");
	Check(!AirHarv::Can_Spawn_Initial_Aerial_Unit(true, true, true, false, false, true), "map editor skips initial harvester spawn");
	Check(!AirHarv::Can_Spawn_Initial_Aerial_Unit(true, false, true, false, false, false), "non-aerial refinery skips initial aerial spawn");

	// Dock pairing separates aerial harvesters + offshore rigs from ground harvesters + refineries.
	Check(AirHarv::Is_Aerial_Dock_Pair(true, true, true), "aerial harvester + aerial refinery in Dock= pairs");
	Check(!AirHarv::Is_Aerial_Dock_Pair(false, true, true), "ground HARV rejected for aerial refinery");
	Check(!AirHarv::Is_Aerial_Dock_Pair(true, false, true), "ground refinery rejected as aerial dock");
	Check(!AirHarv::Is_Aerial_Dock_Pair(true, true, false), "unlisted building rejected as aerial dock");

	// Civilian/passive aerial harvester docks at both neutral and player-captured offshore rigs.
	Check(AirHarv::Can_Dock_At_Aerial_Refinery(true, true, true, true, true), "civilian aerial harvester docks at neutral rig");
	Check(AirHarv::Can_Dock_At_Aerial_Refinery(true, true, true, true, false), "civilian aerial harvester docks at captured player rig");
	Check(!AirHarv::Can_Dock_At_Aerial_Refinery(true, false, true, true, false), "player aerial harvester cannot dock at enemy rig");
	Check(AirHarv::Can_Dock_At_Aerial_Refinery(true, false, true, true, true), "player aerial harvester docks at allied rig");
	Check(!AirHarv::Can_Dock_At_Aerial_Refinery(false, true, true, true, false), "ground harvester cannot use civilian aerial dock rule");

	// Indestructibility guard applies only to immune aerial harvesters.
	Check(AirHarv::Is_Indestructible_Aerial_Harvester(true, true), "immune aerial harvester is indestructible");
	Check(!AirHarv::Is_Indestructible_Aerial_Harvester(true, false), "non-immune aerial harvester takes damage normally");
	Check(!AirHarv::Is_Indestructible_Aerial_Harvester(false, true), "non-aerial unit does not trigger aerial harvester guard");

	// Aerial harvesters docking at offshore aerial refineries bypass silo storage waits so
	// silos fill first and overflow converts directly to credits without stalling or bouncing.
	Check(AirHarv::Bypasses_Storage_Wait(true, true), "aerial harvester with aerial refinery dock bypasses storage wait");
	Check(!AirHarv::Bypasses_Storage_Wait(true, false), "aerial harvester without aerial refinery dock waits for storage");
	Check(!AirHarv::Bypasses_Storage_Wait(false, true), "ground harvester does not bypass storage wait");
	Check(!AirHarv::Bypasses_Storage_Wait(false, false), "non-aerial non-overflow unit does not bypass storage wait");

	// Captured (non-passive) offshore platforms refine 100% of every unloaded bail directly into
	// spendable credits with no silage cap; neutral/passive rigs still stockpile their capture tank.
	Check(AirHarv::Refines_Directly_To_Credits(true, true, false), "captured aerial refinery refines directly to credits");
	Check(!AirHarv::Refines_Directly_To_Credits(true, true, true), "neutral/passive aerial refinery stocks capture tank");
	Check(!AirHarv::Refines_Directly_To_Credits(false, true, false), "ground harvester does not use direct aerial refinement");
	Check(!AirHarv::Refines_Directly_To_Credits(true, false, false), "non-aerial building does not use direct aerial refinement");

	// Unload cadence honors HarvesterUnloadTime (90 frames under Definitive rules, matching ground HARV)
	// and falls back to DEFAULT_UNLOAD_FRAMES (90) when unset, never truncating to an instant 35-frame dump.
	Check(AirHarv::Unload_Duration_Frames(90) == 90, "aerial harvester honors Rule->HarvesterUnloadTime=90");
	Check(AirHarv::Unload_Duration_Frames(120) == 120, "aerial harvester honors longer custom unload time");
	Check(AirHarv::Unload_Duration_Frames(0) == AirHarv::DEFAULT_UNLOAD_FRAMES, "zero unload time defaults to 90 frames");
	Check(AirHarv::Unload_Duration_Frames(-10) == AirHarv::DEFAULT_UNLOAD_FRAMES, "negative unload time defaults to 90 frames");
	Check(AirHarv::UNLOAD_RELEASE_TICKS >= 4 && AirHarv::UNLOAD_RELEASE_TICKS <= 16, "post-dump release pause is realistic");
}

void Test_Holding_Hover_Slots()
{
	std::set<std::pair<int, int>> slots;
	for (int id = 0; id < 8; id++) {
		int dx = 0;
		int dy = 0;
		AirHarv::Holding_Hover_Offset(id, dx, dy);
		slots.emplace(dx, dy);
		double const dist = std::hypot(double(dx), double(dy));
		Check(dist >= 360.0 && dist <= 400.0, "holding hover slot lies on deterministic ring");
	}
	Check(slots.size() == 8, "all 8 holding hover slots are distinct");

	int dx_neg = 0, dy_neg = 0, dx_pos = 0, dy_pos = 0;
	AirHarv::Holding_Hover_Offset(-1, dx_neg, dy_neg);
	AirHarv::Holding_Hover_Offset(7, dx_pos, dy_pos);
	Check(dx_neg == dx_pos && dy_neg == dy_pos, "negative unit ID wraps deterministically into ring");

	// Open-water holding hover slots must stay strictly outside the rig superstructure on all 4 orientations.
	static constexpr int PADS[4][2] = {
		{  449, -170 },		// CAPLAT (CAPLATS)
		{ -170, -449 },		// CAPLATE
		{  170,  449 },		// CAPLATW
		{ -449,  170 },		// CAPLATN
	};
	for (int o = 0; o < 4; ++o) {
		std::set<std::pair<int, int>> open_slots;
		int ox = 0, oy = 0, fx = 0, fy = 0;
		AirHarv::Pad_Basis(PADS[o][0], PADS[o][1], ox, oy, fx, fy);
		for (int id = 0; id < 8; ++id) {
			int dx = 0, dy = 0;
			AirHarv::Holding_Hover_Coord_Offset(id, PADS[o][0], PADS[o][1], dx, dy);
			open_slots.emplace(dx, dy);
			int const rx = PADS[o][0] + dx;
			int const ry = PADS[o][1] + dy;
			int const local_out = rx * ox + ry * oy;
			Check(local_out >= 600, "open-water holding slot stays strictly outside rig superstructure");
		}
		Check(open_slots.size() == 8, "all 8 open-water holding slots are distinct");
	}
}

void Test_Landing_Alignment_Depth_And_Corridors()
{
	// Zero-collision parked headings for all 4 CAPLAT orientations (both shifted and legacy pad offsets).
	Check(AirHarv::Pad_Landing_Dir256( 449, -170) == 0,   "CAPLAT(S) landing heading is DIR_N (0)");
	Check(AirHarv::Pad_Landing_Dir256(-170, -449) == 192, "CAPLATE landing heading is DIR_W (192)");
	Check(AirHarv::Pad_Landing_Dir256( 170,  449) == 64,  "CAPLATW landing heading is DIR_E (64)");
	Check(AirHarv::Pad_Landing_Dir256(-449,  170) == 128, "CAPLATN landing heading is DIR_S (128)");
	Check(AirHarv::Pad_Landing_Dir256( 388, -154) == 0,   "legacy CAPLAT(S) offset resolves DIR_N");

	// Heading alignment handles wrap-around cleanly across 0/255.
	Check(AirHarv::Is_Heading_Aligned_For_Dock(0, 0), "exact heading is aligned");
	Check(AirHarv::Is_Heading_Aligned_For_Dock(252, 0), "wrap-around -4 Dir256 is aligned");
	Check(AirHarv::Is_Heading_Aligned_For_Dock(4, 0), "+4 Dir256 is aligned");
	Check(!AirHarv::Is_Heading_Aligned_For_Dock(64, 0), "90-degree heading mismatch waits before descending");
	Check(!AirHarv::Is_Heading_Aligned_For_Dock(128, 0), "180-degree heading mismatch waits before descending");

	// Exact 3D GPU-mesh depth-key lift: 0 on ground, -13 at pad height (34 px), never over-biased to -64/-96.
	Check(AirHarv::True_3D_Z_Adjust(0) == 0, "ground 3D Z_Adjust is 0");
	Check(AirHarv::True_3D_Z_Adjust(-5) == 0, "negative AGL clamps 3D Z_Adjust to 0");
	Check(AirHarv::True_3D_Z_Adjust(34) == -13, "perched 3D Z_Adjust at 34px (295 lep) is -13");
	Check(AirHarv::True_3D_Z_Adjust(44) == -16, "cruise 3D Z_Adjust at 44px (384 lep) is -16");
	Check(AirHarv::True_3D_Z_Adjust(34) > -20, "3D Z_Adjust avoids -64 tower bleed-through hack");

	// Simulate approach from 16 angles around all 4 CAPLAT orientations and verify every flight
	// reaches the helipad without ever entering the rig's 3D superstructure envelope [-400,340]x[-360,360].
	static constexpr int PADS[4][2] = {
		{  449, -170 },		// CAPLAT (CAPLATS)
		{ -170, -449 },		// CAPLATE
		{  170,  449 },		// CAPLATW
		{ -449,  170 },		// CAPLATN
	};
	constexpr double TWO_PI = 6.283185307179586;
	bool all_approaches_ok = true;
	bool all_departures_ok = true;

	for (int o = 0; o < 4; ++o) {
		int const rig_x = 10000;
		int const rig_y = 10000;
		int const pad_x = rig_x + PADS[o][0];
		int const pad_y = rig_y + PADS[o][1];
		int ox = 0, oy = 0, fx = 0, fy = 0;
		AirHarv::Pad_Basis(PADS[o][0], PADS[o][1], ox, oy, fx, fy);

		for (int a = 0; a < 16; ++a) {
			double const ang = TWO_PI * double(a) / 16.0;
			double px = double(rig_x) + std::cos(ang) * 1400.0;
			double py = double(rig_y) + std::sin(ang) * 1400.0;
			bool reached = false;
			bool clipped = false;
			double final_dir_dot = 0.0;

			for (int step = 0; step < 260; ++step) {
				double const dist_pad = std::hypot(double(pad_x) - px, double(pad_y) - py);
				if (dist_pad < 24.0) {
					reached = true;
					break;
				}
				int wp_x = pad_x, wp_y = pad_y;
				AirHarv::Compute_Rig_Approach_Waypoint(
					static_cast<int>(std::lround(px)), static_cast<int>(std::lround(py)),
					pad_x, pad_y, rig_x, rig_y, wp_x, wp_y);
				double const dx = double(wp_x) - px;
				double const dy = double(wp_y) - py;
				double const len = std::hypot(dx, dy);
				if (len > 1.0e-3) {
					double const mv = std::min(24.0, len);
					px += (dx / len) * mv;
					py += (dy / len) * mv;
					final_dir_dot = (dx * fx + dy * fy) / len;
				}
				double const lo = (px - rig_x) * ox + (py - rig_y) * oy;
				double const lf = (px - rig_x) * fx + (py - rig_y) * fy;
				if (lo > -400.0 && lo < 340.0 && lf > -360.0 && lf < 360.0) {
					clipped = true;
					break;
				}
			}
			if (!reached || clipped || final_dir_dot < 0.85) {
				all_approaches_ok = false;
			}

			// Departure from perched pad heading outward to 16 destinations around the rig.
			double dpx = double(pad_x);
			double dpy = double(pad_y);
			int const dst_x = rig_x + static_cast<int>(std::lround(std::cos(ang) * 1400.0));
			int const dst_y = rig_y + static_cast<int>(std::lround(std::sin(ang) * 1400.0));
			bool dep_reached = false;
			bool dep_clipped = false;
			for (int step = 0; step < 260; ++step) {
				if (std::hypot(double(dst_x) - dpx, double(dst_y) - dpy) < 28.0) {
					dep_reached = true;
					break;
				}
				int wp_x = dst_x, wp_y = dst_y;
				AirHarv::Compute_Rig_Avoidance_Waypoint(
					static_cast<int>(std::lround(dpx)), static_cast<int>(std::lround(dpy)),
					dst_x, dst_y, rig_x, rig_y, pad_x, pad_y, wp_x, wp_y);
				double const dx = double(wp_x) - dpx;
				double const dy = double(wp_y) - dpy;
				double const len = std::hypot(dx, dy);
				if (len > 1.0e-3) {
					double const mv = std::min(26.0, len);
					dpx += (dx / len) * mv;
					dpy += (dy / len) * mv;
				}
				double const lo = (dpx - rig_x) * ox + (dpy - rig_y) * oy;
				double const lf = (dpy - rig_y) * fy + (dpx - rig_x) * fx;
				if (lo > -400.0 && lo < 340.0 && lf > -360.0 && lf < 360.0) {
					dep_clipped = true;
					break;
				}
			}
			if (!dep_reached || dep_clipped) {
				all_departures_ok = false;
			}
		}
	}
	Check(all_approaches_ok, "all 64 rig approaches (4 orients x 16 angles) avoid rig and align nose-in");
	Check(all_departures_ok, "all 64 rig departures (4 orients x 16 angles) avoid rig superstructure");
}

void Test_Pose_Pitch_Downwash_And_Altitude()
{
	// Articulated HVA frames: 0 = ground harvest, 0..7 = collector fold, 7 = perched/stowed, 7..15 = gear retract + vane tilt.
	Check(AirHarv::Flight_Pose_Frame(-1, 0, 0, true, false) == AirHarv::POSE_GROUND_HARVEST, "harvesting on ground uses lowered collector (frame 0)");
	Check(AirHarv::Flight_Pose_Frame(-1, 0, 0, false, true) == AirHarv::POSE_GROUND_HARVEST, "driving on Tiberium uses lowered collector (frame 0)");
	Check(AirHarv::Flight_Pose_Frame(-1, 0, 0, false, false) == AirHarv::POSE_STOWED_WHEELS, "driving on clear ground stows collector (frame 7)");

	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_PRE_TAKEOFF, 0, 0, false, false) == 0, "pre-takeoff starts at frame 0");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_PRE_TAKEOFF, AirHarv::PRE_TAKEOFF_TICKS, 0, false, false) == AirHarv::POSE_STOWED_WHEELS, "pre-takeoff finishes at stowed collector (frame 7)");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_PERCHED, 0, 0, false, false) == AirHarv::POSE_STOWED_WHEELS, "perched on rig holds wheels down, collector up (frame 7)");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_ASCENDING, 0, 0, false, false) == AirHarv::POSE_STOWED_WHEELS, "liftoff starts at frame 7");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_ASCENDING, 0, AirHarv::GEAR_TRANSITION_LEPTONS, false, false) == AirHarv::POSE_CRUISE_FLIGHT, "full ascent reaches cruise frame 15");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_CRUISING, 0, 500, false, false) == AirHarv::POSE_CRUISE_FLIGHT, "cruise holds frame 15");
	Check(AirHarv::Flight_Pose_Frame(AirHarv::STATE_DESCENDING, 0, AirHarv::GEAR_TRANSITION_LEPTONS / 2, false, false) > AirHarv::POSE_STOWED_WHEELS
		&& AirHarv::Flight_Pose_Frame(AirHarv::STATE_DESCENDING, 0, AirHarv::GEAR_TRANSITION_LEPTONS / 2, false, false) < AirHarv::POSE_CRUISE_FLIGHT,
		"mid-descent interpolates gear/vane frame between 7 and 15");

	// Pitch only applies in cruise and scales with speed.
	Check(AirHarv::Flight_Pitch_Rad(AirHarv::STATE_HOVERING, 20.0, 20.0) == 0.0f, "hovering craft stays level");
	Check(AirHarv::Flight_Pitch_Rad(AirHarv::STATE_CRUISING, 0.0, 20.0) == 0.0f, "zero-speed cruise stays level");
	Check(AirHarv::Flight_Pitch_Rad(AirHarv::STATE_CRUISING, 20.0, 20.0) > 0.10f, "full-speed cruise pitches nose down");

	// Downwash disappears when perched or high, peaks near surface.
	Check(AirHarv::Downwash_Intensity(AirHarv::STATE_PERCHED, 0) == 0.0f, "perched craft produces no downwash");
	Check(AirHarv::Downwash_Intensity(AirHarv::STATE_PRE_TAKEOFF, 0) > 0.3f, "pre-takeoff spools visible downwash");
	Check(AirHarv::Downwash_Intensity(AirHarv::STATE_ASCENDING, 10) > AirHarv::Downwash_Intensity(AirHarv::STATE_ASCENDING, 150), "downwash fades smoothly with altitude");
	Check(AirHarv::Downwash_Intensity(AirHarv::STATE_CRUISING, AirHarv::DOWNWASH_HEIGHT_LEPTONS) == 0.0f, "downwash fades to zero above cutoff altitude");

	// Elevated helipad altitude adds cleanly to base terrain height.
	Check(AirHarv::Aerial_Dock_Z(104, 295) == 399, "aerial dock Z adds DockingAltitude to base height");
	Check(AirHarv::Aerial_Dock_Z(104, -50) == 104, "negative DockingAltitude clamps to zero");
}

} // namespace


int main()
{
	Test_Takeoff_Policy();
	Test_Capture_Spawn_And_Dock_Pair();
	Test_Holding_Hover_Slots();
	Test_Landing_Alignment_Depth_And_Corridors();
	Test_Pose_Pitch_Downwash_And_Altitude();

	if (Failures > 0) {
		std::printf("\n%d failure(s)\n", Failures);
		return 1;
	}
	std::printf("\nAll AirHarv checks passed.\n");
	return 0;
}
