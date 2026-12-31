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
#include <cstdint>
#include <cstdlib>

/*
 * Pure logic of the Smooth turning option (docs/smooth_turning.md): how a vehicle's drawn angle and
 * position are derived from the simulation's per-tick states. Presentation only: it reads facings and
 * coordinates and never writes them. Angles are 16-bit binary angles (65536 per turn, 0 = north,
 * clockwise, as DirType); coordinates are leptons (256 per cell), X east and Y south.
 */
namespace TurnSmooth
{
	/* Tuning constants. */

	// The pose cache holds this many body facings (voxel.h VoxelFacing::CACHED_FACINGS).
	int const CACHE_FACINGS = 128;

	/*
	 * A body angle within this many units of a cached pose (64 of 65536 is 0.35 degrees, 1/8 of a
	 * cache step) draws from the cache; any other angle is drawn exactly and uncached.
	 */
	int const CACHE_SNAP_UNITS = 64;

	// The drawn position never leaves the tick-to-tick straight line by more than this: 24 leptons, 0.09 cell.
	int const MAX_OFFSET_LEPTONS = 24;

	double const PI = 3.14159265358979323846;
	double const UNITS_PER_TURN = 65536.0;


	/* Angles. */

	// The shortest signed turn from one angle to the other, in units: -32768 to 32767.
	inline int Angle_Delta(unsigned short from, unsigned short to)
	{
		return(static_cast<int>(static_cast<short>(static_cast<unsigned short>(to - from))));
	}

	// From toward to by the shortest way, across the wrap at north, rounded to a whole unit.
	inline unsigned short Lerp_Angle(unsigned short from, unsigned short to, double alpha)
	{
		double const diff = static_cast<double>(Angle_Delta(from, to));
		return(static_cast<unsigned short>(static_cast<int>(from) + static_cast<int>(std::lround(diff * alpha))));
	}

	// The angle as radians in the voxel convention (0 = north, clockwise, as VoxelFacing).
	inline double Radian_Of(unsigned short angle)
	{
		return(PI / 2.0 - static_cast<double>(angle) * (2.0 * PI / UNITS_PER_TURN));
	}


	/* Cached poses. */

	// The nearest cached pose index of an angle.
	inline int Cache_Index(unsigned short angle)
	{
		int const step = 65536 / CACHE_FACINGS;
		return(((static_cast<int>(angle) + step / 2) / step) % CACHE_FACINGS);
	}

	// Distance in units from an angle to the centre of a cached pose.
	inline int Cache_Error(unsigned short angle, int index)
	{
		int const step = 65536 / CACHE_FACINGS;
		return(std::abs(Angle_Delta(static_cast<unsigned short>(index * step), angle)));
	}

	/*
	 * Should a body at this angle be drawn from the pose cache (true, with its index) or exactly,
	 * uncached (false)? Cached only where the cached pose is no more than CACHE_SNAP_UNITS away.
	 */
	inline bool Use_Cached_Pose(unsigned short angle, int & index)
	{
		index = Cache_Index(angle);
		return(Cache_Error(angle, index) <= CACHE_SNAP_UNITS);
	}

	/* Motion. */

	struct Vec
	{
		double X;
		double Y;
	};

	// Cubic Hermite curve through p0 (t = 0) and p1 (t = 1) with end tangents m0 and m1.
	inline Vec Hermite_Point(Vec p0, Vec p1, Vec m0, Vec m1, double t)
	{
		double const t2 = t * t;
		double const t3 = t2 * t;
		double const h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
		double const h10 = t3 - 2.0 * t2 + t;
		double const h01 = -2.0 * t3 + 3.0 * t2;
		double const h11 = t3 - t2;
		return(Vec{h00 * p0.X + h10 * m0.X + h01 * p1.X + h11 * m1.X, h00 * p0.Y + h10 * m0.Y + h01 * p1.Y + h11 * m1.Y});
	}

	// The curve's direction of travel at t (derivative with respect to t; not normalised).
	inline Vec Hermite_Tangent(Vec p0, Vec p1, Vec m0, Vec m1, double t)
	{
		double const t2 = t * t;
		double const d00 = 6.0 * t2 - 6.0 * t;
		double const d10 = 3.0 * t2 - 4.0 * t + 1.0;
		double const d01 = -6.0 * t2 + 6.0 * t;
		double const d11 = 3.0 * t2 - 2.0 * t;
		return(Vec{d00 * p0.X + d10 * m0.X + d01 * p1.X + d11 * m1.X, d00 * p0.Y + d10 * m0.Y + d01 * p1.Y + d11 * m1.Y});
	}

	// The spline point, held to within max leptons of the straight line between the two tick positions.
	inline Vec Cap_Offset(Vec linear, Vec spline, double max)
	{
		double const dx = spline.X - linear.X;
		double const dy = spline.Y - linear.Y;
		double const length = std::sqrt(dx * dx + dy * dy);
		if (length <= max || length <= 0.0) {
			return(spline);
		}
		double const scale = max / length;
		return(Vec{linear.X + dx * scale, linear.Y + dy * scale});
	}

	/*
	 * The path between two tick positions, from the tick before (older, when there was one), the
	 * tick the drawing starts from (prev) and the tick it runs to (curr). The end tangents are the
	 * average of the two steps at prev and the last step at curr, so steady motion stays a straight
	 * line. The point is capped to MAX_OFFSET_LEPTONS from that line; tangent is the direction of
	 * travel there.
	 */
	struct PathSample
	{
		Vec Point;
		Vec Tangent;
	};

	inline PathSample Sample_Path(Vec older, bool has_older, Vec prev, Vec curr, double t)
	{
		Vec const step{curr.X - prev.X, curr.Y - prev.Y};
		Vec const m0 = has_older ? Vec{(curr.X - older.X) * 0.5, (curr.Y - older.Y) * 0.5} : step;
		Vec const linear{prev.X + step.X * t, prev.Y + step.Y * t};
		Vec const point = Cap_Offset(linear, Hermite_Point(prev, curr, m0, step, t), static_cast<double>(MAX_OFFSET_LEPTONS));
		return(PathSample{point, Hermite_Tangent(prev, curr, m0, step, t)});
	}

	/*
	 * Keeps the smoothed point inside a cell the vehicle touches during the corner: either the prev
	 * or curr tick's cell, the corner cell inside a diagonal step between them (3-cell corner), or
	 * the adjacent older tick cell. Prevents clipping into side walls while keeping corners smooth.
	 */
	inline bool Cell_Allowed(int prev_x, int prev_y, int curr_x, int curr_y, int drawn_x, int drawn_y, bool has_older = false, int older_x = 0, int older_y = 0)
	{
		if ((drawn_x == prev_x && drawn_y == prev_y) || (drawn_x == curr_x && drawn_y == curr_y)) {
			return(true);
		}
		if (std::abs(prev_x - curr_x) <= 1 && std::abs(prev_y - curr_y) <= 1
			&& (drawn_x == prev_x || drawn_x == curr_x) && (drawn_y == prev_y || drawn_y == curr_y)) {
			return(true);
		}
		if (has_older && drawn_x == older_x && drawn_y == older_y
			&& std::abs(drawn_x - prev_x) <= 1 && std::abs(drawn_y - prev_y) <= 1) {
			return(true);
		}
		return(false);
	}

	/*
	 * Pulls a spline-smoothed point continuously back toward the linear segment when it would leave
	 * the allowed cell neighborhood, avoiding discontinuous jumps back to linear at cell boundaries.
	 */
	inline Vec Smooth_Cell_Clamp(
		Vec linear, Vec drawn,
		int prev_cx, int prev_cy,
		int curr_cx, int curr_cy,
		bool has_older = false, int older_cx = 0, int older_cy = 0,
		int cell_leptons = 256)
	{
		auto to_cell = [cell_leptons](double v) {
			return(static_cast<int>(std::lround(v)) / cell_leptons);
		};
		if (Cell_Allowed(prev_cx, prev_cy, curr_cx, curr_cy, to_cell(drawn.X), to_cell(drawn.Y), has_older, older_cx, older_cy)) {
			return(drawn);
		}
		if (!Cell_Allowed(prev_cx, prev_cy, curr_cx, curr_cy, to_cell(linear.X), to_cell(linear.Y), has_older, older_cx, older_cy)) {
			return(linear);
		}
		double lo = 0.0;
		double hi = 1.0;
		Vec best = linear;
		for (int i = 0; i < 12; ++i) {
			double const mid = 0.5 * (lo + hi);
			Vec const probe{linear.X + (drawn.X - linear.X) * mid, linear.Y + (drawn.Y - linear.Y) * mid};
			if (Cell_Allowed(prev_cx, prev_cy, curr_cx, curr_cy, to_cell(probe.X), to_cell(probe.Y), has_older, older_cx, older_cy)) {
				lo = mid;
				best = probe;
			} else {
				hi = mid;
			}
		}
		return(best);
	}

	// The 16-bit angle of a direction of travel (X east, Y south), 0 = north, clockwise.
	inline unsigned short Heading_Of(double dx, double dy)
	{
		double const radian = std::atan2(-dy, dx);
		double units = (PI / 2.0 - radian) * (UNITS_PER_TURN / (2.0 * PI));
		units = std::fmod(units, UNITS_PER_TURN);
		if (units < 0.0) {
			units += UNITS_PER_TURN;
		}
		return(static_cast<unsigned short>(static_cast<int>(std::lround(units)) & 0xFFFF));
	}

	/*
	 * The heading a walking machine is drawn at (mech.h). Its locomotor aims anew at the next cell's middle every tick from a place cut to
	 * whole leptons, so on four of the eight ways its facing runs up to 20 degrees off just before each cell and springs back. The way from
	 * where a leg of the march began to the cell it goes to is the way it really walks: that is taken once for each cell, and the machine
	 * turns to it at its own rate of turn. Standing, it keeps that heading until the simulation turns it to something, and follows then.
	 * It goes the way round the simulation goes: turning about, those few degrees would have it go round the other side.
	 */
	struct SteadyHeading
	{
		unsigned short Drawn = 0;
		unsigned short Aim = 0;			// The way of the leg it walks,
		unsigned short Kept = 0;		// and what the simulation wanted when it had stopped.
		int HeadX = 0, HeadY = 0;
		bool Marches = false;
		bool Rests = false;				// It has stopped and nothing has turned it since.
		bool Begun = false;

		void Reset(unsigned short facing)
		{
			*this = SteadyHeading();
			Drawn = facing;
			Begun = true;
		}

		/*
		 * One tick. moving and head are the locomotor's (head is the place itself while it has none), facing and desired the body's, rate how
		 * far it turns in a tick, 0 for at once.
		 */
		void Tick(int x, int y, bool moving, int head_x, int head_y, bool reverse, unsigned short facing, unsigned short desired, int rate)
		{
			if (!Begun) {
				Reset(facing);
			}
			bool const headed = moving && (head_x != x || head_y != y);
			if (headed && (!Marches || head_x != HeadX || head_y != HeadY)) {
				double const dx = double(head_x - x);
				double const dy = double(head_y - y);
				// Closer than this the way is no way: the machine is all but there.
				if (dx * dx + dy * dy >= 32.0 * 32.0 || !Marches) {
					Aim = static_cast<unsigned short>(Heading_Of(dx, dy) + (reverse ? 32768 : 0));
				}
				HeadX = head_x;
				HeadY = head_y;
				Marches = true;
				Rests = false;
			} else if (!moving && Marches) {
				Marches = false;
				Rests = true;
				Kept = desired;
			}
			if (Rests && desired != Kept) {
				Rests = false;
			}
			if (Rests) {
				return;
			}
			int left = Angle_Delta(Drawn, Marches ? Aim : facing);
			int const real = Angle_Delta(facing, desired);
			if (std::abs(left) > 24576 && std::abs(real) > 16384 && (left < 0) != (real < 0)) {
				left += (left < 0) ? 65536 : -65536;
			}
			// Behind the simulation it catches up; with it, it turns as fast as the machine does.
			int const most = (rate <= 0) ? 65536 : (Marches ? rate : rate + rate / 2);
			Drawn = static_cast<unsigned short>(Drawn + std::clamp(left, -most, most));
		}
	};
}
