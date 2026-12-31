/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "rmgrails.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace RMGRails;

namespace {

int TestsRun = 0;
int TestsFailed = 0;

#define CHECK(expr) do { \
	TestsRun++; \
	if (!(expr)) { \
		std::printf("FAIL (%s:%d): %s\n", __FILE__, __LINE__, #expr); \
		TestsFailed++; \
	} \
} while (0)

Grid Make_Open_Grid(int w, int h, int margin = 3)
{
	Grid g;
	g.Resize(w, h);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			CellInfo & c = g.At(x, y);
			c.Height = 4;
			c.Ramp = 0;
			c.Flags = FLAG_IN_RADAR;
			if (x >= margin && y >= margin && x < w - margin && y < h - margin) {
				c.Flags |= FLAG_PLAYABLE;
			} else {
				c.Flags |= FLAG_EDGE_OK;
			}
		}
	}
	return(g);
}

void Test_Track_Piece_Bijection(void)
{
	// Verify all 4 straight pieces match rules.ini + TRACKS01..04.SNO.
	CHECK(Track_Piece(3, 3) == 1);		// SE -> SE (TRACKS01 NW<->SE)
	CHECK(Track_Piece(7, 7) == 1);		// NW -> NW
	CHECK(Track_Piece(1, 1) == 2);		// NE -> NE (TRACKS02 NE<->SW)
	CHECK(Track_Piece(5, 5) == 2);		// SW -> SW
	CHECK(Track_Piece(0, 0) == 3);		// N  -> N  (TRACKS03 N<->S)
	CHECK(Track_Piece(4, 4) == 3);		// S  -> S
	CHECK(Track_Piece(2, 2) == 4);		// E  -> E  (TRACKS04 E<->W)
	CHECK(Track_Piece(6, 6) == 4);		// W  -> W

	// Verify all 8 +/-45 degree curve pieces match TRACKS05..12.SNO in both directions.
	CHECK(Track_Piece(4, 3) == 5 && Track_Piece(7, 0) == 5);	// N  <-> SE
	CHECK(Track_Piece(2, 3) == 6 && Track_Piece(7, 6) == 6);	// W  <-> SE
	CHECK(Track_Piece(3, 2) == 7 && Track_Piece(6, 7) == 7);	// NW <-> E
	CHECK(Track_Piece(3, 4) == 8 && Track_Piece(0, 7) == 8);	// NW <-> S
	CHECK(Track_Piece(1, 0) == 9 && Track_Piece(4, 5) == 9);	// SW <-> N
	CHECK(Track_Piece(1, 2) == 10 && Track_Piece(6, 5) == 10);	// SW <-> E
	CHECK(Track_Piece(2, 1) == 11 && Track_Piece(5, 6) == 11);	// W  <-> NE
	CHECK(Track_Piece(0, 1) == 12 && Track_Piece(5, 4) == 12);	// S  <-> NE

	// 90-degree, 135-degree, and 180-degree turns must be rejected (piece 0).
	for (int h1 = 0; h1 < 8; h1++) {
		for (int h2 = 0; h2 < 8; h2++) {
			int const p = Track_Piece(h1, h2);
			int const d = Turn_Delta(h1, h2);
			if (d >= -1 && d <= 1) {
				CHECK(p >= 1 && p <= 12);
				// Reversing traversal direction must yield the exact same physical piece.
				CHECK(Track_Piece(Opposite(h2), Opposite(h1)) == p);
			} else {
				CHECK(p == 0);
			}
		}
	}

	// Symmetry transforms must map every valid piece 1..12 bijectively onto 1..12.
	for (int copy = 0; copy < 4; copy++) {
		bool seen[13] = {};
		for (int p = 1; p <= 12; p++) {
			int const tp = Transform_Piece(p, RMGSymmetry::Mode::FourWay, copy);
			CHECK(tp >= 1 && tp <= 12);
			seen[tp] = true;
		}
		for (int p = 1; p <= 12; p++) {
			CHECK(seen[p]);
		}
	}
}

void Test_Monorail_Slopes_And_Gating(void)
{
	// Tslope01..04 correspond to RAMP_WEST(1)..RAMP_SOUTH(4) along matching cardinal axes only.
	CHECK(Monorail_Slope_Offset(1, 2) == 0);	// RAMP_WEST, E
	CHECK(Monorail_Slope_Offset(1, 6) == 0);	// RAMP_WEST, W
	CHECK(Monorail_Slope_Offset(1, 0) == -1);	// RAMP_WEST, N (rejected)
	CHECK(Monorail_Slope_Offset(2, 0) == 1);	// RAMP_NORTH, N
	CHECK(Monorail_Slope_Offset(2, 4) == 1);	// RAMP_NORTH, S
	CHECK(Monorail_Slope_Offset(2, 2) == -1);	// RAMP_NORTH, E (rejected)
	CHECK(Monorail_Slope_Offset(3, 2) == 2);	// RAMP_EAST, E
	CHECK(Monorail_Slope_Offset(4, 4) == 3);	// RAMP_SOUTH, S
	CHECK(Monorail_Slope_Offset(1, 1) == -1);	// diagonal rejected

	CHECK(Ramp_Matches_Approach(1, 4, 4, 2) && Ramp_Exit_Height(1, 4, 2) == 5);		// climb RAMP_WEST heading E
	CHECK(Ramp_Matches_Approach(1, 4, 5, 6) && Ramp_Exit_Height(1, 4, 6) == 4);		// descend RAMP_WEST heading W
	CHECK(!Ramp_Matches_Approach(1, 4, 5, 2));

	// Tiny/Small map gating vs Medium+.
	CHECK(!Is_Large_Enough(0, 0, 50, 50));
	CHECK(!Is_Large_Enough(0, 0, 75, 75));
	CHECK(!Is_Large_Enough(1, 1, 50, 50));
	CHECK(Is_Large_Enough(1, 1, 66, 66));
	CHECK(Is_Large_Enough(2, 1, 100, 80));
	CHECK(Should_Generate(0));
	CHECK(Should_Generate(CHANCE_PERCENT - 1));
	CHECK(!Should_Generate(CHANCE_PERCENT));
}

void Test_Tangent_AStar_Detour_And_Road_Crossing(void)
{
	Grid g = Make_Open_Grid(60, 60, 3);
	std::vector<Point> const starts = { Point{ 6, 6 }, Point{ 53, 53 } };
	// Block start clearance < 16 just as Build_Planning_Grid does.
	for (int y = 0; y < 60; y++) {
		for (int x = 0; x < 60; x++) {
			for (Point const & st : starts) {
				if (Chebyshev(Point{ x, y }, st) < START_CLEARANCE) {
					g.At(x, y).Flags |= FLAG_BLOCKED;
				}
			}
		}
	}
	// Block a central obstacle forcing smooth +/-45 degree detour.
	for (int y = 26; y <= 34; y++) {
		for (int x = 26; x <= 32; x++) {
			g.At(x, y).Flags |= FLAG_BLOCKED;
		}
	}
	// Place a straight NS road at x = 18 (EW rail may cross orthogonally).
	for (int y = 4; y < 56; y++) {
		if (!g.At(18, y).Has(FLAG_BLOCKED)) {
			g.At(18, y).Flags |= FLAG_ROAD_NS;
		}
	}

	SearchBounds bounds;
	Corridor cor;
	bool const ok = Plan_Path(g, Point{ 0, 30 }, 2 /*E*/, Point{ 59, 30 }, 2 /*E*/, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0);
	CHECK(ok);

	PlanResult plan;
	plan.Corridors.push_back(cor);
	CHECK(Validate_Plan(plan, g, starts, 1));

	// Verify the route crossed the NS road cleanly with an EW straight piece (TRACKS04).
	int crossings = 0;
	for (TrackNode const & n : cor.Nodes) {
		if (n.Kind == NodeKind::ROAD_CROSSING) {
			crossings++;
			CHECK(n.At.X == 18);
			CHECK(n.EnterHeading == 2 && n.ExitHeading == 2);
			CHECK(n.Piece == 4);
		}
	}
	CHECK(crossings == 1);
}

void Test_Monorail_Slope_And_Obstacle_Jumps(void)
{
	Grid g = Make_Open_Grid(50, 30, 3);
	// Lower terrain on right half (x >= 16) by 1 level with a RAMP_EAST (3) at x = 15, y = 15.
	for (int y = 0; y < 30; y++) {
		for (int x = 16; x < 50; x++) {
			g.At(x, y).Height = 3;
		}
		// Block vertical cliff wall at x = 15 except the single ramp at y = 15.
		g.At(15, y).Flags |= FLAG_BLOCKED;
	}
	g.At(15, 15).Flags &= (unsigned char)(~FLAG_BLOCKED);
	g.At(15, 15).Height = 3;
	g.At(15, 15).Ramp = 3;		// RAMP_EAST: west high (4), east low (3)
	g.At(15, 15).Flags |= FLAG_RAMP_OK;

	// Put a 4-level gorge at x in [25..31] (blocked) with a registered TRUSS_BRIDGE jump across it.
	for (int y = 0; y < 30; y++) {
		for (int x = 25; x <= 31; x++) {
			g.At(x, y).Flags |= FLAG_BLOCKED;
		}
	}
	ObstacleJump bridge;
	bridge.Kind = JumpKind::TRUSS_BRIDGE;
	bridge.Entry = Point{ 24, 15 };
	bridge.Exit = Point{ 32, 15 };
	bridge.Heading = 2;
	bridge.BankHeight = 3;
	bridge.Span = 5;
	bridge.Cost = 90;
	bridge.Origin = Point{ 26, 14 };
	bridge.Piers[0] = 2;
	bridge.PierCount = 1;
	g.Jumps.push_back(bridge);

	SearchBounds bounds;
	Corridor cor;
	bool const ok = Plan_Path(g, Point{ 0, 15 }, 2, Point{ 49, 15 }, 2, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0);
	CHECK(ok);

	PlanResult plan;
	plan.Corridors.push_back(cor);
	CHECK(Validate_Plan(plan, g, {}, 1));

	int slope_nodes = 0;
	int jump_nodes = 0;
	for (TrackNode const & n : cor.Nodes) {
		if (n.Kind == NodeKind::MONORAIL_SLOPE) {
			slope_nodes++;
			CHECK(n.Piece == 0);			// NEVER place OVERLAY_TRAIN_* on MonorailSlopes!
			CHECK(n.RampOffset == 2);		// RAMP_EAST -> Tslope03 (offset 2)
		}
		if (n.Kind == NodeKind::OBSTACLE_ENTRY) {
			jump_nodes++;
		}
	}
	CHECK(slope_nodes == 1);
	CHECK(jump_nodes == 1);
	CHECK(cor.UsedJumps.size() == 1);

	// Verify Transform_Jump pier flipping under Rot180: pier at offset 2 of Span 5 maps to 5 - 2 = 3.
	ObstacleJump const mirrored = Transform_Jump(bridge, 60, RMGSymmetry::Mode::Rot180, 1);
	CHECK(mirrored.PierCount == 1);
	CHECK(mirrored.Piers[0] == 3);
	CHECK(mirrored.Heading == 6);
}

void Test_Rot180_Centerline_And_Loop(void)
{
	// 1. Odd center_sum = 61 -> seam twins (30,30) -> (31,31) heading SE(3).
	{
		Grid g = Make_Open_Grid(62, 62, 3);
		int const center_sum = 61;
		SearchBounds bounds;
		bounds.RestrictHalfPlane = true;
		bounds.KeepLowerSum = true;
		bounds.CenterSum = center_sum;
		bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
		bounds.AllowStart = Point{ 0, 16 };
		bounds.AllowGoal = Point{ 30, 30 };
		bounds.ExemptRadius = 3;

		Corridor half;
		CHECK(Plan_Path(g, Point{ 0, 16 }, 2, Point{ 30, 30 }, 3, MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0));
		Corridor second = Reverse_Corridor(Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1));
		CHECK(Join_Corridors(half, second, false));

		PlanResult plan;
		plan.Corridors.push_back(half);
		CHECK(Validate_Plan(plan, g, {}, 2));
		CHECK(!half.IsClosedLoop);
		CHECK(half.Nodes.back().At == RMGSymmetry::Transform_Cell(half.Nodes.front().At, center_sum, RMGSymmetry::Mode::Rot180, 1));
	}

	// 2. Rot180 closed symmetric loop across x + y == center_sum.
	{
		Grid g = Make_Open_Grid(62, 62, 3);
		int const center_sum = 61;
		Point const p{ 42, 19 };
		Point const q = RMGSymmetry::Transform_Cell(p, center_sum, RMGSymmetry::Mode::Rot180, 1);
		SearchBounds bounds;
		bounds.RestrictHalfPlane = true;
		bounds.KeepLowerSum = false;
		bounds.CenterSum = center_sum;
		bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
		bounds.AllowStart = p;
		bounds.AllowGoal = q;
		bounds.ExemptRadius = 3;

		Corridor half;
		CHECK(Plan_Path(g, p, 3 /*SE*/, q, 7 /*NW*/, MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0));
		Corridor mirror = Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1);
		CHECK(Join_Corridors(half, mirror, true));

		PlanResult plan;
		plan.Corridors.push_back(half);
		CHECK(Validate_Plan(plan, g, {}, 2));
		CHECK(half.IsClosedLoop);
	}
}

void Test_FourWay_Closed_Loop(void)
{
	Grid g = Make_Open_Grid(64, 64, 3);
	int const center_sum = 63;
	Point const p{ 18, 18 };		// on x == y
	Point const q{ 45, 18 };		// on x + y == 63
	SearchBounds bounds;
	bounds.RestrictQuadrant = true;
	bounds.CenterSum = center_sum;
	bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
	bounds.AllowStart = p;
	bounds.AllowGoal = q;
	bounds.ExemptRadius = 3;

	Corridor arc0;
	CHECK(Plan_Path(g, p, 1 /*NE*/, q, 3 /*SE*/, MIN_STRAIGHT_RUN, bounds, arc0.Nodes, arc0.UsedJumps, 0));
	Corridor arc3 = Reverse_Corridor(Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 3));
	Corridor arc1 = Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 1);
	Corridor arc2 = Reverse_Corridor(Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 2));

	Corridor loop = arc0;
	CHECK(Join_Corridors(loop, arc3, false));
	CHECK(Join_Corridors(loop, arc1, false));
	CHECK(Join_Corridors(loop, arc2, true));

	PlanResult plan;
	plan.Corridors.push_back(loop);
	CHECK(Validate_Plan(plan, g, {}, 4));
	CHECK(loop.IsClosedLoop);
}

void Test_Validator_Rejects_Violations(void)
{
	Grid g = Make_Open_Grid(48, 48, 3);
	SearchBounds bounds;
	Corridor cor;
	CHECK(Plan_Path(g, Point{ 0, 24 }, 2, Point{ 47, 24 }, 2, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));

	PlanResult plan;
	plan.Corridors.push_back(cor);
	CHECK(Validate_Plan(plan, g, { Point{ 24, 5 } }, 1));

	// 1. Start clearance < 16 must fail.
	CHECK(!Validate_Plan(plan, g, { Point{ 24, 9 } }, 1));		// distance 15 < 16 -> reject

	// 2. Two parallel corridors only 1 cell apart (Chebyshev 2 < SELF_GAP_CHEBYSHEV 3) must fail.
	Corridor too_close = cor;
	for (TrackNode & n : too_close.Nodes) {
		n.At.Y += 2;
	}
	PlanResult parallel_bad;
	parallel_bad.Corridors.push_back(cor);
	parallel_bad.Corridors.push_back(too_close);
	CHECK(!Validate_Plan(parallel_bad, g, {}, 2));

	// 3. Two parallel corridors with 2 non-rail cells between them (Chebyshev 3) pass.
	Corridor spaced_ok = cor;
	for (TrackNode & n : spaced_ok.Nodes) {
		n.At.Y += 3;
	}
	PlanResult parallel_ok;
	parallel_ok.Corridors.push_back(cor);
	parallel_ok.Corridors.push_back(spaced_ok);
	CHECK(Validate_Plan(parallel_ok, g, {}, 2));

	// 4. Non-zero Piece on MONORAIL_SLOPE must fail.
	PlanResult bad_slope = plan;
	g.At(20, 24).Ramp = 1;
	bad_slope.Corridors[0].Nodes[20].Kind = NodeKind::MONORAIL_SLOPE;
	bad_slope.Corridors[0].Nodes[20].RampOffset = 0;
	bad_slope.Corridors[0].Nodes[20].Piece = 4;		// Illegal overlay on MonorailSlope!
	CHECK(!Validate_Plan(bad_slope, g, {}, 1));

	// 5. Road crossing within 2 cells of a rail curve (TRACKS05..12) must fail; >= 3 cells away passes.
	Grid g2 = Make_Open_Grid(60, 60, 3);
	for (int y = 26; y <= 34; y++) {
		for (int x = 26; x <= 32; x++) {
			g2.At(x, y).Flags |= FLAG_BLOCKED;
		}
	}
	Corridor curved;
	CHECK(Plan_Path(g2, Point{ 0, 30 }, 2, Point{ 59, 30 }, 2, MIN_STRAIGHT_RUN, bounds, curved.Nodes, curved.UsedJumps, 0));
	int curve_idx = -1;
	for (int i = 0; i < (int)curved.Nodes.size(); i++) {
		if (curved.Nodes[(std::size_t)i].EnterHeading != curved.Nodes[(std::size_t)i].ExitHeading) {
			curve_idx = i;
			break;
		}
	}
	CHECK(curve_idx >= 5);
	if (curve_idx >= 5) {
		PlanResult cplan;
		cplan.Corridors.push_back(curved);
		// Road crossing 1 cell before curve -> reject
		Grid g_near1 = g2;
		Point const p1 = curved.Nodes[(std::size_t)(curve_idx - 1)].At;
		g_near1.At(p1.X, p1.Y).Flags |= FLAG_ROAD_NS;
		CHECK(!Validate_Plan(cplan, g_near1, {}, 1));
		// Road crossing 2 cells before curve -> reject
		Grid g_near2 = g2;
		Point const p2 = curved.Nodes[(std::size_t)(curve_idx - 2)].At;
		g_near2.At(p2.X, p2.Y).Flags |= FLAG_ROAD_NS;
		CHECK(!Validate_Plan(cplan, g_near2, {}, 1));
		// Road crossing 3 cells before curve (2 full straight cells buffer) -> pass
		Grid g_ok3 = g2;
		Point const p3 = curved.Nodes[(std::size_t)(curve_idx - 3)].At;
		g_ok3.At(p3.X, p3.Y).Flags |= FLAG_ROAD_NS;
		CHECK(Validate_Plan(cplan, g_ok3, {}, 1));
	}
}

void Test_Wide_NRD2_Crossing_And_Tokyo_Electrification(void)
{
	Grid g = Make_Open_Grid(64, 64, 3);
	// Place a full-height 2-cell wide NRD2 NS boulevard at x = 20 and x = 21 (both lanes FLAG_ROAD_NS).
	for (int y = 0; y < 64; y++) {
		g.At(20, y).Flags |= FLAG_ROAD_NS;
		g.At(21, y).Flags |= FLAG_ROAD_NS;
	}

	SearchBounds bounds;
	Corridor cor;
	CHECK(Plan_Path(g, Point{ 0, 32 }, 2 /*E*/, Point{ 63, 32 }, 2 /*E*/, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));

	PlanResult plan;
	plan.Corridors.push_back(cor);
	CHECK(Validate_Plan(plan, g, {}, 1));

	int crossings = 0;
	for (TrackNode const & n : cor.Nodes) {
		if (n.Kind == NodeKind::ROAD_CROSSING) {
			crossings++;
			CHECK((n.At.X == 20 || n.At.X == 21) && n.Piece == 4);
		}
	}
	CHECK(crossings == 2);

	// A 3-cell wide road blob (x = 20, 21, 22) must NOT be crossed straight through.
	Grid g_bad3 = g;
	for (int y = 0; y < 64; y++) {
		g_bad3.At(22, y).Flags |= FLAG_ROAD_NS;
	}
	Corridor cor_bad3;
	CHECK(!Plan_Path(g_bad3, Point{ 0, 32 }, 2, Point{ 63, 32 }, 2, MIN_STRAIGHT_RUN, bounds, cor_bad3.Nodes, cor_bad3.UsedJumps, 0));

	// Verify Tokyo JPRC* electrification & LHT wayside signals on EW corridor and its FourWay NS reflection.
	std::vector<RailPropPlacement> const props_ew = Plan_Tokyo_Rail_Electrification(plan);
	int overhead_ew = 0;
	int signals_ew = 0;
	for (RailPropPlacement const & rp : props_ew) {
		if (rp.IsOverheadOnTrack) {
			overhead_ew++;
			CHECK(std::string(rp.TypeName) == "JPRC01" || std::string(rp.TypeName) == "JPRC03");
			// Must stay >= 2 cells clear of the 2-lane grade crossing at x = 20..21.
			CHECK(rp.At.X <= 17 || rp.At.X >= 24);
		} else {
			signals_ew++;
			CHECK(std::string(rp.TypeName) == "JPRC05");
		}
	}
	CHECK(overhead_ew >= 8);
	CHECK(signals_ew == 2);

	// Mirror under FourWay copy 2 (X <-> Y swap -> NS Piece 3 corridor) and Reverse_Corridor:
	// palindrome catenary spacing must emit the exact same count using JPRC01B / JPRC03B / JPRC05B.
	PlanResult plan_ns;
	plan_ns.Corridors.push_back(Reverse_Corridor(Mirror_Corridor(cor, 63, RMGSymmetry::Mode::FourWay, 2)));
	std::vector<RailPropPlacement> const props_ns = Plan_Tokyo_Rail_Electrification(plan_ns);
	int overhead_ns = 0;
	int signals_ns = 0;
	for (RailPropPlacement const & rp : props_ns) {
		if (rp.IsOverheadOnTrack) {
			overhead_ns++;
			CHECK(std::string(rp.TypeName) == "JPRC01B" || std::string(rp.TypeName) == "JPRC03B");
		} else {
			signals_ns++;
			CHECK(std::string(rp.TypeName) == "JPRC05B");
		}
	}
	CHECK(overhead_ns == overhead_ew);
	CHECK(signals_ns == signals_ew);
}

// The parts of the ground no track gets from one to the other, and the bridge that joins two of them.
void Test_Parts_And_Closed_Cells(void)
{
	Grid g = Make_Open_Grid(50, 30, 3);
	for (int y = 0; y < 30; y++) {
		for (int x = 25; x <= 31; x++) {
			g.At(x, y).Flags |= x == 28 ? FLAG_WATER : FLAG_BLOCKED;
		}
	}
	std::vector<int> parts = Parts_Of(g);
	int const west = parts[(std::size_t)g.Index(0, 15)];
	int const east = parts[(std::size_t)g.Index(49, 15)];
	CHECK(west >= 0 && east >= 0 && west != east);
	CHECK(parts[(std::size_t)g.Index(24, 0)] == west && parts[(std::size_t)g.Index(26, 5)] == -1 && parts[(std::size_t)g.Index(28, 5)] == -1);
	SearchBounds bounds;
	Corridor cor;
	CHECK(!Plan_Path(g, Point{ 0, 15 }, 2, Point{ 49, 15 }, 2, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));

	ObstacleJump bridge;
	bridge.Kind = JumpKind::TRUSS_BRIDGE;
	bridge.Entry = Point{ 24, 15 };
	bridge.Exit = Point{ 32, 15 };
	bridge.Heading = 2;
	bridge.BankHeight = 4;
	bridge.Span = 5;
	bridge.Cost = 90;
	bridge.Origin = Point{ 26, 14 };
	g.Jumps.push_back(bridge);
	parts = Parts_Of(g);
	CHECK(parts[(std::size_t)g.Index(0, 15)] == parts[(std::size_t)g.Index(49, 15)]);
	cor = Corridor();
	CHECK(Plan_Path(g, Point{ 0, 15 }, 2, Point{ 49, 15 }, 2, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));

	// A cliff four levels high parts the ground as well, and a step of one level does not.
	Grid cliff = Make_Open_Grid(40, 20, 3);
	for (int y = 0; y < 20; y++) {
		for (int x = 20; x < 40; x++) cliff.At(x, y).Height = y == 10 ? 5 : 8;
	}
	parts = Parts_Of(cliff);
	CHECK(parts[(std::size_t)cliff.Index(5, 5)] != parts[(std::size_t)cliff.Index(30, 5)]);
	CHECK(parts[(std::size_t)cliff.Index(5, 5)] == parts[(std::size_t)cliff.Index(30, 10)]);

	// Every node of a plan is open until something is built on it; a road straight across closes nothing.
	Grid open = Make_Open_Grid(48, 48, 3);
	PlanResult plan;
	plan.Corridors.resize(1);
	CHECK(Plan_Path(open, Point{ 0, 24 }, 2, Point{ 47, 24 }, 2, MIN_STRAIGHT_RUN, bounds, plan.Corridors[0].Nodes, plan.Corridors[0].UsedJumps, 0));
	Point closed;
	CHECK(!Find_Closed(plan, open, closed));
	Point const middle = plan.Corridors[0].Nodes[plan.Corridors[0].Nodes.size() / 2].At;
	open.At(middle.X, middle.Y).Flags |= FLAG_ROAD_NS;
	CHECK(!Find_Closed(plan, open, closed));
	open.At(middle.X, middle.Y).Flags |= FLAG_BLOCKED;
	CHECK(Find_Closed(plan, open, closed) && closed == middle);
}

} // namespace

int main(void)
{
	Test_Track_Piece_Bijection();
	Test_Monorail_Slopes_And_Gating();
	Test_Tangent_AStar_Detour_And_Road_Crossing();
	Test_Monorail_Slope_And_Obstacle_Jumps();
	Test_Rot180_Centerline_And_Loop();
	Test_FourWay_Closed_Loop();
	Test_Validator_Rejects_Violations();
	Test_Wide_NRD2_Crossing_And_Tokyo_Electrification();
	Test_Parts_And_Closed_Cells();

	std::printf("RMGRailsTest: %d/%d passed\n", TestsRun - TestsFailed, TestsRun);
	return(TestsFailed == 0 ? 0 : 1);
}
