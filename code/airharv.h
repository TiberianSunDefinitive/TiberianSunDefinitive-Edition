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
#include <cmath>

/*
 * Pure policy, flight-transition, and pose math for aerial-capable wheeled harvesters
 * (e.g. OLL OH-07 Orca Harvester) docking with offshore aerial refineries (CAPLAT*).
 * Free of engine headers so standalone CTests compile without game state.
 */
namespace AirHarv
{
	constexpr int AIR_TRANSIT_CELLS = 10;
	constexpr int AIR_TRANSIT_TENTHS = AIR_TRANSIT_CELLS * 10;
	constexpr int PRE_TAKEOFF_TICKS = 4;
	constexpr int HOLD_RADIUS_LEPTONS = 384;
	constexpr int GEAR_TRANSITION_LEPTONS = 200;
	constexpr int DOWNWASH_HEIGHT_LEPTONS = 260;

	constexpr int POSE_FRAME_COUNT = 16;
	constexpr int POSE_GROUND_HARVEST = 0;
	constexpr int POSE_STOWED_WHEELS = 7;
	constexpr int POSE_CRUISE_FLIGHT = 15;

	enum FlightState : int
	{
		STATE_PRE_TAKEOFF = 0,
		STATE_ASCENDING = 1,
		STATE_CRUISING = 2,
		STATE_HOVERING = 3,
		STATE_DESCENDING = 4,
		STATE_PERCHED = 5,
	};


	inline bool Should_Take_Off(
		bool is_aerial_harvester,
		bool already_airborne_or_perched,
		bool heading_to_aerial_dock,
		bool same_land_zone,
		int octile_tenths,
		bool ion_storm_active)
	{
		if (!is_aerial_harvester) {
			return false;
		}
		if (already_airborne_or_perched) {
			return true;
		}
		if (ion_storm_active) {
			return false;
		}
		if (heading_to_aerial_dock) {
			return true;
		}
		if (!same_land_zone) {
			return true;
		}
		return octile_tenths > AIR_TRANSIT_TENTHS;
	}


	inline bool Can_Capture_Spawn_Free_Unit(
		bool has_free_unit,
		bool free_unit_on_capture,
		bool already_spawned,
		bool new_owner_passive)
	{
		return has_free_unit && free_unit_on_capture && !already_spawned && !new_owner_passive;
	}


	inline bool Can_Spawn_Initial_Aerial_Unit(
		bool has_free_unit,
		bool is_aerial_refinery,
		bool unit_is_aerial_harvester,
		bool free_unit_on_capture,
		bool already_spawned,
		bool debug_map)
	{
		return !debug_map
			&& has_free_unit
			&& is_aerial_refinery
			&& unit_is_aerial_harvester
			&& !free_unit_on_capture
			&& !already_spawned;
	}


	inline bool Is_Aerial_Dock_Pair(
		bool unit_is_aerial_harvester,
		bool building_is_aerial_refinery,
		bool in_dock_list)
	{
		return unit_is_aerial_harvester && building_is_aerial_refinery && in_dock_list;
	}


	// A civilian/passive aerial harvester (e.g. Neutral OLL OH-07) can dock at any matching
	// active aerial refinery whether neutral or captured by a player; player-owned aerial
	// harvesters remain restricted to allied docks.
	inline bool Can_Dock_At_Aerial_Refinery(
		bool unit_is_aerial_harvester,
		bool unit_house_passive,
		bool building_is_aerial_refinery,
		bool in_dock_list,
		bool houses_allied)
	{
		if (!Is_Aerial_Dock_Pair(unit_is_aerial_harvester, building_is_aerial_refinery, in_dock_list)) {
			return false;
		}
		return houses_allied || unit_house_passive;
	}


	inline bool Is_Indestructible_Aerial_Harvester(bool is_aerial_harvester, bool is_immune)
	{
		return is_aerial_harvester && is_immune;
	}


	// Offshore aerial refineries convert overflow Tiberium directly into credits once owner
	// silos are full, so aerial harvesters docking there never stall waiting for silo room.
	inline bool Bypasses_Storage_Wait(bool is_aerial_harvester, bool has_aerial_refinery_dock)
	{
		return is_aerial_harvester && has_aerial_refinery_dock;
	}


	// Deterministic 8-slot holding ring around a busy offshore rig so queued craft never overlap.
	inline void Holding_Hover_Offset(int unit_id, int & dx, int & dy)
	{
		static constexpr int OFFSETS[8][2] = {
			{  HOLD_RADIUS_LEPTONS,    0 },
			{  272,  272 },
			{    0,  HOLD_RADIUS_LEPTONS },
			{ -272,  272 },
			{ -HOLD_RADIUS_LEPTONS,    0 },
			{ -272, -272 },
			{    0, -HOLD_RADIUS_LEPTONS },
			{  272, -272 },
		};
		int const slot = ((unit_id % 8) + 8) % 8;
		dx = OFFSETS[slot][0];
		dy = OFFSETS[slot][1];
	}


	// Maps flight phase and altitude to the 16-frame articulated HVA pose:
	//   0       = ground harvest (wheels down, collector lowered, vanes vertical)
	//   0..7    = collector folds 19 deg upward while wheels remain extended
	//   7       = perched / stowed on wheels (wheels down, collector up, vanes vertical)
	//   7..15   = wheels retract 550 mm into hull and outlet vanes angle 26 deg aft
	//   15      = full cruise flight
	inline int Flight_Pose_Frame(
		int state,
		int pre_tick,
		int height_above_surface,
		bool harvesting_on_ground,
		bool on_tiberium_ground)
	{
		switch (state) {
			case STATE_PRE_TAKEOFF: {
				int const clamped = std::clamp(pre_tick, 0, PRE_TAKEOFF_TICKS);
				return (clamped * POSE_STOWED_WHEELS) / PRE_TAKEOFF_TICKS;
			}
			case STATE_PERCHED:
				return POSE_STOWED_WHEELS;
			case STATE_CRUISING:
			case STATE_HOVERING:
				return POSE_CRUISE_FLIGHT;
			case STATE_ASCENDING:
			case STATE_DESCENDING: {
				int const h = std::clamp(height_above_surface, 0, GEAR_TRANSITION_LEPTONS);
				return POSE_STOWED_WHEELS + (h * (POSE_CRUISE_FLIGHT - POSE_STOWED_WHEELS)) / GEAR_TRANSITION_LEPTONS;
			}
			default:
				break;
		}
		if (harvesting_on_ground || on_tiberium_ground) {
			return POSE_GROUND_HARVEST;
		}
		return POSE_STOWED_WHEELS;
	}


	// How the parts of its model stand in such a frame, which may lie between two of them.
	struct FlightParts
	{
		float PickupRad = 0.0f;		// The collector's turn about its hinge, nose up negative.
		float VaneRad = 0.0f;		// The outlet vanes', their lower edges aft.
		float WheelLift = 0.0f;		// Mesh units, wheels and axles.
	};

	inline FlightParts Flight_Parts(float frame)
	{
		constexpr float DEG = 3.14159265358979f / 180.0f;
		auto const ease = [](float t) {
			t = std::clamp(t, 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		};
		float const fold = ease(frame / float(POSE_STOWED_WHEELS));
		float const gear = ease((frame - float(POSE_STOWED_WHEELS)) / float(POSE_CRUISE_FLIGHT - POSE_STOWED_WHEELS));
		return FlightParts{ -19.0f * DEG * fold, 26.0f * DEG * gear, 1.65f * gear };
	}


	// The frame shown on its way to the one above, which steps with the game: no faster than the collector folds before a take-off.
	inline float Flight_Pose_Step(float shown, float wanted, float seconds)
	{
		constexpr float FASTEST = 28.0f;	// Frames a second.
		constexpr float SETTLES = 0.09f;
		float const left = wanted - shown;
		if (std::fabs(left) < 0.01f || !(seconds > 0.0f)) {
			return (std::fabs(left) < 0.01f) ? wanted : shown;
		}
		return shown + std::clamp(left * (1.0f - std::exp(-seconds / SETTLES)), -FASTEST * seconds, FASTEST * seconds);
	}


	inline float Flight_Pitch_Rad(int state, double current_speed, double max_speed)
	{
		if (state != STATE_CRUISING || max_speed <= 0.0) {
			return 0.0f;
		}
		double const frac = std::clamp(current_speed / max_speed, 0.0, 1.0);
		return static_cast<float>(0.13 * frac);
	}


	inline float Downwash_Intensity(int state, int height_above_surface)
	{
		if (state == STATE_PERCHED) {
			return 0.0f;
		}
		if (state == STATE_PRE_TAKEOFF) {
			return 0.45f;
		}
		if (height_above_surface < 0 || height_above_surface >= DOWNWASH_HEIGHT_LEPTONS) {
			return 0.0f;
		}
		float const t = 1.0f - static_cast<float>(height_above_surface) / static_cast<float>(DOWNWASH_HEIGHT_LEPTONS);
		return t * t;
	}


	inline int Aerial_Dock_Z(int base_ground_z, int docking_altitude)
	{
		return base_ground_z + std::max(0, docking_altitude);
	}
}
