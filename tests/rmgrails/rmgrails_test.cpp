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
		std::fflush(stdout); \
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
	bool saw_jprc02 = false;
	for (RailPropPlacement const & rp : props_ew) {
		if (rp.IsOverheadOnTrack) {
			overhead_ew++;
			std::string const nm(rp.TypeName);
			CHECK(nm == "JPRC01" || nm == "JPRC02" || nm == "JPRC03");
			if (nm == "JPRC02") saw_jprc02 = true;
			// Must stay >= 2 cells clear of the 2-lane grade crossing at x = 20..21.
			CHECK(rp.At.X <= 17 || rp.At.X >= 24);
		} else {
			signals_ew++;
			CHECK(std::string(rp.TypeName) == "JPRC05");
		}
	}
	CHECK(overhead_ew >= 8);
	CHECK(saw_jprc02);
	CHECK(signals_ew >= 2);

	// Mirror under FourWay copy 2 (X <-> Y swap -> NS Piece 3 corridor) and Reverse_Corridor:
	// palindrome catenary & block-signal spacing must emit the exact same count using JPRC01B..03B / JPRC05B.
	PlanResult plan_ns;
	plan_ns.Corridors.push_back(Reverse_Corridor(Mirror_Corridor(cor, 63, RMGSymmetry::Mode::FourWay, 2)));
	std::vector<RailPropPlacement> const props_ns = Plan_Tokyo_Rail_Electrification(plan_ns);
	int overhead_ns = 0;
	int signals_ns = 0;
	for (RailPropPlacement const & rp : props_ns) {
		if (rp.IsOverheadOnTrack) {
			overhead_ns++;
			std::string const nm(rp.TypeName);
			CHECK(nm == "JPRC01B" || nm == "JPRC02B" || nm == "JPRC03B");
		} else {
			signals_ns++;
			CHECK(std::string(rp.TypeName) == "JPRC05B");
		}
	}
	CHECK(overhead_ns == overhead_ew);
	CHECK(signals_ns == signals_ew);

	// Elevated viaduct corridors must emit ZERO ground-JR catenary or JPRC05 signals.
	PlanResult elev_plan = plan;
	elev_plan.Corridors[0].IsElevatedViaduct = true;
	CHECK(Plan_Tokyo_Rail_Electrification(elev_plan).empty());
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

void Test_ElevRail_Tunnel_And_Jump_Deduplication(void)
{
	// 1. Tokyo spawn chance (95%) and 18-cell start clearance constants.
	CHECK(TOKYO_CHANCE_PERCENT == 95);
	CHECK(TOKYO_START_CLEARANCE == 18);
	CHECK(Should_Generate_Tokyo(0));
	CHECK(Should_Generate_Tokyo(94));
	CHECK(!Should_Generate_Tokyo(95));
	CHECK(!Should_Generate_Tokyo(99));

	// 2. Style D TKTUND (+4) and HKTUND (+2) 3x3 mouth ground-under-mouth helper for all 4 facings.
	for (int floor = 0; floor < 4; ++floor) {
		bool const open_view = (floor == 2 || floor == 3);
		for (int drop : { 2, 4 }) {
			int cliff_rim_subs = 0;
			int cliff_foot_subs = 0;
			int flat_subs = 0;
			for (int sub = 0; sub < 9; ++sub) {
				bool is_cliff = false;
				int cliff_sub = -1;
				int out_h = -1;
				int out_foot = -1;
				CHECK(ElevRail_Mouth_Ground_Info(floor, sub, 3, drop, is_cliff, cliff_sub, out_h, out_foot));
				CHECK(out_foot == 3);
				if (is_cliff && cliff_sub == 0) {
					CHECK(out_h == 3 + drop);
					cliff_rim_subs++;
				} else if (is_cliff && cliff_sub == 1) {
					CHECK(out_h == 3);
					cliff_foot_subs++;
				} else {
					CHECK(!is_cliff && out_h == 3);
					flat_subs++;
				}
			}
			CHECK(cliff_rim_subs == 3);
			CHECK(cliff_foot_subs == (open_view ? 3 : 0));
			CHECK(flat_subs == (open_view ? 3 : 6));
		}
	}

	// 3. Planning and validating Style D JumpKind::ELEVRAIL_TUNNEL through a +4 TKTUND ridge and a +2 HKTUND cut-cover ridge.
	for (int drop : { 4, 2 }) {
		Grid g = Make_Open_Grid(64, 48, 3);		// Default open height is 4
		for (int y = 0; y < 48; ++y) {
			for (int x = 24; x <= 38; ++x) {
				g.At(x, y).Height = static_cast<int8_t>(4 + drop);
				g.At(x, y).Flags |= FLAG_BLOCKED;
			}
		}
		// Without the tunnel jump, west and east belong to different Parts_Of components.
		std::vector<int> parts_before = Parts_Of(g);
		CHECK(parts_before[(std::size_t)g.Index(0, 24)] != parts_before[(std::size_t)g.Index(63, 24)]);

		ObstacleJump fwd;
		fwd.Kind = JumpKind::ELEVRAIL_TUNNEL;
		fwd.Entry = Point{ 21, 24 };
		fwd.Exit = Point{ 41, 24 };
		fwd.Heading = 2;		// E
		fwd.BankHeight = 4;
		fwd.Span = 16;
		fwd.Cost = 100;
		fwd.Origin = Point{ 24, 23 };
		fwd.FarOrigin = Point{ 38, 23 };
		fwd.Extra = (drop == 4) ? 69 : 70;
		fwd.Drop = drop;

		ObstacleJump rev = fwd;
		rev.Entry = fwd.Exit;
		rev.Exit = fwd.Entry;
		rev.Heading = 6;		// W
		rev.Origin = fwd.FarOrigin;
		rev.FarOrigin = fwd.Origin;
		g.Jumps.push_back(fwd);
		g.Jumps.push_back(rev);

		std::vector<int> parts_after = Parts_Of(g);
		CHECK(parts_after[(std::size_t)g.Index(0, 24)] == parts_after[(std::size_t)g.Index(63, 24)]);

		SearchBounds bounds;
		Corridor cor;
		CHECK(Plan_Path(g, Point{ 0, 24 }, 2, Point{ 63, 24 }, 2, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));
		CHECK(cor.UsedJumps.size() == 1);
		if (cor.UsedJumps.size() == 1) {
			CHECK(cor.UsedJumps[0].Kind == JumpKind::ELEVRAIL_TUNNEL);
			CHECK(cor.UsedJumps[0].Drop == drop);
		}

		PlanResult plan;
		plan.Corridors.push_back(cor);
		// Start clearance check: 17 cells fails TOKYO_START_CLEARANCE (18), 18 cells passes.
		CHECK(!Validate_Plan(plan, g, { Point{ 10, 7 } }, 1, TOKYO_START_CLEARANCE));
		CHECK(Validate_Plan(plan, g, { Point{ 10, 6 } }, 1, TOKYO_START_CLEARANCE));

		// Symmetry transforms (Rot180 & FourWay copy 2) and Reverse_Corridor preserve ELEVRAIL_TUNNEL fields cleanly.
		ObstacleJump const rot = Transform_Jump(fwd, 63, RMGSymmetry::Mode::Rot180, 1);
		CHECK(rot.Kind == JumpKind::ELEVRAIL_TUNNEL && rot.Drop == drop && rot.Heading == 6 && rot.Extra == fwd.Extra);
		ObstacleJump const fw2 = Transform_Jump(fwd, 63, RMGSymmetry::Mode::FourWay, 2);
		CHECK(fw2.Kind == JumpKind::ELEVRAIL_TUNNEL && fw2.Drop == drop && fw2.Heading == 4);

		Corridor const rcor = Reverse_Corridor(cor);
		CHECK(rcor.UsedJumps.size() == 1);
		if (rcor.UsedJumps.size() == 1) {
			CHECK(rcor.UsedJumps[0].Kind == JumpKind::ELEVRAIL_TUNNEL
				&& rcor.UsedJumps[0].Entry == fwd.Exit && rcor.UsedJumps[0].Exit == fwd.Entry);
		}
	}

	// 4. Mirrored jump deduplication (self-symmetric Rot180 jump collapses 2 -> 1; distinct mirrored jumps stay 2).
	{
		ObstacleJump j_fwd;
		j_fwd.Kind = JumpKind::ELEVRAIL_TUNNEL;
		j_fwd.Entry = Point{ 21, 31 };
		j_fwd.Exit = Point{ 42, 31 };
		j_fwd.Heading = 2;
		j_fwd.Origin = Point{ 24, 30 };
		j_fwd.FarOrigin = Point{ 39, 30 };
		j_fwd.Span = 16;
		j_fwd.Drop = 4;

		ObstacleJump j_rev = j_fwd;
		j_rev.Entry = j_fwd.Exit;
		j_rev.Exit = j_fwd.Entry;
		j_rev.Heading = 6;
		j_rev.Origin = j_fwd.FarOrigin;
		j_rev.FarOrigin = j_fwd.Origin;

		CHECK(Is_Same_Physical_Jump(j_fwd, j_rev));
		CHECK(Is_Same_Physical_Jump(j_rev, j_fwd));

		ObstacleJump j_other = j_fwd;
		j_other.Origin.Y += 12;
		j_other.FarOrigin.Y += 12;
		j_other.Entry.Y += 12;
		j_other.Exit.Y += 12;
		CHECK(!Is_Same_Physical_Jump(j_fwd, j_other));

		PlanResult dup_plan;
		Corridor c0;
		c0.UsedJumps.push_back(j_fwd);
		c0.UsedJumps.push_back(j_rev);
		Corridor c1;
		c1.UsedJumps.push_back(j_rev);
		c1.UsedJumps.push_back(j_other);
		dup_plan.Corridors.push_back(c0);
		dup_plan.Corridors.push_back(c1);

		std::vector<ObstacleJump> const unique = Deduplicate_Plan_Jumps(dup_plan);
		CHECK(unique.size() == 2);

		// Bridge deduplication across opposite headings at identical origin.
		ObstacleJump b_fwd;
		b_fwd.Kind = JumpKind::TRUSS_BRIDGE;
		b_fwd.Heading = 2;
		b_fwd.Origin = Point{ 28, 30 };
		b_fwd.Span = 6;
		ObstacleJump b_rev = b_fwd;
		b_rev.Heading = 6;
		CHECK(Is_Same_Physical_Jump(b_fwd, b_rev));
		PlanResult bridge_dup;
		Corridor bc;
		bc.UsedJumps.push_back(b_fwd);
		bc.UsedJumps.push_back(b_rev);
		bridge_dup.Corridors.push_back(bc);
		CHECK(Deduplicate_Plan_Jumps(bridge_dup).size() == 1);
	}
}

void Test_Parts_Of_Symmetric_Planners(void)
{
	// 1. Rot180 reachability pre-filter: a diagonal barrier isolates (0, 20) from its Rot180 twin (63, 43).
	int const S = 63;
	Grid g = Make_Open_Grid(64, 64, 3);
	for (int y = 0; y < 64; ++y) {
		for (int x = 0; x < 64; ++x) {
			if (x + y >= S - 1 && x + y <= S + 1) {
				g.At(x, y).Flags |= FLAG_BLOCKED;
			}
		}
	}
	std::vector<int> p_rot = Parts_Of(g);
	Point const a{ 0, 20 };
	Point const a_mirror = RMGSymmetry::Transform_Cell(a, S, RMGSymmetry::Mode::Rot180, 1);
	CHECK(p_rot[(std::size_t)g.Index(a.X, a.Y)] >= 0);
	CHECK(p_rot[(std::size_t)g.Index(a_mirror.X, a_mirror.Y)] >= 0);
	CHECK(p_rot[(std::size_t)g.Index(a.X, a.Y)] != p_rot[(std::size_t)g.Index(a_mirror.X, a_mirror.Y)]);

	// Adding a single jump across the Rot180 seam reunites both components.
	ObstacleJump bridge;
	bridge.Kind = JumpKind::TRUSS_BRIDGE;
	bridge.Entry = Point{ 29, 32 };
	bridge.Exit = Point{ 35, 32 };
	bridge.Heading = 2;
	bridge.Origin = Point{ 30, 31 };
	bridge.Span = 4;
	g.Jumps.push_back(bridge);
	p_rot = Parts_Of(g);
	CHECK(p_rot[(std::size_t)g.Index(a.X, a.Y)] == p_rot[(std::size_t)g.Index(a_mirror.X, a_mirror.Y)]);

	// 2. FourWay quarter-arc reachability pre-filter: a barrier inside the quarter splits axis_a (10,10) from axis_b (50,13).
	Grid g4 = Make_Open_Grid(64, 64, 3);
	for (int y = 0; y < 64; ++y) {
		g4.At(31, y).Flags |= FLAG_BLOCKED;
		g4.At(32, y).Flags |= FLAG_BLOCKED;
	}
	std::vector<int> p4 = Parts_Of(g4);
	CHECK(p4[(std::size_t)g4.Index(10, 10)] != p4[(std::size_t)g4.Index(50, 13)]);
	ObstacleJump tun;
	tun.Kind = JumpKind::ELEVRAIL_TUNNEL;
	tun.Entry = Point{ 28, 12 };
	tun.Exit = Point{ 35, 12 };
	tun.Heading = 2;
	tun.Origin = Point{ 30, 11 };
	tun.FarOrigin = Point{ 33, 11 };
	tun.Span = 4;
	tun.Drop = 4;
	g4.Jumps.push_back(tun);
	p4 = Parts_Of(g4);
	CHECK(p4[(std::size_t)g4.Index(10, 10)] == p4[(std::size_t)g4.Index(50, 13)]);
}

void Test_Tokyo_Viaduct_Ramps_And_Piers(void)
{
	// Constant-world-Z (+4 over base=3 -> deck_z=7) Tokyo elevated viaduct spanning ground, NRD2 road, canal, +2 terrace, and +4 plateau.
	Grid vg = Make_Open_Grid(72, 40, 3);
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 72; ++x) {
			CellInfo & ci = vg.At(x, y);
			ci.Height = 7;			// Constant world deck Z = 7
			ci.ViaductLift = 4;		// Base ground height 3 -> ERAILM (+4)
			ci.ViaductUnder = VIADUCT_UNDER_GROUND;
			if (x == 18 || x == 19) {
				ci.ViaductUnder = VIADUCT_UNDER_ROAD;
			} else if (x >= 24 && x <= 27) {
				ci.ViaductUnder = VIADUCT_UNDER_WATER;
			} else if (x >= 34 && x <= 46) {
				ci.ViaductLift = 2;	// +2 terrace -> ERAILH (+2)
				if (x == 38) ci.ViaductUnder = VIADUCT_UNDER_ROAD;
				else if (x == 42) ci.ViaductUnder = VIADUCT_UNDER_WATER;
			} else if (x >= 52 && x <= 58) {
				ci.ViaductLift = 0;	// +4 plateau -> ground TRACKS (+0)
				ci.ViaductUnder = VIADUCT_UNDER_GROUND;
			}
		}
	}

	SearchBounds bounds;
	Corridor cor;
	cor.IsElevatedViaduct = true;
	cor.DeckZ = 7;
	CHECK(Plan_Path(vg, Point{ 0, 20 }, 2 /*E*/, Point{ 71, 20 }, 2 /*E*/, MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0));
	if (cor.Nodes.size() < 20) return;

	int n_max = 0;
	int n_half = 0;
	int n_flat = 0;
	for (TrackNode const & nd : cor.Nodes) {
		if (nd.Kind == NodeKind::ELEVRAIL_MAX) n_max++;
		else if (nd.Kind == NodeKind::ELEVRAIL_HALF) n_half++;
		else if (nd.Kind == NodeKind::FLAT) n_flat++;
	}
	CHECK(n_max > 30);
	CHECK(n_half == 13);	// x = 34..46
	CHECK(n_flat == 7);		// x = 52..58

	// Apply 8-cell parabolic ERAILR ramp at front end: x = 0..2 ground_lead (FLAT), x = 3..10 ramp steps 0..7 climbing East (dir 0).
	CHECK(Apply_Viaduct_End_Ramps(cor, vg, true, false));
	int const lead = EDGE_EXTEND;
	for (int k = 0; k < lead; ++k) {
		CHECK(cor.Nodes[(std::size_t)k].Kind == NodeKind::FLAT);
	}
	for (int s = 0; s < 8; ++s) {
		TrackNode const & rn = cor.Nodes[(std::size_t)(lead + s)];
		CHECK(rn.Kind == NodeKind::ELEVRAIL_RAMP);
		CHECK(rn.RampDir == 0);
		CHECK(rn.RampStep == s);
	}
	CHECK(cor.Nodes[(std::size_t)(lead + 8)].Kind == NodeKind::ELEVRAIL_MAX);

	// Symmetry transform of ramp direction across Rot180 (E->W: dir 0->1) and FourWay copy 2 (E->S: dir 0->2).
	Corridor const mir_rot = Mirror_Corridor(cor, 71, RMGSymmetry::Mode::Rot180, 1);
	CHECK(mir_rot.Nodes[(std::size_t)lead].Kind == NodeKind::ELEVRAIL_RAMP && mir_rot.Nodes[(std::size_t)lead].RampDir == 1 && mir_rot.Nodes[(std::size_t)lead].RampStep == 0);
	Corridor const mir_fw2 = Mirror_Corridor(cor, 71, RMGSymmetry::Mode::FourWay, 2);
	CHECK(mir_fw2.Nodes[(std::size_t)lead].Kind == NodeKind::ELEVRAIL_RAMP && mir_fw2.Nodes[(std::size_t)lead].RampDir == 2 && mir_fw2.Nodes[(std::size_t)lead].RampStep == 0);

	// Plan structural piers and check every pier placement rule + skip list.
	PlanResult vplan;
	vplan.Corridors.push_back(cor);
	CHECK(Validate_Plan(vplan, vg, {}, 1, TOKYO_START_CLEARANCE));

	std::vector<Point> const skip_cells = { Point{ 14, 20 } };
	std::vector<ViaductPierPlacement> const piers = Plan_Tokyo_Viaduct_Piers(vplan, vg, skip_cells);

	auto find_pier = [&](int x, int y) -> std::string {
		for (ViaductPierPlacement const & p : piers) {
			if (p.At.X == x && p.At.Y == y) return(std::string(p.TypeName));
		}
		return(std::string());
	};

	// Ramp piers (ramp starts at x = lead = 4): step 2 -> TKPIR1, steps 3 & 4 -> TKPIH1, step 6 -> TKPIR3, step 7 -> TKPIM1.
	CHECK(find_pier(lead + 2, 20) == "TKPIR1");
	CHECK(find_pier(lead + 3, 20) == "TKPIH1");
	CHECK(find_pier(lead + 4, 20) == "TKPIH1");
	CHECK(find_pier(lead + 6, 20) == "TKPIR3");
	CHECK(find_pier(lead + 7, 20) == "TKPIM1");
	// Skipped cell gets no pier.
	CHECK(find_pier(14, 20).empty());
	// Road portal gantries (EW viaduct): TKPGM1 (+4) and TKPGH1 (+2).
	CHECK(find_pier(18, 20) == "TKPGM1");
	CHECK(find_pier(19, 20) == "TKPGM1");
	CHECK(find_pier(38, 20) == "TKPGH1");
	// Water cutwater piers: TKPIWM (+4) and TKPIWH (+2).
	CHECK(find_pier(24, 20) == "TKPIWM");
	CHECK(find_pier(27, 20) == "TKPIWM");
	CHECK(find_pier(42, 20) == "TKPIWH");
	// Ground plateau (ViaductLift == 0, x = 52..58) gets ZERO piers.
	for (int x = 52; x <= 58; ++x) {
		CHECK(find_pier(x, 20).empty());
	}
	// Urban ground viaduct receives TKPIM1..3 piers every 2-3 cells.
	int urban_max_piers = 0;
	for (ViaductPierPlacement const & p : piers) {
		std::string const nm(p.TypeName);
		if (nm == "TKPIM1" || nm == "TKPIM2" || nm == "TKPIM3") urban_max_piers++;
	}
	CHECK(urban_max_piers >= 6);

	// Dual-corridor spacing (Large/Giant Tokyo maps): crossing corridors rejected, parallel spaced corridors accepted.
	Corridor jr_cross = cor;
	jr_cross.IsElevatedViaduct = false;
	PlanResult bad_dual;
	bad_dual.Corridors.push_back(cor);
	bad_dual.Corridors.push_back(jr_cross);
	CHECK(!Validate_Cross_Corridor_Spacing(bad_dual));

	Corridor jr_ok = cor;
	jr_ok.IsElevatedViaduct = false;
	for (TrackNode & nd : jr_ok.Nodes) nd.At.Y += 6;
	PlanResult ok_dual;
	ok_dual.Corridors.push_back(cor);
	ok_dual.Corridors.push_back(jr_ok);
	CHECK(Validate_Cross_Corridor_Spacing(ok_dual));
}

void Test_Tokyo_Rail_Infrastructure_Cap_And_Same_Side_Mirroring(void)
{
	std::vector<RailLotSpec> lots;
	// Group 1: Symmetric EW + NS elevated station lots (Same-Side Paired: EW at +Y, NS at +X).
	lots.push_back(RailLotSpec{ 20, 11, 4, 2, 20, 10, 4, 0, true,  false, true,  1 });
	lots.push_back(RailLotSpec{ 41, 20, 2, 4, 40, 20, 4, 0, false, false, true,  1 });
	// Group 2: Outer elevated yard lot across 1-cell apron (4x3 TKDEPO).
	lots.push_back(RailLotSpec{ 10, 12, 4, 3, 10, 10, 4, 1, true,  true,  true,  2 });
	// Group 3: Symmetric EW + NS ground JR station lots (Same-Side Paired: EW at +Y, NS at +X).
	lots.push_back(RailLotSpec{ 20, 31, 3, 2, 20, 30, 3, 0, true,  false, false, 3 });
	lots.push_back(RailLotSpec{ 51, 30, 2, 3, 50, 30, 3, 0, false, false, false, 3 });
	// Group 4: Outer ground JR depot/freight lot (4x3 JPDEPO / JPFRGT).
	lots.push_back(RailLotSpec{ 10, 32, 4, 3, 10, 30, 4, 1, true,  true,  false, 4 });

	TokyoInfraPlan const plan = Plan_Tokyo_Rail_Infrastructure(lots, false /*TKSTNH*/, false /*JPDEPO*/, MAX_TOKYO_RAIL_BUILDING_TSMS);
	CHECK(plan.Buildings.size() == 6);
	CHECK(plan.UniqueBuildingTSMs.size() == 4);		// TKSTNH, JPSTNG, TKDEPO, JPDEPO (shared across _E twins!)
	CHECK((int)plan.UniqueBuildingTSMs.size() <= MAX_TOKYO_RAIL_BUILDING_TSMS);

	if (plan.Buildings.size() == 6) {
		// Check Same-Side Paired facings (Pass 1: stations first; Pass 2: yards): EW -> base (S), NS -> _E (E).
		CHECK(std::string(plan.Buildings[0].TypeName) == "TKSTNH" && plan.Buildings[0].At == (Point{ 20, 11 }));
		CHECK(std::string(plan.Buildings[1].TypeName) == "TKSTNH_E" && plan.Buildings[1].At == (Point{ 41, 20 }));
		CHECK(std::string(plan.Buildings[2].TypeName) == "JPSTNG" && plan.Buildings[2].At == (Point{ 20, 31 }));
		CHECK(std::string(plan.Buildings[3].TypeName) == "JPSTNG_E" && plan.Buildings[3].At == (Point{ 51, 30 }));
		CHECK(std::string(plan.Buildings[4].TypeName) == "TKDEPO" && plan.Buildings[4].At == (Point{ 10, 12 }));
		CHECK(std::string(plan.Buildings[5].TypeName) == "JPDEPO" && plan.Buildings[5].At == (Point{ 10, 32 }));
	}

	// Elevated station platform swaps: 4 cells frame 39 (EW +Y) + 4 cells frame 41 (NS +X).
	CHECK(plan.PlatformSwaps.size() == 8);
	int f39 = 0;
	int f41 = 0;
	for (PlatformDeckSwap const & sw : plan.PlatformSwaps) {
		if (sw.Frame == 39) f39++;
		if (sw.Frame == 41) f41++;
	}
	CHECK(f39 == 4 && f41 == 4);

	// Ground JR Kosenkyo overpasses: EW uses JPRP10 on track + JPRP11 North (y=29); NS uses JPRP10B + JPRP11B West (x=49).
	CHECK(plan.Kosenkyos.size() == 2);
	if (plan.Kosenkyos.size() == 2) {
		CHECK(std::string(plan.Kosenkyos[0].SpanType) == "JPRP10" && plan.Kosenkyos[0].SpanAt == (Point{ 21, 30 }));
		CHECK(std::string(plan.Kosenkyos[0].TowerType) == "JPRP11" && plan.Kosenkyos[0].TowerAt == (Point{ 21, 29 }));
		CHECK(std::string(plan.Kosenkyos[1].SpanType) == "JPRP10B" && plan.Kosenkyos[1].SpanAt == (Point{ 50, 31 }));
		CHECK(std::string(plan.Kosenkyos[1].TowerType) == "JPRP11B" && plan.Kosenkyos[1].TowerAt == (Point{ 49, 31 }));
	}

	// Terminal + freight variant check (TKTERM 4x3 on TrackLen>=4, H>=3; JPFRGT 4x3 on JR yard).
	std::vector<RailLotSpec> term_lots;
	term_lots.push_back(RailLotSpec{ 20, 11, 4, 3, 20, 10, 4, 0, true,  false, true,  1 });
	term_lots.push_back(RailLotSpec{ 10, 32, 4, 3, 10, 30, 4, 1, true,  true,  false, 2 });
	TokyoInfraPlan const tplan = Plan_Tokyo_Rail_Infrastructure(term_lots, true /*TKTERM*/, true /*JPFRGT*/, MAX_TOKYO_RAIL_BUILDING_TSMS);
	CHECK(tplan.Buildings.size() == 2);
	if (tplan.Buildings.size() == 2) {
		CHECK(std::string(tplan.Buildings[0].TypeName) == "TKTERM");
		CHECK(std::string(tplan.Buildings[1].TypeName) == "JPFRGT");
	}

	// Strict VRAM cap enforcement: with cap = 2, stations (TKSTNH/TKSTNH_E + JPSTNG/JPSTNG_E = 2 families) are prioritized and yards are rejected.
	TokyoInfraPlan const capped = Plan_Tokyo_Rail_Infrastructure(lots, false, false, 2);
	CHECK(capped.UniqueBuildingTSMs.size() == 2);
	CHECK(capped.Buildings.size() == 4);	// TKSTNH, TKSTNH_E, JPSTNG, JPSTNG_E (all within 2 unique .TSM families)
}

void Test_Tokyo_Salvage_Offset_LBend_Tunnels_And_MidCorridor_Ramps(void)
{
	// 1. Salvage_Tokyo_Plan keeps intact corridor class independently when the sibling corridor is blocked.
	{
		Grid gg = Make_Open_Grid(64, 48, 3);
		Grid vg = Make_Open_Grid(64, 48, 3);
		for (int y = 0; y < 48; ++y) {
			for (int x = 0; x < 64; ++x) {
				vg.At(x, y).Height = 8;
				vg.At(x, y).ViaductLift = 4;
				vg.At(x, y).ViaductUnder = VIADUCT_UNDER_GROUND;
			}
		}
		SearchBounds bounds;
		Corridor cor_elev;
		cor_elev.IsElevatedViaduct = true;
		cor_elev.DeckZ = 8;
		CHECK(Plan_Path(vg, Point{ 0, 14 }, 2, Point{ 63, 14 }, 2, MIN_STRAIGHT_RUN, bounds, cor_elev.Nodes, cor_elev.UsedJumps, 0));

		Corridor cor_jr;
		cor_jr.IsElevatedViaduct = false;
		CHECK(Plan_Path(gg, Point{ 0, 30 }, 2, Point{ 63, 30 }, 2, MIN_STRAIGHT_RUN, bounds, cor_jr.Nodes, cor_jr.UsedJumps, 0));

		PlanResult dual;
		dual.Corridors.push_back(cor_elev);
		dual.Corridors.push_back(cor_jr);

		TokyoSalvageResult const both_ok = Salvage_Tokyo_Plan(dual, gg, vg, {}, 2);
		CHECK(both_ok.HadElevated && both_ok.KeptElevated && both_ok.HadGroundJR && both_ok.KeptGroundJR && both_ok.Kept.Corridors.size() == 2);

		// Block one cell on ground JR -> elevated viaduct is salvaged intact.
		Grid gg_blocked = gg;
		gg_blocked.At(32, 30).Flags |= FLAG_BLOCKED;
		TokyoSalvageResult const keep_elev = Salvage_Tokyo_Plan(dual, gg_blocked, vg, {}, 2);
		CHECK(keep_elev.KeptElevated && !keep_elev.KeptGroundJR && keep_elev.Kept.Corridors.size() == 1 && keep_elev.Kept.Corridors[0].IsElevatedViaduct);

		// Block one cell on elevated viaduct -> ground JR is salvaged intact.
		Grid vg_blocked = vg;
		vg_blocked.At(32, 14).Flags |= FLAG_BLOCKED;
		TokyoSalvageResult const keep_jr = Salvage_Tokyo_Plan(dual, gg, vg_blocked, {}, 2);
		CHECK(!keep_jr.KeptElevated && keep_jr.KeptGroundJR && keep_jr.Kept.Corridors.size() == 1 && !keep_jr.Kept.Corridors[0].IsElevatedViaduct);

		// Jump revalidation failure on elevated drops only elevated, keeping ground JR.
		TokyoSalvageResult const jump_fail_elev = Salvage_Tokyo_Plan(dual, gg, vg, {}, 2, /*elev_jumps_ok=*/false, /*jr_jumps_ok=*/true);
		CHECK(!jump_fail_elev.KeptElevated && jump_fail_elev.KeptGroundJR && jump_fail_elev.Kept.Corridors.size() == 1);
	}

	// 2. Offset & L-bend Style D TKTUND underground step vectors, Plan_Path, Validate_Plan, Reverse_Corridor, Transform_Jump.
	{
		// (a) Lateral-offset tunnel (WEST=3 -> EAST=1, len=14, across=+5).
		std::vector<int> off_steps;
		Point const e0{ 20, 20 };
		Point const e1{ 34, 25 };
		CHECK(Build_ElevRail_Offset_Tube_Steps(e0, 3 /*WEST*/, e1, 1 /*EAST*/, off_steps));
		CHECK(off_steps.size() == 14u && off_steps.front() == 2 && off_steps.back() == 2);
		Point walked = e0;
		for (int s : off_steps) {
			walked.X += DX[s];
			walked.Y += DY[s];
		}
		CHECK(walked == e1);

		// Reject offset exceeding |across| <= 12 or |across| <= len - 4.
		std::vector<int> bad_steps;
		CHECK(!Build_ElevRail_Offset_Tube_Steps(Point{ 20, 20 }, 3, Point{ 34, 33 }, 1, bad_steps));	// across=13 > 12
		CHECK(!Build_ElevRail_Offset_Tube_Steps(Point{ 20, 20 }, 3, Point{ 28, 25 }, 1, bad_steps));	// across=5 > len-4=4

		// (b) L-bend corner tunnel (WEST=3 -> SOUTH=2: enter going E(2), corner SE(3), exit going S(4)).
		std::vector<int> corner_steps;
		Point const ce0{ 23, 20 };
		Point const ce1{ 32, 30 };
		CHECK(Build_ElevRail_Corner_Tube_Steps(ce0, 3 /*WEST*/, ce1, 2 /*SOUTH*/, corner_steps));
		CHECK(corner_steps.size() >= 8u && corner_steps.front() == 2 && corner_steps.back() == 4);
		Point cwalk = ce0;
		bool saw_se = false;
		for (int s : corner_steps) {
			if (s == 3) saw_se = true;
			cwalk.X += DX[s];
			cwalk.Y += DY[s];
		}
		CHECK(saw_se && cwalk == ce1);

		// Route across a cliff wall exclusively via the L-bend corner tunnel jump!
		Grid cg = Make_Open_Grid(64, 64, 3);
		for (int y = 0; y < 64; ++y) {
			for (int x = 0; x < 64; ++x) {
				if ((x >= 24 && y <= 29) || y == 30) {
					cg.At(x, y).Height = 8;
					cg.At(x, y).Flags |= FLAG_BLOCKED;
				}
			}
		}
		ObstacleJump ljump;
		ljump.Kind = JumpKind::ELEVRAIL_TUNNEL;
		ljump.Entry = Point{ 21, 20 };
		ljump.Exit = Point{ 32, 32 };
		ljump.Heading = 2;			// Enter heading E into WEST-facing mouth
		ljump.ExitHeading = 4;		// Exit heading S out of SOUTH-facing mouth
		ljump.BankHeight = 4;
		ljump.Span = (int)corner_steps.size();
		ljump.Cost = 140;
		ljump.Extra = 69;
		ljump.Drop = 4;
		ljump.Origin = Point{ 24, 19 };
		ljump.FarOrigin = Point{ 31, 29 };
		ljump.TubeStepsFwd = corner_steps;
		cg.Jumps.push_back(ljump);
		cg.Jumps.push_back(Reverse_Jump(ljump));

		SearchBounds bounds;
		Corridor lcor;
		CHECK(Plan_Path(cg, Point{ 0, 20 }, 2 /*E*/, Point{ 32, 63 }, 4 /*S*/, MIN_STRAIGHT_RUN, bounds, lcor.Nodes, lcor.UsedJumps, 0));
		CHECK(lcor.UsedJumps.size() == 1);
		if (lcor.UsedJumps.size() == 1) {
			CHECK(lcor.UsedJumps[0].Heading == 2 && lcor.UsedJumps[0].Effective_Exit_Heading() == 4);
		}
		PlanResult lplan;
		lplan.Corridors.push_back(lcor);
		CHECK(Validate_Plan(lplan, cg, {}, 1));

		// Reverse_Corridor and Transform_Jump preserve L-bend headings and exact step-chain displacement!
		Corridor const rlcor = Reverse_Corridor(lcor);
		PlanResult rlplan;
		rlplan.Corridors.push_back(rlcor);
		CHECK(Validate_Plan(rlplan, cg, {}, 1));
		if (rlcor.UsedJumps.size() == 1) {
			ObstacleJump const & rj = rlcor.UsedJumps[0];
			CHECK(rj.Heading == 0 /*N*/ && rj.Effective_Exit_Heading() == 6 /*W*/);
			Point rw = ce1;
			for (int s : rj.TubeStepsFwd) {
				rw.X += DX[s];
				rw.Y += DY[s];
			}
			CHECK(rw == ce0);
		}

		ObstacleJump const rot_l = Transform_Jump(ljump, 63, RMGSymmetry::Mode::Rot180, 1);
		CHECK(rot_l.Heading == 6 /*W*/ && rot_l.Effective_Exit_Heading() == 0 /*N*/ && rot_l.TubeStepsFwd.size() == corner_steps.size());
		Point const r_e0 = RMGSymmetry::Transform_Cell(ce0, 63, RMGSymmetry::Mode::Rot180, 1);
		Point const r_e1 = RMGSymmetry::Transform_Cell(ce1, 63, RMGSymmetry::Mode::Rot180, 1);
		Point rwalk = r_e0;
		for (int s : rot_l.TubeStepsFwd) {
			rwalk.X += DX[s];
			rwalk.Y += DY[s];
		}
		CHECK(rwalk == r_e1);
	}

	// 3. Mid-corridor JumpKind::VIADUCT_RAMP (8-cell full 0<->4 and 4-cell half 2<->4) + auto-piers + plateau road crossing.
	{
		// (a) 8-cell full descent & ascent around a central ground valley on base_h=4 / deck_z=8.
		Grid vg = Make_Open_Grid(72, 32, 3);
		for (int y = 0; y < 32; ++y) {
			for (int x = 0; x < 72; ++x) {
				CellInfo & ci = vg.At(x, y);
				ci.ViaductUnder = VIADUCT_UNDER_GROUND;
				if (x >= 26 && x <= 44) {
					ci.Height = 4;
					ci.ViaductLift = 0;		// Ground valley (base_h = 4)
				} else {
					ci.Height = 8;
					ci.ViaductLift = 4;		// +4 ERAILM viaduct (base_h = 4, deck_z = 8)
				}
			}
		}
		// Add a ground road crossing on a lift==0 plateau cell at x=35 (straight NS road crossed by EW rail).
		vg.At(35, 16).Flags |= FLAG_ROAD_NS;

		Add_Viaduct_Ramp_Jumps(vg);
		CHECK(!vg.Jumps.empty());

		SearchBounds bounds;
		Corridor rcor;
		rcor.IsElevatedViaduct = true;
		rcor.DeckZ = 8;
		CHECK(Plan_Path(vg, Point{ 0, 16 }, 2 /*E*/, Point{ 71, 16 }, 2 /*E*/, MIN_STRAIGHT_RUN, bounds, rcor.Nodes, rcor.UsedJumps, 0));

		int ramp_nodes = 0;
		int desc_nodes = 0;
		int climb_nodes = 0;
		int road_xings = 0;
		for (TrackNode const & nd : rcor.Nodes) {
			if (nd.Kind == NodeKind::ELEVRAIL_RAMP) {
				ramp_nodes++;
				if (nd.RampDir == 1 /*W*/) desc_nodes++;
				if (nd.RampDir == 0 /*E*/) climb_nodes++;
			} else if (nd.Kind == NodeKind::ROAD_CROSSING) {
				road_xings++;
			}
		}
		CHECK(ramp_nodes == 16 && desc_nodes == 8 && climb_nodes == 8);
		CHECK(road_xings == 1);

		PlanResult rplan;
		rplan.Corridors.push_back(rcor);
		CHECK(Validate_Plan(rplan, vg, {}, 1, TOKYO_START_CLEARANCE));

		// Reverse_Corridor and Mirror_Corridor preserve all mid-corridor ramp invariants.
		PlanResult rev_rplan;
		rev_rplan.Corridors.push_back(Reverse_Corridor(rcor));
		CHECK(Validate_Plan(rev_rplan, vg, {}, 1, TOKYO_START_CLEARANCE));

		std::vector<ViaductPierPlacement> const piers = Plan_Tokyo_Viaduct_Piers(rplan, vg);
		int r1_piers = 0, r3_piers = 0;
		for (ViaductPierPlacement const & p : piers) {
			std::string const nm(p.TypeName);
			if (nm == "TKPIR1") r1_piers++;
			if (nm == "TKPIR3") r3_piers++;
		}
		CHECK(r1_piers == 2 && r3_piers == 2);

		// (b) 4-cell half ramp (steps 4..7) transitioning ERAILH (+2, Height=6) <-> ERAILM (+4, Height=8) on base_h=4.
		Grid hg = Make_Open_Grid(56, 24, 3);
		for (int y = 0; y < 24; ++y) {
			for (int x = 0; x < 56; ++x) {
				CellInfo & ci = hg.At(x, y);
				ci.ViaductUnder = VIADUCT_UNDER_GROUND;
				if (x < 28) {
					ci.Height = 6;
					ci.ViaductLift = 2;		// +2 ERAILH
				} else {
					ci.Height = 8;
					ci.ViaductLift = 4;		// +4 ERAILM
				}
			}
		}
		Add_Viaduct_Ramp_Jumps(hg);
		Corridor hcor;
		hcor.IsElevatedViaduct = true;
		hcor.DeckZ = 8;
		CHECK(Plan_Path(hg, Point{ 0, 12 }, 2, Point{ 55, 12 }, 2, MIN_STRAIGHT_RUN, bounds, hcor.Nodes, hcor.UsedJumps, 0));
		int half_ramp_nodes = 0;
		bool half_steps_4_to_7 = true;
		for (TrackNode const & nd : hcor.Nodes) {
			if (nd.Kind == NodeKind::ELEVRAIL_RAMP) {
				if (nd.RampStep < 4 || nd.RampStep > 7 || nd.RampDir != 0) half_steps_4_to_7 = false;
				half_ramp_nodes++;
			}
		}
		CHECK(half_ramp_nodes == 4 && half_steps_4_to_7);
		PlanResult hplan;
		hplan.Corridors.push_back(hcor);
		CHECK(Validate_Plan(hplan, hg, {}, 1, TOKYO_START_CLEARANCE));
	}

	// 4. Lowered JPRC05 ABS block-signal straight-run threshold (L >= 8) emits signals on 10-cell straight segments.
	{
		Grid sg = Make_Open_Grid(30, 20, 3);
		SearchBounds bounds;
		Corridor scor;
		CHECK(Plan_Path(sg, Point{ 0, 10 }, 2, Point{ 21, 10 }, 2, MIN_STRAIGHT_RUN, bounds, scor.Nodes, scor.UsedJumps, 0));
		// Truncate to a 13-node corridor (inner catenary_ok straight run length L = 9, between 8 and 13).
		if (scor.Nodes.size() > 13u) scor.Nodes.resize(13u);
		PlanResult splan;
		splan.Corridors.push_back(scor);
		std::vector<RailPropPlacement> const sprops = Plan_Tokyo_Rail_Electrification(splan);
		int jprc05_count = 0;
		for (RailPropPlacement const & rp : sprops) {
			if (!rp.IsOverheadOnTrack && std::string(rp.TypeName) == "JPRC05") jprc05_count++;
		}
		CHECK(jprc05_count >= 1);
	}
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
	Test_ElevRail_Tunnel_And_Jump_Deduplication();
	Test_Parts_Of_Symmetric_Planners();
	Test_Tokyo_Viaduct_Ramps_And_Piers();
	Test_Tokyo_Rail_Infrastructure_Cap_And_Same_Side_Mirroring();
	Test_Tokyo_Salvage_Offset_LBend_Tunnels_And_MidCorridor_Ramps();

	std::printf("RMGRailsTest: %d/%d passed\n", TestsRun - TestsFailed, TestsRun);
	return(TestsFailed == 0 ? 0 : 1);
}
