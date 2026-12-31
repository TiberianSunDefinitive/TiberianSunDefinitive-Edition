/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for RMGRoadNet (diagonal scaling, MST + chordal loop planner, symmetry preservation,
// DRSLPE slope indexing/rotation, RMGRoads water-crossing bridge pathfinding, and vehicular dead-end stitch/prune).

#include "rmgroadnet.h"

#include <cstdio>
#include <vector>

using namespace RMGRoadNet;

namespace {

int Passed = 0;
int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (condition) {
		Passed++;
	} else {
		Failures++;
	}
}

void Test_Diagonal_Scaling(void)
{
	int const diag_small = Map_Diagonal(80, 80);
	int const diag_vl = Map_Diagonal(220, 220);
	int const diag_huge = Map_Diagonal(230, 230);
	Check(diag_small == 113 && diag_vl == 311 && diag_huge == 325, "Map_Diagonal computes exact integer floor diagonals");
	Check(Max_Link_Reach(diag_vl) > 150 && Max_Road_Length(diag_vl) > 200, "Very Large 220x220 reach and road length exceed 72-cell cap");
	Check(Edge_Portal_Count(80, 80, RMGSymmetry::Mode::None) == 2, "Small asymmetric map gets 2 edge portals");
	Check(Edge_Portal_Count(160, 160, RMGSymmetry::Mode::None) == 4, "Large asymmetric map gets 4 edge portals");
	Check(Edge_Portal_Count(100, 100, RMGSymmetry::Mode::Rot180) == 2, "Small Rot180 map gets 2 symmetric edge portals");
	Check(Edge_Portal_Count(200, 200, RMGSymmetry::Mode::Rot180) == 4, "Large Rot180 map gets 4 symmetric edge portals");
	Check(Edge_Portal_Count(120, 120, RMGSymmetry::Mode::FourWay) == 4, "FourWay map gets 4 symmetric edge portals");
}

void Test_Very_Large_Basin_MST_And_Classes(void)
{
	// Two towns and a portal separated by ~120 cells on a 220x220 map must connect in one MST.
	std::vector<Anchor> anchors = {
		{0, AnchorKind::PORTAL, 10, 110, 0, true},
		{1, AnchorKind::TOWN, 95, 110, 0, true},
		{2, AnchorKind::TOWN, 195, 110, 0, true},
		{3, AnchorKind::HAMLET, 95, 160, 0, true},
		{4, AnchorKind::BRIDGE, 195, 45, 0, true},
		{5, AnchorKind::TOWN, 50, 50, 1, true},	// separate unreachable island component
	};
	std::vector<PlannedEdge> const edges = Plan_Network(anchors, 220, 220, RMGSymmetry::Mode::None);
	int mst_edges = 0;
	int wide_trunks = 0;
	int narrow_links = 0;
	bool crosses_components = false;
	for (PlannedEdge const & e : edges) {
		if (!e.IsChord) mst_edges++;
		if (e.RoadKind == RMGRoads::Kind::WIDE) wide_trunks++;
		if (e.RoadKind == RMGRoads::Kind::NARROW) narrow_links++;
		if (anchors[e.From].Component != anchors[e.To].Component) crosses_components = true;
	}
	Check(mst_edges == 4, "MST spans all 5 reachable anchors across >100-cell spans on 220x220 map");
	Check(!crosses_components, "Planner never links anchors across distinct unreachable components");
	Check(wide_trunks >= 3 && narrow_links >= 1, "Trunk anchors (town/bridge/portal) use WIDE and hamlet links use NARROW");
}

void Test_Chordal_Loop_Detour_And_Non_Parallel(void)
{
	// C-shaped chain of 4 towns: 0-1 = 50, 1-2 = 50, 2-3 = 50, direct 0-3 = 55.
	// MST picks 0-1, 1-2, 2-3 (path 0->3 = 150); direct 0-3 is 55 -> detour ratio 150/55 = 2.72 >= 2.2.
	std::vector<Anchor> anchors = {
		{0, AnchorKind::TOWN, 20, 20, 0, true},
		{1, AnchorKind::TOWN, 20, 70, 0, true},
		{2, AnchorKind::TOWN, 70, 70, 0, true},
		{3, AnchorKind::TOWN, 75, 20, 0, true},
	};
	std::vector<PlannedEdge> const edges = Plan_Network(anchors, 140, 140, RMGSymmetry::Mode::None);
	int mst_count = 0;
	int chord_count = 0;
	bool has_0_3 = false;
	for (PlannedEdge const & e : edges) {
		if (e.IsChord) {
			chord_count++;
			if ((e.From == 0 && e.To == 3) || (e.From == 3 && e.To == 0)) has_0_3 = true;
		} else {
			mst_count++;
		}
	}
	Check(mst_count == 3, "C-shape builds 3-edge MST backbone");
	Check(chord_count == 1 && has_0_3, "Adds non-parallel chordal loop edge when detour ratio >= 2.2");

	// Close parallel edge (only 4 cells away from existing edge) must be rejected by Is_Non_Parallel_Chord.
	std::vector<Anchor> parallel_pts = {
		{0, AnchorKind::TOWN, 20, 20, 0, true},
		{1, AnchorKind::TOWN, 80, 20, 0, true},
		{2, AnchorKind::TOWN, 20, 24, 0, true},
		{3, AnchorKind::TOWN, 80, 24, 0, true},
	};
	std::vector<std::pair<int, int>> existing = {{0, 1}};
	Check(!Is_Non_Parallel_Chord(parallel_pts, existing, 2, 3, 140), "Is_Non_Parallel_Chord rejects close parallel redundant chord");

	// Collinear chain: detour ratio between 0 and 2 is 1.0 (< 2.2), so zero chordal loops are added.
	std::vector<Anchor> line = {
		{0, AnchorKind::TOWN, 20, 60, 0, true},
		{1, AnchorKind::TOWN, 50, 60, 0, true},
		{2, AnchorKind::TOWN, 80, 60, 0, true},
	};
	std::vector<PlannedEdge> const line_edges = Plan_Network(line, 120, 120, RMGSymmetry::Mode::None);
	int line_chords = 0;
	for (PlannedEdge const & e : line_edges) {
		if (e.IsChord) line_chords++;
	}
	Check(line_chords == 0, "No parallel chordal loop added when detour ratio < 2.2 or collinear");
}

void Test_Symmetric_Rot180_And_FourWay(void)
{
	// Rot180 map with center_sum = 100 (coordinates mirrored by x' = 100 - x, y' = 100 - y).
	std::vector<Anchor> rot_anchors = {
		{0, AnchorKind::PORTAL, 10, 20, 0, true},
		{1, AnchorKind::TOWN, 35, 30, 0, true},
		{2, AnchorKind::TOWN, 65, 70, 0, false},
		{3, AnchorKind::PORTAL, 90, 80, 0, false},
	};
	std::vector<PlannedEdge> const rot_edges = Plan_Network(rot_anchors, 100, 100, RMGSymmetry::Mode::Rot180, 100);
	// Canonical edges: (0,1) [mirrors to (3,2)] and (1,2) [self-symmetric bridge across center] -> 2 canonical edges span all 4 nodes!
	Check(rot_edges.size() == 2, "Rot180 planner emits 2 canonical edges spanning all 4 symmetric anchors");
	bool all_have_canonical = true;
	for (PlannedEdge const & e : rot_edges) {
		if (!rot_anchors[e.From].IsCanonical && !rot_anchors[e.To].IsCanonical) all_have_canonical = false;
	}
	Check(all_have_canonical, "Every Rot180 planned edge includes a canonical anchor");

	// FourWay map with center_sum = 100: 4 symmetric towns in a ring + 4 portals.
	std::vector<Anchor> fw = {
		{0, AnchorKind::PORTAL, 10, 30, 0, true},
		{1, AnchorKind::PORTAL, 90, 70, 0, false},
		{2, AnchorKind::PORTAL, 30, 10, 0, false},
		{3, AnchorKind::PORTAL, 70, 90, 0, false},
		{4, AnchorKind::TOWN, 30, 35, 0, true},
		{5, AnchorKind::TOWN, 70, 65, 0, false},
		{6, AnchorKind::TOWN, 35, 30, 0, false},
		{7, AnchorKind::TOWN, 65, 70, 0, false},
	};
	std::vector<PlannedEdge> const fw_edges = Plan_Network(fw, 100, 100, RMGSymmetry::Mode::FourWay, 100);
	Check(!fw_edges.empty() && fw_edges.size() <= 4, "FourWay planner emits compact canonical orbit edges");
}

void Test_Water_Crossing_Bridges(void)
{
	using namespace RMGRoads;
	// 24x10 field with a vertical river of 4 water cells at x = 10..13.
	auto make_river_field = [&](int water_width, bool near_existing_bridge) {
		Field field(0, 0, 26, 10);
		for (int y = 0; y < 10; y++) {
			for (int x = 0; x < 26; x++) {
				Ground & g = field.At(x, y);
				if (x >= 10 && x < 10 + water_width) {
					g.Cost = 0;
					g.IsWater = true;
				} else {
					g.Cost = 1;
				}
				g.Height = 2;
				g.NearBridge = near_existing_bridge;
			}
		}
		return(field);
	};

	std::vector<Gate> from = {{Gate::What::END, 3, 4, EAST, 0, 0}};
	std::vector<Gate> to = {{Gate::What::END, 22, 4, WEST, 0, 0}};

	Field const river4 = make_river_field(4, false);
	Plan plan;
	Check(!Find_Way(river4, Kind::NARROW, from, to, 40, plan, false), "Find_Way refuses water when water bridges are disabled");
	Check(Find_Way(river4, Kind::NARROW, from, to, 40, plan, true) && plan.Bridges.size() == 1
		&& plan.Bridges[0].WaterCells == 4 && plan.Bridges[0].Width == 6 && plan.Bridges[0].Height == 1,
		"Find_Way crosses 4-cell narrow river with 6x1 narrow bridge (abutments + water)");

	// 2-wide (Kind::WIDE) bridge across 3-cell river.
	Field const river3 = make_river_field(3, false);
	Plan wide_plan;
	Check(Find_Way(river3, Kind::WIDE, from, to, 40, wide_plan, true) && wide_plan.Bridges.size() == 1
		&& wide_plan.Bridges[0].WaterCells == 3 && wide_plan.Bridges[0].Width == 5 && wide_plan.Bridges[0].Height == 2,
		"Find_Way crosses 3-cell narrow river with 5x2 wide bridge");

	// River too wide (9 cells > BRIDGE_WATER_MAX=8) must be refused.
	Field const river9 = make_river_field(9, false);
	Plan wide_fail;
	Check(!Find_Way(river9, Kind::NARROW, from, to, 40, wide_fail, true), "Find_Way refuses river wider than 8 water cells");

	// Near existing bridge (< VILLAGE_BRIDGE_APART) must be refused.
	Field const river_near = make_river_field(4, true);
	Plan near_fail;
	Check(!Find_Way(river_near, Kind::NARROW, from, to, 40, near_fail, true), "Find_Way refuses bridge within VILLAGE_BRIDGE_APART of existing bridge");

	// Footpaths (Kind::PATH) must never spawn vehicular timber bridges.
	Plan path_fail;
	Check(!Find_Way(river4, Kind::PATH, from, to, 40, path_fail, true), "Find_Way never places vehicular water bridges for footpaths");
}

void Test_DRSLPE_Indexing_And_Rotation(void)
{
	Check(Dirt_Slope_Index(1, 0) == 0 && Dirt_Slope_Index(1, 1) == 1 && Dirt_Slope_Is_Along_X(1), "RAMP_WEST maps to DRSLPE 0..1 along X");
	Check(Dirt_Slope_Index(2, 0) == 2 && Dirt_Slope_Index(2, 1) == 3 && !Dirt_Slope_Is_Along_X(2), "RAMP_NORTH maps to DRSLPE 2..3 along Y");
	Check(Dirt_Slope_Index(3, 0) == 4 && Dirt_Slope_Index(3, 1) == 5 && Dirt_Slope_Is_Along_X(3), "RAMP_EAST maps to DRSLPE 4..5 along X");
	Check(Dirt_Slope_Index(4, 0) == 6 && Dirt_Slope_Index(4, 1) == 7 && !Dirt_Slope_Is_Along_X(4), "RAMP_SOUTH maps to DRSLPE 6..7 along Y");
	Check(Dirt_Slope_Index(0, 0) == -1 && Dirt_Slope_Index(5, 0) == -1, "Non-cardinal ramps return -1");
	Check(Turned_Dirt_Slope_Index(0, 1) == 4 && Turned_Dirt_Slope_Index(2, 1) == 6, "Rot180 turns WEST<->EAST and NORTH<->SOUTH DRSLPE tiles");
	Check(Turned_Dirt_Slope_Index(0, 2) == 2 && Turned_Dirt_Slope_Index(4, 2) == 6, "FourWay copy 2 swaps X/Y DRSLPE tiles cleanly");
}

void Test_Dead_End_Stitch_And_Prune(void)
{
	// T-junction at node 2:
	// 0 (anchor) -- 1 -- 2 (junction) -- 3 -- 4 (anchor)
	//                     |
	//                     5 -- 6 (unanchored open-field stub!)
	// Plus a separate road node 7 at Manhattan distance 8 from node 6 (stitch candidate!).
	std::vector<RoadNode> nodes(8);
	nodes[0] = {10, 10, RoadSystem::NARROW, 0, true, true, {1}};
	nodes[1] = {11, 10, RoadSystem::NARROW, 0, false, true, {0, 2}};
	nodes[2] = {12, 10, RoadSystem::NARROW, 0, false, true, {1, 3, 5}};
	nodes[3] = {13, 10, RoadSystem::NARROW, 0, false, true, {2, 4}};
	nodes[4] = {14, 10, RoadSystem::NARROW, 0, true, true, {3}};
	nodes[5] = {12, 11, RoadSystem::NARROW, 0, false, true, {2, 6}};
	nodes[6] = {12, 12, RoadSystem::NARROW, 0, false, true, {5}};
	nodes[7] = {12, 20, RoadSystem::NARROW, 0, true, true, {}};

	std::vector<int> const dead = Find_Dead_Ends(nodes);
	Check(dead.size() == 1 && dead[0] == 6, "Find_Dead_Ends identifies only unanchored degree-1 vehicular ends");

	StitchChoice const stitch_road = Find_Stitch_Target(nodes, 6, 30);
	Check(stitch_road.Kind == StitchChoice::Mode::TO_ROAD && stitch_road.TargetNode == 7 && stitch_road.Distance == 8,
		"Find_Stitch_Target picks same-system road within 3..16 cells");

	// Move node 7 out of range (> 16 cells), check map-edge fallback within <= 20 cells.
	nodes[7].Y = 50;
	StitchChoice const stitch_edge = Find_Stitch_Target(nodes, 6, 15);
	Check(stitch_edge.Kind == StitchChoice::Mode::TO_EDGE && stitch_edge.Distance == 15,
		"Find_Stitch_Target falls back to Find_Edge when <= 20 cells");

	// Out of range of both road and edge -> NONE.
	StitchChoice const stitch_none = Find_Stitch_Target(nodes, 6, 25);
	Check(stitch_none.Kind == StitchChoice::Mode::NONE, "Find_Stitch_Target returns NONE when unstitchable");

	// Prune peels nodes 6 and 5, stopping cleanly at junction node 2 (degree >= 2) and never touching anchored 0..4!
	std::vector<bool> const pruned = Compute_Prune_Set(nodes);
	Check(!pruned[0] && !pruned[1] && !pruned[2] && !pruned[3] && !pruned[4] && pruned[5] && pruned[6] && !pruned[7],
		"Compute_Prune_Set peels open-field stub back to degree >= 2 junction and preserves anchors");

	// Protected / non-vehicular nodes (e.g., footpaths / farm tracks) are never pruned.
	std::vector<RoadNode> prot(2);
	prot[0] = {5, 5, RoadSystem::NONE, 0, false, false, {1}};
	prot[1] = {6, 5, RoadSystem::NARROW, 0, false, false, {0}};
	std::vector<bool> const prot_pruned = Compute_Prune_Set(prot);
	Check(!prot_pruned[0] && !prot_pruned[1], "Non-vehicular and protected nodes are never pruned");
}


void Test_Next_Places(void)
{
	std::vector<Anchor> anchors(8);
	int const at[8][2] = {{0, 0}, {10, 0}, {0, 12}, {15, 0}, {0, 20}, {30, 0}, {5, 5}, {90, 0}};
	for (int i = 0; i < 8; i++) {
		anchors[i].Id = i;
		anchors[i].X = at[i][0];
		anchors[i].Y = at[i][1];
	}
	anchors[6].Component = 1;		// across the water
	std::vector<int> const nets = {0, 1, 1, 3, 4, 1, 1, 1};
	std::vector<bool> in_net = {false, true, true, false, true, true, true, true};
	Check(Next_Places(anchors, nets, in_net, 0, 1, 60) == std::vector<int>({2, 4, 5}),
		"Next_Places gives the nearest three of the network, without the one tried, the cut-off and the unreachable");
	Check(Next_Places(anchors, nets, in_net, 0, -1, 60, 2) == std::vector<int>({1, 2}), "Next_Places gives no more than asked for");
	Check(Next_Places(anchors, nets, in_net, 1, -1, 60) == std::vector<int>({4}), "Next_Places leaves out what is joined already");
}

}

int main(void)
{
	Check(Is_Road_Terminal(HalfCliff::FURTHER_QUAYS, 0) && !Is_Road_Terminal(HalfCliff::FURTHER_RETAINING_WALLS, 0)
		&& !Is_Road_Terminal(HalfCliff::FURTHER_FOOTPATHS, 0) && !Is_Road_Terminal(HalfCliff::FURTHER_SEA_PATHS, 0),
		"a quay takes a road, a wall or walkway does not");
	int const creek = HalfCliff::FURTHER_SMALL_BRIDGES;
	int const tile = HalfCliff::FURTHER_SETS[creek].FirstTile;
	Check(Is_Road_Terminal(creek, tile) && Is_Road_Terminal(creek, tile + 3) && Is_Road_Terminal(creek, tile + 6)
		&& !Is_Road_Terminal(creek, tile + 4) && !Is_Road_Terminal(creek, tile + 9), "only vehicle crossings over a creek take a road");
	Test_Diagonal_Scaling();
	Test_Very_Large_Basin_MST_And_Classes();
	Test_Chordal_Loop_Detour_And_Non_Parallel();
	Test_Symmetric_Rot180_And_FourWay();
	Test_Water_Crossing_Bridges();
	Test_DRSLPE_Indexing_And_Rotation();
	Test_Dead_End_Stitch_And_Prune();
	Test_Next_Places();
	std::printf("RMGRoadNetTest: %d passed, %d failed\n", Passed, Failures);
	return(Failures == 0 ? 0 : 1);
}
