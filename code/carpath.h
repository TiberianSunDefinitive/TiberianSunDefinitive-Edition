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
#include <cstdint>
#include <cstdlib>
#include <iterator>


/*
 * Integer geometry for wheeled car motion: a racing line through the gates between route cells,
 * sampled by arc length, plus in-cell three-point turns. Everything here is integer arithmetic so
 * the simulation stays deterministic; it has no game globals so tests can run it directly.
 *
 * Coordinates are leptons (a cell is 256 x 256). Headings are 16-bit binary angles, 0 = north
 * (negative Y), clockwise, so east is 0x4000.
 */
namespace CarPath
{
	inline constexpr int CELL = 256;
	inline constexpr int HALF_CELL = CELL / 2;
	inline constexpr int UNIT_Q = 14;							// Unit vectors are scaled by 1 << UNIT_Q.
	inline constexpr int LUT_STEPS = 32;						// Arc-length table resolution per curve.
	inline constexpr int T_ONE = 1 << 12;						// Curve parameter fixed-point scale.

	struct Vec2
	{
		int X = 0;
		int Y = 0;

		friend constexpr bool operator==(Vec2 a, Vec2 b) { return(a.X == b.X && a.Y == b.Y); }
		friend constexpr bool operator!=(Vec2 a, Vec2 b) { return(!(a == b)); }
	};

	struct Pose
	{
		Vec2 At;
		int Heading16 = 0;
	};


	inline constexpr int Wrap16(int angle)
	{
		return(angle & 0xFFFF);
	}


	// Shortest signed difference from `from` to `to`, in [-32768, 32767].
	inline constexpr int Delta16(int from, int to)
	{
		return(static_cast<int>(static_cast<short>(static_cast<unsigned short>(to - from))));
	}


	// Division rounded to nearest, halves away from zero, for any sign.
	inline int Round_Div(std::int64_t num, std::int64_t den)
	{
		return(static_cast<int>(num >= 0 ? (num + den / 2) / den : -((-num + den / 2) / den)));
	}


	inline std::int64_t Isqrt(std::int64_t value)
	{
		if (value <= 0) {
			return(0);
		}
		std::int64_t result = 0;
		std::int64_t bit = std::int64_t(1) << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= result + bit) {
				value -= result + bit;
				result = (result >> 1) + bit;
			} else {
				result >>= 1;
			}
			bit >>= 2;
		}
		return(result);
	}


	inline int Length(int dx, int dy)
	{
		return(static_cast<int>(Isqrt(std::int64_t(dx) * dx + std::int64_t(dy) * dy)));
	}


	// Heading of a direction vector; a zero vector returns `fallback`.
	inline int Heading_Of(int dx, int dy, int fallback = 0)
	{
		if (dx == 0 && dy == 0) {
			return(Wrap16(fallback));
		}
		// The eight exact compass directions come out exact rather than with CORDIC residue.
		if (dx == 0) {
			return(dy < 0 ? 0 : 0x8000);
		}
		if (dy == 0) {
			return(dx > 0 ? 0x4000 : 0xC000);
		}
		if (dx == dy || dx == -dy) {
			return(dx > 0 ? (dy < 0 ? 0x2000 : 0x6000) : (dy > 0 ? 0xA000 : 0xE000));
		}
		static constexpr int ATAN16[] = { 8192, 4836, 2555, 1297, 651, 326, 163, 81, 41, 20, 10, 5, 3, 1 };

		// Measure clockwise from north: x runs north, y runs east.
		std::int64_t x = -std::int64_t(dy) << 16;
		std::int64_t y = std::int64_t(dx) << 16;
		int angle = 0;
		if (x < 0) {
			x = -x;
			y = -y;
			angle = 0x8000;
		}
		for (int i = 0; i < static_cast<int>(std::size(ATAN16)); i++) {
			std::int64_t const nx = (y > 0) ? x + (y >> i) : x - (y >> i);
			std::int64_t const ny = (y > 0) ? y - (x >> i) : y + (x >> i);
			angle += (y > 0) ? ATAN16[i] : -ATAN16[i];
			x = nx;
			y = ny;
		}
		return(Wrap16(angle));
	}


	// sin(heading) scaled by 1 << UNIT_Q, from a quarter-wave table with linear interpolation.
	inline int Sin_Q(int heading16)
	{
		static constexpr int SIN_Q14[65] = {
			0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897,
			6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003, 11297,
			11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978,
			15137, 15286, 15426, 15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379,
			16384
		};
		int const a = Wrap16(heading16);
		int const quadrant = a >> 14;
		int q = a & 0x3FFF;
		if (quadrant & 1) {
			q = 0x4000 - q;
		}
		int const idx = q >> 8;
		int const frac = q & 0xFF;
		int const lo = SIN_Q14[idx];
		int const hi = SIN_Q14[std::min(idx + 1, 64)];
		int const value = lo + (((hi - lo) * frac) >> 8);
		return((quadrant & 2) ? -value : value);
	}


	// Unit vector of a heading (x east, y south), scaled by 1 << UNIT_Q.
	inline Vec2 Unit_Of(int heading16)
	{
		return(Vec2{Sin_Q(heading16), -Sin_Q(heading16 + 0x4000)});
	}


	inline Vec2 Along(Vec2 from, int heading16, int distance)
	{
		Vec2 const u = Unit_Of(heading16);
		return(Vec2{
			from.X + static_cast<int>((std::int64_t(u.X) * distance) >> UNIT_Q),
			from.Y + static_cast<int>((std::int64_t(u.Y) * distance) >> UNIT_Q)});
	}


	// The point where the racing line crosses between two neighbouring cell centres.
	inline constexpr Vec2 Gate(Vec2 a, Vec2 b)
	{
		return(Vec2{(a.X + b.X) / 2, (a.Y + b.Y) / 2});
	}


	inline bool Inside_Cell(Vec2 p, Vec2 centre, int slack = 0)
	{
		return(std::abs(p.X - centre.X) <= HALF_CELL + slack && std::abs(p.Y - centre.Y) <= HALF_CELL + slack);
	}


	/*
	 * A quadratic or cubic Bezier segment with an arc-length table. `Reverse` means the vehicle backs
	 * along it, so its hull faces opposite the direction of travel.
	 */
	struct Curve
	{
		Vec2 P[4];
		int Order = 0;					// 0 = empty, 2 = quadratic, 3 = cubic.
		bool Reverse = false;
		int Length = 0;
		int Lut[LUT_STEPS + 1] = {};	// Arc length from the start to parameter i / LUT_STEPS.

		bool Is_Empty(void) const { return(Order == 0 || Length <= 0); }
	};


	inline Vec2 Evaluate(Curve const & c, int t)
	{
		std::int64_t const u = T_ONE - t;
		std::int64_t const s = t;
		if (c.Order == 2) {
			std::int64_t const w0 = u * u;
			std::int64_t const w1 = 2 * u * s;
			std::int64_t const w2 = s * s;
			std::int64_t const d = std::int64_t(T_ONE) * T_ONE;
			return(Vec2{
				Round_Div(w0 * c.P[0].X + w1 * c.P[1].X + w2 * c.P[2].X, d),
				Round_Div(w0 * c.P[0].Y + w1 * c.P[1].Y + w2 * c.P[2].Y, d)});
		}
		std::int64_t const w0 = u * u * u;
		std::int64_t const w1 = 3 * u * u * s;
		std::int64_t const w2 = 3 * u * s * s;
		std::int64_t const w3 = s * s * s;
		std::int64_t const d = std::int64_t(T_ONE) * T_ONE * T_ONE;
		return(Vec2{
			Round_Div(w0 * c.P[0].X + w1 * c.P[1].X + w2 * c.P[2].X + w3 * c.P[3].X, d),
			Round_Div(w0 * c.P[0].Y + w1 * c.P[1].Y + w2 * c.P[2].Y + w3 * c.P[3].Y, d)});
	}


	// Direction of travel along the curve at parameter t (unnormalised, any positive scale).
	inline Vec2 Tangent(Curve const & c, int t)
	{
		std::int64_t const u = T_ONE - t;
		std::int64_t const s = t;
		if (c.Order == 2) {
			std::int64_t const x = u * (c.P[1].X - c.P[0].X) + s * (c.P[2].X - c.P[1].X);
			std::int64_t const y = u * (c.P[1].Y - c.P[0].Y) + s * (c.P[2].Y - c.P[1].Y);
			if (x != 0 || y != 0) {
				return(Vec2{static_cast<int>(x), static_cast<int>(y)});
			}
			return(Vec2{c.P[2].X - c.P[0].X, c.P[2].Y - c.P[0].Y});
		}
		std::int64_t const a = u * u;
		std::int64_t const b = 2 * u * s;
		std::int64_t const e = s * s;
		std::int64_t x = a * (c.P[1].X - c.P[0].X) + b * (c.P[2].X - c.P[1].X) + e * (c.P[3].X - c.P[2].X);
		std::int64_t y = a * (c.P[1].Y - c.P[0].Y) + b * (c.P[2].Y - c.P[1].Y) + e * (c.P[3].Y - c.P[2].Y);
		if (x == 0 && y == 0) {
			x = c.P[3].X - c.P[0].X;
			y = c.P[3].Y - c.P[0].Y;
			return(Vec2{static_cast<int>(x), static_cast<int>(y)});
		}
		// Scale down while keeping the direction; |x|,|y| stay well inside int range.
		while (std::llabs(x) > (1 << 28) || std::llabs(y) > (1 << 28)) {
			x /= 2;
			y /= 2;
		}
		return(Vec2{static_cast<int>(x), static_cast<int>(y)});
	}


	inline void Finish(Curve & c)
	{
		c.Lut[0] = 0;
		Vec2 prev = c.P[0];
		int total = 0;
		for (int i = 1; i <= LUT_STEPS; i++) {
			Vec2 const p = Evaluate(c, (i * T_ONE) / LUT_STEPS);
			total += Length(p.X - prev.X, p.Y - prev.Y);
			c.Lut[i] = total;
			prev = p;
		}
		c.Length = total;
	}


	inline Curve Make_Quadratic(Vec2 a, Vec2 control, Vec2 b, bool reverse = false)
	{
		Curve c;
		c.P[0] = a;
		c.P[1] = control;
		c.P[2] = b;
		c.P[3] = b;
		c.Order = 2;
		c.Reverse = reverse;
		Finish(c);
		return(c);
	}


	inline Curve Make_Line(Vec2 a, Vec2 b, bool reverse = false)
	{
		return(Make_Quadratic(a, Gate(a, b), b, reverse));
	}


	inline Curve Make_Cubic(Vec2 a, Vec2 a_out, Vec2 b_in, Vec2 b, bool reverse = false)
	{
		Curve c;
		c.P[0] = a;
		c.P[1] = a_out;
		c.P[2] = b_in;
		c.P[3] = b;
		c.Order = 3;
		c.Reverse = reverse;
		Finish(c);
		return(c);
	}


	// Parameter t at arc length `distance`, interpolated from the table.
	inline int Param_At(Curve const & c, int distance)
	{
		if (c.Length <= 0 || distance <= 0) {
			return(0);
		}
		if (distance >= c.Length) {
			return(T_ONE);
		}
		int i = 1;
		while (i < LUT_STEPS && c.Lut[i] < distance) {
			i++;
		}
		int const lo = c.Lut[i - 1];
		int const hi = c.Lut[i];
		int const span = std::max(1, hi - lo);
		int const t0 = ((i - 1) * T_ONE) / LUT_STEPS;
		int const t1 = (i * T_ONE) / LUT_STEPS;
		return(t0 + static_cast<int>((std::int64_t(t1 - t0) * (distance - lo)) / span));
	}


	// Hull heading for a direction of travel; a vehicle backing up faces the other way.
	inline int Hull_Heading(Curve const & c, Vec2 travel, int fallback)
	{
		int const heading = Heading_Of(travel.X, travel.Y, c.Reverse ? fallback + 0x8000 : fallback);
		return(c.Reverse ? Wrap16(heading + 0x8000) : heading);
	}


	inline Pose Sample(Curve const & c, int distance, int fallback_heading = 0)
	{
		int const t = Param_At(c, distance);
		Pose pose;
		pose.At = Evaluate(c, t);
		Vec2 const tan = Tangent(c, t);
		pose.Heading16 = Hull_Heading(c, tan, fallback_heading);
		return(pose);
	}


	// Hull heading at the start and end of a curve.
	inline int Start_Heading(Curve const & c, int fallback = 0) { return(Hull_Heading(c, Tangent(c, 0), fallback)); }
	inline int End_Heading(Curve const & c, int fallback = 0) { return(Hull_Heading(c, Tangent(c, T_ONE), fallback)); }


	/*
	 * Turning radius in leptons around arc length `distance`, estimated from the heading change over
	 * a short window. Straight stretches return `straight` (a large number).
	 */
	inline int Radius_At(Curve const & c, int distance, int window = 16, int straight = 1 << 20)
	{
		int const a = std::max(0, distance - window / 2);
		int const b = std::min(c.Length, a + window);
		if (b <= a) {
			return(straight);
		}
		Vec2 const ta = Tangent(c, Param_At(c, a));
		Vec2 const tb = Tangent(c, Param_At(c, b));
		int const ha = Heading_Of(ta.X, ta.Y);
		int const hb = Heading_Of(tb.X, tb.Y, ha);
		int const turn = std::abs(Delta16(ha, hb));
		if (turn == 0) {
			return(straight);
		}
		// radius = arc / angle(rad); one radian is 10430.38 heading units.
		return(std::min(straight, static_cast<int>((std::int64_t(b - a) * 10430) / turn)));
	}


	/*
	 * Largest speed, as a fraction of `max_speed` scaled by 256, that keeps lateral acceleration
	 * v^2 / r under `grip` (leptons per tick squared, scaled by 256). Never below `floor_q8`.
	 */
	inline int Corner_Speed_Q8(int radius, int max_speed, int grip_q8, int floor_q8 = 48)
	{
		if (max_speed <= 0) {
			return(256);
		}
		std::int64_t const v_q8 = Isqrt(std::int64_t(grip_q8) * radius * 256);	// sqrt(grip * r) scaled by 256.
		std::int64_t const frac = v_q8 / max_speed;
		return(static_cast<int>(std::clamp<std::int64_t>(frac, floor_q8, 256)));
	}


	/*
	 * The racing line through one route cell, from the gate it is entered by to the gate it is left
	 * by, bent around the cell centre. The curve stays inside the cell and its end tangents point
	 * along the lines to the neighbouring centres, so consecutive cells join without a heading jump.
	 */
	inline Curve Make_Cell_Curve(Vec2 entry_gate, Vec2 centre, Vec2 exit_gate, bool reverse = false)
	{
		return(Make_Quadratic(entry_gate, centre, exit_gate, reverse));
	}


	/*
	 * A curve from an arbitrary pose to a target point that arrives with heading `arrive16`. The
	 * handles shrink until every sample satisfies `inside`, so a rebuilt curve never cuts into a
	 * cell the vehicle has not reserved. `travel16` is the direction of travel at the start (the
	 * hull heading, or its opposite when backing up).
	 */
	template <typename InsideFn>
	inline Curve Make_Fitted_Curve(Vec2 from, int travel16, Vec2 to, int arrive16, bool reverse, InsideFn inside)
	{
		int const chord = Length(to.X - from.X, to.Y - from.Y);
		if (chord == 0) {
			return(Make_Line(from, to, reverse));
		}
		int const chord16 = Heading_Of(to.X - from.X, to.Y - from.Y);
		if (std::abs(Delta16(travel16, chord16)) <= 64 && std::abs(Delta16(arrive16, chord16)) <= 64) {
			return(Make_Line(from, to, reverse));
		}
		// A curve that cannot fit with any handle keeps its smallest handles rather than becoming a straight
		// line, so the start and end headings still match; Corridor_Clamp absorbs the last lepton or two.
		Curve smallest;
		int const turn = std::abs(Delta16(travel16, arrive16));
		int const start_handle = (turn > 0x4000) ? (chord * 2) / 3 : (chord * 2) / 5;
		for (int handle = std::max(1, start_handle); handle >= 1; handle = (handle > 4) ? handle * 3 / 4 : handle - 1) {
			Vec2 const a = Along(from, travel16, handle);
			Vec2 const b = Along(to, arrive16 + 0x8000, handle);
			smallest = Make_Cubic(from, a, b, to, reverse);
			bool ok = true;
			for (int i = 1; i < LUT_STEPS && ok; i++) {
				ok = inside(Evaluate(smallest, (i * T_ONE) / LUT_STEPS));
			}
			if (ok) {
				return(smallest);
			}
		}
		return(smallest);
	}


	// Make_Fitted_Curve kept inside one cell.
	inline Curve Make_Pose_Curve(Vec2 from, int travel16, Vec2 to, int arrive16, Vec2 cell_centre, bool reverse = false)
	{
		return(Make_Fitted_Curve(from, travel16, to, arrive16, reverse, [cell_centre](Vec2 p) { return(Inside_Cell(p, cell_centre, 2)); }));
	}


	// The cell a lepton position lies in, as its centre (positions are never negative on the map).
	inline constexpr Vec2 Cell_Centre_Of(Vec2 p)
	{
		return(Vec2{(p.X / CELL) * CELL + HALF_CELL, (p.Y / CELL) * CELL + HALF_CELL});
	}


	/*
	 * Keeps a position inside one of two cells. A point exactly on a shared cell corner, or a rounding
	 * step past an edge, would otherwise count as standing in a neighbouring cell off the route.
	 */
	inline Vec2 Corridor_Clamp(Vec2 p, Vec2 centre_a, Vec2 centre_b)
	{
		Vec2 const cell = Cell_Centre_Of(p);
		if (cell == centre_a || cell == centre_b) {
			return(p);
		}
		auto clamp_into = [p](Vec2 c) {
			return(Vec2{
				std::clamp(p.X, c.X - HALF_CELL, c.X + HALF_CELL - 1),
				std::clamp(p.Y, c.Y - HALF_CELL, c.Y + HALF_CELL - 1)});
		};
		Vec2 const a = clamp_into(centre_a);
		Vec2 const b = clamp_into(centre_b);
		int const da = std::abs(a.X - p.X) + std::abs(a.Y - p.Y);
		int const db = std::abs(b.X - p.X) + std::abs(b.Y - p.Y);
		return(da <= db ? a : b);
	}


	/*
	 * One move from wherever the vehicle is to the centre of the next cell, as one or two curves.
	 * A diagonal step is split at the shared corner with a diagonal heading there, so neither half
	 * strays into the two side cells.
	 */
	struct Segment
	{
		Curve Leg[2];
		int Count = 0;
		int Length = 0;
		Vec2 From_Cell;
		Vec2 To_Cell;

		bool Is_Empty(void) const { return(Count == 0); }
	};


	inline Segment Plan_Segment(Vec2 from, int travel16, Vec2 to_centre, int arrive16, bool reverse = false)
	{
		Segment seg;
		seg.From_Cell = Cell_Centre_Of(from);
		seg.To_Cell = Cell_Centre_Of(to_centre);
		int const cdx = (seg.To_Cell.X - seg.From_Cell.X) / CELL;
		int const cdy = (seg.To_Cell.Y - seg.From_Cell.Y) / CELL;
		Vec2 const fc = seg.From_Cell;
		Vec2 const tc = seg.To_Cell;

		if (cdx == 0 && cdy == 0) {
			seg.Leg[0] = Make_Pose_Curve(from, travel16, to_centre, arrive16, tc, reverse);
			seg.Count = 1;
		} else if (std::abs(cdx) == 1 && std::abs(cdy) == 1) {
			Vec2 const corner = Gate(fc, tc);
			int const diagonal16 = Heading_Of(cdx, cdy);
			seg.Leg[0] = Make_Pose_Curve(from, travel16, corner, diagonal16, fc, reverse);
			seg.Leg[1] = Make_Pose_Curve(corner, diagonal16, to_centre, arrive16, tc, reverse);
			seg.Count = 2;
		} else if (std::abs(cdx) + std::abs(cdy) == 1) {
			auto inside = [fc, tc](Vec2 p) { return(Inside_Cell(p, fc, 2) || Inside_Cell(p, tc, 2)); };
			seg.Leg[0] = Make_Fitted_Curve(from, travel16, to_centre, arrive16, reverse, inside);
			seg.Count = 1;
		} else {
			seg.Leg[0] = Make_Line(from, to_centre, reverse);
			seg.Count = 1;
		}
		for (int i = 0; i < seg.Count; i++) {
			seg.Length += seg.Leg[i].Length;
		}
		return(seg);
	}


	inline Curve const & Leg_At(Segment const & seg, int distance, int & local)
	{
		local = distance;
		if (seg.Count == 2 && (distance > seg.Leg[0].Length || seg.Leg[0].Length == 0)) {
			local = distance - seg.Leg[0].Length;
			return(seg.Leg[1]);
		}
		return(seg.Leg[0]);
	}


	// The pose `distance` leptons along a segment, kept inside the segment's two cells.
	inline Pose Sample(Segment const & seg, int distance, int fallback_heading = 0)
	{
		int local = 0;
		Curve const & leg = Leg_At(seg, std::clamp(distance, 0, seg.Length), local);
		Pose pose = Sample(leg, local, fallback_heading);
		pose.At = Corridor_Clamp(pose.At, seg.From_Cell, seg.To_Cell);
		return(pose);
	}


	inline int Radius_At(Segment const & seg, int distance)
	{
		int local = 0;
		Curve const & leg = Leg_At(seg, std::clamp(distance, 0, seg.Length), local);
		return(Radius_At(leg, local));
	}


	/*
	 * The direction of travel to arrive at cell centre `b` with, coming from `a` and leaving toward
	 * `c`: halfway between the two steps, so the turn is shared between the two segments, but never
	 * more than 67.5 degrees off the step into `b`. With no next cell it is the step into `b`.
	 */
	inline int Arrival_Heading(Vec2 a, Vec2 b, bool has_next, Vec2 c)
	{
		int const in16 = Heading_Of(b.X - a.X, b.Y - a.Y);
		if (!has_next) {
			return(in16);
		}
		int const out16 = Heading_Of(c.X - b.X, c.Y - b.Y, in16);
		int const half = Delta16(in16, out16) / 2;
		return(Wrap16(in16 + std::clamp(half, -0x3000, 0x3000)));
	}


	/*
	 * Largest speed, as a fraction of `max_speed` scaled by 256, from which the vehicle can still stop
	 * within `distance` leptons braking at `brake_q8` (leptons per tick squared, scaled by 256).
	 */
	inline int Stop_Speed_Q8(int distance, int max_speed, int brake_q8)
	{
		if (max_speed <= 0) {
			return(256);
		}
		std::int64_t const v_q8 = Isqrt(std::int64_t(2) * brake_q8 * std::max(0, distance) * 256);
		return(static_cast<int>(std::clamp<std::int64_t>(v_q8 / max_speed, 0, 256)));
	}


	/*
	 * A three-point turn on the spot: forward, back and forward again, each leg turning a third of
	 * the way, ending on `centre` with heading `desired16`. The legs' chords sum to zero, so the
	 * vehicle returns to where it started. `leg` is the length of the first and last chords.
	 */
	struct ThreePointTurn
	{
		Curve Leg[3];
		int Count = 0;
	};


	inline ThreePointTurn Plan_Three_Point_Turn(Vec2 centre, int heading16, int desired16, int leg = 56)
	{
		ThreePointTurn turn;
		int const delta = Delta16(heading16, desired16);
		if (delta == 0) {
			return(turn);
		}
		int const phi = delta / 3;							// Signed turn per leg.
		int const h1 = Wrap16(heading16 + phi);
		int const h2 = Wrap16(heading16 + 2 * phi);
		int const h3 = Wrap16(desired16);

		/*
		 * Chord i points along the mid-leg heading. With equal outer chords L, the middle chord is
		 * 2 L cos(phi), which makes the three chords close: u1 + u3 = 2 cos(phi) u2.
		 */
		int const cos_phi = Sin_Q(phi + 0x4000);
		int const middle = std::max(8, static_cast<int>((std::int64_t(2) * leg * cos_phi) >> UNIT_Q));
		Vec2 const p0 = centre;
		Vec2 const p1 = Along(p0, Wrap16(heading16 + phi / 2), leg);
		Vec2 const p2 = Along(p1, Wrap16(heading16 + phi + phi / 2 + 0x8000), middle);
		Vec2 const p3 = centre;

		int const handle0 = leg / 3;
		int const handle1 = middle / 3;
		turn.Leg[0] = Make_Cubic(p0, Along(p0, heading16, handle0), Along(p1, h1 + 0x8000, handle0), p1, false);
		turn.Leg[1] = Make_Cubic(p1, Along(p1, h1 + 0x8000, handle1), Along(p2, h2, handle1), p2, true);
		turn.Leg[2] = Make_Cubic(p2, Along(p2, h2, handle0), Along(p3, h3 + 0x8000, handle0), p3, false);
		turn.Count = 3;
		return(turn);
	}


	// 0 at t = 0, T_ONE at t = T_ONE, flat at both ends.
	inline int Smoothstep_Q(int t)
	{
		std::int64_t const s = std::clamp(t, 0, T_ONE);
		return(static_cast<int>((s * s * (3 * std::int64_t(T_ONE) - 2 * s)) / (std::int64_t(T_ONE) * T_ONE)));
	}


	// Furthest a pass point lies from its cell centre, so the line through it keeps clear of the cell's edges.
	inline constexpr int PASS_MAX_OFFSET = 96;


	/*
	 * Where a car crosses a route cell it drives through without stopping. A corner is driven as one
	 * circular arc between the straight lines through the neighbouring centres, as wide as the straight
	 * run on each side allows, so the pass point lies inside the corner and its heading halves the turn.
	 * A side has a whole step of room, or half of one when it is diagonal (it must cross the shared
	 * corner on the centre line) or when the next corner shares it. Straight on, at the end of the route
	 * and for turns wider than max_turn the pass pose is the centre with the incoming heading.
	 */
	inline Pose Pass_Pose(Vec2 prev, Vec2 here, bool has_next, Vec2 next, bool prev_corner, bool next_corner,
		int max_turn = 0x4000, int max_offset = PASS_MAX_OFFSET)
	{
		int const in16 = Heading_Of(here.X - prev.X, here.Y - prev.Y);
		Pose pose;
		pose.At = here;
		pose.Heading16 = in16;
		if (!has_next || next == here) {
			return(pose);
		}
		int const out16 = Heading_Of(next.X - here.X, next.Y - here.Y, in16);
		int const turn = Delta16(in16, out16);
		if (turn == 0 || std::abs(turn) > max_turn) {
			return(pose);
		}
		int const half = turn / 2;
		auto room_of = [](Vec2 a, Vec2 b, bool shared) {
			int const len = Length(b.X - a.X, b.Y - a.Y);
			return((shared || (a.X != b.X && a.Y != b.Y)) ? len / 2 : len);
		};
		int const room = std::min(room_of(prev, here, prev_corner), room_of(here, next, next_corner));

		// The arc's middle lies room * tan(half / 2) inside the corner.
		int const sin_half = std::max(1, Sin_Q(std::abs(half)));
		int const cos_half = Sin_Q(std::abs(half) + 0x4000);
		int const offset = std::min<int>(max_offset, static_cast<int>((std::int64_t(room) * ((1 << UNIT_Q) - cos_half)) / sin_half));
		int const inner16 = Wrap16(in16 + half + (turn > 0 ? 0x4000 : -0x4000));
		pose.At = Along(here, inner16, offset);
		pose.Heading16 = Wrap16(in16 + half);
		return(pose);
	}


	/*
	 * A turn on the spot about a point `radius` ahead of the centre (the front wheels): the rear swings
	 * round while that point slides across, so the centre ends where it began and strays no further than
	 * `radius` from it. `t` runs from 0 to T_ONE and the turn eases in and out.
	 */
	inline Pose Pivot_Pose(Vec2 centre, int from16, int to16, int t, int radius)
	{
		int const s = Smoothstep_Q(t);
		int const delta = Delta16(from16, to16);
		int const heading = Wrap16(from16 + static_cast<int>((std::int64_t(delta) * s) / T_ONE));

		// Pivot point minus hull direction, both in unit vectors scaled by 1 << UNIT_Q, rounded once.
		Vec2 const u0 = Unit_Of(from16);
		Vec2 const u1 = Unit_Of(to16);
		Vec2 const uh = Unit_Of(heading);
		std::int64_t const ox = u0.X + ((std::int64_t(u1.X) - u0.X) * s) / T_ONE - uh.X;
		std::int64_t const oy = u0.Y + ((std::int64_t(u1.Y) - u0.Y) * s) / T_ONE - uh.Y;
		Pose pose;
		pose.At = (s <= 0 || s >= T_ONE) ? centre : Vec2{
			centre.X + Round_Div(ox * radius, std::int64_t(1) << UNIT_Q),
			centre.Y + Round_Div(oy * radius, std::int64_t(1) << UNIT_Q)};
		pose.Heading16 = heading;
		return(pose);
	}


	// Ticks a turn on the spot of `delta16` takes at a rate of turn of `rot` (Dir256 units per tick), at least 2.
	// The arc divided by the rate, rounded down, as FacingClass::Set_Desired times the stock turn.
	inline int Pivot_Ticks(int delta16, int rot)
	{
		int const rate = std::max(1, rot) * 256;
		return(std::max(2, std::abs(delta16) / rate));
	}


	// Leaves room for every leg inside the cell, so a turn started off-centre still never crosses into a neighbour.
	inline ThreePointTurn Plan_Fitted_Three_Point_Turn(Vec2 centre, int heading16, int desired16, int leg = 72)
	{
		Vec2 const cell = Cell_Centre_Of(centre);
		ThreePointTurn turn;
		for (int size = leg; size >= 12; size -= 6) {
			turn = Plan_Three_Point_Turn(centre, heading16, desired16, size);
			bool ok = true;
			for (int i = 0; i < turn.Count && ok; i++) {
				for (int s = 0; s <= LUT_STEPS && ok; s++) {
					ok = Inside_Cell(Evaluate(turn.Leg[i], (s * T_ONE) / LUT_STEPS), cell, -4);
				}
			}
			if (ok) {
				return(turn);
			}
		}
		return(ThreePointTurn{});
	}
}
