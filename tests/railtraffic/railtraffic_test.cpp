/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic contract tests for live ambient railway traffic (railtraffic.h):
// corridor discovery, symmetry pairing, consist planning, portal feeding,
// loop waypoints, collision policies, bridge/orphan recovery, crate quota,
// serialization round-trip, and CRC determinism.

#include "railtraffic.h"
#include "savestamps.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace RailTraffic;

int Assertions = 0;
int Failures = 0;


void Check(bool condition, char const * what)
{
	Assertions++;
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


class MemoryStream {
	public:
		explicit MemoryStream(bool loading, std::vector<std::uint8_t> & buf) :
			Loading(loading),
			Buffer(buf)
		{
		}

		bool Is_Loading(void) const { return(Loading); }
		bool Failed(void) const { return(HasFailed); }
		void Fail(void) { HasFailed = true; }

		template<typename T>
		void Serialize(T & value)
		{
			if (HasFailed) return;
			std::uint8_t * bytes = reinterpret_cast<std::uint8_t *>(&value);
			if (Loading) {
				if (Offset + sizeof(T) > Buffer.size()) {
					HasFailed = true;
					return;
				}
				std::memcpy(bytes, Buffer.data() + Offset, sizeof(T));
				Offset += sizeof(T);
			} else {
				Buffer.insert(Buffer.end(), bytes, bytes + sizeof(T));
			}
		}

		std::size_t Bytes_Read(void) const { return(Offset); }

	private:
		bool Loading = false;
		bool HasFailed = false;
		std::size_t Offset = 0;
		std::vector<std::uint8_t> & Buffer;
};


void Mark_Playable_Box(TrackGraph & g, int min_x, int min_y, int max_x, int max_y)
{
	for (int y = min_y; y <= max_y; y++) {
		for (int x = min_x; x <= max_x; x++) {
			g.Flags[g.Index(x, y)] |= CELL_PLAYABLE;
		}
	}
}


void Test_Corridor_Discovery_Mainline_Tunnel_Bridge_Crossing(void)
{
	TrackGraph g;
	g.Resize(40, 40);
	Mark_Playable_Box(g, 3, 3, 36, 36);

	// Horizontal border-to-border mainline at y=20 from x=0..39 (EDGE_EXTEND=3 outside playable).
	// Includes a bridge at x=12..15, a grade crossing at x=20, and a tunnel jump from x=24 to x=30.
	std::uint8_t const ew_mask = static_cast<std::uint8_t>((1u << 2) | (1u << 6));
	for (int x = 0; x <= 24; x++) {
		std::uint8_t flags = CELL_RAIL | CELL_STRAIGHT;
		if (x >= 12 && x <= 15) {
			flags = CELL_RAIL | CELL_BRIDGE_DECK;
		}
		if (x == 20) {
			flags |= CELL_ROAD_ADJ;
		}
		g.Set_Cell(x, 20, flags, ew_mask);
	}
	for (int x = 30; x <= 39; x++) {
		g.Set_Cell(x, 20, CELL_RAIL | CELL_STRAIGHT, ew_mask);
	}
	g.Tunnels.push_back({ { 24, 20 }, { 30, 20 } });

	// Dead-end spur entirely inside playable area: must be ignored.
	for (int x = 10; x <= 22; x++) {
		g.Set_Cell(x, 8, CELL_RAIL | CELL_STRAIGHT, ew_mask);
	}

	std::vector<CorridorDef> const cors = Discover_Corridors(g);
	Check(cors.size() == 1u, "discovers single border-to-border mainline and rejects dead-end spur");
	if (cors.size() == 1u) {
		CorridorDef const & c = cors[0];
		Check(c.Kind == CorridorKind::Mainline, "classifies border-to-border chain as Mainline");
		Check(c.Nodes.size() == 35u, "tunnel jump bridges gap cleanly as one corridor edge (25 + 10 nodes)");
		Check(c.Nodes.front() == Point{ 0, 20 } && c.Nodes.back() == Point{ 39, 20 }, "mainline endpoints span both outer portals");
		Check(c.EntryInnerIdx == 3 && c.ExitInnerIdx == 31, "playable entry and exit inner indices respect EDGE_EXTEND=3");
		Check(c.BridgeIndices.size() == 4u && c.BridgeIndices.front() == 12 && c.BridgeIndices.back() == 15, "records all four rail bridge deck indices");
		Check(c.Crossings.size() == 1u && c.Crossings[0] == 20, "indexes straight playable road-adjacent grade crossing");
	}
}


void Test_Corridor_Discovery_Closed_Loop_And_Waypoints(void)
{
	TrackGraph g;
	g.Resize(40, 40);
	Mark_Playable_Box(g, 2, 2, 37, 37);

	// 10x10 rectangle perimeter = 36 cells inside playable area (x in [10..19], y in [10..19]).
	for (int x = 10; x <= 19; x++) {
		g.Set_Cell(x, 10, CELL_RAIL | CELL_STRAIGHT);
		g.Set_Cell(x, 19, CELL_RAIL | CELL_STRAIGHT);
	}
	for (int y = 11; y <= 18; y++) {
		g.Set_Cell(10, y, CELL_RAIL | CELL_STRAIGHT);
		g.Set_Cell(19, y, CELL_RAIL | CELL_STRAIGHT);
	}

	std::vector<CorridorDef> const cors = Discover_Corridors(g);
	Check(cors.size() == 1u, "discovers single closed loop inside playable area");
	if (cors.size() == 1u) {
		CorridorDef const & c = cors[0];
		Check(c.Kind == CorridorKind::ClosedLoop, "classifies ring as ClosedLoop");
		Check(c.Nodes.size() == 36u, "closed loop contains exact 36 perimeter cells");
		Check(c.LoopWaypoints[0] == 0 && c.LoopWaypoints[1] == 9 && c.LoopWaypoints[2] == 18 && c.LoopWaypoints[3] == 27,
			"computes 4 evenly spaced quarter-loop waypoints");
		Check(Loop_Train_Count(static_cast<int>(c.Nodes.size())) == 1, "short loop (<100 cells) spawns 1 cruising train");
		Check(Loop_Train_Count(100) == 2 && Loop_Train_Count(140) == 2, "long loop (>=100 cells) spawns 2 spaced trains");

		// Early-advance ahead of SlowdownDistance = 700 leptons (advance when within <= 5 cells).
		int const wp0 = Advance_Loop_Waypoint(1, 3, c.LoopWaypoints, 36, true);
		Check(wp0 == 1, "loop waypoint holds while > 5 cells away (dist 6)");
		int const wp1 = Advance_Loop_Waypoint(1, 4, c.LoopWaypoints, 36, true);
		Check(wp1 == 2, "loop waypoint advances early at exactly 5 cells away");
		int const wp_wrap = Advance_Loop_Waypoint(0, 32, c.LoopWaypoints, 36, true);
		Check(wp_wrap == 1, "loop waypoint wraps cleanly across node 0 forward");
		int const wp_rev = Advance_Loop_Waypoint(0, 4, c.LoopWaypoints, 36, false);
		Check(wp_rev == 3, "loop waypoint advances cleanly in reverse direction");
	}
}


void Test_Symmetric_Pair_Detection(void)
{
	// Rot180 symmetric pair of mainlines on a 40x40 grid (playable 3..36, center sum = 39).
	TrackGraph g;
	g.Resize(40, 40);
	Mark_Playable_Box(g, 3, 3, 36, 36);
	std::uint8_t const ew_mask = static_cast<std::uint8_t>((1u << 2) | (1u << 6));
	for (int x = 0; x <= 39; x++) {
		g.Set_Cell(x, 10, CELL_RAIL | CELL_STRAIGHT, ew_mask);
		g.Set_Cell(x, 29, CELL_RAIL | CELL_STRAIGHT, ew_mask);		// 39 - 10 = 29
	}

	std::vector<CorridorDef> const cors = Discover_Corridors(g);
	Check(cors.size() == 2u, "discovers both Rot180 mirrored mainlines");
	if (cors.size() == 2u) {
		Check(cors[0].SyncGroup >= 0 && cors[0].SyncGroup == cors[1].SyncGroup, "groups Rot180 mirrored corridors into same SyncGroup");
		Check(cors[0].SyncMaster == 0 && cors[1].SyncMaster == 0, "assigns lowest index corridor as SyncMaster");
		Check(!cors[0].SyncReverse && cors[1].SyncReverse, "Rot180 mirror reverses travel direction on partner corridor");
	}

	// FourWay symmetric corridors (4 cardinal border lines rotated by 90 degrees).
	TrackGraph g4;
	g4.Resize(40, 40);
	Mark_Playable_Box(g4, 3, 3, 36, 36);
	std::uint8_t const ns_mask = static_cast<std::uint8_t>((1u << 0) | (1u << 4));
	for (int k = 0; k <= 39; k++) {
		g4.Set_Cell(k, 8, CELL_RAIL | CELL_STRAIGHT, ew_mask);
		g4.Set_Cell(k, 31, CELL_RAIL | CELL_STRAIGHT, ew_mask);
		g4.Set_Cell(8, k, CELL_RAIL | CELL_STRAIGHT, ns_mask);
		g4.Set_Cell(31, k, CELL_RAIL | CELL_STRAIGHT, ns_mask);
	}
	// Remove intersection junctions by making 4 separate short-arc border corridors that don't cross.
	TrackGraph g4_clean;
	g4_clean.Resize(50, 50);
	Mark_Playable_Box(g4_clean, 3, 3, 46, 46);
	auto add_corner_line = [&](int x0, int y0, int dx1, int dy1, int x1, int y1, int dx2, int dy2) {
		// L-shaped border-to-border line near a corner.
		int x = x0, y = y0;
		for (int i = 0; i < 12; i++) {
			g4_clean.Set_Cell(x, y, CELL_RAIL | CELL_STRAIGHT);
			if (i < 11) { x += dx1; y += dy1; }
		}
		x = x1; y = y1;
		for (int i = 0; i < 12; i++) {
			g4_clean.Set_Cell(x, y, CELL_RAIL | CELL_STRAIGHT);
			if (i < 11) { x += dx2; y += dy2; }
		}
	};
	// 4 disjoint corner corridors symmetric under 90-degree rotations around (24.5, 24.5):
	// Corner NW: (11,0)..(11,11)..(0,11)
	add_corner_line(11, 0, 0, 1, 0, 11, 1, 0);
	// Corner NE: (49,11)..(38,11)..(38,0)
	add_corner_line(49, 11, -1, 0, 38, 0, 0, 1);
	// Corner SE: (38,49)..(38,38)..(49,38)
	add_corner_line(38, 49, 0, -1, 49, 38, -1, 0);
	// Corner SW: (0,38)..(11,38)..(11,49)
	add_corner_line(0, 38, 1, 0, 11, 49, 0, -1);

	std::vector<CorridorDef> const cors4 = Discover_Corridors(g4_clean);
	Check(cors4.size() == 4u, "discovers all four 4-way corner mainlines");
	if (cors4.size() == 4u) {
		bool const same_group = cors4[0].SyncGroup >= 0
			&& cors4[1].SyncGroup == cors4[0].SyncGroup
			&& cors4[2].SyncGroup == cors4[0].SyncGroup
			&& cors4[3].SyncGroup == cors4[0].SyncGroup;
		Check(same_group, "groups all four FourWay symmetric corridors into one SyncGroup");
	}
}


void Test_Consist_Planning_And_Portal_Feeding(void)
{
	ConsistPlan const f0 = Plan_Consist(0, 0);
	ConsistPlan const f1 = Plan_Consist(0, 1);
	ConsistPlan const f2 = Plan_Consist(0, 2);
	Check(f0.Style == ConsistStyle::Freight && f0.Cars.size() == 3u && f0.Cars[0] == CarKind::Locomotive && f0.Cars[1] == CarKind::CargoCar,
		"Freight consist starts with LOCOMOTIVE + 2 CARGOCAR");
	Check(f1.Cars.size() == 4u && f2.Cars.size() == 5u, "Freight consist spans 2..4 CARGOCAR (up to 5 total cars)");

	ConsistPlan const p0 = Plan_Consist(1, 0);
	ConsistPlan const p1 = Plan_Consist(1, 1);
	Check(p0.Style == ConsistStyle::Passenger && p0.Cars.size() == 3u && p0.Cars[1] == CarKind::TrainCar,
		"Passenger consist starts with LOCOMOTIVE + 2 TRAINCAR");
	Check(p1.Cars.size() == 4u && p1.Cars[3] == CarKind::TrainCar, "Passenger consist spans 2..3 TRAINCAR");

	ConsistPlan const m0 = Plan_Consist(2, 0);
	Check(m0.Style == ConsistStyle::MixedSupply && m0.Cars.size() == 4u
		&& m0.Cars[0] == CarKind::Locomotive && m0.Cars[1] == CarKind::TrainCar
		&& m0.Cars[2] == CarKind::CargoCar && m0.Cars[3] == CarKind::CargoCar,
		"MixedSupply consist is LOCOMOTIVE + TRAINCAR + 2 CARGOCAR");

	// Sequential portal feed for 5-car train through EDGE_EXTEND = 3 portal at (0, 20).
	Point const portal{ 0, 20 };
	Check(!Can_Feed_Next_Car(portal, Point{ 0, 20 }, true, 1, 5), "blocks next car while preceding car still on portal cell");
	Check(!Can_Feed_Next_Car(portal, Point{ 1, 20 }, true, 1, 5), "blocks next car if portal cell is occupied");
	Check(Can_Feed_Next_Car(portal, Point{ 1, 20 }, false, 1, 5), "feeds car 2 once preceding car clears portal by 1 cell");
	Check(Can_Feed_Next_Car(portal, Point{ 1, 20 }, false, 4, 5), "feeds 5th car cleanly despite EDGE_EXTEND=3 < 5 cars");
	Check(!Can_Feed_Next_Car(portal, Point{ 1, 20 }, false, 5, 5), "stops feeding once full consist is spawned");

	// Exit approach switch: playable nodes [3..31] on 35-node mainline.
	Check(!Should_Switch_To_Exit(26, 3, 31, true), "keeps interior NavCom while > 4 cells from exit boundary");
	Check(Should_Switch_To_Exit(27, 3, 31, true), "switches NavCom to outer exit portal at <= 4 cells from exit boundary");
	Check(!Should_Switch_To_Exit(8, 3, 31, false), "reverse keeps interior NavCom while > 4 cells from entry boundary");
	Check(Should_Switch_To_Exit(7, 3, 31, false), "reverse switches NavCom to outer exit portal at <= 4 cells");
}


void Test_Collision_Policies_And_INI_Layering(void)
{
	// INI precedence: default Crush -> Rules -> Theater (future JAPAN.INI) -> Map override.
	Check(Resolve_Collision_Policy(false, -1, -1) == CollisionPolicy::Crush, "default collision policy is Crush (Option A)");
	Check(Resolve_Collision_Policy(true, -1, -1) == CollisionPolicy::BrakeForHeavy, "rules BrakeForHeavy=yes enables BrakeForHeavy");
	Check(Resolve_Collision_Policy(false, 1, -1) == CollisionPolicy::BrakeForHeavy, "theater BrakeForHeavy=yes (e.g. JAPAN.INI) overrides rules");
	Check(Resolve_Collision_Policy(false, 1, 0) == CollisionPolicy::Crush, "map BrakeForHeavy=no overrides theater");
	Check(Resolve_Collision_Policy(false, 0, 1) == CollisionPolicy::BrakeForHeavy, "map BrakeForHeavy=yes overrides theater");

	// Option A (Crush): nudge crushable/light ahead, C4 impact on non-crushable at distance 0, ignore own cars/cover/spared.
	ObstacleProbe heavy_impact{ true, false, false, false, false, 0 };
	ObstacleProbe heavy_ahead{ true, false, false, false, false, 2 };
	ObstacleProbe infantry_ahead{ true, false, true, false, false, 6 };
	ObstacleProbe own_car{ true, true, false, false, false, 0 };
	ObstacleProbe cover{ true, false, false, true, false, 0 };
	ObstacleProbe spared{ true, false, false, false, true, 0 };

	Check(Evaluate_Collision(CollisionPolicy::Crush, heavy_impact) == CollisionAction::CrushImpact,
		"Crush policy deals classic C4 impact to heavy occupier at impact cell");
	Check(Evaluate_Collision(CollisionPolicy::Crush, infantry_ahead) == CollisionAction::NudgeClear,
		"Crush policy nudges units clear within 1..8 cells ahead");
	Check(Evaluate_Collision(CollisionPolicy::Crush, own_car) == CollisionAction::None,
		"Crush policy ignores own coupled train cars");
	Check(Evaluate_Collision(CollisionPolicy::Crush, cover) == CollisionAction::None
		&& Evaluate_Collision(CollisionPolicy::Crush, spared) == CollisionAction::None,
		"Crush policy ignores ground cover and spared units");

	// Option B (BrakeForHeavy): yield for heavy occupiers at 0..3 cells, still nudge crushable, ignore own cars.
	Check(Evaluate_Collision(CollisionPolicy::BrakeForHeavy, heavy_impact) == CollisionAction::BrakeYield,
		"BrakeForHeavy suppresses C4 impact and yields at distance 0");
	Check(Evaluate_Collision(CollisionPolicy::BrakeForHeavy, heavy_ahead) == CollisionAction::BrakeYield,
		"BrakeForHeavy halts and yields for heavy unit 1..3 cells ahead");
	Check(Evaluate_Collision(CollisionPolicy::BrakeForHeavy, infantry_ahead) == CollisionAction::NudgeClear,
		"BrakeForHeavy still nudges crushable units clear ahead");
	Check(Evaluate_Collision(CollisionPolicy::BrakeForHeavy, own_car) == CollisionAction::None,
		"BrakeForHeavy never brakes for its own coupled train cars");
}


void Test_Bridge_Recovery_Orphans_And_Crate_Quota(void)
{
	std::vector<int> const bridges = { 12, 13, 14, 15 };
	std::vector<bool> intact = { true, true, true, true };
	Check(All_Bridges_Intact(intact), "intact bridge passes corridor integrity check");
	Check(Find_Broken_Bridge_Ahead(bridges, intact, 6, 35, false, true) == -1, "no broken bridge ahead when intact");

	intact[2] = false;		// Blow cell 14
	Check(!All_Bridges_Intact(intact), "blown bridge cell suspends corridor");
	Check(Find_Broken_Bridge_Ahead(bridges, intact, 6, 35, false, true) == 8, "detects blown bridge 8 cells ahead forward");
	Check(Find_Broken_Bridge_Ahead(bridges, intact, 20, 35, false, true) == -1, "ignores blown bridge behind train on mainline");
	Check(Find_Broken_Bridge_Ahead(bridges, intact, 20, 35, false, false) == 6, "detects blown bridge 6 cells ahead in reverse");
	Check(Find_Broken_Bridge_Ahead(bridges, intact, 20, 36, true, true) == 30, "wraps distance to blown bridge around closed loop");

	intact[2] = true;		// Repaired via CABHUT
	Check(All_Bridges_Intact(intact), "repaired bridge restores corridor passability");

	// Stranded-car 60-second (900-tick) grace timer.
	int timer = STRANDED_GRACE_TICKS;
	Check(timer == 900, "stranded car grace window is 900 ticks (60s at 15 FPS)");
	Check(!Advance_Stranded_Timer(timer, 899) && timer == 1, "orphaned cars remain raidable up to tick 899");
	Check(Advance_Stranded_Timer(timer, 1) && timer == 0, "orphaned cars expire for cleanup at tick 900");

	// Capped CARGOCAR crate raiding quota.
	Check(Compute_Crate_Cap(1) == 4 && Compute_Crate_Cap(2) == 4, "crate cap is 4 for <= 2 players");
	Check(Compute_Crate_Cap(3) == 6 && Compute_Crate_Cap(8) == 6, "crate cap is 6 for 3+ players");

	int dropped = 0;
	int const cap = Compute_Crate_Cap(2);
	Check(!Try_Consume_Crate_Quota(false, true, dropped, cap), "non-RailTraffic train car never consumes quota");
	Check(!Try_Consume_Crate_Quota(true, false, dropped, cap), "no crates dropped when Session.Options.Goodies is OFF");
	bool all_four = true;
	for (int i = 0; i < 4; i++) {
		all_four = all_four && Try_Consume_Crate_Quota(true, true, dropped, cap);
	}
	Check(all_four && dropped == 4, "allows up to 4 raided CARGOCAR crates in 2-player match");
	Check(!Try_Consume_Crate_Quota(true, true, dropped, cap) && dropped == 4, "blocks 5th crate once match cap is reached");
}


void Test_Serialize_RoundTrip_CRC_And_SaveStamp(void)
{
	Check(SaveStamps::Rail_Traffic == 0x00026Bu, "SaveStamps::Rail_Traffic is 0x00026B");
	Check(SaveStamps::Newest >= SaveStamps::Rail_Traffic, "SaveStamps::Newest includes Rail_Traffic");
	Check(SaveStamps::Is_Known(SaveStamps::Rail_Traffic), "SaveStamps::Rail_Traffic is known");

	DirectorState empty;
	Check(Compute_State_CRC(empty) == 0u, "inactive director produces 0 CRC (zero impact on Campaign/WDT/Classic)");

	DirectorState src;
	src.Active = true;
	src.Policy = CollisionPolicy::BrakeForHeavy;
	src.TickCount = 1420;
	src.CratesDropped = 2;
	src.CrateCap = 6;

	CorridorRuntime cr;
	cr.Def.Kind = CorridorKind::Mainline;
	cr.Def.Nodes = { { 0, 10 }, { 1, 10 }, { 2, 10 }, { 3, 10 }, { 4, 10 } };
	cr.Def.Crossings = { 3 };
	cr.Def.BridgeIndices = { 2 };
	cr.Def.EntryInnerIdx = 1;
	cr.Def.ExitInnerIdx = 3;
	cr.Def.SyncGroup = 0;
	cr.Def.SyncMaster = 0;
	cr.Suspended = true;
	cr.NextForward = false;
	cr.NextDispatchTick = 2100;
	src.Corridors.push_back(cr);

	ActiveTrainState tr;
	tr.Phase = TrainPhase::Feeding;
	tr.CorridorIdx = 0;
	tr.Forward = true;
	tr.LocoID = 42;
	tr.CarIDs = { 42, 43 };
	tr.PlannedCars = { CarKind::Locomotive, CarKind::CargoCar, CarKind::CargoCar };
	tr.NextFeedIdx = 2;
	tr.LocoNodeIdx = 3;
	tr.TargetNodeIdx = 4;
	tr.IsYielding = true;
	tr.BrakeHornTimer = 30;
	tr.LastLocoCell = { 3, 10 };
	src.Trains.push_back(tr);

	OrphanGroup og;
	og.CorridorIdx = 0;
	og.RemainingTicks = 450;
	og.CarIDs = { 99 };
	src.Orphans.push_back(og);

	unsigned int const crc_before = Compute_State_CRC(src);
	Check(crc_before != 0u, "active director produces non-zero deterministic CRC");
	Check(crc_before == Compute_State_CRC(src), "CRC is deterministic on repeated calls");

	std::vector<std::uint8_t> bytes;
	MemoryStream writer(false, bytes);
	Serialize_State(writer, src);
	Check(!writer.Failed() && !bytes.empty(), "Serialize_State writes full director state cleanly");

	DirectorState dst;
	MemoryStream reader(true, bytes);
	Serialize_State(reader, dst);
	Check(!reader.Failed() && reader.Bytes_Read() == bytes.size(), "Serialize_State reads exact byte count on load");
	Check(dst.Active == src.Active && dst.Policy == src.Policy && dst.TickCount == src.TickCount
		&& dst.CratesDropped == src.CratesDropped && dst.CrateCap == src.CrateCap,
		"round-trip preserves top-level director fields");
	Check(dst.Corridors.size() == 1u && dst.Corridors[0].Def.Nodes == src.Corridors[0].Def.Nodes
		&& dst.Corridors[0].Suspended == src.Corridors[0].Suspended,
		"round-trip preserves corridors and suspension flags");
	Check(dst.Trains.size() == 1u && dst.Trains[0].CarIDs == src.Trains[0].CarIDs
		&& dst.Trains[0].PlannedCars == src.Trains[0].PlannedCars && dst.Trains[0].IsYielding,
		"round-trip preserves active train feed/yield state");
	Check(dst.Orphans.size() == 1u && dst.Orphans[0].RemainingTicks == 450 && dst.Orphans[0].CarIDs == src.Orphans[0].CarIDs,
		"round-trip preserves orphaned car raid grace groups");
	Check(Compute_State_CRC(dst) == crc_before, "round-trip loaded state produces identical sync CRC");

	dst.CratesDropped++;
	Check(Compute_State_CRC(dst) != crc_before, "mutating state changes sync CRC");
}


void Test_Tokyo_Train_Type_Selection(void)
{
	ConsistPlan const pass = Plan_Consist(1, 0);
	ConsistPlan const frt = Plan_Consist(0, 0);
	ConsistPlan const mix = Plan_Consist(2, 0);
	Check(Infer_Consist_Style(pass.Cars) == ConsistStyle::Passenger, "infers Passenger consist from TrainCar roster");
	Check(Infer_Consist_Style(frt.Cars) == ConsistStyle::Freight, "infers Freight consist from CargoCar roster");
	Check(Infer_Consist_Style(mix.Cars) == ConsistStyle::MixedSupply, "infers MixedSupply consist from combined roster");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::Locomotive, ConsistStyle::Passenger), "JPEMU1") == 0, "Tokyo passenger loco is JPEMU1");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::CommuterLoco, ConsistStyle::Passenger), "JPLOC1") == 0, "Tokyo regional commuter loco is JPLOC1");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::TrainCar, ConsistStyle::Passenger), "JPEMU2") == 0, "Tokyo passenger coach is JPEMU2");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::Locomotive, ConsistStyle::MixedSupply), "JPEXP1") == 0, "Tokyo express loco is JPEXP1");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::TrainCar, ConsistStyle::MixedSupply), "JPEXP2") == 0, "Tokyo express coach is JPEXP2");
	// R-06: JPFRTL, JPFRTC, JPFRTT properly wired for JR Freight.
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::Locomotive, ConsistStyle::Freight), "JPFRTL") == 0, "Tokyo freight loco is JPFRTL (R-06)");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::CargoCar, ConsistStyle::Freight), "JPFRTC") == 0, "Tokyo freight container car is JPFRTC");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::TankerCar, ConsistStyle::Freight), "JPFRTT") == 0, "Tokyo freight tank car is JPFRTT (R-06)");

	// Tokyo JR Plan_Consist includes TankerCar (JPFRTT) in freight consists while non-Tokyo remains unchanged.
	ConsistPlan const jr_frt = Plan_Consist(0, 1, true);
	bool jr_has_tanker = false;
	for (CarKind k : jr_frt.Cars) {
		if (k == CarKind::TankerCar) jr_has_tanker = true;
	}
	Check(jr_frt.Style == ConsistStyle::Freight && jr_has_tanker, "Tokyo JR freight consist includes JPFRTT TankerCar (R-06)");

	// R-06: TokyoFreight monorail consists have ZERO JPLOC1 twin-rail contamination (TKCOMM/TKMAINT + TKCONT/TKTANK + TKARMD).
	bool monorail_pure = true;
	bool saw_tkcomm = false;
	bool saw_tkmaint = false;
	bool saw_tkarmd = false;
	for (int cnt = 0; cnt < 4; ++cnt) {
		ConsistPlan const mf = Plan_Urban_Consist(2, cnt);
		if (mf.Style != ConsistStyle::TokyoFreight) monorail_pure = false;
		for (CarKind k : mf.Cars) {
			char const * nm = Tokyo_Train_Type_Name(k, mf.Style);
			if (nm[0] != 'T' || nm[1] != 'K') monorail_pure = false;
			if (std::strcmp(nm, "TKCOMM") == 0) saw_tkcomm = true;
			if (std::strcmp(nm, "TKMAINT") == 0) saw_tkmaint = true;
			if (std::strcmp(nm, "TKARMD") == 0) saw_tkarmd = true;
		}
	}
	Check(monorail_pure && saw_tkcomm && saw_tkmaint && saw_tkarmd,
		"TokyoFreight monorail uses TKCOMM/TKMAINT + TKCONT/TKTANK + TKARMD with zero JPLOC1 contamination");

	// Gauge-pure inspection consists (Doctor Yellow on monorail, JR railcar on twin-rail).
	ConsistPlan const dy = Plan_Inspection_Consist(true, RailNetwork::Gauge::Monorail);
	ConsistPlan const jr_insp = Plan_Inspection_Consist(true, RailNetwork::Gauge::TwinRail);
	Check(dy.Style == ConsistStyle::TokyoMaint && std::strcmp(Tokyo_Train_Type_Name(dy.Cars[0], dy.Style), "TKMAINT") == 0,
		"monorail inspection run dispatches TKMAINT Doctor Yellow");
	Check(jr_insp.Style == ConsistStyle::Freight && std::strcmp(Tokyo_Train_Type_Name(jr_insp.Cars[0], jr_insp.Style), "JPLOC1") == 0,
		"twin-rail inspection run stays gauge-pure JR (JPLOC1)");
}


void Test_3D_Graph_Crossings_Switches_And_N04_N05(void)
{
	// N-05: MonorailSlopes exact 2-bit masks (ramp 0/2 = EW, ramp 1/3 = NS).
	std::uint8_t const ew_mask = static_cast<std::uint8_t>((1u << 2) | (1u << 6));
	std::uint8_t const ns_mask = static_cast<std::uint8_t>((1u << 0) | (1u << 4));
	Check(RailNetwork::Monorail_Slope_Allowed_Dirs(0) == ew_mask && RailNetwork::Monorail_Slope_Allowed_Dirs(2) == ew_mask,
		"MonorailSlopes ramps 0 and 2 use exact EW 2-bit mask (N-05)");
	Check(RailNetwork::Monorail_Slope_Allowed_Dirs(1) == ns_mask && RailNetwork::Monorail_Slope_Allowed_Dirs(3) == ns_mask,
		"MonorailSlopes ramps 1 and 3 use exact NS 2-bit mask (N-05)");

	// N-04: Monorail seeding ONLY from ERAIL* and Sets 215..220; NEVER Style D Sets 221..222 unless connected to ERAIL*.
	Check(RailNetwork::Is_Monorail_Only_Tunnel_Further(HalfCliff::FURTHER_ERAIL_TUNA_MAX)
		&& RailNetwork::Is_Monorail_Only_Tunnel_Further(HalfCliff::FURTHER_ERAIL_TUNC_HALF),
		"RTUNA..C / HRTUNA..C (Sets 215..220) seed monorail trough (N-04)");
	Check(!RailNetwork::Is_Monorail_Only_Tunnel_Further(HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX)
		&& !RailNetwork::Is_Monorail_Only_Tunnel_Further(HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF),
		"Style D TKTUND / HKTUND (Sets 221..222) do NOT seed monorail trough (N-04)");

	// 3D (Cell, Layer) graph: ground JR line with Style D tunnel passing directly underneath a +4 ERAILM monorail viaduct!
	RailNetwork::Graph3D g3;
	g3.Resize(30, 30);
	for (int y = 3; y <= 26; ++y) {
		for (int x = 3; x <= 26; ++x) {
			g3.Set_Playable(x, y);
		}
	}
	// Ground JR twin-rail NS along x=15 (height 0, Style D tunnel jump 10->16, NO monorail seed).
	for (int y = 0; y <= 10; ++y) {
		std::uint8_t aux = (y == 10) ? RailNetwork::AUX_TUNNEL_MOUTH : RailNetwork::AUX_NONE;
		g3.Set_Node(15, y, RailNetwork::Layer::Ground, CELL_RAIL | CELL_STRAIGHT, ns_mask, 0, true, aux);
	}
	for (int y = 16; y <= 29; ++y) {
		std::uint8_t aux = (y == 16) ? RailNetwork::AUX_TUNNEL_MOUTH : RailNetwork::AUX_NONE;
		g3.Set_Node(15, y, RailNetwork::Layer::Ground, CELL_RAIL | CELL_STRAIGHT, ns_mask, 0, true, aux);
	}
	g3.Tunnels.push_back({ { 15, 10, RailNetwork::Layer::Ground }, { 15, 16, RailNetwork::Layer::Ground } });

	// Elevated +4 ERAILM monorail EW along y=8 (Layer::Max, world height +4, AUX_MONORAIL_SEED) crossing OVER x=15!
	for (int x = 0; x <= 29; ++x) {
		g3.Set_Node(x, 8, RailNetwork::Layer::Max, CELL_RAIL | CELL_BRIDGE_DECK | CELL_STRAIGHT, ew_mask, 4, true, RailNetwork::AUX_MONORAIL_SEED);
	}

	std::vector<CorridorDef> const stacked = Discover_Corridors(g3);
	Check(stacked.size() == 2u, "3D graph separates ground JR track under +4 ERAILM viaduct into 2 independent corridors");
	if (stacked.size() == 2u) {
		bool found_jr = false, found_mono = false;
		for (CorridorDef const & c : stacked) {
			if (c.Gauge == RailNetwork::Gauge::TwinRail && c.NodeLayers[0] == RailNetwork::Layer::Ground) found_jr = true;
			if (c.Gauge == RailNetwork::Gauge::Monorail && c.NodeLayers[0] == RailNetwork::Layer::Max) found_mono = true;
		}
		Check(found_jr && found_mono, "Style D JR line stays TwinRail while overhead ERAILM viaduct classifies as Monorail (N-04)");
	}

	// R-07: X-crossing (24 / TRACKS13) + Y-switch (27) + depot spur + buffer stop (34) do NOT abort corridors!
	RailNetwork::Graph3D gx;
	gx.Resize(30, 30);
	for (int y = 3; y <= 26; ++y) {
		for (int x = 3; x <= 26; ++x) {
			gx.Set_Playable(x, y);
		}
	}
	// EW mainline at y=15 with X-crossing at (15,15) and Y-switch at (10,15) branching to SE depot spur ending in buffer at (12,17).
	std::uint8_t const ysw27 = ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 27);
	std::uint8_t const diag_se = static_cast<std::uint8_t>((1u << 3) | (1u << 7));
	std::uint8_t const buf_e = ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 34);
	for (int x = 0; x <= 29; ++x) {
		if (x == 15) {
			gx.Set_Node(x, 15, RailNetwork::Layer::Ground, CELL_RAIL | CELL_X_CROSSING, 0x55u, 0, true);
		} else if (x == 10) {
			gx.Set_Node(x, 15, RailNetwork::Layer::Ground, CELL_RAIL | CELL_Y_SWITCH, ysw27, 0, true);
		} else {
			gx.Set_Node(x, 15, RailNetwork::Layer::Ground, CELL_RAIL | CELL_STRAIGHT, ew_mask, 0, true);
		}
	}
	// Depot spur off Y-switch (10,15) -> (11,16) -> (12,17) buffer.
	gx.Set_Node(11, 16, RailNetwork::Layer::Ground, CELL_RAIL, diag_se, 0, true);
	gx.Set_Node(12, 17, RailNetwork::Layer::Ground, CELL_RAIL | CELL_BUFFER_STOP, static_cast<std::uint8_t>(1u << 7), 0, true);
	(void)buf_e;
	// Perpendicular NS mainline at x=15 crossing through (15,15).
	for (int y = 0; y <= 29; ++y) {
		if (y != 15) {
			gx.Set_Node(15, y, RailNetwork::Layer::Ground, CELL_RAIL | CELL_STRAIGHT, ns_mask, 0, true);
		}
	}

	std::vector<CorridorDef> const xcors = Discover_Corridors(gx);
	Check(xcors.size() == 2u, "discovers both perpendicular mainlines across X-crossing without aborting on Y-switch/buffer spur (R-07)");
	if (xcors.size() == 2u) {
		Check(!xcors[0].XCrossings.empty() && !xcors[1].XCrossings.empty(), "records X-crossing diamond index on both crossing corridors");
	}
	std::vector<DiamondClaim> claims;
	Check(Try_Claim_Diamond(Point{ 15, 15 }, 0, 101, claims), "first train claims X-crossing diamond atomically");
	Check(!Try_Claim_Diamond(Point{ 15, 15 }, 1, 202, claims), "second train is denied contested X-crossing diamond");
	Check(Try_Claim_Diamond(Point{ 15, 15 }, 0, 101, claims), "owning train retains X-crossing diamond claim");
}


void Test_ABS_Dwell_YieldTicks_S1_And_UrbanDirector_Save(void)
{
	// 1. 3-aspect local ABS (D5 / Rule S4: <= 8 cells/block).
	Check(ABS_BLOCK_LEN_CELLS <= 10, "ABS block length stays <= 10 cells (Rule S4 local-only)");
	std::vector<std::uint8_t> occ(5, 0u);
	occ[2] = 1u;
	Check(Compute_Local_Block_Aspect(0, 5, false, true, occ, false) == ABS_ASPECT_AMBER, "ABS shows Amber 2 blocks upstream of occupied block");
	Check(Compute_Local_Block_Aspect(1, 5, false, true, occ, false) == ABS_ASPECT_RED, "ABS shows Red 1 block upstream of occupied block");
	Check(Compute_Local_Block_Aspect(3, 5, false, true, occ, false) == ABS_ASPECT_GREEN, "ABS shows Green ahead of clear blocks");
	Check(Compute_Local_Block_Aspect(2, 5, false, true, occ, true) == ABS_ASPECT_RED, "wayside JPRC05 aspect is Red on occupied block");
	Check(Compute_Local_Block_Aspect(1, 5, false, true, occ, true) == ABS_ASPECT_AMBER, "wayside JPRC05 aspect is Amber adjacent to occupied block");
	Check(Compute_Local_Block_Aspect(4, 5, false, true, occ, true) == ABS_ASPECT_GREEN, "wayside JPRC05 aspect is Green two blocks away (S4)");

	// 2. Station dwell eligibility & grade-crossing tail validation.
	Check(Should_Dwell_At_Station(ConsistStyle::Passenger, CarKind::Locomotive, false), "commuter JPEMU dwells at regular station");
	Check(Should_Dwell_At_Station(ConsistStyle::TokyoCommuter, CarKind::CommuterLoco, false), "commuter TKCOMM dwells at regular station");
	Check(!Should_Dwell_At_Station(ConsistStyle::TokyoExpress, CarKind::ExpressLoco, false), "express TKSHNK skips non-terminal station");
	Check(Should_Dwell_At_Station(ConsistStyle::TokyoExpress, CarKind::ExpressLoco, true), "express TKSHNK dwells at TKTERM terminal");
	Check(!Should_Dwell_At_Station(ConsistStyle::Freight, CarKind::Locomotive, true), "freight passes through terminals without dwelling");

	CorridorDef dwell_cor;
	dwell_cor.Kind = CorridorKind::Mainline;
	for (int x = 0; x < 20; ++x) dwell_cor.Nodes.push_back({ x, 10 });
	dwell_cor.Crossings = { 8 };
	Check(Tail_Blocks_Crossing(dwell_cor, 10, true, 4), "rejects station dwell when 4-car consist tail straddles crossing at node 8");
	Check(!Tail_Blocks_Crossing(dwell_cor, 15, true, 4), "allows station dwell when 4-car consist tail clears crossing at node 8");

	// 3. YieldTicks anti-grief escalation (G-01) & Tokyo default BrakeForHeavy (D2).
	Check(Resolve_Collision_Policy(false, -1, -1, true) == CollisionPolicy::BrakeForHeavy,
		"Tokyo defaults to BrakeForHeavy when theater/map unset (D2)");
	Check(Resolve_Collision_Policy(false, -1, 0, true) == CollisionPolicy::Crush,
		"explicit map BrakeForHeavy=no overrides Tokyo default");

	int horns = 0;
	Check(Evaluate_Yield_Escalation(0, horns, false) == YieldAction::PoliteHoldHorn && horns == 1, "tick 0 sounds 1st polite horn");
	Check(Evaluate_Yield_Escalation(75, horns, false) == YieldAction::PoliteHoldHorn && horns == 2, "tick 75 sounds 2nd polite horn");
	Check(Evaluate_Yield_Escalation(140, horns, false) == YieldAction::PoliteHold && horns == 2, "polite phase caps at max 2 horns");
	Check(Evaluate_Yield_Escalation(150, horns, false) == YieldAction::ScatterNudge, "tick 150 escalates to gentle off-track Scatter nudge");
	Check(Evaluate_Yield_Escalation(450, horns, true) == YieldAction::RetireClean, "tick 450 retires cleanly when unseen");
	Check(Evaluate_Yield_Escalation(450, horns, false) == YieldAction::BumperPush, "tick 450 triggers bounded Slow Bumper Push (15 dmg/15t)");
	Check(Evaluate_Yield_Escalation(455, horns, false) == YieldAction::PoliteHold, "bumper push holds between 15-tick intervals");
	Check(Evaluate_Yield_Escalation(465, horns, false) == YieldAction::BumperPush, "bumper push fires again at +15 ticks");
	Check(Evaluate_Yield_Escalation(900, horns, false) == YieldAction::RetireClean, "tick 900 auto-retires so crossings never lock forever");

	// 4. Rule S1 (L-4): cloaked/stealthed vehicles are strictly invisible to BrakeForHeavy and Crush.
	ObstacleProbe cloaked_heavy{ true, false, false, false, false, 1, true };
	ObstacleProbe cloaked_impact{ true, false, false, false, false, 0, true };
	Check(Evaluate_Collision(CollisionPolicy::BrakeForHeavy, cloaked_heavy) == CollisionAction::None,
		"Rule S1: BrakeForHeavy ignores cloaked/stealthed heavy unit");
	Check(Evaluate_Collision(CollisionPolicy::Crush, cloaked_impact) == CollisionAction::None,
		"Rule S1: Crush policy ignores cloaked/stealthed unit");

	// 5. T-02 dynamic crossing tail & direct corridor path steps (-75% A*).
	Check(Dynamic_Crossing_Tail_Cells(5) == 6, "5-car consist holds crossing warning for 6 tail cells (T-02)");
	Check(Is_Crossing_In_Warning_Window(-5, 5), "crossing stays warned while 5th car clears road (T-02)");
	Check(!Is_Crossing_In_Warning_Window(-7, 5), "crossing clears once 5-car tail is fully clear");

	CorridorDef path_cor;
	path_cor.Kind = CorridorKind::Mainline;
	path_cor.Nodes = { { 0, 5 }, { 1, 5 }, { 2, 5 }, { 8, 5 }, { 9, 5 } };	// Tunnel jump 2->8
	int steps[8] = {};
	int const sc = Build_Corridor_Path_Steps(path_cor, 0, 4, true, steps, 8);
	Check(sc == 4 && steps[0] == 2 && steps[1] == 2 && steps[2] == PATH_STEP_TUNNEL && steps[3] == 2,
		"Build_Corridor_Path_Steps emits exact FacingType steps including tunnel jump");

	// 6. SaveStamps::Urban_Director round-trip + legacy backward-compatible load.
	Check(SaveStamps::Urban_Director == 0x00027Au, "SaveStamps::Urban_Director is 0x00027A");
	DirectorState src;
	src.Active = true;
	src.Policy = CollisionPolicy::BrakeForHeavy;
	src.TickCount = 777;
	CorridorRuntime cr;
	cr.Def.Kind = CorridorKind::Mainline;
	cr.Def.Gauge = RailNetwork::Gauge::Monorail;
	cr.Def.Nodes = { { 0, 5 }, { 1, 5 }, { 2, 5 } };
	cr.Def.NodeLayers = { RailNetwork::Layer::Max, RailNetwork::Layer::Max, RailNetwork::Layer::Max };
	cr.Def.XCrossings = { 1 };
	cr.ServiceState = CorridorServiceState::InspectPending;
	cr.DisruptionTicks = 120;
	cr.InspectTrainLocoID = 55;
	src.Corridors.push_back(cr);

	ActiveTrainState tr;
	tr.Phase = TrainPhase::Dwelling;
	tr.CorridorIdx = 0;
	tr.Style = ConsistStyle::TokyoCommuter;
	tr.LocoID = 55;
	tr.CarIDs = { 55, 56 };
	tr.PlannedCars = { CarKind::CommuterLoco, CarKind::CommuterCoach };
	tr.YieldTicks = 180;
	tr.YieldHornCount = 2;
	tr.DwellTicks = 45;
	tr.LastStationNodeIdx = 1;
	tr.HaltedForSignal = true;
	tr.UnderAttackSkipStop = true;
	tr.IsInspectionRun = true;
	src.Trains.push_back(tr);

	StabledTrain st;
	st.CorridorIdx = 0;
	st.DepotNodeIdx = 1;
	st.Forward = false;
	st.Style = ConsistStyle::TokyoExpress;
	st.PlannedCars = { CarKind::ExpressLoco, CarKind::CommuterCoach };
	st.ReadyTick = 1200;
	src.Stabled.push_back(st);

	unsigned int const crc_src = Compute_State_CRC(src);
	std::vector<std::uint8_t> modern_bytes;
	MemoryStream mw(false, modern_bytes);
	Serialize_State(mw, src, true);
	DirectorState modern_dst;
	MemoryStream mr(true, modern_bytes);
	Serialize_State(mr, modern_dst, true);
	Check(!mr.Failed() && mr.Bytes_Read() == modern_bytes.size()
		&& Compute_State_CRC(modern_dst) == crc_src
		&& modern_dst.Corridors[0].ServiceState == CorridorServiceState::InspectPending
		&& modern_dst.Corridors[0].Def.Gauge == RailNetwork::Gauge::Monorail
		&& modern_dst.Trains[0].YieldTicks == 180
		&& modern_dst.Trains[0].DwellTicks == 45
		&& modern_dst.Stabled.size() == 1u && modern_dst.Stabled[0].Style == ConsistStyle::TokyoExpress,
		"SaveStamps::Urban_Director round-trip preserves CorridorServiceState, ABS/dwell/yield, Gauge, Stabled, and CRC");

	// Legacy save compatibility (<= Turns_Posts_Pads): include_urban_director = false.
	std::vector<std::uint8_t> legacy_bytes;
	MemoryStream lw(false, legacy_bytes);
	Serialize_State(lw, src, false);
	DirectorState legacy_dst;
	MemoryStream lr(true, legacy_bytes);
	Serialize_State(lr, legacy_dst, false);
	Check(!lr.Failed() && lr.Bytes_Read() == legacy_bytes.size()
		&& legacy_dst.Corridors[0].ServiceState == CorridorServiceState::Normal
		&& legacy_dst.Trains[0].YieldTicks == 0
		&& legacy_dst.Stabled.empty(),
		"legacy save (< Urban_Director) loads cleanly with safe defaults");
}


std::string Read_Source_File(char const * rel_path)
{
	std::filesystem::path const root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	std::ifstream file(root / rel_path, std::ios::binary);
	std::ostringstream out;
	out << file.rdbuf();
	return(out.str());
}


std::string Slice_Between(std::string const & src, char const * start_marker, char const * end_marker)
{
	std::size_t const s = src.find(start_marker);
	if (s == std::string::npos) {
		return(std::string());
	}
	std::size_t const e = src.find(end_marker, s + std::strlen(start_marker));
	return(e == std::string::npos ? src.substr(s) : src.substr(s, e - s));
}


void Test_Curved_Corridors_Feed_Clamp_And_Exit_Boundary(void)
{
	// Parallel curved tracks 1 cell apart with exact AllowedDirs masks must stay 2 independent corridors
	// without cross-track shortcuts, and trace every 45-degree curve cell in order.
	TrackGraph g;
	g.Resize(30, 30);
	Mark_Playable_Box(g, 3, 3, 26, 26);

	auto bit = [](int h) -> std::uint8_t { return(static_cast<std::uint8_t>(1u << (h & 7))); };
	std::uint8_t const ew_mask = static_cast<std::uint8_t>(bit(2) | bit(6));
	std::uint8_t const ns_mask = static_cast<std::uint8_t>(bit(0) | bit(4));
	std::uint8_t const w_se_mask = static_cast<std::uint8_t>(bit(6) | bit(3));
	std::uint8_t const nw_s_mask = static_cast<std::uint8_t>(bit(7) | bit(4));

	// Outer curved corridor: (0,10)..(9,10) [EW] -> (10,10) [W<->SE] -> (11,11) [NW<->S] -> (11,12)..(11,29) [NS].
	for (int x = 0; x <= 9; x++) {
		g.Set_Cell(x, 10, CELL_RAIL | CELL_STRAIGHT, ew_mask);
	}
	g.Set_Cell(10, 10, CELL_RAIL, w_se_mask);
	g.Set_Cell(11, 11, CELL_RAIL, nw_s_mask);
	for (int y = 12; y <= 29; y++) {
		g.Set_Cell(11, y, CELL_RAIL | CELL_STRAIGHT, ns_mask);
	}

	// Inner parallel curved corridor 1 cell away: (0,11)..(8,11) [EW] -> (9,11) [W<->SE] -> (10,12) [NW<->S] -> (10,13)..(10,29) [NS].
	for (int x = 0; x <= 8; x++) {
		g.Set_Cell(x, 11, CELL_RAIL | CELL_STRAIGHT, ew_mask);
	}
	g.Set_Cell(9, 11, CELL_RAIL, w_se_mask);
	g.Set_Cell(10, 12, CELL_RAIL, nw_s_mask);
	for (int y = 13; y <= 29; y++) {
		g.Set_Cell(10, y, CELL_RAIL | CELL_STRAIGHT, ns_mask);
	}

	std::vector<CorridorDef> const cors = Discover_Corridors(g);
	Check(cors.size() == 2u, "discovers two independent parallel curved mainlines without cross-track shortcuts");
	if (cors.size() == 2u) {
		Check(cors[0].Nodes.size() == 30u && cors[0].Nodes[10] == Point{ 10, 10 } && cors[0].Nodes[11] == Point{ 11, 11 },
			"outer curved corridor preserves both 45-degree curve transition nodes");
		Check(cors[1].Nodes.size() == 28u && cors[1].Nodes[9] == Point{ 9, 11 } && cors[1].Nodes[10] == Point{ 10, 12 },
			"inner parallel curved corridor preserves its own curve transition nodes");
	}

	// Closed-loop intermediate waypoint stride capping (keeps path legs <= MAINLINE_WAYPOINT_STRIDE < CONQUER_PATH_MAX=24).
	Check(Next_Loop_Waypoint_Target(0, 9, 36, true) == 9, "short loop quarter-waypoint (dist 9 <= 20) targets quarter-waypoint directly");
	Check(Next_Loop_Waypoint_Target(0, 35, 140, true) == 20, "large 140-cell loop caps forward leg to 20 cells (< 24 path buffer)");
	Check(Next_Loop_Waypoint_Target(18, 35, 140, true) == 35, "large loop snaps to quarter-waypoint once within 20 cells");
	Check(Next_Loop_Waypoint_Target(5, 105, 140, false) == 125, "large loop caps reverse leg across wrap boundary cleanly");

	// Mid-curve replan deferral avoids clearing/replanning mid-curve while plenty of runway remains.
	Check(Should_Defer_Mid_Curve_Replan(true, true, 6), "defers waypoint replan while mid-curve with 6 cells remaining");
	Check(Should_Defer_Mid_Curve_Replan(true, true, 4), "defers waypoint replan while mid-curve with 4 cells remaining");
	Check(!Should_Defer_Mid_Curve_Replan(true, true, 3), "allows replan at <= 3 cells so SlowdownDistance=700 is never reached");
	Check(!Should_Defer_Mid_Curve_Replan(false, true, 6), "does not defer waypoint replan on straight track");
	Check(!Should_Defer_Mid_Curve_Replan(true, false, 6), "does not defer replan when locomotive lost NavCom");

	// Portal feed target clamping to [EntryInnerIdx, ExitInnerIdx] (Part B.3).
	// 35-node mainline with EntryInnerIdx=3, ExitInnerIdx=31.
	Check(Clamp_Feed_Target_Node(5, 4, true, 3, 31, 35) == 3,
		"forward feed clamps trailing car target up to EntryInnerIdx=3 (never outer portal 0..2)");
	Check(Clamp_Feed_Target_Node(20, 3, true, 3, 31, 35) == 17,
		"forward feed preserves interior slot offset when inside playable bounds");
	Check(Clamp_Feed_Target_Node(29, 4, false, 3, 31, 35) == 31,
		"reverse feed clamps trailing car target down to ExitInnerIdx=31 (never outer portal 32..34)");
	Check(Clamp_Feed_Target_Node(15, 2, false, 3, 31, 35) == 17,
		"reverse feed steps backward toward ExitInnerIdx inside playable bounds");

	// Off-map exit boundary deletion rules (Part B.2 & B.4).
	Point const exit_outer{ 34, 20 };
	Check(!Should_Delete_Exiting_Car(Point{ 31, 20 }, exit_outer, true, true, true),
		"does not delete exiting car at ExitInnerIdx inside LocalRect");
	Check(!Should_Delete_Exiting_Car(Point{ 32, 20 }, exit_outer, true, false, true),
		"does not delete exiting car 1 cell past LocalRect while heading to exit_outer_idx");
	Check(!Should_Delete_Exiting_Car(Point{ 33, 20 }, exit_outer, true, false, true),
		"does not delete exiting car 2 cells past LocalRect while heading to exit_outer_idx");
	Check(Should_Delete_Exiting_Car(Point{ 34, 20 }, exit_outer, true, false, true),
		"deletes exiting car upon reaching exit_outer_idx");
	Check(Should_Delete_Exiting_Car(Point{ 34, 20 }, exit_outer, true, true, true),
		"deletes exiting car at exit_outer_idx even if elevated height keeps In_Local_Radar true");
	Check(Should_Delete_Exiting_Car(Point{ 33, 20 }, exit_outer, false, false, true),
		"deletes exiting car past LocalRect if NavCom already cleared");
	Check(Should_Delete_Exiting_Car(Point{ 35, 20 }, exit_outer, true, false, false),
		"deletes exiting car immediately if outside In_Radar");
}


void Test_Engine_Integration_Contracts(void)
{
	std::string const drive_cpp = Read_Source_File("code/drive.cpp");
	std::string const foot_cpp = Read_Source_File("code/foot.cpp");
	std::string const unit_cpp = Read_Source_File("code/unit.cpp");
	std::string const astar_cpp = Read_Source_File("code/astar.cpp");
	std::string const rail_cpp = Read_Source_File("code/railtraffic.cpp");

	std::string const jump_fn = Slice_Between(drive_cpp, "bool DriveLocomotionClass::Should_Jump_Tracks", "int DriveLocomotionClass::Effective_Track_Control_Index");
	Check(jump_fn.find("LinkedTo->TClass->IsTrain") != std::string::npos,
		"DriveLocomotionClass::Should_Jump_Tracks enables smooth curve track jumping for trains");

	std::string const replan_fn = Slice_Between(drive_cpp, "void DriveLocomotionClass::Replan_Mid_Track", "void STDMETHODCALLTYPE DriveLocomotionClass::Stop_Moving");
	Check(replan_fn.find("saved_path") != std::string::npos && replan_fn.find("LinkedTo->Path") != std::string::npos,
		"DriveLocomotionClass::Replan_Mid_Track restores Path[] if mid-track replan fails");

	std::string const while_moving = Slice_Between(drive_cpp, "bool DriveLocomotionClass::While_Moving", "bool DriveLocomotionClass::Start_Of_Move");
	std::size_t const head_snap = while_moving.find("if (HeadToCoord.As_Cell() != LinkedTo->PositionCoord.As_Cell())");
	std::size_t const pcp_end = head_snap != std::string::npos ? while_moving.find("LinkedTo->Per_Cell_Process(PCP_END);", head_snap) : std::string::npos;
	std::string const track_end_slice = (head_snap != std::string::npos && pcp_end != std::string::npos)
		? while_moving.substr(head_snap, pcp_end - head_snap) : std::string{};
	Check(track_end_slice.find("LinkedTo->IsOnBridge = true") != std::string::npos
		&& track_end_slice.find("LinkedTo->IsOnBridge = false") != std::string::npos,
		"DriveLocomotionClass::While_Moving updates IsOnBridge at track end before Per_Cell_Process");

	std::string const offmap_fn = Slice_Between(foot_cpp, "bool FootClass::Should_Delete_Off_Map", "void FootClass::Set_Waypoint_Path");
	Check(offmap_fn.find("PositionCell != nav_cell") != std::string::npos && offmap_fn.find("Map.In_Radar(PositionCell)") != std::string::npos,
		"FootClass::Should_Delete_Off_Map spares exiting trains until reaching exit portal cell");

	Check(rail_cpp.find("Clamp_Feed_Target_Node(") != std::string::npos && rail_cpp.find("Should_Delete_Exiting_Car(") != std::string::npos,
		"railtraffic.cpp clamps feed target to inner bounds and deletes exiting cars at outer portal");

	std::string const can_enter = Slice_Between(unit_cpp, "MoveType UnitClass::Can_Enter_Cell", "ActionType UnitClass::What_Action");
	Check(can_enter.find("Rail_Cell_Allowed_Dirs(") != std::string::npos,
		"UnitClass::Can_Enter_Cell enforces directional rail piece and elevated rail edge masks");

	std::string const find_reg = Slice_Between(astar_cpp, "PathStruct * AStarClass::Find_Path_Regular", "AStarClass::RegularOpenNode * AStarClass::Create_Node");
	Check(find_reg.find("if (!is_train)") != std::string::npos && find_reg.find("train_start_dir") != std::string::npos,
		"AStarClass::Find_Path_Regular preserves curved train moves and uses arrival heading at search start");

	Check(drive_cpp.find("Cell_Has_Stationary_Train(") != std::string::npos,
		"drive.cpp blocks trains from stacking onto cells occupied by stationary trains");
	Check(rail_cpp.find("Corridor_Has_Preplaced_Train(") != std::string::npos,
		"railtraffic.cpp skips ambient corridors hosting pre-existing scripted map trains");
	Check(rail_cpp.find("UrbanDirector::Post_Crossing_Warning(") != std::string::npos
		&& rail_cpp.find("UrbanDirector::Post_Transit_Arrival(") != std::string::npos,
		"railtraffic.cpp posts crossing warnings and station transit arrivals to UrbanDirector");

	std::string const scen_cpp = Read_Source_File("code/scenario.cpp");
	std::string const lp_cpp = Read_Source_File("code/liveplayfield.cpp");
	std::string const amb_cpp = Read_Source_File("code/ambience.cpp");
	std::string const sfx_cpp = Read_Source_File("code/shaderfx.cpp");
	Check(scen_cpp.find("RailTraffic::Post_Load();") != std::string::npos,
		"scenario.cpp calls RailTraffic::Post_Load() after UrbanDirector::Post_Load()");
	Check(lp_cpp.find("RailTraffic::Keep()") != std::string::npos,
		"liveplayfield.cpp includes RailTraffic::Keep() in DetailSnapshot::Modules");
	Check(amb_cpp.find("#include \"shaderfx.h\"") == std::string::npos
		&& amb_cpp.find("UrbanDirector::Set_Crossing_Event_Sink(") != std::string::npos
		&& amb_cpp.find("Tky_FumikiriBell") != std::string::npos
		&& amb_cpp.find("Tky_TrainHornElec") != std::string::npos
		&& amb_cpp.find("Tky_StationChime") != std::string::npos
		&& amb_cpp.find("Tky_MaglevStop") != std::string::npos
		&& amb_cpp.find("Scan_Crossing_Bells(") != std::string::npos
		&& amb_cpp.find("CROSSWALK_CHIME_INTERSECTION_TICKS = 60") != std::string::npos
		&& amb_cpp.find("UrbanDirector::Active_Crowd_Density_Percent()") != std::string::npos
		&& amb_cpp.find("JPFRTL") != std::string::npos && amb_cpp.find("JPFRTT") != std::string::npos,
		"ambience.cpp wires Tky_MaglevStop, sustained fumikiri bell, 60t crosswalk throttle, and crowd urban modulation");
	Check(sfx_cpp.find("UrbanDirector::Get_Presentation_Snapshot()") != std::string::npos
		&& sfx_cpp.find("TKAN_XING") != std::string::npos
		&& sfx_cpp.find("TKAN_XINGD") != std::string::npos
		&& sfx_cpp.find("Rail_Sim_Seconds(") != std::string::npos
		&& sfx_cpp.find("TrafficSignal::Mode::RAIL_BLOCK") != std::string::npos
		&& sfx_cpp.find("Crossing_Pulse_From_Warn_Frame(") != std::string::npos,
		"shaderfx.cpp uses sim time for crossings, gates TKAN_XING/TKAN_XINGD, and blooms JPRC05 RAIL_BLOCK heads");

	std::string const groundrail_cpp = Read_Source_File("code/groundrail.cpp");
	Check(groundrail_cpp.find("Is_Multi_Track_Road_Crossing(") != std::string::npos,
		"groundrail.cpp recognizes 1..3 consecutive multi-track crossings in GroundRail::Look");

	std::string const rail_h = Read_Source_File("code/railtraffic.h");
	Check(rail_h.find("bool Should_Avoid_Crush_Damage(UnitClass const * train, TechnoClass const * victim);") != std::string::npos
		&& rail_h.find("bool Is_Consist_Tail_Car(int unit_id);") != std::string::npos
		&& rail_cpp.find("bool RailTraffic::Should_Avoid_Crush_Damage(UnitClass const * train, TechnoClass const * victim)") != std::string::npos
		&& rail_cpp.find("bool RailTraffic::Is_Consist_Tail_Car(int unit_id)") != std::string::npos,
		"railtraffic.h/.cpp declare and implement pinned contracts Should_Avoid_Crush_Damage and Is_Consist_Tail_Car");

	std::string const keep_fn = Slice_Between(rail_cpp, "std::function<void()> RailTraffic::Keep(void)", "void RailTraffic::Tick(void)");
	Check(keep_fn.find("Rebuild_Block_Occupancy_And_Diamonds()") != std::string::npos
		&& keep_fn.find("Rebuild_Corridor_Caches()") != std::string::npos,
		"RailTraffic::Keep() rebuilds _BlockOccupancy and _DiamondClaims on restore");

	std::string const dwell_fn = Slice_Between(rail_cpp, "void Try_Station_Dwell(", "void Tick_Train_Warnings_And_Policy(");
	Check(dwell_fn.find("EventKind::StationChime") == std::string::npos
		&& rail_cpp.find("Should_Emit_Departure_Chime(train.DwellTicks)") != std::string::npos,
		"railtraffic.cpp emits StationChime on departure (DwellTicks == 20) instead of arrival");

	std::string const policy_fn = Slice_Between(rail_cpp, "void Tick_Train_Warnings_And_Policy(", "void Tick_Active_Trains(");
	Check(policy_fn.find("abs_hazard_dist <= 1") != std::string::npos
		&& policy_fn.find("Approach_Brake_Speed_Cap(") != std::string::npos,
		"railtraffic.cpp enforces dist<=1 Red ABS hard halt and smooth 4-cell braking curve");
}


void Test_Wave3B_Contracts_ABS_Layers_Braking_Chime_And_Diurnal(void)
{
	// 1. Pinned contract policy: Should_Avoid_Crush_Damage_Policy.
	Check(!Should_Avoid_Crush_Damage_Policy(false, CollisionPolicy::BrakeForHeavy, true, true, true),
		"Should_Avoid_Crush_Damage stays false when director is inactive (Classic/Campaign/WDT isolation)");
	Check(!Should_Avoid_Crush_Damage_Policy(true, CollisionPolicy::Crush, true, true, true),
		"Should_Avoid_Crush_Damage stays false under Crush policy");
	Check(Should_Avoid_Crush_Damage_Policy(true, CollisionPolicy::BrakeForHeavy, true, false, false),
		"Should_Avoid_Crush_Damage protects cloaked/stealthed unit under BrakeForHeavy (Rule S1)");
	Check(Should_Avoid_Crush_Damage_Policy(true, CollisionPolicy::BrakeForHeavy, false, true, false),
		"Should_Avoid_Crush_Damage protects heavy non-crushable vehicle under BrakeForHeavy");
	Check(Should_Avoid_Crush_Damage_Policy(true, CollisionPolicy::BrakeForHeavy, false, false, true),
		"Should_Avoid_Crush_Damage protects MCV/harvester under BrakeForHeavy");
	Check(!Should_Avoid_Crush_Damage_Policy(true, CollisionPolicy::BrakeForHeavy, false, false, false),
		"Should_Avoid_Crush_Damage allows normal crush on uncloaked crushable units");

	// 2. Pinned contract helper: Is_Consist_Tail_Car_In_State.
	DirectorState st;
	st.Active = false;
	ActiveTrainState tr;
	tr.Phase = TrainPhase::Cruising;
	tr.CorridorIdx = 0;
	tr.LocoID = 10;
	tr.CarIDs = { 10, 11, 12 };
	st.Trains.push_back(tr);
	Check(!Is_Consist_Tail_Car_In_State(st, 12), "Is_Consist_Tail_Car returns false when director is inactive");
	st.Active = true;
	Check(!Is_Consist_Tail_Car_In_State(st, 10) && !Is_Consist_Tail_Car_In_State(st, 11) && Is_Consist_Tail_Car_In_State(st, 12),
		"Is_Consist_Tail_Car identifies only the rearmost car of a multi-car consist");
	ActiveTrainState solo;
	solo.Phase = TrainPhase::Cruising;
	solo.LocoID = 20;
	solo.CarIDs = { 20 };
	st.Trains.push_back(solo);
	Check(Is_Consist_Tail_Car_In_State(st, 20), "Is_Consist_Tail_Car returns true for a solo railcar");
	OrphanGroup og;
	og.CarIDs = { 30, 31 };
	st.Orphans.push_back(og);
	Check(!Is_Consist_Tail_Car_In_State(st, 30) && Is_Consist_Tail_Car_In_State(st, 31),
		"Is_Consist_Tail_Car identifies tail car of an orphaned consist segment");

	// 3. Layer- & direction-aware Query_Block_Aspect_At helpers.
	CorridorRuntime elevated_mono;
	elevated_mono.Def.Kind = CorridorKind::Mainline;
	elevated_mono.Def.Gauge = RailNetwork::Gauge::Monorail;
	for (int x = 0; x < 30; ++x) {
		elevated_mono.Def.Nodes.push_back({ x, 10 });
		elevated_mono.Def.NodeLayers.push_back(RailNetwork::Layer::Max);
	}
	CorridorRuntime ground_ew;
	ground_ew.Def.Kind = CorridorKind::Mainline;
	ground_ew.Def.Gauge = RailNetwork::Gauge::TwinRail;
	for (int x = 0; x < 30; ++x) {
		ground_ew.Def.Nodes.push_back({ x, 10 });
		ground_ew.Def.NodeLayers.push_back(RailNetwork::Layer::Ground);
	}
	CorridorRuntime ground_ns;
	ground_ns.Def.Kind = CorridorKind::Mainline;
	ground_ns.Def.Gauge = RailNetwork::Gauge::TwinRail;
	for (int y = 0; y < 30; ++y) {
		ground_ns.Def.Nodes.push_back({ 12, y });
		ground_ns.Def.NodeLayers.push_back(RailNetwork::Layer::Ground);
	}

	// Signal next to elevated-only corridor binds to nothing (zero monorail bleed).
	std::vector<CorridorRuntime> only_elev = { elevated_mono };
	int bound_ci = -1, bound_ni = -1;
	Check(!Find_Closest_Ground_Corridor_Node(only_elev, Point{ 12, 11 }, WaysideSignalAxis::AlongX, bound_ci, bound_ni),
		"ground wayside signal ignores overhead Layer::Max monorail corridor");

	// With stacked monorail + EW ground + NS ground, JPRC05 (AlongX) binds to EW ground and JPRC05B (AlongY) to NS ground.
	std::vector<CorridorRuntime> stacked = { elevated_mono, ground_ew, ground_ns };
	Check(Find_Closest_Ground_Corridor_Node(stacked, Point{ 12, 11 }, WaysideSignalAxis::AlongX, bound_ci, bound_ni)
		&& bound_ci == 1 && bound_ni == 12,
		"JPRC05 (AlongX) binds strictly to EW Layer::Ground corridor, ignoring overhead monorail and NS track");
	Check(Find_Closest_Ground_Corridor_Node(stacked, Point{ 13, 10 }, WaysideSignalAxis::AlongY, bound_ci, bound_ni)
		&& bound_ci == 2 && bound_ni == 10,
		"JPRC05B (AlongY) binds strictly to NS Layer::Ground corridor");

	// Direction-aware wayside aspect at node 10 on ground_ew (length 30):
	std::vector<ActiveTrainState> dir_trains(1);
	dir_trains[0].Phase = TrainPhase::Cruising;
	dir_trains[0].CorridorIdx = 1;
	dir_trains[0].Forward = true;
	dir_trains[0].CarIDs = { 1, 2, 3 };	// 3-car consist (span = 2)
	std::vector<int> no_hazards;

	dir_trains[0].LocoNodeIdx = 6;		// Approaching signal at node 10 from behind (sdist = -4)
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_GREEN,
		"wayside signal stays Green while train approaches from behind into clear block");
	dir_trains[0].LocoNodeIdx = 12;		// Just passed signal (sdist = +2, inside [0..8])
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_RED,
		"wayside signal snaps Red once train passes into protected block [0..8]");
	dir_trains[0].LocoNodeIdx = 22;		// Head at +12, tail at +10 (in Amber block [9..16])
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_AMBER,
		"wayside signal clears to Amber when train tail enters next block [9..16]");
	dir_trains[0].LocoNodeIdx = 29;		// Head at +19, tail at +17 (> 16 cells past)
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_GREEN,
		"wayside signal returns to Green once train clears 2 blocks ahead");
	// Reverse direction check: train moving reverse approaches node 10 from node 14 (sdist = -4 -> Green), passes to node 8 (sdist = +2 -> Red).
	dir_trains[0].Forward = false;
	dir_trains[0].LocoNodeIdx = 14;
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_GREEN,
		"reverse train approaching signal from behind sees Green");
	dir_trains[0].LocoNodeIdx = 8;
	Check(Compute_Wayside_Directional_Aspect(ground_ew.Def, 10, dir_trains, 1, no_hazards) == ABS_ASPECT_RED,
		"reverse train passing signal snaps aspect Red");

	// 4. Departure chime timing (DwellTicks == 20) & smooth 4-cell braking curve.
	Check(STATION_DEPARTURE_CHIME_TICKS == 20
		&& Should_Emit_Departure_Chime(20)
		&& !Should_Emit_Departure_Chime(45)
		&& !Should_Emit_Departure_Chime(21)
		&& !Should_Emit_Departure_Chime(19)
		&& !Should_Emit_Departure_Chime(0),
		"hassha StationChime triggers strictly at departure DwellTicks == 20");
	Check(Approach_Brake_Speed_Cap(5) == 1.0
		&& Approach_Brake_Speed_Cap(4) < 1.0
		&& Approach_Brake_Speed_Cap(3) < Approach_Brake_Speed_Cap(4)
		&& Approach_Brake_Speed_Cap(2) < Approach_Brake_Speed_Cap(3)
		&& Approach_Brake_Speed_Cap(1) < Approach_Brake_Speed_Cap(2)
		&& Approach_Brake_Speed_Cap(1) >= 0.25,
		"Approach_Brake_Speed_Cap tapers smoothly over final 4 cells");

	// 5. Diurnal rush-hour headway & fleet mix scaling.
	Check(Diurnal_Headway_Percent(720) == 100, "clockless midday (720) keeps 100% unchanged headway");
	Check(Diurnal_Headway_Percent(8 * 60) == 75 && Diurnal_Headway_Percent(18 * 60) == 75,
		"morning and evening rush tighten headway to 75%");
	Check(Diurnal_Headway_Percent(2 * 60) == 135 && Diurnal_Headway_Percent(23 * 60) == 135,
		"night widens headway to 135%");
	Check(Scale_Dispatch_Interval_Diurnal(1800, 100, 8 * 60) < Scale_Dispatch_Interval_Diurnal(1800, 100, 720)
		&& Scale_Dispatch_Interval_Diurnal(1800, 100, 720) < Scale_Dispatch_Interval_Diurnal(1800, 100, 2 * 60),
		"Scale_Dispatch_Interval_Diurnal orders rush < midday < night dispatch intervals");

	int rush_commuter_express = 0, night_freight_maint = 0;
	for (int r = 0; r < 10; ++r) {
		int const us_rush = Diurnal_Urban_Style_Roll(8 * 60, r);
		if (us_rush == 0 || us_rush == 1) rush_commuter_express++;
		int const us_night = Diurnal_Urban_Style_Roll(2 * 60, r);
		if (us_night == 2 || us_night == 4) night_freight_maint++;
	}
	Check(rush_commuter_express >= 7 && night_freight_maint >= 6,
		"diurnal fleet mix favors commuter/express at rush hour and freight/maintenance at night");

	// 6. Tick-0 double-horn prevention & Issue_Consist_Move waypoint lookahead guard.
	int already_sounded = 1;
	Check(Evaluate_Yield_Escalation(0, already_sounded, false) == YieldAction::PoliteHold && already_sounded == 1,
		"Evaluate_Yield_Escalation suppresses duplicate tick-0 horn when horn_count == 1");
	Check(Evaluate_Yield_Escalation(75, already_sounded, false) == YieldAction::PoliteHoldHorn && already_sounded == 2,
		"Evaluate_Yield_Escalation still sounds 2nd polite horn at tick 75");

	CorridorDef short_runway;
	short_runway.Kind = CorridorKind::Mainline;
	for (int x = 0; x < 40; ++x) short_runway.Nodes.push_back({ x, 10 });
	short_runway.EntryInnerIdx = 3;
	short_runway.ExitInnerIdx = 36;
	int const advanced_t = Ensure_Consist_Move_Target(short_runway, 18, 20, true, 4);
	Check(advanced_t > 20, "Ensure_Consist_Move_Target advances waypoint when runway <= car_count");

	// 7. Complete CRC audit: newly covered synced fields mutate CRC.
	DirectorState crc_s;
	crc_s.Active = true;
	CorridorRuntime crc_cr;
	crc_cr.Def.Nodes = { { 0, 5 }, { 1, 5 }, { 2, 5 } };
	crc_cr.Def.NodeLayers = { RailNetwork::Layer::Ground, RailNetwork::Layer::Ground, RailNetwork::Layer::Ground };
	crc_cr.Def.XCrossings = { 1 };
	crc_s.Corridors.push_back(crc_cr);
	ActiveTrainState crc_tr;
	crc_tr.Phase = TrainPhase::Cruising;
	crc_tr.LastWarnedCrossingIdx = -1;
	crc_tr.BrakeHornTimer = 0;
	crc_s.Trains.push_back(crc_tr);
	unsigned int const base_crc = Compute_State_CRC(crc_s);
	crc_s.Corridors[0].Def.NodeLayers[1] = RailNetwork::Layer::Max;
	Check(Compute_State_CRC(crc_s) != base_crc, "Compute_State_CRC covers CorridorDef::NodeLayers");
	crc_s.Corridors[0].Def.NodeLayers[1] = RailNetwork::Layer::Ground;
	crc_s.Corridors[0].Def.XCrossings.push_back(2);
	Check(Compute_State_CRC(crc_s) != base_crc, "Compute_State_CRC covers CorridorDef::XCrossings");
	crc_s.Corridors[0].Def.XCrossings.pop_back();
	crc_s.Trains[0].BrakeHornTimer = 15;
	Check(Compute_State_CRC(crc_s) != base_crc, "Compute_State_CRC covers ActiveTrainState::BrakeHornTimer");
}

} // namespace


int main(void)
{
	Test_Corridor_Discovery_Mainline_Tunnel_Bridge_Crossing();
	Test_Corridor_Discovery_Closed_Loop_And_Waypoints();
	Test_Symmetric_Pair_Detection();
	Test_Consist_Planning_And_Portal_Feeding();
	Test_Collision_Policies_And_INI_Layering();
	Test_Bridge_Recovery_Orphans_And_Crate_Quota();
	Test_Serialize_RoundTrip_CRC_And_SaveStamp();
	Test_Tokyo_Train_Type_Selection();
	Test_3D_Graph_Crossings_Switches_And_N04_N05();
	Test_ABS_Dwell_YieldTicks_S1_And_UrbanDirector_Save();
	Test_Curved_Corridors_Feed_Clamp_And_Exit_Boundary();
	Test_Engine_Integration_Contracts();
	Test_Wave3B_Contracts_ABS_Layers_Braking_Chime_And_Diurnal();

	std::printf("\nRailTrafficTest: %d assertions, %d failed\n", Assertions, Failures);
	return(Failures == 0 ? 0 : 1);
}
