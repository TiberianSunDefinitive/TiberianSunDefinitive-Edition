/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carpath.h"

#include <cstdio>
#include <cstdlib>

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

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
