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
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::TrainCar, ConsistStyle::Passenger), "JPEMU2") == 0, "Tokyo passenger coach is JPEMU2");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::Locomotive, ConsistStyle::MixedSupply), "JPEXP1") == 0, "Tokyo express loco is JPEXP1");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::TrainCar, ConsistStyle::MixedSupply), "JPEXP2") == 0, "Tokyo express coach is JPEXP2");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::Locomotive, ConsistStyle::Freight), "JPLOC1") == 0, "Tokyo freight loco is JPLOC1");
	Check(std::strcmp(Tokyo_Train_Type_Name(CarKind::CargoCar, ConsistStyle::Freight), "JPFRTC") == 0, "Tokyo freight car is JPFRTC");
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

	std::printf("\nRailTrafficTest: %d assertions, %d failed\n", Assertions, Failures);
	return(Failures == 0 ? 0 : 1);
}
