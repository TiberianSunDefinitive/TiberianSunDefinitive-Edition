/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carpath.h"
#include "bodylean.h"
#include "wheelturn.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace CarPath;

namespace {

int Failures = 0;

void Check(bool ok, char const * name)
{
	std::printf("%-78s %s\n", name, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

Vec2 Centre(int cx, int cy)
{
	return(Vec2{cx * CELL + HALF_CELL, cy * CELL + HALF_CELL});
}

// The eight neighbour steps, 0 = north clockwise.
constexpr int STEP_X[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
constexpr int STEP_Y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

// Walks a curve in small arc-length steps and reports the worst heading change per step.
int Worst_Heading_Step(Curve const & c, int step)
{
	int worst = 0;
	int prev = Sample(c, 0).Heading16;
	for (int d = step; d <= c.Length; d += step) {
		int const h = Sample(c, d, prev).Heading16;
		worst = std::max(worst, std::abs(Delta16(prev, h)));
		prev = h;
	}
	return(worst);
}

bool Curve_Inside(Curve const & c, Vec2 centre, int slack)
{
	for (int d = 0; d <= c.Length; d++) {
		if (!Inside_Cell(Sample(c, d).At, centre, slack)) {
			return(false);
		}
	}
	return(true);
}


struct RouteStats
{
	int MinRadius = 1 << 20;
	int Length = 0;
	int Time = 0;				// Ticks at a nominal 8 leptons per tick, slowed for corners as the car is.
	int WorstJoin = 0;
	bool InRoute = true;
	bool Lands = true;
};


/*
 * Drives a route of steps (0 = north clockwise) as the car does, one segment per cell step, either
 * through every centre (the old way) or through the pass points of the racing line.
 */
RouteStats Drive_Route(std::vector<int> const & steps, bool racing)
{
	std::vector<Vec2> cells{Centre(40, 40)};
	for (int s : steps) {
		cells.push_back(Vec2{cells.back().X + STEP_X[s] * CELL, cells.back().Y + STEP_Y[s] * CELL});
	}
	int const n = static_cast<int>(cells.size());
	RouteStats stats;
	Vec2 pos = cells[0];
	int heading = Heading_Of(cells[1].X - cells[0].X, cells[1].Y - cells[0].Y);
	std::int64_t time_q8 = 0;
	for (int k = 1; k < n; k++) {
		Vec2 const prev = cells[k - 1];
		Vec2 const here = cells[k];
		bool const has_next = k + 1 < n;
		Vec2 const next = has_next ? cells[k + 1] : here;
		Pose target;
		if (racing) {
			bool const prev_corner = k < 2 || steps[k - 2] != steps[k - 1];
			bool const next_corner = k + 1 < n - 1 && steps[k] != steps[k + 1];
			target = Pass_Pose(prev, here, has_next, next, prev_corner, next_corner, 0x6000);
		} else {
			target.At = here;
			target.Heading16 = Arrival_Heading(prev, here, has_next, next);
		}
		Segment const seg = Plan_Segment(pos, heading, target.At, target.Heading16);
		stats.WorstJoin = std::max(stats.WorstJoin, std::abs(Delta16(heading, Sample(seg, 0, heading).Heading16)));
		for (int d = 0; d <= seg.Length; d += 2) {
			Vec2 const cell = Cell_Centre_Of(Sample(seg, d, heading).At);
			stats.InRoute = stats.InRoute && (cell == prev || cell == here);
			int const radius = Radius_At(seg, d);
			stats.MinRadius = std::min(stats.MinRadius, radius);
			int const frac = std::clamp(static_cast<int>(Isqrt(std::int64_t(radius) * 65536 / 144)), 216, 256);
			time_q8 += (2 * 256 * 256) / (8 * frac);
		}
		stats.Length += seg.Length;
		Pose const end = Sample(seg, seg.Length, heading);
		pos = end.At;
		heading = end.Heading16;
	}
	stats.Time = static_cast<int>(time_q8 / 256);
	stats.Lands = pos == cells[n - 1];
	return(stats);
}

}

int main(void)
{
	// Heading and unit-vector primitives.
	Check(Heading_Of(0, -10) == 0, "Heading_Of north is 0");
	Check(Heading_Of(10, 0) == 0x4000, "Heading_Of east is 0x4000");
	Check(Heading_Of(0, 10) == 0x8000, "Heading_Of south is 0x8000");
	Check(Heading_Of(-10, 0) == 0xC000, "Heading_Of west is 0xC000");
	Check(std::abs(Delta16(Heading_Of(10, -10), 0x2000)) <= 2, "Heading_Of north-east is within 2 units of 0x2000");
	{
		bool round_trip = true;
		for (int h = 0; h < 0x10000; h += 97) {
			Vec2 const u = Unit_Of(h);
			int const back = Heading_Of(u.X, u.Y);
			int const len = Length(u.X, u.Y);
			if (std::abs(Delta16(h, back)) > 8 || std::abs(len - (1 << UNIT_Q)) > 8) {
				round_trip = false;
			}
		}
		Check(round_trip, "Unit_Of and Heading_Of round-trip within 8 units and unit length");
	}

	/*
	 * Every pair of route steps through a cell: the racing line stays inside the cell, starts and
	 * ends on the gates, and its end headings match the straight lines to the neighbour centres.
	 */
	{
		Vec2 const c = Centre(10, 10);
		bool inside = true;
		bool ends = true;
		bool tangents = true;
		bool smooth = true;
		for (int in = 0; in < 8; in++) {
			for (int out = 0; out < 8; out++) {
				int const turn = std::abs((out - in + 12) % 8 - 4);	// 0 = straight on, 4 = doubling back.
				if (turn == 4) {
					continue;	// Doubling back through one cell is a three-point turn, not a curve.
				}
				Vec2 const prev = Vec2{c.X - STEP_X[in] * CELL, c.Y - STEP_Y[in] * CELL};
				Vec2 const next = Vec2{c.X + STEP_X[out] * CELL, c.Y + STEP_Y[out] * CELL};
				Curve const curve = Make_Cell_Curve(Gate(prev, c), c, Gate(c, next));
				inside = inside && Curve_Inside(curve, c, 1);
				ends = ends && Sample(curve, 0).At == Gate(prev, c) && Sample(curve, curve.Length).At == Gate(c, next);
				int const want_in = Heading_Of(c.X - prev.X, c.Y - prev.Y);
				int const want_out = Heading_Of(next.X - c.X, next.Y - c.Y);
				tangents = tangents
					&& std::abs(Delta16(Start_Heading(curve), want_in)) <= 4
					&& std::abs(Delta16(End_Heading(curve), want_out)) <= 4;
				if (turn <= 2) {	// Up to 90 degrees: no single 4-lepton step may turn by more than 12 degrees.
					int const worst = Worst_Heading_Step(curve, 4);
					if (worst > 0x0880) {
						std::printf("  in %d out %d worst step %d\n", in, out, worst);
						smooth = false;
					}
				}
			}
		}
		Check(inside, "Cell curves stay inside their cell for every entry and exit step");
		Check(ends, "Cell curves start and end exactly on their gates");
		Check(tangents, "Cell curve end headings point along the lines to the neighbour centres");
		Check(smooth, "Cell curves up to 90 degrees turn smoothly at 4-lepton steps");
	}

	// A whole route: no heading jump at any gate and it lands exactly on the last centre.
	{
		int const route[] = { 0, 0, 1, 1, 2, 2, 1, 0, 0 };
		Vec2 cells[std::size(route) + 1];
		cells[0] = Centre(20, 20);
		for (size_t i = 0; i < std::size(route); i++) {
			cells[i + 1] = Vec2{cells[i].X + STEP_X[route[i]] * CELL, cells[i].Y + STEP_Y[route[i]] * CELL};
		}
		int const n = static_cast<int>(std::size(cells));
		int worst_join = 0;
		int prev_end = -1;
		Vec2 last_point;
		for (int i = 1; i < n; i++) {
			Vec2 const entry = Gate(cells[i - 1], cells[i]);
			Curve const curve = (i == n - 1) ? Make_Line(entry, cells[i]) : Make_Cell_Curve(entry, cells[i], Gate(cells[i], cells[i + 1]));
			if (prev_end >= 0) {
				worst_join = std::max(worst_join, std::abs(Delta16(prev_end, Start_Heading(curve))));
			}
			prev_end = End_Heading(curve);
			last_point = Sample(curve, curve.Length).At;
		}
		Check(worst_join <= 8, "A multi-cell route joins its cell curves with no heading jump");
		Check(last_point == cells[n - 1], "A route ends exactly on the last cell centre");
	}

	// Starting from rest at a centre facing up to 90 degrees off the exit: a curve, not a pivot.
	{
		Vec2 const c = Centre(5, 5);
		bool ok = true;
		for (int off = -0x4000; off <= 0x4000; off += 0x1000) {
			for (int out = 0; out < 8; out++) {
				Vec2 const next = Vec2{c.X + STEP_X[out] * CELL, c.Y + STEP_Y[out] * CELL};
				int const exit16 = Heading_Of(next.X - c.X, next.Y - c.Y);
				int const start16 = Wrap16(exit16 + off);
				Curve const curve = Make_Pose_Curve(c, start16, Gate(c, next), exit16, c);
				bool const in_cell = Curve_Inside(curve, c, 2);
				int const start_err = std::abs(Delta16(Start_Heading(curve, start16), start16));
				int const end_err = std::abs(Delta16(End_Heading(curve, exit16), exit16));
				bool const good = in_cell && start_err <= (off == 0 ? 8 : 0x0400) && end_err <= 0x0400;
				if (!good) {
					std::printf("  off %d out %d inside %d start_err %d end_err %d order %d\n", off, out, in_cell ? 1 : 0, start_err, end_err, curve.Order);
				}
				ok = ok && good;
			}
		}
		Check(ok, "Pose curves from rest start on the hull heading, end on the exit and stay in the cell");
	}

	// Three-point turns end on the centre with the wanted heading and stay inside the cell.
	{
		Vec2 const c = Centre(8, 8);
		bool closes = true;
		bool inside = true;
		bool legs = true;
		for (int from = 0; from < 0x10000; from += 0x1000) {
			for (int delta : { 0x6000, -0x6000, 0x7000, -0x7000, 0x8000 }) {
				ThreePointTurn const turn = Plan_Three_Point_Turn(c, from, Wrap16(from + delta));
				legs = legs && turn.Count == 3 && !turn.Leg[0].Reverse && turn.Leg[1].Reverse && !turn.Leg[2].Reverse;
				for (int i = 0; i < turn.Count; i++) {
					inside = inside && Curve_Inside(turn.Leg[i], c, 0);
				}
				Curve const & last = turn.Leg[turn.Count - 1];
				closes = closes
					&& Sample(last, last.Length).At == c
					&& std::abs(Delta16(End_Heading(last), Wrap16(from + delta))) <= 0x0300;
			}
		}
		Check(legs, "Three-point turns are forward, reverse, forward");
		Check(inside, "Three-point turns stay inside the vehicle's own cell");
		Check(closes, "Three-point turns end on the centre facing the wanted way");
	}

	// A three-point turn started off-centre shrinks to fit, so no leg crosses into a neighbour cell.
	{
		Vec2 const c = Centre(9, 9);
		bool ok = true;
		for (int dx : { -60, 0, 60 }) {
			for (int dy : { -60, 0, 60 }) {
				Vec2 const start{c.X + dx, c.Y + dy};
				for (int from = 0; from < 0x10000; from += 0x2000) {
					for (int delta : { 0x2400, 0x6000, -0x8000 }) {
						ThreePointTurn const turn = Plan_Fitted_Three_Point_Turn(start, from, Wrap16(from + delta));
						for (int i = 0; i < turn.Count; i++) {
							ok = ok && Curve_Inside(turn.Leg[i], c, 0);
						}
						ok = ok && (turn.Count == 0 || Sample(turn.Leg[turn.Count - 1], turn.Leg[turn.Count - 1].Length).At == start);
					}
				}
			}
		}
		Check(ok, "Off-centre three-point turns stay in their cell and end where they began");
	}

	/*
	 * Centre-to-centre driving over every pair of consecutive steps that turns 135 degrees or less:
	 * each segment stays in its two cells, passes through the centres, and the heading never jumps,
	 * within a segment or across the centre between two segments.
	 */
	{
		bool cells_ok = true;
		bool lands = true;
		int worst_step = 0;
		int worst_join = 0;
		for (int first = 0; first < 8; first++) {
			for (int second = 0; second < 8; second++) {
				int const turn = std::abs((second - first + 12) % 8 - 4);	// 0 = straight on, 4 = doubling back.
				if (turn == 4) {
					continue;
				}
				Vec2 const a = Centre(30, 30);
				Vec2 const b = Vec2{a.X + STEP_X[first] * CELL, a.Y + STEP_Y[first] * CELL};
				Vec2 const c = Vec2{b.X + STEP_X[second] * CELL, b.Y + STEP_Y[second] * CELL};
				Vec2 const d = Vec2{c.X + STEP_X[second] * CELL, c.Y + STEP_Y[second] * CELL};
				int const start16 = Heading_Of(b.X - a.X, b.Y - a.Y);
				Segment const ab = Plan_Segment(a, start16, b, Arrival_Heading(a, b, true, c));
				int const arrive_b = Sample(ab, ab.Length, start16).Heading16;
				Segment const bc = Plan_Segment(b, arrive_b, c, Arrival_Heading(b, c, true, d));
				for (Segment const * seg : { &ab, &bc }) {
					int prev = Sample(*seg, 0, start16).Heading16;
					for (int dist = 0; dist <= seg->Length; dist++) {
						Pose const p = Sample(*seg, dist, prev);
						Vec2 const cell = Cell_Centre_Of(p.At);
						cells_ok = cells_ok && (cell == seg->From_Cell || cell == seg->To_Cell);
						worst_step = std::max(worst_step, std::abs(Delta16(prev, p.Heading16)));
						prev = p.Heading16;
					}
					lands = lands && Sample(*seg, seg->Length).At == seg->To_Cell;
				}
				worst_join = std::max(worst_join, std::abs(Delta16(arrive_b, Sample(bc, 0, arrive_b).Heading16)));
			}
		}
		std::printf("  worst heading change per lepton %d, worst join %d\n", worst_step, worst_join);
		Check(cells_ok, "Segments never leave the two cells they join, diagonal corners included");
		Check(lands, "Segments end exactly on the next cell centre");
		Check(worst_step <= 0x0300, "Segment headings never turn more than about 4 degrees per lepton");
		Check(worst_join <= 0x0100, "Consecutive segments join at a centre without a heading jump");
	}

	// A re-order mid-segment rebuilds from the current pose: no position or heading jump.
	{
		Vec2 const a = Centre(12, 12);
		Vec2 const b = Centre(12, 11);
		Segment const old_seg = Plan_Segment(a, 0, b, 0);
		bool ok = true;
		for (int dist = 8; dist < old_seg.Length; dist += 24) {
			Pose const now = Sample(old_seg, dist, 0);
			for (int arrive : { 0x2000, -0x2000 & 0xFFFF, 0 }) {
				Segment const fresh = Plan_Segment(now.At, now.Heading16, b, arrive);
				Pose const start = Sample(fresh, 0, now.Heading16);
				ok = ok && start.At == now.At && std::abs(Delta16(start.Heading16, now.Heading16)) <= 0x0200
					&& Sample(fresh, fresh.Length).At == b;
			}
		}
		Check(ok, "Mid-segment rebuilds start on the current pose and still land on the centre");
	}

	// Corner speed: tighter turns allow less speed, straights allow full speed.
	{
		int const straight = Corner_Speed_Q8(1 << 20, 10, 64);
		int const wide = Corner_Speed_Q8(256, 10, 64);
		int const tight = Corner_Speed_Q8(64, 10, 64);
		Check(straight == 256 && wide > tight && tight >= 48, "Corner speed falls with radius and never below the floor");
	}

	// Same inputs, same outputs: sampling is pure integer arithmetic.
	{
		Vec2 const c = Centre(3, 4);
		Curve const a = Make_Cell_Curve(Gate(Centre(3, 5), c), c, Gate(c, Centre(4, 3)));
		Curve const b = Make_Cell_Curve(Gate(Centre(3, 5), c), c, Gate(c, Centre(4, 3)));
		bool same = a.Length == b.Length;
		for (int d = 0; d <= a.Length && same; d += 3) {
			Pose const pa = Sample(a, d);
			Pose const pb = Sample(b, d);
			same = pa.At == pb.At && pa.Heading16 == pb.Heading16;
		}
		Check(same, "Curve sampling is deterministic");
	}

	// Pass points: inside their cell, halving the turn, the centre when the route runs straight or ends.
	{
		Vec2 const c = Centre(15, 15);
		bool inside = true;
		bool halves = true;
		bool centred = true;
		for (int in = 0; in < 8; in++) {
			for (int out = 0; out < 8; out++) {
				int const turn = std::abs((out - in + 12) % 8 - 4);
				if (turn == 4) {
					continue;
				}
				Vec2 const prev = Vec2{c.X - STEP_X[in] * CELL, c.Y - STEP_Y[in] * CELL};
				Vec2 const next = Vec2{c.X + STEP_X[out] * CELL, c.Y + STEP_Y[out] * CELL};
				int const in16 = Heading_Of(c.X - prev.X, c.Y - prev.Y);
				int const out16 = Heading_Of(next.X - c.X, next.Y - c.Y);
				for (int corners = 0; corners < 4; corners++) {
					Pose const p = Pass_Pose(prev, c, true, next, (corners & 1) != 0, (corners & 2) != 0, 0x6000);
					inside = inside && Inside_Cell(p.At, c, -(HALF_CELL - PASS_MAX_OFFSET - 1));
					halves = halves && std::abs(Delta16(Wrap16(in16 + Delta16(in16, out16) / 2), p.Heading16)) <= 4;
					if (turn == 0) {
						centred = centred && p.At == c;
					}
				}
				centred = centred && Pass_Pose(prev, c, false, next, false, false).At == c;
			}
		}
		Check(inside, "Pass points stay within PASS_MAX_OFFSET of their cell centre");
		Check(halves, "Pass headings halve the turn at the cell");
		Check(centred, "Straight runs and route ends pass through the centre");
	}

	/*
	 * The racing line against driving through every centre: it stays in the route's cells, lands on the
	 * last centre, never turns tighter, is never longer and never slower.
	 */
	{
		std::vector<std::vector<int>> const routes = {
			{ 0, 0, 0, 2, 2, 2 },			// 90-degree corner
			{ 0, 0, 2, 2, 4, 4 },			// two corners, a U
			{ 0, 1, 0, 1, 0, 1, 0 },		// zig-zag
			{ 0, 0, 1, 1, 2, 2 },			// two 45-degree corners
			{ 0, 0, 0, 3, 3, 3 },			// 135-degree hairpin
			{ 2, 2, 1, 0, 7, 6, 6 },		// sweeping S through diagonals
			{ 0, 2, 0, 2, 0, 2 }			// staircase of 90-degree corners
		};
		bool in_route = true;
		bool lands = true;
		bool wider = true;
		bool shorter = true;
		bool faster = true;
		bool joined = true;
		for (size_t r = 0; r < routes.size(); r++) {
			RouteStats const old_way = Drive_Route(routes[r], false);
			RouteStats const racing = Drive_Route(routes[r], true);
			std::printf("  route %d: min radius %d -> %d, length %d -> %d, time %d -> %d, worst join %d\n", int(r),
				old_way.MinRadius, racing.MinRadius, old_way.Length, racing.Length, old_way.Time, racing.Time, racing.WorstJoin);
			in_route = in_route && racing.InRoute;
			lands = lands && racing.Lands;
			wider = wider && racing.MinRadius >= old_way.MinRadius;
			shorter = shorter && racing.Length <= old_way.Length;
			faster = faster && racing.Time <= old_way.Time;
			joined = joined && racing.WorstJoin <= 0x0200;
		}
		Check(in_route, "The racing line never leaves the cells of its route");
		Check(lands, "The racing line ends exactly on the last centre");
		Check(wider, "The racing line never turns tighter than driving through every centre");
		Check(shorter, "The racing line is never longer than driving through every centre");
		Check(faster, "The racing line is never slower than driving through every centre");
		Check(joined, "Racing-line segments join without a heading jump");
	}

	// The 90-degree corner is at least 1.75 times as wide as through the centre.
	{
		std::vector<int> const corner{ 0, 0, 0, 2, 2, 2 };
		Check(4 * Drive_Route(corner, true).MinRadius >= 7 * Drive_Route(corner, false).MinRadius,
			"A 90-degree corner is driven at least 1.75 times as wide on the racing line");
	}

	// Pivots on the spot: start and end on the centre, never stray beyond the pivot radius, take the stock time.
	{
		Vec2 const c = Centre(6, 6);
		bool ends = true;
		bool near = true;
		bool monotonic = true;
		for (int from = 0; from < 0x10000; from += 0x1800) {
			for (int delta : { 0x0C00, -0x2000, 0x4000, -0x6000, 0x7FFF }) {
				int const to = Wrap16(from + delta);
				Pose const start = Pivot_Pose(c, from, to, 0, 28);
				Pose const finish = Pivot_Pose(c, from, to, T_ONE, 28);
				ends = ends && start.At == c && start.Heading16 == from && finish.At == c && finish.Heading16 == to;
				int prev = from;
				for (int t = 0; t <= T_ONE; t += 64) {
					Pose const p = Pivot_Pose(c, from, to, t, 28);
					near = near && Length(p.At.X - c.X, p.At.Y - c.Y) <= 29;
					int const step = Delta16(prev, p.Heading16);
					monotonic = monotonic && (step == 0 || (step > 0) == (delta > 0));
					prev = p.Heading16;
				}
			}
		}
		Check(ends, "Pivots start and end on the centre with the starting and wanted headings");
		Check(near, "Pivots never move the centre further than the pivot radius");
		Check(monotonic, "Pivots turn one way only");
		Check(Pivot_Ticks(0x8000, 8) == 16 && Pivot_Ticks(0x4000, 8) == 8 && Pivot_Ticks(0x0100, 8) == 2 && Pivot_Ticks(0x4000, 5) == 12,
			"Pivots take the stock rate-of-turn time");
	}

	// Body lean: a motorcycle leans into a turn, a car rolls out of it, nothing when stopped or straight.
	{
		double const top = 8.0;
		double const yaw_ref = (top / BodyLean::REF_RADIUS) * 65536.0 / (2.0 * BodyLean::PI);
		float const bike_right = BodyLean::Roll(top, yaw_ref, top, true);
		float const bike_left = BodyLean::Roll(top, -yaw_ref, top, true);
		float const car_right = BodyLean::Roll(top, yaw_ref, top, false);
		float const hard = BodyLean::Roll(top, yaw_ref * 10.0, top, true);
		double const deg = 180.0 / BodyLean::PI;
		Check(bike_right < 0.0f && bike_left > 0.0f && car_right > 0.0f, "Motorcycles lean into turns and cars roll out of them");
		Check(std::abs(-bike_right * deg - BodyLean::BIKE_REF_DEGREES) < 0.5, "A motorcycle at top speed on the reference arc leans 25 degrees");
		Check(std::abs(car_right * deg) <= BodyLean::CAR_MAX_DEGREES + 0.01 && std::abs(hard * deg) <= BodyLean::BIKE_MAX_DEGREES + 0.01,
			"Lean is capped");
		Check(BodyLean::Roll(0.0, yaw_ref, top, true) == 0.0f && BodyLean::Roll(top, 0.0, top, true) == 0.0f,
			"No lean when stopped or driving straight");
	}

	// Forward U-turn opening semicircle stays inside its two cells with a wide radius.
	{
		Vec2 const c0 = Centre(40, 40);
		Vec2 const n = Vec2{c0.X, c0.Y - CELL};
		Vec2 const w = Vec2{c0.X - CELL, c0.Y};
		Vec2 const w2 = Vec2{w.X - CELL, w.Y};
		Vec2 const leg1_target = Along(n, 0x8000, 32);
		Segment const leg1 = Plan_Segment(c0, 0x4000, leg1_target, 0xC000);
		int min_r1 = 1 << 20;
		bool in1 = true;
		for (int d = 0; d <= leg1.Length; d += 2) {
			Pose const p = Sample(leg1, d, 0x4000);
			Vec2 const cc = Cell_Centre_Of(p.At);
			in1 = in1 && (cc == c0 || cc == n);
			min_r1 = std::min(min_r1, Radius_At(leg1, d));
		}
		Pose const leg2_target = Pass_Pose(n, w, true, w2, true, false, 0x6000);
		Segment const leg2 = Plan_Segment(Sample(leg1, leg1.Length, 0xC000).At, 0xC000, leg2_target.At, leg2_target.Heading16);
		int min_r2 = 1 << 20;
		bool in2 = true;
		for (int d = 0; d <= leg2.Length; d += 2) {
			Pose const p = Sample(leg2, d, 0xC000);
			Vec2 const cc = Cell_Centre_Of(p.At);
			in2 = in2 && (cc == n || cc == w);
			min_r2 = std::min(min_r2, Radius_At(leg2, d));
		}
		std::printf("  U-turn leg1 min radius %d (len %d), leg2 min radius %d (len %d)\n", min_r1, leg1.Length, min_r2, leg2.Length);
		Check(in1 && min_r1 >= 90, "U-turn opening semicircle stays in two cells with radius >= 90");
		Check(in2 && min_r2 >= 75, "U-turn exit leg stays in two cells with radius >= 75");
	}

	// Wheeled U-turn side-cell trigger guard and intermediate curve trigger gating.
	{
		bool side_ok = true;
		for (int mask = 0; mask < 8; mask++) {
			bool const has_tag = (mask & 1) != 0;
			bool const horiz = (mask & 2) != 0;
			bool const vert = (mask & 4) != 0;
			bool const expected = !has_tag && !horiz && !vert;
			side_ok = side_ok && (WheeledTurn::UTurn_Side_Cell_Safe(has_tag, horiz, vert) == expected);
		}
		Check(side_ok, "U-turn side cell is safe only without tag or crossing lines");

		bool trig_ok = true;
		for (int mask = 0; mask < 16; mask++) {
			bool const changed = (mask & 1) != 0;
			bool const is_head_to = (mask & 2) != 0;
			bool const is_origin = (mask & 4) != 0;
			bool const already_fired = (mask & 8) != 0;
			bool const expected = changed && !is_head_to && !is_origin && !already_fired;
			trig_ok = trig_ok && (WheeledTurn::Needs_Intermediate_Cell_Triggers(changed, is_head_to, is_origin, already_fired) == expected);
		}
		Check(trig_ok, "Intermediate curve triggers fire only on a new non-origin non-head-to cell");
	}

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
