/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#pragma once

#ifndef HTOL_PURE_ONLY
#include "coord.h"
#include "face.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
 * Pure fixed-wing HTOL (Horizontal Takeoff & Landing) flight pattern, runway rollout/takeoff
 * geometry, and airborne orbit calculations. Core math compiles standalone under HTOL_PURE_ONLY
 * for unit tests (tests/htol) without engine headers.
 */
enum HTOLPhaseType {
	HTOL_NONE = 0,
	HTOL_TAKEOFF_ROLL,
	HTOL_DOWNWIND,
	HTOL_BASE,
	HTOL_FINAL_GLIDE,
	HTOL_ROLLOUT,
};

namespace HTOL
{
	constexpr int TAKEOFF_ROLL_LEPTONS = 384;         // Horizontal runway ground roll distance before liftoff (~1.5 cells)
	constexpr int PATTERN_FINAL_LEPTONS = 768;        // Final approach glide length behind threshold (3 cells)
	constexpr int PATTERN_DOWNWIND_OFFSET = 768;      // Lateral downwind offset from runway centerline (3 cells)
	constexpr int WAYPOINT_REACHED_LEPTONS = 192;     // Capture radius for pattern corners
	constexpr int FINAL_ALIGN_LATERAL_LEPTONS = 144;  // Max lateral error from centerline to capture final glide
	constexpr int TOUCHDOWN_TOLERANCE_LEPTONS = 96;   // Longitudinal tolerance ahead/before threshold to flare onto rollout
	constexpr int ROLLOUT_DONE_LEPTONS = 48;          // Capture radius around pad Docking_Coord() to finish taxi
	constexpr int ORBIT_RADIUS_LEPTONS = 640;         // Airborne holding circle radius (~2.5 cells)
	constexpr int AIR_BREAKOFF_MIN_LEPTONS = 384;     // Base closing trigger for non-tail break-off (1.5 cells)
	constexpr int AIR_BREAKOFF_HARD_LEPTONS = 320;    // Hard separation floor when not tail-chasing (1.25 cells)
	constexpr int AIR_BREAKOFF_TAIL_HARD_LEPTONS = 224; // Hard collision floor while on an enemy's tail (0.875 cells)
	constexpr int AIR_BREAKOFF_TAIL_MIN_LEPTONS = 320;  // Tail-chase overshoot pull-off when closing fast (1.25 cells)
	constexpr int AIR_BREAKOFF_MAX_LEPTONS = 832;     // Max base head-on trigger before role offset (3.25 cells)
	constexpr int AIR_BREAKOFF_EXTEND_LEPTONS = 1280; // Default extension distance on break-off (5 cells)
	constexpr int AIR_BREAKOFF_REACH_LEPTONS = 384;   // Capture radius around break-off waypoint (1.5 cells)
	constexpr int AIR_REENGAGE_DIST_LEPTONS = 2304;   // Max separation cutoff so long slash legs complete (9 cells)
	constexpr int AIR_LEAD_MAX_TICKS = 20;
	constexpr int AIR_MAP_MARGIN_CELLS = 3;
	constexpr double TAKEOFF_PITCH_RAD = 0.22;        // Nose-up climbout pitch
	constexpr double FINAL_PITCH_RAD = 0.06;          // Slight nose-down glide slope pitch
	constexpr double PI = 3.14159265358979323846;

	inline bool Is_Turnaround_Runway(int threshold_offset)
	{
		return(threshold_offset >= 0);
	}

	inline int Takeoff_Roll_For(int threshold_offset)
	{
		return(threshold_offset > 0 ? std::max(TAKEOFF_ROLL_LEPTONS, threshold_offset) : TAKEOFF_ROLL_LEPTONS);
	}

	inline double Approach_Rad(double rad, int threshold_offset)
	{
		return(Is_Turnaround_Runway(threshold_offset) ? (rad + PI) : rad);
	}

	inline double Approach_Threshold_Along(int threshold_offset)
	{
		return(Is_Turnaround_Runway(threshold_offset) ? -(double)threshold_offset : (double)threshold_offset);
	}

	struct Vec3
	{
		int X;
		int Y;
		int Z;
	};

	struct PureWaypoints
	{
		Vec3 PadCenter;
		Vec3 Threshold;
		Vec3 FinalEntry;
		Vec3 BasePoint;
		Vec3 DownwindPoint;
		Vec3 TakeoffExit;
	};

	// Matches DirType::From_Dir256 / DirType::As_Radian in face.h cleanly without engine headers.
	inline double Dir256_To_Radian(int dir256)
	{
		int const facing16 = (int)(short)((dir256 & 0xFF) << 8);
		return((double)(facing16 - 16383) * -(PI * 2.0 / 65534.0));
	}

	// Forward unit vector in world Coord XY (matches Move_Coord: X += cos(rad)*d, Y -= sin(rad)*d).
	inline void Runway_Axes_Rad(double rad, double & fwd_x, double & fwd_y, double & right_x, double & right_y)
	{
		fwd_x = std::cos(rad);
		fwd_y = -std::sin(rad);
		// +90 deg clockwise in binary facing (DIR_N->DIR_E) maps to rad - pi/2 -> (-fwd_y, fwd_x).
		right_x = -fwd_y;
		right_y = fwd_x;
	}

	inline Vec3 Offset_In_Runway_Frame_Pure(Vec3 const & origin, double rad, double along, double lateral, int z)
	{
		double fx = 0.0, fy = 0.0, rx = 0.0, ry = 0.0;
		Runway_Axes_Rad(rad, fx, fy, rx, ry);
		return(Vec3{
			(int)std::lround((double)origin.X + fx * along + rx * lateral),
			(int)std::lround((double)origin.Y + fy * along + ry * lateral),
			z});
	}

	inline void Runway_Projection_Pure(Vec3 const & pos, Vec3 const & pad, double rad, double & out_along, double & out_lateral)
	{
		double fx = 0.0, fy = 0.0, rx = 0.0, ry = 0.0;
		Runway_Axes_Rad(rad, fx, fy, rx, ry);
		double const dx = (double)pos.X - (double)pad.X;
		double const dy = (double)pos.Y - (double)pad.Y;
		out_along = dx * fx + dy * fy;
		out_lateral = dx * rx + dy * ry;
	}

	inline bool Choose_Pattern_Side_Pure(Vec3 const & aircraft_pos, Vec3 const & pad, double rad)
	{
		double along = 0.0, lateral = 0.0;
		Runway_Projection_Pure(aircraft_pos, pad, rad, along, lateral);
		return(lateral < 0.0);
	}

	inline PureWaypoints Compute_Runway_Waypoints_Pure(
		Vec3 const & pad,
		double rad,
		int threshold_offset,
		int flight_level,
		bool left_pattern)
	{
		double const side = left_pattern ? -1.0 : 1.0;
		int const cruise_z = pad.Z + flight_level;
		int const final_z = pad.Z + (flight_level * 2) / 3;
		double const app_rad = Approach_Rad(rad, threshold_offset);
		double const app_thresh = Approach_Threshold_Along(threshold_offset);
		double const final_entry_along = app_thresh - (double)PATTERN_FINAL_LEPTONS;

		PureWaypoints wp;
		wp.PadCenter = pad;
		wp.Threshold = Offset_In_Runway_Frame_Pure(pad, app_rad, app_thresh, 0.0, pad.Z);
		wp.FinalEntry = Offset_In_Runway_Frame_Pure(pad, app_rad, final_entry_along, 0.0, final_z);
		wp.BasePoint = Offset_In_Runway_Frame_Pure(pad, app_rad, final_entry_along, side * (double)PATTERN_DOWNWIND_OFFSET, final_z);
		wp.DownwindPoint = Offset_In_Runway_Frame_Pure(pad, app_rad, 0.0, side * (double)PATTERN_DOWNWIND_OFFSET, cruise_z);
		wp.TakeoffExit = Offset_In_Runway_Frame_Pure(pad, rad, (double)Takeoff_Roll_For(threshold_offset), 0.0, pad.Z);
		return(wp);
	}

	inline int Final_Glide_Height_Pure(Vec3 const & pos, Vec3 const & pad, double rad, int threshold_offset, int entry_agl)
	{
		double along = 0.0, lateral = 0.0;
		Runway_Projection_Pure(pos, pad, Approach_Rad(rad, threshold_offset), along, lateral);
		double const remaining = Approach_Threshold_Along(threshold_offset) - along;
		if (remaining <= 0.0) {
			return(0);
		}
		double const frac = std::clamp(remaining / (double)PATTERN_FINAL_LEPTONS, 0.0, 1.0);
		return((int)std::lround(frac * (double)std::max(entry_agl, 0)));
	}

	inline Vec3 Next_Orbit_Waypoint_Pure(Vec3 const & aircraft_pos, Vec3 const & anchor, int flight_level, int radius_leptons)
	{
		double const dx = (double)aircraft_pos.X - (double)anchor.X;
		double const dy = (double)aircraft_pos.Y - (double)anchor.Y;
		double const theta = (dx == 0.0 && dy == 0.0) ? 0.0 : std::atan2(dy, dx);
		double const lead = theta + 0.60;
		return(Vec3{
			(int)std::lround((double)anchor.X + std::cos(lead) * (double)radius_leptons),
			(int)std::lround((double)anchor.Y + std::sin(lead) * (double)radius_leptons),
			anchor.Z + flight_level});
	}

	// Nose-out parking heading facing the taxiway/runway (+90 deg clockwise from RunwayFacing).
	inline int Stand_Parking_Facing_Dir256(int runway_dir256)
	{
		return((runway_dir256 + 64) & 0xFF);
	}

	// Taxiway lateral offset in runway frame (fraction 0.52 from runway toward stand matches by=150 between by=52 and by=241).
	inline double Taxiway_Lateral_Offset(double stand_lateral)
	{
		if (std::abs(stand_lateral) < 512.0) {
			return(stand_lateral);
		}
		return(stand_lateral * 0.52);
	}

	struct TaxiwayRoute
	{
		int Count = 0;
		Vec3 Points[4] = {};
	};

	// Deterministic 10x5 taxiway polyline between a bay stand and the runway threshold.
	inline TaxiwayRoute Taxiway_Waypoints_Pure(
		Vec3 const & stand,
		Vec3 const & runway,
		double runway_rad,
		bool departing)
	{
		double along = 0.0, lateral = 0.0;
		Runway_Projection_Pure(stand, runway, runway_rad, along, lateral);
		TaxiwayRoute route;
		if (std::abs(lateral) < 512.0) {
			route.Count = 2;
			route.Points[0] = departing ? stand : runway;
			route.Points[1] = departing ? runway : stand;
			return(route);
		}
		double const taxi_lat = Taxiway_Lateral_Offset(lateral);
		Vec3 const stand_lane = Offset_In_Runway_Frame_Pure(runway, runway_rad, along, taxi_lat, stand.Z);
		Vec3 const rwy_lane = Offset_In_Runway_Frame_Pure(runway, runway_rad, 0.0, taxi_lat, runway.Z);
		route.Count = 4;
		if (departing) {
			route.Points[0] = stand;
			route.Points[1] = stand_lane;
			route.Points[2] = rwy_lane;
			route.Points[3] = runway;
		} else {
			route.Points[0] = runway;
			route.Points[1] = rwy_lane;
			route.Points[2] = stand_lane;
			route.Points[3] = stand;
		}
		return(route);
	}

	// Next steering waypoint along the dedicated taxiway polyline (stateless & save/load safe).
	inline Vec3 Taxiway_Next_Waypoint_Pure(
		Vec3 const & here,
		double stand_lateral,
		double stand_along,
		Vec3 const & runway,
		double runway_rad,
		bool departing)
	{
		double along = 0.0, lateral = 0.0;
		Runway_Projection_Pure(here, runway, runway_rad, along, lateral);
		if (std::abs(stand_lateral) < 512.0) {
			if (departing) {
				Vec3 const target = Offset_In_Runway_Frame_Pure(runway, runway_rad, along, 0.0, here.Z);
				double dx = (double)here.X - (double)target.X;
				double dy = (double)here.Y - (double)target.Y;
				return((dx * dx + dy * dy <= 4.0) ? Vec3{runway.X, runway.Y, here.Z} : target);
			}
			Vec3 const target = Offset_In_Runway_Frame_Pure(runway, runway_rad, stand_along, lateral, here.Z);
			double dx = (double)here.X - (double)target.X;
			double dy = (double)here.Y - (double)target.Y;
			return((dx * dx + dy * dy <= 4.0) ? Offset_In_Runway_Frame_Pure(runway, runway_rad, stand_along, stand_lateral, here.Z) : target);
		}
		double const taxi_lat = Taxiway_Lateral_Offset(stand_lateral);
		double const side = (stand_lateral < 0.0) ? -1.0 : 1.0;
		if (departing) {
			if (std::abs(along) > 10.0) {
				if (side * (lateral - taxi_lat) > 8.0) {
					return(Offset_In_Runway_Frame_Pure(runway, runway_rad, along, taxi_lat, here.Z));
				}
				return(Offset_In_Runway_Frame_Pure(runway, runway_rad, 0.0, taxi_lat, here.Z));
			}
			return(Vec3{runway.X, runway.Y, here.Z});
		}
		if (std::abs(along - stand_along) > 10.0) {
			if (side * lateral < side * taxi_lat - 8.0) {
				return(Offset_In_Runway_Frame_Pure(runway, runway_rad, 0.0, taxi_lat, here.Z));
			}
			return(Offset_In_Runway_Frame_Pure(runway, runway_rad, stand_along, taxi_lat, here.Z));
		}
		return(Offset_In_Runway_Frame_Pure(runway, runway_rad, stand_along, stand_lateral, here.Z));
	}

	inline int Isqrt64(int64_t n)
	{
		if (n <= 0) {
			return(0);
		}
		uint64_t value = static_cast<uint64_t>(n);
		uint64_t res = 0;
		uint64_t bit = uint64_t(1) << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= res + bit) {
				value -= res + bit;
				res = (res >> 1) + bit;
			} else {
				res >>= 1;
			}
			bit >>= 2;
		}
		return(static_cast<int>(res));
	}

	struct PlayBounds
	{
		int SumMin = 0;
		int SumMax = 0;
		int DiffMin = 0;
		int DiffMax = 0;
		bool Valid = false;
	};

	// Isometric local-radar diamond bounds in leptons, inset by margin_cells so waypoints stay playable.
	inline PlayBounds Make_Play_Bounds(int map_w, int loc_x, int loc_y, int loc_w, int loc_h, int margin_cells = AIR_MAP_MARGIN_CELLS)
	{
		PlayBounds b;
		int const smin = (map_w + 2 * (loc_y + margin_cells) + 2) * 256;
		int const smax = (map_w + 2 * (loc_y + loc_h - margin_cells)) * 256;
		int const dmin = (2 * (loc_x + margin_cells) - map_w) * 256;
		int const dmax = (2 * (loc_x + loc_w - margin_cells) - map_w) * 256;
		if (smin <= smax && dmin <= dmax) {
			b.SumMin = smin;
			b.SumMax = smax;
			b.DiffMin = dmin;
			b.DiffMax = dmax;
			b.Valid = true;
		}
		return(b);
	}

	inline Vec3 Clamp_To_Bounds(Vec3 p, PlayBounds const & b)
	{
		if (!b.Valid) {
			return(p);
		}
		int const s = std::clamp(p.X + p.Y, b.SumMin, b.SumMax);
		int const d = std::clamp(p.X - p.Y, b.DiffMin, b.DiffMax);
		p.X = (s + d) / 2;
		p.Y = (s - d) / 2;
		return(p);
	}

	inline uint32_t Air_Pass_Mix(int a, int b, int c, int d)
	{
		uint32_t h = static_cast<uint32_t>(a) * 2654435761u;
		h ^= static_cast<uint32_t>(b) * 2246822519u;
		h = (h ^ (h >> 15)) * 3266489917u;
		h ^= static_cast<uint32_t>(c) * 668265263u;
		h ^= static_cast<uint32_t>(d) * 374761393u;
		h ^= h >> 13;
		h *= 1274126177u;
		return(h ^ (h >> 16));
	}

	struct AirGeometry
	{
		int Dist = 0;
		int NoseToTgtQ12 = 0;   // +4096 when target is dead ahead
		int LatQ12 = 0;         // +4096 when target is dead right, -4096 dead left
		int BehindTgtQ12 = 0;   // +4096 when self is directly behind target's tail
		int SameWayQ12 = 0;     // +4096 parallel same heading, -4096 dead head-on
		int TgtCrossQ12 = 0;    // +4096 target heading right across self nose
		int Closing = 0;        // closing speed in leptons/tick
		int TgtSpeedQ8 = 0;     // target planar speed in Q8
		int RightXQ12 = 0;
		int RightYQ12 = 0;
	};

	inline AirGeometry Compute_Air_Geometry(
		Vec3 const & self,
		int self_vx_q8,
		int self_vy_q8,
		int self_fx_q12,
		int self_fy_q12,
		Vec3 const & tgt,
		int tgt_vx_q8,
		int tgt_vy_q8,
		int tgt_fx_q12,
		int tgt_fy_q12)
	{
		AirGeometry g;
		int64_t const dx = int64_t(tgt.X) - int64_t(self.X);
		int64_t const dy = int64_t(tgt.Y) - int64_t(self.Y);
		g.Dist = Isqrt64(dx * dx + dy * dy);
		int64_t const denom = std::max<int64_t>(g.Dist, 1);
		g.RightXQ12 = -self_fy_q12;
		g.RightYQ12 = self_fx_q12;
		g.NoseToTgtQ12 = static_cast<int>((dx * self_fx_q12 + dy * self_fy_q12) / denom);
		g.LatQ12 = static_cast<int>((dx * g.RightXQ12 + dy * g.RightYQ12) / denom);
		g.BehindTgtQ12 = static_cast<int>((dx * tgt_fx_q12 + dy * tgt_fy_q12) / denom);
		g.SameWayQ12 = static_cast<int>((int64_t(self_fx_q12) * tgt_fx_q12 + int64_t(self_fy_q12) * tgt_fy_q12) / 4096);
		g.TgtCrossQ12 = static_cast<int>((int64_t(tgt_fx_q12) * g.RightXQ12 + int64_t(tgt_fy_q12) * g.RightYQ12) / 4096);
		int64_t const rvx_q8 = int64_t(self_vx_q8) - int64_t(tgt_vx_q8);
		int64_t const rvy_q8 = int64_t(self_vy_q8) - int64_t(tgt_vy_q8);
		g.Closing = static_cast<int>((rvx_q8 * dx + rvy_q8 * dy) / (denom * 256));
		g.TgtSpeedQ8 = Isqrt64(int64_t(tgt_vx_q8) * tgt_vx_q8 + int64_t(tgt_vy_q8) * tgt_vy_q8);
		return(g);
	}

	inline bool Has_Tail_Advantage(AirGeometry const & g)
	{
		// Target inside forward ~55 deg arc, self behind target's 3/9 line, flying generally same direction.
		return(g.TgtSpeedQ8 >= 64 && g.NoseToTgtQ12 >= 2350 && g.BehindTgtQ12 >= 1400 && g.SameWayQ12 >= 400);
	}

	inline uint32_t Air_Pair_Hash(Vec3 const & self, Vec3 const & tgt, int self_id, int tgt_id, int ammo_sum)
	{
		int const lo = std::min(self_id, tgt_id);
		int const hi = std::max(self_id, tgt_id);
		int const qx = (self.X + tgt.X) >> 10;
		int const qy = (self.Y + tgt.Y) >> 10;
		return(Air_Pass_Mix(lo, hi, (qx * 73856093) ^ (qy * 19349663), ammo_sum));
	}

	inline int Air_Pair_Role(int self_id, int tgt_id, uint32_t pair_h)
	{
		// Guaranteed opposite roles (0 = tight hook, 1 = long slash/extend) for two meeting jets.
		int const is_hi = (self_id > tgt_id) ? 1 : 0;
		return(is_hi ^ static_cast<int>(pair_h & 1u));
	}

	inline int Air_Breakoff_Distance(int closing_lep_per_tick)
	{
		int const extra = std::max(0, closing_lep_per_tick) * 3;
		return(std::clamp(AIR_BREAKOFF_MIN_LEPTONS + extra, AIR_BREAKOFF_MIN_LEPTONS, AIR_BREAKOFF_MAX_LEPTONS));
	}

	inline bool Should_Break_Off(
		Vec3 const & self,
		int self_vx_q8,
		int self_vy_q8,
		int self_fx_q12,
		int self_fy_q12,
		Vec3 const & tgt,
		int tgt_vx_q8,
		int tgt_vy_q8,
		int tgt_fx_q12,
		int tgt_fy_q12,
		int self_id,
		int tgt_id,
		int ammo_sum)
	{
		AirGeometry const g = Compute_Air_Geometry(
			self, self_vx_q8, self_vy_q8, self_fx_q12, self_fy_q12,
			tgt, tgt_vx_q8, tgt_vy_q8, tgt_fx_q12, tgt_fy_q12);
		if (Has_Tail_Advantage(g)) {
			return(g.Dist < AIR_BREAKOFF_TAIL_HARD_LEPTONS ||
				(g.Dist < AIR_BREAKOFF_TAIL_MIN_LEPTONS && g.Closing > 12));
		}
		if (g.Dist < AIR_BREAKOFF_HARD_LEPTONS) {
			return(true);
		}
		uint32_t const pair_h = Air_Pair_Hash(self, tgt, self_id, tgt_id, ammo_sum);
		int const role = Air_Pair_Role(self_id, tgt_id, pair_h);
		// Break a neutral flat abeam turn circle by having one jet extend out and reset.
		if (g.TgtSpeedQ8 >= 64 && g.Dist < 704 && std::abs(g.NoseToTgtQ12) < 1800 && g.SameWayQ12 > 1400) {
			if (role == 1) {
				return(true);
			}
		}
		if (g.NoseToTgtQ12 <= 600 || g.Closing <= 0) {
			return(false);
		}
		int trig = Air_Breakoff_Distance(g.Closing);
		if (g.TgtSpeedQ8 >= 64 && g.SameWayQ12 <= -2000) {
			// Asymmetric head-on merge timing: extender pulls off slightly earlier, hooker presses deeper.
			trig += (role == 1) ? 160 : -96;
		}
		return(g.Dist < trig);
	}

	// Deterministic integer lead pursuit point ahead of a moving airborne target.
	inline Vec3 Air_Pursuit_Point(
		Vec3 const & self,
		int self_speed_lep,
		Vec3 const & tgt,
		int tgt_vx_q8,
		int tgt_vy_q8,
		int proj_speed_lep,
		int weapon_range_lep,
		PlayBounds const & bounds)
	{
		int64_t const dx = int64_t(tgt.X) - int64_t(self.X);
		int64_t const dy = int64_t(tgt.Y) - int64_t(self.Y);
		int const dist = Isqrt64(dx * dx + dy * dy);
		int const tgt_spd_q8 = Isqrt64(int64_t(tgt_vx_q8) * tgt_vx_q8 + int64_t(tgt_vy_q8) * tgt_vy_q8);
		if (dist <= 1 || tgt_spd_q8 < 64) {
			return(Clamp_To_Bounds(tgt, bounds));
		}
		bool const in_range = (weapon_range_lep > 0 && dist <= weapon_range_lep);
		int const ref_spd = in_range
			? std::max(proj_speed_lep, std::max(self_speed_lep, 1))
			: std::max(self_speed_lep, 1);
		int const lead_cap = in_range ? 12 : AIR_LEAD_MAX_TICKS;
		int const lead_ticks = std::clamp(dist / ref_spd, 0, lead_cap);
		int64_t lx = (int64_t(tgt_vx_q8) * lead_ticks) / 256;
		int64_t ly = (int64_t(tgt_vy_q8) * lead_ticks) / 256;
		int const max_lead = in_range ? ((dist * 3) / 8) : (dist / 2);
		int const lead_mag = Isqrt64(lx * lx + ly * ly);
		if (lead_mag > max_lead && lead_mag > 0) {
			lx = (lx * max_lead) / lead_mag;
			ly = (ly * max_lead) / lead_mag;
		}
		Vec3 aim{ tgt.X + static_cast<int>(lx), tgt.Y + static_cast<int>(ly), tgt.Z };
		return(Clamp_To_Bounds(aim, bounds));
	}

	// Deterministic asymmetric break-off waypoint driven by crossing geometry, tail advantage, and per-pass variation.
	inline Vec3 Air_Breakoff_Point(
		Vec3 const & self,
		int self_fx_q12,
		int self_fy_q12,
		Vec3 const & tgt,
		int tgt_vx_q8,
		int tgt_vy_q8,
		int tgt_fx_q12,
		int tgt_fy_q12,
		int self_id,
		int tgt_id,
		int ammo_sum,
		PlayBounds const & bounds)
	{
		AirGeometry const g = Compute_Air_Geometry(
			self, 0, 0, self_fx_q12, self_fy_q12,
			tgt, tgt_vx_q8, tgt_vy_q8, tgt_fx_q12, tgt_fy_q12);
		uint32_t const pair_h = Air_Pair_Hash(self, tgt, self_id, tgt_id, ammo_sum);
		int const role = Air_Pair_Role(self_id, tgt_id, pair_h);

		int side = 1;
		int cos_q12 = 2349;
		int sin_q12 = 3355;
		int ext = AIR_BREAKOFF_EXTEND_LEPTONS;

		if (g.TgtSpeedQ8 < 64) {
			// Hovering or slow target: turn cleanly away from its flank and extend for another pass.
			side = (g.LatQ12 > 64) ? -1 : 1;
			cos_q12 = 2349;
			sin_q12 = 3355;
			ext = AIR_BREAKOFF_EXTEND_LEPTONS;
		} else if (g.SameWayQ12 <= -2400 && std::abs(g.LatQ12) <= 1000) {
			// Symmetric head-on merge: pair splits into tight hook (Role 0) vs long shallow slash (Role 1).
			int const s0 = ((pair_h >> 1) & 1u) ? 1 : -1;
			bool const one_circle = ((pair_h >> 2) & 1u) != 0;
			if (role == 0) {
				side = s0;
				cos_q12 = 852;   // ~78 deg tight hook
				sin_q12 = 4006;
				ext = 832 + static_cast<int>((pair_h >> 4) & 3u) * 64;     // 3.25..4.0 cells
			} else {
				side = one_circle ? -s0 : s0;
				cos_q12 = 3616;  // ~28 deg shallow fast slash/extension
				sin_q12 = 1923;
				ext = 1664 + static_cast<int>((pair_h >> 6) & 3u) * 128;   // 6.5..8.0 cells
			}
		} else if (g.SameWayQ12 > 1200) {
			// Same-direction overshoot or abeam stall breaker: pull wide and extend for a clean re-entry.
			if (g.LatQ12 > 64) {
				side = -1;
			} else if (g.LatQ12 < -64) {
				side = 1;
			} else {
				side = ((self_id ^ static_cast<int>(pair_h >> 3)) & 1) ? 1 : -1;
			}
			cos_q12 = 3138;      // ~40 deg
			sin_q12 = 2635;
			ext = 1536 + static_cast<int>((pair_h >> 4) & 3u) * 128;       // 6.0..7.5 cells
		} else if (g.SameWayQ12 > -2400 && std::abs(g.TgtCrossQ12) > 1000) {
			// Angled crossing pass: behind/neutral hooks onto target's tail; ahead extends away from attacker's nose.
			if (g.BehindTgtQ12 >= -600) {
				side = (g.TgtCrossQ12 > 0) ? 1 : -1;
				cos_q12 = 1401;  // ~70 deg turn behind stern
				sin_q12 = 3849;
				ext = 832 + static_cast<int>((pair_h >> 4) & 1u) * 128;    // 3.25..3.75 cells
			} else {
				side = (g.LatQ12 >= 0) ? -1 : 1;
				cos_q12 = 3314;  // ~36 deg defensive extension
				sin_q12 = 2408;
				ext = 1664 + static_cast<int>((pair_h >> 5) & 3u) * 128;   // 6.5..8.0 cells
			}
		} else {
			// Offset head-on / oblique pass: turn away from target's side with asymmetric leg lengths.
			side = (g.LatQ12 >= 0) ? -1 : 1;
			if (role == 0) {
				cos_q12 = 1266;  // ~72 deg
				sin_q12 = 3895;
				ext = 896 + static_cast<int>((pair_h >> 4) & 3u) * 64;     // 3.5..4.25 cells
			} else {
				cos_q12 = 3474;  // ~32 deg
				sin_q12 = 2171;
				ext = 1664 + static_cast<int>((pair_h >> 6) & 3u) * 128;   // 6.5..8.0 cells
			}
		}

		auto make_pt = [&](int s) -> Vec3 {
			int const bx = (self_fx_q12 * cos_q12 + s * g.RightXQ12 * sin_q12) / 4096;
			int const by = (self_fy_q12 * cos_q12 + s * g.RightYQ12 * sin_q12) / 4096;
			Vec3 p{
				self.X + (bx * ext) / 4096,
				self.Y + (by * ext) / 4096,
				self.Z
			};
			return(Clamp_To_Bounds(p, bounds));
		};

		Vec3 best = make_pt(side);
		int64_t const bdx = int64_t(best.X) - int64_t(self.X);
		int64_t const bdy = int64_t(best.Y) - int64_t(self.Y);
		int const best_d = Isqrt64(bdx * bdx + bdy * bdy);
		if (best_d < ext / 2) {
			Vec3 alt = make_pt(-side);
			int64_t const adx = int64_t(alt.X) - int64_t(self.X);
			int64_t const ady = int64_t(alt.Y) - int64_t(self.Y);
			if (Isqrt64(adx * adx + ady * ady) > best_d) {
				best = alt;
			}
		}
		return(best);
	}

	inline bool Should_End_Breakoff(
		Vec3 const & self,
		int self_fx_q12,
		int self_fy_q12,
		Vec3 const & anchor,
		Vec3 const & tgt,
		int tgt_fx_q12,
		int tgt_fy_q12)
	{
		int64_t const adx = int64_t(self.X) - int64_t(anchor.X);
		int64_t const ady = int64_t(self.Y) - int64_t(anchor.Y);
		if (Isqrt64(adx * adx + ady * ady) <= AIR_BREAKOFF_REACH_LEPTONS) {
			return(true);
		}
		int64_t const tdx = int64_t(tgt.X) - int64_t(self.X);
		int64_t const tdy = int64_t(tgt.Y) - int64_t(self.Y);
		int const tgt_dist = Isqrt64(tdx * tdx + tdy * tdy);
		if (tgt_dist >= AIR_REENGAGE_DIST_LEPTONS) {
			return(true);
		}
		// Snap back to pursuit if break-off already placed us cleanly behind the enemy's 3/9 line at safe distance.
		if (tgt_dist >= 640 && (tgt_fx_q12 != 0 || tgt_fy_q12 != 0)) {
			int const nose_to_tgt = static_cast<int>((tdx * self_fx_q12 + tdy * self_fy_q12) / std::max(tgt_dist, 1));
			int const behind_tgt = static_cast<int>((tdx * tgt_fx_q12 + tdy * tgt_fy_q12) / std::max(tgt_dist, 1));
			int const same_way = static_cast<int>((int64_t(self_fx_q12) * tgt_fx_q12 + int64_t(self_fy_q12) * tgt_fy_q12) / 4096);
			if (nose_to_tgt >= 2896 && behind_tgt >= 1500 && same_way >= 400) {
				return(true);
			}
		}
		return(false);
	}

#ifndef HTOL_PURE_ONLY
	struct RunwayWaypoints
	{
		Coord PadCenter;
		Coord Threshold;
		Coord FinalEntry;
		Coord BasePoint;
		Coord DownwindPoint;
		Coord TakeoffExit;
	};

	inline Vec3 To_Vec3(Coord const & c) { return(Vec3{c.X, c.Y, c.Z}); }
	inline Coord To_Coord(Vec3 const & v) { return(Coord(v.X, v.Y, v.Z)); }

	inline DirType Approach_Facing(DirType runway_facing, int threshold_offset)
	{
		return(Is_Turnaround_Runway(threshold_offset) ? DirType((Dir256)((int)runway_facing.As_Dir256() ^ 0x80)) : runway_facing);
	}

	inline Coord Offset_In_Runway_Frame(Coord const & origin, DirType runway_facing, double along, double lateral, int z)
	{
		return(To_Coord(Offset_In_Runway_Frame_Pure(To_Vec3(origin), runway_facing.As_Radian(), along, lateral, z)));
	}

	inline void Runway_Projection(Coord const & pos, Coord const & pad, DirType runway_facing, double & out_along, double & out_lateral)
	{
		Runway_Projection_Pure(To_Vec3(pos), To_Vec3(pad), runway_facing.As_Radian(), out_along, out_lateral);
	}

	inline bool Choose_Pattern_Side(Coord const & aircraft_pos, Coord const & pad, DirType runway_facing)
	{
		return(Choose_Pattern_Side_Pure(To_Vec3(aircraft_pos), To_Vec3(pad), runway_facing.As_Radian()));
	}

	inline RunwayWaypoints Compute_Runway_Waypoints(
		Coord const & pad,
		DirType runway_facing,
		int threshold_offset,
		int flight_level,
		bool left_pattern)
	{
		PureWaypoints const p = Compute_Runway_Waypoints_Pure(
			To_Vec3(pad), runway_facing.As_Radian(), threshold_offset, flight_level, left_pattern);
		return(RunwayWaypoints{
			To_Coord(p.PadCenter),
			To_Coord(p.Threshold),
			To_Coord(p.FinalEntry),
			To_Coord(p.BasePoint),
			To_Coord(p.DownwindPoint),
			To_Coord(p.TakeoffExit),
		});
	}

	inline int Final_Glide_Height(Coord const & pos, Coord const & pad, DirType runway_facing, int threshold_offset, int entry_agl)
	{
		return(Final_Glide_Height_Pure(To_Vec3(pos), To_Vec3(pad), runway_facing.As_Radian(), threshold_offset, entry_agl));
	}

	inline Coord Next_Orbit_Waypoint(Coord const & aircraft_pos, Coord const & anchor, int flight_level, int radius_leptons)
	{
		return(To_Coord(Next_Orbit_Waypoint_Pure(To_Vec3(aircraft_pos), To_Vec3(anchor), flight_level, radius_leptons)));
	}
#endif
}
