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
