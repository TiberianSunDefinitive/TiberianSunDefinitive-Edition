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
	Test_Pose_Pitch_Downwash_And_Altitude();

	if (Failures > 0) {
		std::printf("\n%d failure(s)\n", Failures);
		return 1;
	}
	std::printf("\nAll AirHarv checks passed.\n");
	return 0;
}
