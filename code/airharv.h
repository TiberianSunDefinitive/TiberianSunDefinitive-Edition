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
#include <cstdlib>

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

	constexpr int DEFAULT_UNLOAD_FRAMES = 90;
	constexpr int UNLOAD_RELEASE_TICKS = 8;
	constexpr int DOCK_TAKEOFF_VERTICAL_LEPTONS = 120;
	constexpr int DOCK_ALIGN_HOLD_LEPTONS = 96;
	constexpr int DOCK_ALIGN_TOLERANCE_DIR256 = 8;
	constexpr int PAD_SURFACE_RADIUS_LEPTONS = 180;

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


	// Offshore aerial refineries never stall aerial harvesters waiting for silo room.
	inline bool Bypasses_Storage_Wait(bool is_aerial_harvester, bool has_aerial_refinery_dock)
	{
		return is_aerial_harvester && has_aerial_refinery_dock;
	}


	// Captured (non-passive) offshore aerial refineries refine every unloaded bail directly into
	// spendable credits with no silage cap; neutral/passive rigs still stockpile bails in their
	// own tank so capturing an active neutral rig pays out its stored Tiberium.
	inline bool Refines_Directly_To_Credits(
		bool is_aerial_harvester,
		bool is_aerial_refinery,
		bool recipient_is_passive)
	{
		return is_aerial_harvester && is_aerial_refinery && !recipient_is_passive;
	}


	// Full-load unload cadence for aerial harvesters: honors Rule->HarvesterUnloadTime (90 frames
	// in Definitive rules, matching ground HARV pacing) instead of truncating to an instant dump.
	inline int Unload_Duration_Frames(int rule_harvester_unload_time)
	{
		return (rule_harvester_unload_time > 0) ? rule_harvester_unload_time : DEFAULT_UNLOAD_FRAMES;
	}


	// Preferred parked/landing Dir256 heading parallel to the open-water edge of the cantilevered
	// helipad for all four CAPLAT orientations (S/E/W/N), keeping OH07's long axis clear of the
	// rig's jackhouse tower, ops block, crane, and flagpole.
	inline int Pad_Landing_Dir256(int pad_dx, int pad_dy)
	{
		if (std::abs(pad_dx) >= std::abs(pad_dy)) {
			return (pad_dx >= 0) ? 0 : 128;		// CAPLAT(S): DIR_N (0), CAPLATN: DIR_S (128)
		}
		return (pad_dy < 0) ? 192 : 64;			// CAPLATE: DIR_W (192), CAPLATW: DIR_E (64)
	}


	// Exact integer orthonormal basis for an offshore rig centered at its BuildingClass::Center_Coord:
	//   out = unit vector from rig body outward across the cantilevered helipad into open water
	//   fwd = unit vector along the landing heading (Pad_Landing_Dir256)
	inline void Pad_Basis(int pad_dx, int pad_dy, int & out_x, int & out_y, int & fwd_x, int & fwd_y)
	{
		switch (Pad_Landing_Dir256(pad_dx, pad_dy)) {
			case 0:		// DIR_N (CAPLAT / CAPLATS)
				fwd_x = 0; fwd_y = -1;
				out_x = 1; out_y = 0;
				break;
			case 64:	// DIR_E (CAPLATW)
				fwd_x = 1; fwd_y = 0;
				out_x = 0; out_y = 1;
				break;
			case 128:	// DIR_S (CAPLATN)
				fwd_x = 0; fwd_y = 1;
				out_x = -1; out_y = 0;
				break;
			default:	// DIR_W (192, CAPLATE)
				fwd_x = -1; fwd_y = 0;
				out_x = 0; out_y = -1;
				break;
		}
	}


	inline bool Is_Heading_Aligned_For_Dock(
		int current_dir256,
		int target_dir256,
		int tolerance = DOCK_ALIGN_TOLERANCE_DIR256)
	{
		int d = ((current_dir256 - target_dir256) % 256 + 256) % 256;
		if (d > 128) {
			d = 256 - d;
		}
		return d <= std::max(0, tolerance);
	}


	// Exact 3D GPU-mesh depth-key lift for an elevated craft: matches fs_gpumesh.sc's Mesh_Key_Lift
	// (4/3 - 1 = 1/3 key per elevated pixel) plus a 1-key floor() rounding margin so perched wheels
	// sit crisply on the 3D helipad without z-fighting while rig towers/derrick still occlude properly.
	inline int True_3D_Z_Adjust(int agl_px)
	{
		if (agl_px <= 0) {
			return 0;
		}
		return -((agl_px + 2) / 3) - 1;
	}


	// Deterministic 8-slot open-water holding arc outside a busy rig's helipad, keeping queued
	// craft strictly clear of the rig superstructure on all four CAPLAT orientations.
	inline void Holding_Hover_Coord_Offset(int unit_id, int pad_dx, int pad_dy, int & out_dx, int & out_dy)
	{
		static constexpr int LOCAL_SLOTS[8][2] = {
			{ 260,    0 },
			{ 240,  200 },
			{ 240, -200 },
			{ 200,  360 },
			{ 200, -360 },
			{ 400,  120 },
			{ 400, -120 },
			{ 420,    0 },
		};
		int ox = 1, oy = 0, fx = 0, fy = -1;
		Pad_Basis(pad_dx, pad_dy, ox, oy, fx, fy);
		int const slot = ((unit_id % 8) + 8) % 8;
		int const lo = LOCAL_SLOTS[slot][0];
		int const lf = LOCAL_SLOTS[slot][1];
		out_dx = lo * ox + lf * fx;
		out_dy = lo * oy + lf * fy;
	}


	// Liang-Barsky 2D segment vs axis-aligned box intersection test.
	inline bool Segment_Hits_Box(
		double x0, double y0,
		double x1, double y1,
		double min_x, double min_y,
		double max_x, double max_y)
	{
		double const dx = x1 - x0;
		double const dy = y1 - y0;
		double t0 = 0.0;
		double t1 = 1.0;
		double const p[4] = { -dx, dx, -dy, dy };
		double const q[4] = { x0 - min_x, max_x - x0, y0 - min_y, max_y - y0 };
		for (int i = 0; i < 4; ++i) {
			if (p[i] == 0.0) {
				if (q[i] < 0.0) {
					return false;
				}
			} else {
				double const t = q[i] / p[i];
				if (p[i] < 0.0) {
					if (t > t1) return false;
					if (t > t0) t0 = t;
				} else {
					if (t < t0) return false;
					if (t < t1) t1 = t;
				}
			}
		}
		return t0 <= t1;
	}


	// Shortest collision-free detour around the rig's 3D superstructure box in local (out, fwd)
	// leptons using its 4 clear perimeter corners. Returns true when routing via a corner waypoint.
	inline bool Route_Around_Rig_Box_Local(
		double po, double pf,
		double to, double tf,
		double & wpo, double & wpf,
		double box_max_o = 420.0)
	{
		// Superstructure envelope in rig-local (out, fwd) leptons, padded to absorb OH-07's
		// VTOL turn radius around the derrick, 4 jackhouse towers, ops block, crane, and flagpole.
		constexpr double BOX_MIN_O = -480.0;
		double const BOX_MAX_O = std::max(350.0, box_max_o);
		constexpr double BOX_MIN_F = -440.0;
		constexpr double BOX_MAX_F =  440.0;

		if (to > BOX_MIN_O && to < BOX_MAX_O && tf > BOX_MIN_F && tf < BOX_MAX_F) {
			wpo = to;
			wpf = tf;
			return false;
		}
		if (!Segment_Hits_Box(po, pf, to, tf, BOX_MIN_O, BOX_MIN_F, BOX_MAX_O, BOX_MAX_F)) {
			wpo = to;
			wpf = tf;
			return false;
		}

		// 4 perimeter corners strictly outside the padded superstructure box: NE, SE, SW, NW.
		double const east_c = std::max(560.0, BOX_MAX_O + 140.0);
		double const corners[4][2] = {
			{ east_c,  560.0 },
			{ east_c, -560.0 },
			{ -580.0, -560.0 },
			{ -580.0,  560.0 },
		};
		constexpr double INF = 1.0e18;
		double d_to_dest[4];
		for (int i = 0; i < 4; ++i) {
			double const cx = corners[i][0];
			double const cy = corners[i][1];
			d_to_dest[i] = Segment_Hits_Box(cx, cy, to, tf, BOX_MIN_O, BOX_MIN_F, BOX_MAX_O, BOX_MAX_F)
				? INF
				: std::hypot(to - cx, tf - cy);
		}
		// Relax along the 4 perimeter edges (3 passes covers all paths on a 4-cycle).
		for (int pass = 0; pass < 3; ++pass) {
			for (int i = 0; i < 4; ++i) {
				int const prev = (i + 3) & 3;
				int const next = (i + 1) & 3;
				double const d_prev = std::hypot(corners[i][0] - corners[prev][0], corners[i][1] - corners[prev][1]) + d_to_dest[prev];
				double const d_next = std::hypot(corners[i][0] - corners[next][0], corners[i][1] - corners[next][1]) + d_to_dest[next];
				d_to_dest[i] = std::min(d_to_dest[i], std::min(d_prev, d_next));
			}
		}

		bool const inside_box = (po > BOX_MIN_O && po < BOX_MAX_O && pf > BOX_MIN_F && pf < BOX_MAX_F);
		int best = -1;
		double best_cost = INF;
		for (int i = 0; i < 4; ++i) {
			double const cx = corners[i][0];
			double const cy = corners[i][1];
			double const dist_here = std::hypot(cx - po, cy - pf);
			if (dist_here < 80.0) {
				continue;
			}
			if (!inside_box && Segment_Hits_Box(po, pf, cx, cy, BOX_MIN_O, BOX_MIN_F, BOX_MAX_O, BOX_MAX_F)) {
				continue;
			}
			double const cost = dist_here + d_to_dest[i];
			if (cost < best_cost) {
				best_cost = cost;
				best = i;
			}
		}
		if (best < 0) {
			// Fallback: push directly outward to the nearest perimeter corner.
			for (int i = 0; i < 4; ++i) {
				double const dist_here = std::hypot(corners[i][0] - po, corners[i][1] - pf);
				if (dist_here >= 32.0 && dist_here + d_to_dest[i] < best_cost) {
					best_cost = dist_here + d_to_dest[i];
					best = i;
				}
			}
		}
		if (best < 0) {
			wpo = to;
			wpf = tf;
			return false;
		}
		wpo = corners[best][0];
		wpf = corners[best][1];
		return true;
	}


	// Computes a collision-free approach steering point for docking at an offshore rig.
	// Routes around the rig superstructure over open water and lines up on a final-approach gate
	// aft of the helipad along Pad_Landing_Dir256 so OH07 arrives nose-aligned with zero clipping.
	// Returns true when detouring to an intermediate waypoint, false when on final straight-in to pad.
	inline bool Compute_Rig_Approach_Waypoint(
		int pos_x, int pos_y,
		int pad_x, int pad_y,
		int rig_x, int rig_y,
		int & wp_x, int & wp_y)
	{
		int const pad_dx = pad_x - rig_x;
		int const pad_dy = pad_y - rig_y;
		int ox = 1, oy = 0, fx = 0, fy = -1;
		Pad_Basis(pad_dx, pad_dy, ox, oy, fx, fy);

		double const pdo = double(pad_dx * ox + pad_dy * oy);
		double const pdf = double(pad_dx * fx + pad_dy * fy);
		double const rx = double(pos_x - rig_x);
		double const ry = double(pos_y - rig_y);
		double const po = rx * ox + ry * oy;
		double const pf = rx * fx + ry * fy;

		// Already immediately over the helipad or lined up inside the open-water final corridor.
		if (std::hypot(po - pdo, pf - pdf) <= 40.0) {
			wp_x = pad_x;
			wp_y = pad_y;
			return false;
		}
		if (po >= pdo - 24.0
			&& std::fabs(po - pdo) <= 120.0
			&& pf <= pdf + 8.0
			&& pf >= pdf - 460.0
			&& (pdf - pf) >= std::fabs(po - pdo) * 1.8) {
			wp_x = pad_x;
			wp_y = pad_y;
			return false;
		}

		// South open-water lineup gate (strictly east of the padded rig box so turning onto
		// final never clips the jackhouse tower or ops block). If north of the pad on the
		// open-water side, swing wide east first using a monotonic half-slope cone boundary.
		double const box_max_o = std::min(420.0, pdo - 24.0);
		double const gate_o = pdo + 70.0;
		double const gate_f = pdf - 400.0;
		double wpo = pdo;
		double wpf = pdf;
		if (pf > pdf - 20.0 && po >= box_max_o && (po - (pdo + 190.0)) < (pf - (pdf - 20.0)) * 0.5) {
			wpo = pdo + 280.0;
			wpf = gate_f + 40.0;
		} else {
			Route_Around_Rig_Box_Local(po, pf, gate_o, gate_f, wpo, wpf, box_max_o);
		}

		wp_x = rig_x + static_cast<int>(std::lround(wpo * ox + wpf * fx));
		wp_y = rig_y + static_cast<int>(std::lround(wpo * oy + wpf * fy));
		return true;
	}


	// Computes a collision-free departure/transit steering point around a nearby offshore rig's
	// superstructure when NOT docking at it. Returns true if detouring, false if straight line is clear.
	inline bool Compute_Rig_Avoidance_Waypoint(
		int pos_x, int pos_y,
		int dest_x, int dest_y,
		int rig_x, int rig_y,
		int pad_x, int pad_y,
		int & wp_x, int & wp_y)
	{
		if (std::hypot(double(dest_x - pos_x), double(dest_y - pos_y)) <= 64.0) {
			wp_x = dest_x;
			wp_y = dest_y;
			return false;
		}
		int const pad_dx = pad_x - rig_x;
		int const pad_dy = pad_y - rig_y;
		int ox = 1, oy = 0, fx = 0, fy = -1;
		Pad_Basis(pad_dx, pad_dy, ox, oy, fx, fy);

		double const pdo = double(pad_dx * ox + pad_dy * oy);
		double const rx = double(pos_x - rig_x);
		double const ry = double(pos_y - rig_y);
		double const dx = double(dest_x - rig_x);
		double const dy = double(dest_y - rig_y);
		double const po = rx * ox + ry * oy;
		double const pf = rx * fx + ry * fy;
		double const to = dx * ox + dy * oy;
		double const tf = dx * fx + dy * fy;

		double wpo = to;
		double wpf = tf;
		double const box_max_o = std::min(420.0, pdo - 24.0);
		if (!Route_Around_Rig_Box_Local(po, pf, to, tf, wpo, wpf, box_max_o)) {
			wp_x = dest_x;
			wp_y = dest_y;
			return false;
		}
		wp_x = rig_x + static_cast<int>(std::lround(wpo * ox + wpf * fx));
		wp_y = rig_y + static_cast<int>(std::lround(wpo * oy + wpf * fy));
		return true;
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
