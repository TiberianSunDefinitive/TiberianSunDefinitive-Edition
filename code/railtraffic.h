/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "railnetwork.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <vector>

class CCINIClass;
class Cell;
class Coord;
class SaveStreamClass;
class TechnoClass;
class UnitClass;


/*
 * Live ambient railway traffic on Definitive skirmish and multiplayer maps.
 *
 * Discovers continuous border-to-border mainlines and closed loops directly from map
 * tiles, overlays, rail bridges, and rail tunnels, then dispatches Neutral-owned train
 * consists on a dedicated deterministic RNG stream. Pure-logic graph, schedule, policy,
 * recovery, and state-hash helpers live here so unit tests verify them without game globals.
 *
 * Stage 2B extends this with shared 3D (Cell, Layer) edge-masked track graphs (railnetwork.h),
 * local 3-aspect ABS block signaling, atomic X-crossing diamond reservations, covered depot
 * stabling, station dwell & UrbanDirector transit arrivals, YieldTicks anti-grief escalation,
 * Rule S1 cloak blindness, and physical-event CorridorServiceState recovery.
 */
namespace RailTraffic {

constexpr int TICKS_PER_SEC = 15;
constexpr int EDGE_EXTEND = 3;
constexpr int FIRST_ARRIVAL_MIN_TICKS = 35 * TICKS_PER_SEC;			// 525 ticks (35s)
constexpr int FIRST_ARRIVAL_MAX_TICKS = 55 * TICKS_PER_SEC;			// 825 ticks (55s)
constexpr int DISPATCH_INTERVAL_MIN_TICKS = 90 * TICKS_PER_SEC;		// 1350 ticks (90s)
constexpr int DISPATCH_INTERVAL_MAX_TICKS = 150 * TICKS_PER_SEC;	// 2250 ticks (150s)
constexpr int LOOP_START_DELAY_TICKS = 8 * TICKS_PER_SEC;			// 120 ticks (8s)
constexpr int LOOP_RESPAWN_COOLDOWN_TICKS = 45 * TICKS_PER_SEC;		// 675 ticks (45s)
constexpr int DUAL_LOOP_MIN_LEN = 100;
constexpr int PORTAL_EXIT_APPROACH_CELLS = 4;
constexpr int LOOP_WAYPOINT_ADVANCE_CELLS = 5;						// Ahead of SlowdownDistance = 700 leptons
constexpr int MAINLINE_WAYPOINT_STRIDE = 20;
constexpr int MAINLINE_WAYPOINT_ADVANCE_CELLS = 6;
constexpr int CROSSING_WARN_CELLS = 12;
constexpr int CROSSING_TAIL_CELLS = 2;
constexpr int NUDGE_AHEAD_MIN_CELLS = 1;
constexpr int NUDGE_AHEAD_MAX_CELLS = 8;
constexpr int BRAKE_LOOKAHEAD_CELLS = 3;
constexpr int BRAKE_HORN_INTERVAL_TICKS = 3 * TICKS_PER_SEC;		// 45 ticks (3s)
constexpr int BRIDGE_HALT_LOOKAHEAD_CELLS = 10;
constexpr int STRANDED_GRACE_TICKS = 60 * TICKS_PER_SEC;			// 900 ticks (60s)
constexpr int CROSSING_WRECK_CLEAR_TICKS = 20 * TICKS_PER_SEC;		// 300 ticks (20s blocking grade crossing)
constexpr int BRIDGE_CHECK_INTERVAL_TICKS = TICKS_PER_SEC;			// 15 ticks (1s)
constexpr int CRATE_CAP_SMALL = 4;									// <= 2 active players
constexpr int CRATE_CAP_LARGE = 6;									// 3+ active players
constexpr int MIN_MAINLINE_LEN = 8;
constexpr int MIN_LOOP_LEN = 12;
constexpr unsigned int RNG_SEED_SALT = 0x52414954u;					// "RAIT"

// 3-aspect local ABS block signaling constants (D5 / Rule S4: <= 8..10 cells per block).
constexpr int ABS_BLOCK_LEN_CELLS = 8;
constexpr int ABS_ASPECT_GREEN = 0;
constexpr int ABS_ASPECT_AMBER = 1;
constexpr int ABS_ASPECT_RED = 2;
constexpr int DIAMOND_APPROACH_CELLS = 3;

// Station dwell & covered depot stabling constants.
constexpr int STATION_DWELL_MIN_TICKS = 45;							// 3.0 s
constexpr int STATION_DWELL_MAX_TICKS = 60;							// 4.0 s
constexpr int STATION_DEPARTURE_CHIME_TICKS = 20;					// Hassha departure melody ~1.3s before pull-away
constexpr int BRAKE_CURVE_CELLS = 4;								// Smooth 4-cell approach braking taper
constexpr int DEPOT_STABLE_TURNAROUND_MIN_TICKS = 25 * TICKS_PER_SEC;
constexpr int DEPOT_STABLE_TURNAROUND_MAX_TICKS = 45 * TICKS_PER_SEC;
constexpr int MAX_STABLED_PER_CORRIDOR = 2;

// YieldTicks anti-grief escalation constants (G-01).
constexpr int YIELD_POLITE_TICKS = 150;								// 0..150t (10s): polite yield, max 2 horns
constexpr int YIELD_MAX_POLITE_HORNS = 2;
constexpr int YIELD_NUDGE_END_TICKS = 300;							// 150..300t (10..20s): gentle Incoming/Scatter nudge
constexpr int YIELD_BUMPER_START_TICKS = 450;						// >=450t (30s): unseen retire OR Slow Bumper Push
constexpr int YIELD_BUMPER_DAMAGE = 15;								// 15 dmg / 15 ticks (never 1-shots MCV)
constexpr int YIELD_BUMPER_INTERVAL_TICKS = 15;
constexpr int YIELD_AUTO_RETIRE_TICKS = 900;						// 60s hard auto-retire so crossings never lock forever

// Physical-event corridor disruption recovery hold (15s before Doctor Yellow inspection).
constexpr int DISRUPTION_HOLD_TICKS = 15 * TICKS_PER_SEC;			// 225 ticks

// Heading indices matching FacingType: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW.
constexpr int HEADING_COUNT = 8;
constexpr int DX[HEADING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
constexpr int DY[HEADING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };
constexpr int PATH_STEP_TUNNEL = 8;									// Matches FACING_COUNT (TUNNEL) in engine

enum class CollisionPolicy : std::uint8_t {
	Crush = 0,
	BrakeForHeavy = 1
};

enum class CollisionAction : std::uint8_t {
	None = 0,
	NudgeClear = 1,
	CrushImpact = 2,
	BrakeYield = 3
};

enum class YieldAction : std::uint8_t {
	PoliteHold = 0,
	PoliteHoldHorn = 1,
	ScatterNudge = 2,
	BumperPush = 3,
	RetireClean = 4
};

enum class EventKind : std::uint8_t {
	Horn = 0,
	CrossingBell = 1,
	Brake = 2,
	StationChime = 3
};

enum class CorridorKind : std::uint8_t {
	Mainline = 0,
	ClosedLoop = 1
};

enum class CorridorServiceState : std::uint8_t {
	Normal = 0,
	HoldDisrupted = 1,
	BridgeOut = 2,
	InspectPending = 3
};

enum class CarKind : std::uint8_t {
	Locomotive = 0,
	TrainCar = 1,
	CargoCar = 2,
	ExpressLoco = 3,
	CommuterLoco = 4,
	CommuterCoach = 5,
	DoubleDeckCoach = 6,
	ContainerCar = 7,
	TankerCar = 8,
	EscortCar = 9,
	MaintCar = 10
};

enum class ConsistStyle : std::uint8_t {
	Freight = 0,
	Passenger = 1,
	MixedSupply = 2,
	TokyoExpress = 3,
	TokyoCommuter = 4,
	TokyoFreight = 5,
	TokyoEscort = 6,
	TokyoMaint = 7
};

enum class TrainPhase : std::uint8_t {
	Inactive = 0,
	Feeding = 1,
	Cruising = 2,
	Exiting = 3,
	Orphaned = 4,
	Dwelling = 5
};

constexpr std::uint8_t CELL_RAIL = 1u << 0;
constexpr std::uint8_t CELL_BRIDGE_DECK = 1u << 1;
constexpr std::uint8_t CELL_PLAYABLE = 1u << 2;
constexpr std::uint8_t CELL_ROAD_ADJ = 1u << 3;
constexpr std::uint8_t CELL_STRAIGHT = 1u << 4;
constexpr std::uint8_t CELL_X_CROSSING = RailNetwork::NODE_X_CROSSING;
constexpr std::uint8_t CELL_Y_SWITCH = RailNetwork::NODE_Y_SWITCH;
constexpr std::uint8_t CELL_BUFFER_STOP = RailNetwork::NODE_BUFFER_STOP;
static_assert(CELL_RAIL == RailNetwork::NODE_RAIL && CELL_BRIDGE_DECK == RailNetwork::NODE_BRIDGE_DECK
	&& CELL_PLAYABLE == RailNetwork::NODE_PLAYABLE && CELL_ROAD_ADJ == RailNetwork::NODE_ROAD_ADJ
	&& CELL_STRAIGHT == RailNetwork::NODE_STRAIGHT);


struct Point {
	int X = 0;
	int Y = 0;

	constexpr bool operator==(Point const & other) const = default;
	constexpr bool operator!=(Point const & other) const = default;
};


struct TunnelJump {
	Point Enter;
	Point Exit;
};


struct TrackGraph {
	int Width = 0;
	int Height = 0;
	std::vector<std::uint8_t> Flags;
	std::vector<std::uint8_t> AllowedDirs;
	std::vector<TunnelJump> Tunnels;

	void Resize(int width, int height)
	{
		Width = width;
		Height = height;
		std::size_t const total = static_cast<std::size_t>(width > 0 ? width : 0) * static_cast<std::size_t>(height > 0 ? height : 0);
		Flags.assign(total, 0u);
		AllowedDirs.assign(total, 0xFFu);
		Tunnels.clear();
	}

	bool In_Bounds(int x, int y) const
	{
		return(x >= 0 && y >= 0 && x < Width && y < Height);
	}

	std::size_t Index(int x, int y) const
	{
		return(static_cast<std::size_t>(y) * static_cast<std::size_t>(Width) + static_cast<std::size_t>(x));
	}

	bool Is_Rail(int x, int y) const
	{
		if (!In_Bounds(x, y)) return(false);
		std::uint8_t const f = Flags[Index(x, y)];
		return((f & (CELL_RAIL | CELL_BRIDGE_DECK)) != 0u);
	}

	void Set_Cell(int x, int y, std::uint8_t flags, std::uint8_t allowed_dirs = 0xFFu)
	{
		if (!In_Bounds(x, y)) return;
		std::size_t const idx = Index(x, y);
		Flags[idx] |= flags;
		if (allowed_dirs != 0xFFu) {
			if (AllowedDirs[idx] == 0xFFu) {
				AllowedDirs[idx] = allowed_dirs;
			} else {
				AllowedDirs[idx] |= allowed_dirs;
			}
		}
	}
};


struct StationStop {
	int NodeIdx = -1;
	Point StationCell = { 0, 0 };
	bool IsTerminal = false;		// TKTERM*
	bool IsElevated = false;		// TKSTNH* / elevated TKTERM*
};


struct DepotNode {
	int NodeIdx = -1;
	Point DepotCell = { 0, 0 };
	int BuildingID = -1;
};


struct CorridorDef {
	CorridorKind Kind = CorridorKind::Mainline;
	RailNetwork::Gauge Gauge = RailNetwork::Gauge::TwinRail;
	std::vector<Point> Nodes;
	std::vector<RailNetwork::Layer> NodeLayers;
	std::vector<int> Crossings;
	std::vector<int> BridgeIndices;
	std::vector<int> XCrossings;
	std::vector<StationStop> Stations;			// Derived cache rebuilt in Init() / Post_Load()
	std::vector<DepotNode> Depots;				// Derived cache rebuilt in Init() / Post_Load()
	std::array<int, 4> LoopWaypoints = { 0, 0, 0, 0 };
	int EntryInnerIdx = 0;
	int ExitInnerIdx = 0;
	int SyncGroup = -1;
	int SyncMaster = -1;
	bool SyncReverse = false;
};


struct ConsistPlan {
	ConsistStyle Style = ConsistStyle::Freight;
	std::vector<CarKind> Cars;
};


struct ObstacleProbe {
	bool HasOccupier = false;
	bool IsOwnCar = false;
	bool IsCrushable = false;
	bool IsGroundCover = false;
	bool IsSpared = false;
	int DistanceCells = 0;
	bool IsCloakedOrStealthed = false;			// Rule S1 (L-4): absolute stealth blindness
};


struct ActiveTrainState {
	TrainPhase Phase = TrainPhase::Inactive;
	int CorridorIdx = -1;
	bool Forward = true;
	int LocoID = -1;
	ConsistStyle Style = ConsistStyle::Freight;
	std::vector<int> CarIDs;
	std::vector<CarKind> PlannedCars;
	int NextFeedIdx = 0;
	int LocoNodeIdx = 0;
	int TargetNodeIdx = 0;
	int LoopWaypointSlot = 0;
	int LastWarnedCrossingIdx = -1;
	bool IsYielding = false;
	int BrakeHornTimer = 0;
	bool HaltedForBridge = false;
	bool HaltedForSignal = false;
	bool UnderAttackSkipStop = false;
	bool IsInspectionRun = false;
	int OrphanTimer = 0;
	int StuckTicks = 0;
	int YieldTicks = 0;
	int YieldHornCount = 0;
	int DwellTicks = 0;
	int LastStationNodeIdx = -1;
	Point LastLocoCell = { -1, -1 };
};


struct StabledTrain {
	int CorridorIdx = -1;
	int DepotNodeIdx = -1;
	bool Forward = true;
	ConsistStyle Style = ConsistStyle::TokyoCommuter;
	std::vector<CarKind> PlannedCars;
	int ReadyTick = 0;
};


struct CorridorRuntime {
	CorridorDef Def;
	bool Suspended = false;
	bool NextForward = true;
	int NextDispatchTick = 0;
	bool LoopInitialized = false;
	CorridorServiceState ServiceState = CorridorServiceState::Normal;
	int DisruptionTicks = 0;
	int InspectTrainLocoID = -1;
};


struct OrphanGroup {
	int CorridorIdx = -1;
	int RemainingTicks = 0;
	std::vector<int> CarIDs;
};


struct DiamondClaim {
	Point Cell = { 0, 0 };
	int OwnerCorridor = -1;
	int OwnerLocoID = -1;
};


struct DirectorState {
	bool Active = false;
	CollisionPolicy Policy = CollisionPolicy::Crush;
	int TickCount = 0;
	int CratesDropped = 0;
	int CrateCap = CRATE_CAP_SMALL;
	std::vector<CorridorRuntime> Corridors;
	std::vector<ActiveTrainState> Trains;
	std::vector<OrphanGroup> Orphans;
	std::vector<StabledTrain> Stabled;
};


constexpr int Wrap_Heading(int h)
{
	return(((h % HEADING_COUNT) + HEADING_COUNT) % HEADING_COUNT);
}


constexpr int Opposite_Heading(int h)
{
	return(Wrap_Heading(h + 4));
}


constexpr int Chebyshev(Point a, Point b)
{
	int const dx = a.X >= b.X ? a.X - b.X : b.X - a.X;
	int const dy = a.Y >= b.Y ? a.Y - b.Y : b.Y - a.Y;
	return(dx > dy ? dx : dy);
}


constexpr int Heading_Between(Point from, Point to)
{
	int const dx = to.X > from.X ? 1 : (to.X < from.X ? -1 : 0);
	int const dy = to.Y > from.Y ? 1 : (to.Y < from.Y ? -1 : 0);
	for (int h = 0; h < HEADING_COUNT; h++) {
		if (DX[h] == dx && DY[h] == dy) {
			return(h);
		}
	}
	return(0);
}


constexpr int Heading_To_Dir256(int heading)
{
	return(Wrap_Heading(heading) * 32);
}


constexpr CollisionPolicy Resolve_Collision_Policy(bool rules_brake, int theater_override, int map_override)
{
	if (map_override >= 0) {
		return(map_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	if (theater_override >= 0) {
		return(theater_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	return(rules_brake ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
}


constexpr CollisionPolicy Resolve_Collision_Policy(bool rules_brake, int theater_override, int map_override, bool is_tokyo_default)
{
	if (map_override >= 0) {
		return(map_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	if (theater_override >= 0) {
		return(theater_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	if (is_tokyo_default) {
		return(CollisionPolicy::BrakeForHeavy);
	}
	return(rules_brake ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
}


constexpr int Compute_Crate_Cap(int active_player_count)
{
	return(active_player_count <= 2 ? CRATE_CAP_SMALL : CRATE_CAP_LARGE);
}


inline bool Try_Consume_Crate_Quota(bool is_rail_traffic_car, bool goodies_enabled, int & crates_dropped, int crate_cap)
{
	if (!is_rail_traffic_car || !goodies_enabled || crates_dropped >= crate_cap) {
		return(false);
	}
	crates_dropped++;
	return(true);
}


constexpr int Loop_Train_Count(int loop_len)
{
	return(loop_len >= DUAL_LOOP_MIN_LEN ? 2 : 1);
}


/// Scale dispatch interval by [RailTraffic] Density= percent (-1 or 100 = default unchanged).
constexpr int Scale_Dispatch_Interval(int base_ticks, int density_percent)
{
	if (density_percent < 0 || density_percent == 100) {
		return(base_ticks);
	}
	if (density_percent <= 0) {
		return(base_ticks * 100);
	}
	int const clamped = std::clamp(density_percent, 10, 200);
	int const scaled = (base_ticks * 100) / clamped;
	return(std::max(15 * TICKS_PER_SEC, scaled));
}


/// Pure-integer diurnal headway percent from IonStormClass::Sim_Hour_Minutes() (0..1439).
/// Rush hours (07:00..09:59, 16:30..19:59) tighten headway (75%); night (22:00..04:59) widens (135%);
/// clockless default noon (720) returns 100 (unchanged).
constexpr int Diurnal_Headway_Percent(int hour_minutes)
{
	int const m = std::clamp(hour_minutes, 0, 1439);
	if ((m >= 7 * 60 && m < 10 * 60) || (m >= 16 * 60 + 30 && m < 20 * 60)) {
		return(75);
	}
	if (m < 5 * 60 || m >= 22 * 60) {
		return(135);
	}
	return(100);
}


constexpr int Scale_Dispatch_Interval_Diurnal(int base_ticks, int density_percent, int hour_minutes)
{
	int const after_density = Scale_Dispatch_Interval(base_ticks, density_percent);
	int const pct = Diurnal_Headway_Percent(hour_minutes);
	if (pct == 100) {
		return(after_density);
	}
	return(std::max(15 * TICKS_PER_SEC, (after_density * pct) / 100));
}


/// Diurnal fleet-mix selector for Tokyo urban monorail consists (0=Express, 1=Commuter, 2=Freight, 3=Escort, 4=Maint).
constexpr int Diurnal_Urban_Style_Roll(int hour_minutes, int roll_0_to_9)
{
	int const r = ((roll_0_to_9 % 10) + 10) % 10;
	int const m = std::clamp(hour_minutes, 0, 1439);
	if ((m >= 7 * 60 && m < 10 * 60) || (m >= 16 * 60 + 30 && m < 20 * 60)) {
		if (r < 5) return(1);		// 50% Commuter
		if (r < 8) return(0);		// 30% Shinkansen Express
		if (r < 9) return(2);		// 10% Freight
		return(3);					// 10% Escort
	}
	if (m < 5 * 60 || m >= 22 * 60) {
		if (r < 4) return(2);		// 40% Night Freight
		if (r < 7) return(4);		// 30% Doctor Yellow Maintenance
		if (r < 8) return(3);		// 10% Escort
		return(1);					// 20% Late Commuter
	}
	return(r % 5);
}


/// Diurnal fleet-mix selector for Tokyo JR twin-rail consists (0=Freight, 1=Passenger, 2=MixedSupply).
constexpr int Diurnal_TwinRail_Style_Roll(int hour_minutes, int roll_0_to_9)
{
	int const r = ((roll_0_to_9 % 10) + 10) % 10;
	int const m = std::clamp(hour_minutes, 0, 1439);
	if ((m >= 7 * 60 && m < 10 * 60) || (m >= 16 * 60 + 30 && m < 20 * 60)) {
		if (r < 6) return(1);		// 60% Commuter Passenger
		if (r < 9) return(2);		// 30% Express / MixedSupply
		return(0);					// 10% Freight
	}
	if (m < 5 * 60 || m >= 22 * 60) {
		if (r < 7) return(0);		// 70% Night Freight
		if (r < 9) return(2);		// 20% Night Mixed/Mail Express
		return(1);					// 10% Late Local
	}
	return(r % 3);
}


/// Smooth 4-cell approach braking curve cap in [0.42 .. 1.0] for stations, Red ABS/diamonds, and broken bridges.
constexpr double Approach_Brake_Speed_Cap(int dist_cells)
{
	if (dist_cells <= 0 || dist_cells > BRAKE_CURVE_CELLS) {
		return(1.0);
	}
	double const cap = 0.25 + 0.17 * static_cast<double>(dist_cells);
	return(cap < 1.0 ? cap : 1.0);
}


/// Authentic Japanese hassha melody departure chime fires 20 ticks before dwell completion.
constexpr bool Should_Emit_Departure_Chime(int dwell_ticks)
{
	return(dwell_ticks == STATION_DEPARTURE_CHIME_TICKS);
}


/// Policy helper for RailTraffic::Should_Avoid_Crush_Damage (prevents 10,000 C4 instant kill on
/// heavy vehicles, MCVs, harvesters, or cloaked/stealthed units under BrakeForHeavy without revealing cloak).
constexpr bool Should_Avoid_Crush_Damage_Policy(
	bool active,
	CollisionPolicy policy,
	bool is_cloaked_or_stealthed,
	bool is_non_crushable_vehicle,
	bool is_mcv_or_harvester)
{
	if (!active || policy != CollisionPolicy::BrakeForHeavy) {
		return(false);
	}
	return(is_cloaked_or_stealthed || is_non_crushable_vehicle || is_mcv_or_harvester);
}


/// Returns true iff `unit_id` is the rearmost car of any active or orphaned RailTraffic consist.
inline bool Is_Consist_Tail_Car_In_State(DirectorState const & state, int unit_id)
{
	if (!state.Active || unit_id < 0) {
		return(false);
	}
	for (ActiveTrainState const & t : state.Trains) {
		if (t.Phase != TrainPhase::Inactive && !t.CarIDs.empty() && t.CarIDs.back() == unit_id) {
			return(true);
		}
	}
	for (OrphanGroup const & og : state.Orphans) {
		if (!og.CarIDs.empty() && og.CarIDs.back() == unit_id) {
			return(true);
		}
	}
	return(false);
}


inline ConsistPlan Plan_Consist(int style_roll, int count_roll)
{
	ConsistPlan plan;
	int const style_idx = ((style_roll % 3) + 3) % 3;
	int const cnt_idx = ((count_roll % 6) + 6) % 6;
	plan.Cars.push_back(CarKind::Locomotive);

	if (style_idx == 0) {
		plan.Style = ConsistStyle::Freight;
		int const cargos = 2 + (cnt_idx % 3);		// 2..4 CARGOCAR
		for (int i = 0; i < cargos; i++) {
			plan.Cars.push_back(CarKind::CargoCar);
		}
	} else if (style_idx == 1) {
		plan.Style = ConsistStyle::Passenger;
		int const coaches = 2 + (cnt_idx % 2);		// 2..3 TRAINCAR
		for (int i = 0; i < coaches; i++) {
			plan.Cars.push_back(CarKind::TrainCar);
		}
	} else {
		plan.Style = ConsistStyle::MixedSupply;
		plan.Cars.push_back(CarKind::TrainCar);
		plan.Cars.push_back(CarKind::CargoCar);
		plan.Cars.push_back(CarKind::CargoCar);
	}
	return(plan);
}


inline ConsistPlan Plan_Consist(int style_roll, int count_roll, bool tokyo_jr)
{
	if (!tokyo_jr) {
		return(Plan_Consist(style_roll, count_roll));
	}
	ConsistPlan plan;
	int const style_idx = ((style_roll % 3) + 3) % 3;
	int const cnt_idx = ((count_roll % 6) + 6) % 6;

	if (style_idx == 0) {
		plan.Style = ConsistStyle::Freight;
		plan.Cars.push_back(CarKind::Locomotive);
		int const cargos = 2 + (cnt_idx % 3);		// 2..4 CARGOCAR
		for (int i = 0; i < cargos; i++) {
			plan.Cars.push_back(((i + cnt_idx) & 1) != 0 ? CarKind::TankerCar : CarKind::CargoCar);
		}
	} else if (style_idx == 1) {
		plan.Style = ConsistStyle::Passenger;
		plan.Cars.push_back((cnt_idx % 3) == 0 ? CarKind::CommuterLoco : CarKind::Locomotive);
		int const coaches = 2 + (cnt_idx % 2);		// 2..3 TRAINCAR
		for (int i = 0; i < coaches; i++) {
			plan.Cars.push_back(CarKind::TrainCar);
		}
	} else {
		plan.Style = ConsistStyle::MixedSupply;
		plan.Cars.push_back(CarKind::Locomotive);
		plan.Cars.push_back(CarKind::TrainCar);
		plan.Cars.push_back(CarKind::CargoCar);
		plan.Cars.push_back((cnt_idx & 1) != 0 ? CarKind::TankerCar : CarKind::CargoCar);
	}
	return(plan);
}


inline ConsistStyle Infer_Consist_Style(std::vector<CarKind> const & cars)
{
	bool has_express = false;
	bool has_commuter_loco = false;
	bool has_commuter_coach = false;
	bool has_container = false;
	bool has_tanker = false;
	bool has_escort = false;
	bool has_maint = false;
	bool has_coach = false;
	bool has_cargo = false;
	for (CarKind k : cars) {
		switch (k) {
			case CarKind::ExpressLoco:     has_express = true; break;
			case CarKind::CommuterLoco:    has_commuter_loco = true; break;
			case CarKind::CommuterCoach:
			case CarKind::DoubleDeckCoach: has_commuter_coach = true; break;
			case CarKind::ContainerCar:    has_container = true; break;
			case CarKind::TankerCar:       has_tanker = true; break;
			case CarKind::EscortCar:       has_escort = true; break;
			case CarKind::MaintCar:        has_maint = true; break;
			case CarKind::TrainCar:        has_coach = true; break;
			case CarKind::CargoCar:        has_cargo = true; break;
			default: break;
		}
	}
	if (has_escort && has_express) return(ConsistStyle::TokyoEscort);
	if (has_express) return(ConsistStyle::TokyoExpress);
	if (has_maint && (has_container || has_tanker || has_escort)) {
		return(has_tanker || has_escort ? ConsistStyle::TokyoFreight : ConsistStyle::TokyoMaint);
	}
	if (has_commuter_loco && (has_container || has_tanker || has_escort)) return(ConsistStyle::TokyoFreight);
	if (has_commuter_coach) return(ConsistStyle::TokyoCommuter);
	if (has_container) return(ConsistStyle::TokyoFreight);
	if (has_coach && (has_cargo || has_tanker)) return(ConsistStyle::MixedSupply);
	if (has_coach) return(ConsistStyle::Passenger);
	return(ConsistStyle::Freight);
}


/// Returns gauge-pure Tokyo JR twin-rail unit name (JP*) for conventional styles,
/// or monorail unit name (TK*) for Tokyo monorail styles (R-06).
constexpr char const * Tokyo_Train_Type_Name(CarKind kind, ConsistStyle style)
{
	switch (style) {
		case ConsistStyle::TokyoExpress:
		case ConsistStyle::TokyoCommuter:
		case ConsistStyle::TokyoFreight:
		case ConsistStyle::TokyoEscort:
		case ConsistStyle::TokyoMaint:
			switch (kind) {
				case CarKind::ExpressLoco:     return("TKSHNK");
				case CarKind::CommuterLoco:    return("TKCOMM");
				case CarKind::CommuterCoach:   return("TKPASS");
				case CarKind::DoubleDeckCoach: return("TKDOUB");
				case CarKind::ContainerCar:    return("TKCONT");
				case CarKind::TankerCar:       return("TKTANK");
				case CarKind::EscortCar:       return("TKARMD");
				case CarKind::MaintCar:        return("TKMAINT");
				case CarKind::CargoCar:        return("TKCONT");
				case CarKind::TrainCar:        return("TKPASS");
				case CarKind::Locomotive:      return("TKCOMM");
			}
			return("TKPASS");

		case ConsistStyle::Passenger:
			if (kind == CarKind::Locomotive) return("JPEMU1");
			if (kind == CarKind::CommuterLoco || kind == CarKind::MaintCar) return("JPLOC1");
			if (kind == CarKind::TrainCar) return("JPEMU2");
			if (kind == CarKind::TankerCar) return("JPFRTT");
			return("JPFRTC");

		case ConsistStyle::MixedSupply:
			if (kind == CarKind::Locomotive) return("JPEXP1");
			if (kind == CarKind::TrainCar) return("JPEXP2");
			if (kind == CarKind::TankerCar) return("JPFRTT");
			if (kind == CarKind::CommuterLoco || kind == CarKind::MaintCar) return("JPLOC1");
			return("JPFRTC");

		case ConsistStyle::Freight:
		default:
			if (kind == CarKind::Locomotive) return("JPFRTL");
			if (kind == CarKind::TankerCar) return("JPFRTT");
			if (kind == CarKind::CargoCar || kind == CarKind::ContainerCar) return("JPFRTC");
			if (kind == CarKind::CommuterLoco || kind == CarKind::MaintCar) return("JPLOC1");
			if (kind == CarKind::TrainCar) return("JPEMU2");
			return("JPFRTL");
	}
}


/// Plans a strictly gauge-pure Tokyo elevated monorail / Shinkansen consist (TK* only, R-06).
inline ConsistPlan Plan_Urban_Consist(int style_roll, int count_roll)
{
	ConsistPlan plan;
	int const style_idx = ((style_roll % 5) + 5) % 5;
	int const cnt_idx = ((count_roll % 4) + 4) % 4;
	switch (style_idx) {
		case 0: // Shinkansen Express
			plan.Style = ConsistStyle::TokyoExpress;
			plan.Cars = { CarKind::ExpressLoco, CarKind::CommuterCoach, CarKind::DoubleDeckCoach, CarKind::CommuterCoach };
			break;
		case 1: // Yurikamome Commuter
			plan.Style = ConsistStyle::TokyoCommuter;
			plan.Cars.push_back(CarKind::CommuterLoco);
			for (int i = 0; i < 2 + (cnt_idx % 2); i++) {
				plan.Cars.push_back(CarKind::CommuterCoach);
			}
			break;
		case 2: // Monorail Intermodal Freight (R-06: TKCOMM/TKMAINT + TKCONT/TKTANK + TKARMD, zero JPLOC1)
			plan.Style = ConsistStyle::TokyoFreight;
			plan.Cars = {
				((cnt_idx & 2) == 0 ? CarKind::CommuterLoco : CarKind::MaintCar),
				CarKind::ContainerCar,
				CarKind::TankerCar
			};
			if ((cnt_idx & 1) != 0) {
				plan.Cars.push_back(CarKind::EscortCar);
			}
			break;
		case 3: // GDI Armored Escort Convoy
			plan.Style = ConsistStyle::TokyoEscort;
			plan.Cars = { CarKind::ExpressLoco, CarKind::EscortCar, CarKind::ContainerCar, CarKind::EscortCar };
			break;
		default: // Doctor-Yellow Track Inspection & Maintenance
			plan.Style = ConsistStyle::TokyoMaint;
			plan.Cars = { CarKind::MaintCar, CarKind::ContainerCar };
			break;
	}
	return(plan);
}


/// Plans a gauge-pure post-disruption / post-storm inspection run (Doctor Yellow on monorail, JR railcar on twin-rail).
inline ConsistPlan Plan_Inspection_Consist(bool is_tokyo, RailNetwork::Gauge gauge)
{
	ConsistPlan plan;
	if (is_tokyo && gauge == RailNetwork::Gauge::Monorail) {
		plan.Style = ConsistStyle::TokyoMaint;
		plan.Cars = { CarKind::MaintCar, CarKind::ContainerCar };
	} else if (is_tokyo) {
		plan.Style = ConsistStyle::Freight;
		plan.Cars = { CarKind::MaintCar, CarKind::CargoCar };
	} else {
		plan.Style = ConsistStyle::Freight;
		plan.Cars = { CarKind::Locomotive, CarKind::CargoCar };
	}
	return(plan);
}


constexpr bool Should_Dwell_At_Station(ConsistStyle style, CarKind lead_kind, bool is_terminal)
{
	// Commuter consists (JPEMU, JPLOC1, TKCOMM) dwell at all matching stations + terminals.
	if (style == ConsistStyle::Passenger || style == ConsistStyle::TokyoCommuter || lead_kind == CarKind::CommuterLoco) {
		return(true);
	}
	// Express consists (TKSHNK, JPEXP) dwell ONLY at TKTERM terminals.
	if (style == ConsistStyle::TokyoExpress || style == ConsistStyle::MixedSupply || lead_kind == CarKind::ExpressLoco) {
		return(is_terminal);
	}
	// Freight, escort, and maintenance consists pass through without dwelling.
	return(false);
}


constexpr bool Can_Feed_Next_Car(Point portal, Point prev_car_cell, bool portal_occupied, int fed_count, int total_cars)
{
	return(fed_count > 0 && fed_count < total_cars && !portal_occupied && Chebyshev(portal, prev_car_cell) >= 1);
}


constexpr int Corridor_Forward_Distance(int from_idx, int to_idx, int len, bool is_loop, bool forward)
{
	if (len <= 0) {
		return(-1);
	}
	if (is_loop) {
		return(forward ? ((to_idx - from_idx + len) % len) : ((from_idx - to_idx + len) % len));
	}
	int const d = forward ? (to_idx - from_idx) : (from_idx - to_idx);
	return(d >= 0 ? d : -1);
}


constexpr int Corridor_Signed_Distance(int from_idx, int to_idx, int len, bool is_loop, bool forward)
{
	if (len <= 0) {
		return(0);
	}
	if (!is_loop) {
		return(forward ? (to_idx - from_idx) : (from_idx - to_idx));
	}
	int const fwd = forward ? ((to_idx - from_idx + len) % len) : ((from_idx - to_idx + len) % len);
	int const back = len - fwd;
	return(fwd <= back ? fwd : -back);
}


/// Returns true if stopping a consist of length `consist_len` with head at `stop_node_idx`
/// would leave any car (plus 1-cell margin) straddling a grade crossing on `def`.
inline bool Tail_Blocks_Crossing(CorridorDef const & def, int stop_node_idx, bool forward, int consist_len)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0 || def.Crossings.empty() || consist_len <= 0) {
		return(false);
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int const tail_span = std::max(1, consist_len);
	for (int ci : def.Crossings) {
		// Crossing behind or under the train: signed distance in [-tail_span .. +1].
		int const sdist = Corridor_Signed_Distance(stop_node_idx, ci, n, is_loop, forward);
		if (sdist >= -tail_span && sdist <= 1) {
			return(true);
		}
	}
	return(false);
}


/// Dynamic crossing warning window covering approach (CROSSING_WARN_CELLS) through full consist tail (T-02).
constexpr int Dynamic_Crossing_Tail_Cells(int car_count)
{
	int const dynamic_tail = (car_count > 0 ? car_count : 1) + 1;
	return(dynamic_tail > CROSSING_TAIL_CELLS ? dynamic_tail : CROSSING_TAIL_CELLS);
}


constexpr bool Is_Crossing_In_Warning_Window(int sdist, int car_count)
{
	return(sdist >= -Dynamic_Crossing_Tail_Cells(car_count) && sdist <= CROSSING_WARN_CELLS);
}


/// 3-aspect local ABS block helpers (D5 / Rule S4: <= 8..10 cells per block).
constexpr int Corridor_Block_Count(int corridor_len)
{
	return(corridor_len > 0 ? ((corridor_len + ABS_BLOCK_LEN_CELLS - 1) / ABS_BLOCK_LEN_CELLS) : 0);
}


constexpr int Node_To_Block(int node_idx)
{
	return(node_idx > 0 ? (node_idx / ABS_BLOCK_LEN_CELLS) : 0);
}


/// Computes 3-aspect local ABS signal (0=Green, 1=Amber, 2=Red).
/// - When `wayside_at_block` is true (JPRC05/05B wayside signal at `block_idx`):
///   Red if `block_idx` is occupied, Amber if immediately adjacent block is occupied, else Green.
/// - When `wayside_at_block` is false (train inside `block_idx` checking block ahead):
///   Red if `next1` is occupied, Amber if `next2` is occupied, else Green.
inline int Compute_Local_Block_Aspect(
	int block_idx,
	int num_blocks,
	bool is_loop,
	bool forward,
	std::vector<std::uint8_t> const & occupied,
	bool wayside_at_block = false)
{
	if (num_blocks <= 0 || block_idx < 0 || block_idx >= num_blocks
		|| static_cast<int>(occupied.size()) < num_blocks) {
		return(ABS_ASPECT_GREEN);
	}
	auto step_block = [&](int b, int delta) -> int {
		if (is_loop) {
			return(((b + delta) % num_blocks + num_blocks) % num_blocks);
		}
		int const nb = b + delta;
		return((nb >= 0 && nb < num_blocks) ? nb : -1);
	};
	int const dir = forward ? 1 : -1;

	if (wayside_at_block) {
		if (occupied[static_cast<std::size_t>(block_idx)] != 0u) {
			return(ABS_ASPECT_RED);
		}
		int const n_fwd = step_block(block_idx, 1);
		int const n_rev = step_block(block_idx, -1);
		if ((n_fwd >= 0 && n_fwd != block_idx && occupied[static_cast<std::size_t>(n_fwd)] != 0u)
			|| (n_rev >= 0 && n_rev != block_idx && occupied[static_cast<std::size_t>(n_rev)] != 0u)) {
			return(ABS_ASPECT_AMBER);
		}
		return(ABS_ASPECT_GREEN);
	}

	int const next1 = step_block(block_idx, dir);
	if (next1 >= 0 && next1 != block_idx && occupied[static_cast<std::size_t>(next1)] != 0u) {
		return(ABS_ASPECT_RED);
	}
	int const next2 = (next1 >= 0) ? step_block(next1, dir) : -1;
	if (next2 >= 0 && next2 != block_idx && occupied[static_cast<std::size_t>(next2)] != 0u) {
		return(ABS_ASPECT_AMBER);
	}
	return(ABS_ASPECT_GREEN);
}


enum class WaysideSignalAxis : std::uint8_t {
	Any = 0,
	AlongX = 1,			// JPRC05 (NW-SE / OVERLAY_TRAIN_04)
	AlongY = 2			// JPRC05B (NE-SW / OVERLAY_TRAIN_03)
};


inline bool Corridor_Node_Matches_Axis(CorridorDef const & def, int ni, WaysideSignalAxis axis)
{
	if (axis == WaysideSignalAxis::Any) {
		return(true);
	}
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 1 || ni < 0 || ni >= n) {
		return(true);
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int const prev_i = is_loop ? ((ni + n - 1) % n) : std::max(0, ni - 1);
	int const next_i = is_loop ? ((ni + 1) % n) : std::min(n - 1, ni + 1);
	Point const a = def.Nodes[static_cast<std::size_t>(prev_i)];
	Point const b = def.Nodes[static_cast<std::size_t>(next_i)];
	int const adx = std::abs(b.X - a.X);
	int const ady = std::abs(b.Y - a.Y);
	if (adx == ady) {
		return(true);
	}
	return(axis == WaysideSignalAxis::AlongX ? (adx > ady) : (ady > adx));
}


/// Binds a wayside ground JR signal (JPRC05 / JPRC05B) strictly to the single closest
/// Layer::Ground corridor node within Chebyshev <= 2, respecting signal facing axis so
/// overhead monorails and adjacent/perpendicular tracks never bleed into its aspect.
inline bool Find_Closest_Ground_Corridor_Node(
	std::vector<CorridorRuntime> const & corridors,
	Point q,
	WaysideSignalAxis axis,
	int & out_cor_idx,
	int & out_node_idx)
{
	out_cor_idx = -1;
	out_node_idx = -1;
	bool best_axis_match = false;
	int best_cheb = 3;
	int best_d2 = std::numeric_limits<int>::max();

	for (std::size_t ci = 0; ci < corridors.size(); ++ci) {
		CorridorDef const & def = corridors[ci].Def;
		int const n = static_cast<int>(def.Nodes.size());
		if (n <= 0) continue;
		bool const has_layers = (def.NodeLayers.size() == def.Nodes.size());
		if (!has_layers && def.Gauge == RailNetwork::Gauge::Monorail) {
			continue;
		}
		for (int ni = 0; ni < n; ++ni) {
			if (has_layers && def.NodeLayers[static_cast<std::size_t>(ni)] != RailNetwork::Layer::Ground) {
				continue;
			}
			Point const pt = def.Nodes[static_cast<std::size_t>(ni)];
			int const d = Chebyshev(q, pt);
			if (d > 2) continue;
			int const dx = q.X - pt.X;
			int const dy = q.Y - pt.Y;
			int const d2 = dx * dx + dy * dy;
			bool const axis_match = Corridor_Node_Matches_Axis(def, ni, axis);

			bool const better = (out_cor_idx < 0)
				|| (axis_match && !best_axis_match)
				|| (axis_match == best_axis_match && (d < best_cheb || (d == best_cheb && d2 < best_d2)));
			if (better) {
				best_axis_match = axis_match;
				best_cheb = d;
				best_d2 = d2;
				out_cor_idx = static_cast<int>(ci);
				out_node_idx = ni;
			}
		}
	}
	return(out_cor_idx >= 0 && out_node_idx >= 0);
}


/// Direction-aware wayside 3-aspect ABS evaluation anchored at `signal_node_idx` on its single bound ground corridor:
/// - Red if any part of a train on `cor_idx` lies in [0 .. ABS_BLOCK_LEN_CELLS] past the signal along `train.Forward`,
///   or if a static hazard (orphan wreck, broken bridge, unmanaged train) lies within <= ABS_BLOCK_LEN_CELLS.
/// - Amber if any part lies in [ABS_BLOCK_LEN_CELLS + 1 .. 2 * ABS_BLOCK_LEN_CELLS] past the signal.
/// - Green while a train is still approaching from behind (`sdist < 0`) into a clear block ahead.
inline int Compute_Wayside_Directional_Aspect(
	CorridorDef const & def,
	int signal_node_idx,
	std::vector<ActiveTrainState> const & trains,
	int cor_idx,
	std::vector<int> const & static_hazard_nodes)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0 || signal_node_idx < 0 || signal_node_idx >= n) {
		return(ABS_ASPECT_GREEN);
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int aspect = ABS_ASPECT_GREEN;

	for (ActiveTrainState const & t : trains) {
		if (t.Phase == TrainPhase::Inactive || t.CorridorIdx != cor_idx) continue;
		int const car_span = std::max(0, static_cast<int>(t.CarIDs.empty() ? 1u : t.CarIDs.size()) - 1);
		int const sdist = Corridor_Signed_Distance(signal_node_idx, t.LocoNodeIdx, n, is_loop, t.Forward);
		if (sdist < 0) {
			continue;		// Train approaching from behind; block past the signal is still clear.
		}
		int const tail_dist = sdist - car_span;
		if (tail_dist <= ABS_BLOCK_LEN_CELLS) {
			return(ABS_ASPECT_RED);
		}
		if (tail_dist <= 2 * ABS_BLOCK_LEN_CELLS) {
			aspect = std::max(aspect, ABS_ASPECT_AMBER);
		}
	}

	for (int hn : static_hazard_nodes) {
		if (hn < 0 || hn >= n) continue;
		int const d_abs = std::abs(Corridor_Signed_Distance(signal_node_idx, hn, n, is_loop, true));
		if (d_abs <= ABS_BLOCK_LEN_CELLS) {
			return(ABS_ASPECT_RED);
		}
		if (d_abs <= 2 * ABS_BLOCK_LEN_CELLS) {
			aspect = std::max(aspect, ABS_ASPECT_AMBER);
		}
	}
	return(aspect);
}


/// Atomic X-crossing diamond reservation helper (deterministic single-owner per tick).
inline bool Try_Claim_Diamond(Point cell, int cor_idx, int loco_id, std::vector<DiamondClaim> & claims)
{
	for (DiamondClaim const & c : claims) {
		if (c.Cell == cell) {
			return(c.OwnerCorridor == cor_idx && c.OwnerLocoID == loco_id);
		}
	}
	claims.push_back({ cell, cor_idx, loco_id });
	return(true);
}


/// Builds exact FacingType (0..7) / TUNNEL (8) steps directly along CorridorDef::Nodes
/// from `from_idx` to `to_idx`, bypassing full A* for RailTraffic-managed cars (-75% A*).
inline int Build_Corridor_Path_Steps(
	CorridorDef const & def,
	int from_idx,
	int to_idx,
	bool forward,
	int * out_steps,
	int max_steps)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 1 || out_steps == nullptr || max_steps <= 0
		|| from_idx < 0 || from_idx >= n || to_idx < 0 || to_idx >= n) {
		return(0);
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int const dist = Corridor_Forward_Distance(from_idx, to_idx, n, is_loop, forward);
	if (dist <= 0) {
		return(0);
	}
	int const count = std::min(dist, max_steps);
	int const step = forward ? 1 : -1;
	int cur = from_idx;
	for (int i = 0; i < count; ++i) {
		int next = cur + step;
		if (is_loop) {
			next = ((next % n) + n) % n;
		} else if (next < 0 || next >= n) {
			return(i);
		}
		Point const a = def.Nodes[static_cast<std::size_t>(cur)];
		Point const b = def.Nodes[static_cast<std::size_t>(next)];
		out_steps[i] = (Chebyshev(a, b) > 1) ? PATH_STEP_TUNNEL : Heading_Between(a, b);
		cur = next;
	}
	return(count);
}


constexpr bool Should_Switch_To_Exit(int loco_idx, int entry_inner_idx, int exit_inner_idx, bool forward)
{
	int const approach_target = forward ? exit_inner_idx : entry_inner_idx;
	int const dist = forward ? (approach_target - loco_idx) : (loco_idx - approach_target);
	return(dist <= PORTAL_EXIT_APPROACH_CELLS);
}


constexpr int Next_Mainline_Waypoint(int loco_idx, int entry_inner_idx, int exit_inner_idx, bool forward, int stride = MAINLINE_WAYPOINT_STRIDE)
{
	if (forward) {
		int const next = loco_idx + stride;
		return(next < exit_inner_idx ? next : exit_inner_idx);
	}
	int const next = loco_idx - stride;
	return(next > entry_inner_idx ? next : entry_inner_idx);
}


constexpr int Advance_Loop_Waypoint(int current_wp, int loco_idx, std::array<int, 4> const & waypoints, int loop_len, bool forward)
{
	if (loop_len <= 0) {
		return(current_wp);
	}
	int wp = ((current_wp % 4) + 4) % 4;
	for (int guard = 0; guard < 4; guard++) {
		int const dist = Corridor_Forward_Distance(loco_idx, waypoints[static_cast<std::size_t>(wp)], loop_len, true, forward);
		if (dist > LOOP_WAYPOINT_ADVANCE_CELLS) {
			break;
		}
		wp = forward ? ((wp + 1) % 4) : ((wp + 3) % 4);
	}
	return(wp);
}


constexpr int Next_Loop_Waypoint_Target(int loco_idx, int wp_node_idx, int loop_len, bool forward, int stride = MAINLINE_WAYPOINT_STRIDE)
{
	if (loop_len <= 0 || stride <= 0) {
		return(wp_node_idx);
	}
	int const dist = Corridor_Forward_Distance(loco_idx, wp_node_idx, loop_len, true, forward);
	if (dist <= 0 || dist <= stride) {
		return(wp_node_idx);
	}
	int const step = forward ? stride : -stride;
	return(((loco_idx + step) % loop_len + loop_len) % loop_len);
}


constexpr int Clamp_Feed_Target_Node(int target_node_idx, int car_slot, bool forward, int entry_inner_idx, int exit_inner_idx, int corridor_len)
{
	if (corridor_len <= 0) {
		return(0);
	}
	int const step = forward ? 1 : -1;
	int const raw = target_node_idx - car_slot * step;
	int const lo = std::clamp(entry_inner_idx, 0, corridor_len - 1);
	int const hi = std::clamp(exit_inner_idx, lo, corridor_len - 1);
	return(std::clamp(raw, lo, hi));
}


/// Ensures `loco_target_idx` has enough forward runway ahead of `loco_node_idx` (at least `car_count + 1` cells
/// when corridor bounds allow) so trailing cars resuming near a waypoint never collapse to `car_target <= start_idx`.
inline int Ensure_Consist_Move_Target(
	CorridorDef const & def,
	int loco_node_idx,
	int loco_target_idx,
	bool forward,
	int car_count)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 1) {
		return(std::clamp(loco_target_idx, 0, std::max(0, n - 1)));
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int const min_runway = std::max(2, car_count + 1);
	int const rem = Corridor_Forward_Distance(loco_node_idx, loco_target_idx, n, is_loop, forward);
	if (rem >= min_runway) {
		return(loco_target_idx);
	}
	if (is_loop) {
		int const wp_slot = Advance_Loop_Waypoint(0, loco_node_idx, def.LoopWaypoints, n, forward);
		int const wp_node = def.LoopWaypoints[static_cast<std::size_t>(wp_slot)];
		int const next_t = Next_Loop_Waypoint_Target(loco_node_idx, wp_node, n, forward);
		if (Corridor_Forward_Distance(loco_node_idx, next_t, n, true, forward) >= min_runway) {
			return(next_t);
		}
		int const step = forward ? MAINLINE_WAYPOINT_STRIDE : -MAINLINE_WAYPOINT_STRIDE;
		return(((loco_node_idx + step) % n + n) % n);
	}
	return(Next_Mainline_Waypoint(loco_node_idx, def.EntryInnerIdx, def.ExitInnerIdx, forward));
}


constexpr bool Should_Defer_Mid_Curve_Replan(bool is_on_curve_track, bool has_navcom, int remaining_cells, int min_safe_cells = 3)
{
	return(is_on_curve_track && has_navcom && remaining_cells > min_safe_cells);
}


constexpr bool Should_Delete_Exiting_Car(Point car_cell, Point exit_outer_cell, bool has_navcom, bool in_local_radar, bool in_radar)
{
	if (!in_radar) {
		return(true);
	}
	if (car_cell == exit_outer_cell) {
		return(true);
	}
	if (!has_navcom && !in_local_radar) {
		return(true);
	}
	return(false);
}


constexpr CollisionAction Evaluate_Collision(CollisionPolicy policy, ObstacleProbe const & probe)
{
	// Rule S1 (L-4): cloaked/stealthed units are strictly invisible to ambient rail logic.
	if (probe.IsCloakedOrStealthed) {
		return(CollisionAction::None);
	}
	if (!probe.HasOccupier || probe.IsOwnCar || probe.IsGroundCover || probe.IsSpared) {
		return(CollisionAction::None);
	}
	if (policy == CollisionPolicy::BrakeForHeavy) {
		if (!probe.IsCrushable && probe.DistanceCells >= 0 && probe.DistanceCells <= BRAKE_LOOKAHEAD_CELLS) {
			return(CollisionAction::BrakeYield);
		}
		if (probe.IsCrushable && probe.DistanceCells >= NUDGE_AHEAD_MIN_CELLS && probe.DistanceCells <= NUDGE_AHEAD_MAX_CELLS) {
			return(CollisionAction::NudgeClear);
		}
		return(CollisionAction::None);
	}
	// CollisionPolicy::Crush (default Option A)
	if (probe.DistanceCells == 0 && !probe.IsCrushable) {
		return(CollisionAction::CrushImpact);
	}
	if (probe.DistanceCells >= NUDGE_AHEAD_MIN_CELLS && probe.DistanceCells <= NUDGE_AHEAD_MAX_CELLS) {
		return(CollisionAction::NudgeClear);
	}
	return(CollisionAction::None);
}


/// YieldTicks anti-grief escalation state machine (G-01):
///   0..150t   (0..10s): polite yield, max 2 horns
///   150..300t (10..20s): gentle Incoming/Scatter off-track nudge
///   >=450t    (30s): clean unseen retirement OR bounded Slow Bumper Push (15 dmg / 15 ticks + horn)
///   >=900t    (60s): auto-retire cleanly so MCVs are never 1-shot and crossings never lock forever.
constexpr YieldAction Evaluate_Yield_Escalation(int yield_ticks, int & horn_count, bool can_retire_unseen)
{
	if (yield_ticks >= YIELD_AUTO_RETIRE_TICKS) {
		return(YieldAction::RetireClean);
	}
	if (yield_ticks >= YIELD_BUMPER_START_TICKS) {
		if (can_retire_unseen) {
			return(YieldAction::RetireClean);
		}
		if (((yield_ticks - YIELD_BUMPER_START_TICKS) % YIELD_BUMPER_INTERVAL_TICKS) == 0) {
			return(YieldAction::BumperPush);
		}
		return(YieldAction::PoliteHold);
	}
	if (yield_ticks >= YIELD_POLITE_TICKS && yield_ticks <= YIELD_NUDGE_END_TICKS) {
		if (((yield_ticks - YIELD_POLITE_TICKS) % 30) == 0) {
			return(YieldAction::ScatterNudge);
		}
		return(YieldAction::PoliteHold);
	}
	if (yield_ticks > YIELD_NUDGE_END_TICKS) {
		if (((yield_ticks - YIELD_NUDGE_END_TICKS) % 45) == 0) {
			return(YieldAction::ScatterNudge);
		}
		return(YieldAction::PoliteHold);
	}
	// Polite yield window (0..149 ticks): at most 2 horns (tick 0 only if not already sounded, and tick 75).
	if ((yield_ticks == 0 && horn_count == 0) || (yield_ticks == 75 && horn_count < YIELD_MAX_POLITE_HORNS)) {
		horn_count++;
		return(YieldAction::PoliteHoldHorn);
	}
	return(YieldAction::PoliteHold);
}


inline bool All_Bridges_Intact(std::vector<bool> const & intact)
{
	for (bool ok : intact) {
		if (!ok) return(false);
	}
	return(true);
}


inline int Find_Broken_Bridge_Ahead(std::vector<int> const & bridge_indices, std::vector<bool> const & intact, int loco_idx, int corridor_len, bool is_loop, bool forward)
{
	int best = -1;
	std::size_t const n = std::min(bridge_indices.size(), intact.size());
	for (std::size_t i = 0; i < n; i++) {
		if (intact[i]) continue;
		int const dist = Corridor_Forward_Distance(loco_idx, bridge_indices[i], corridor_len, is_loop, forward);
		if (dist >= 0 && (best < 0 || dist < best)) {
			best = dist;
		}
	}
	return(best);
}


constexpr bool Advance_Stranded_Timer(int & remaining_ticks, int step = 1)
{
	remaining_ticks -= step;
	if (remaining_ticks <= 0) {
		remaining_ticks = 0;
		return(true);
	}
	return(false);
}


namespace Detail {

inline bool Point_Less(Point a, Point b)
{
	return(a.Y != b.Y ? a.Y < b.Y : a.X < b.X);
}


inline Point Transform_Symmetry(Point p, int sum_x, int sum_y, int mode)
{
	// mode 0: Rot180; mode 1: Rot90CW; mode 2: Rot270CW; mode 3: MirrorX; mode 4: MirrorY.
	// Using doubled coordinates avoids half-integer center rounding.
	int const dx2 = 2 * p.X - sum_x;
	int const dy2 = 2 * p.Y - sum_y;
	switch (mode) {
		case 0: return { (sum_x - dx2) / 2, (sum_y - dy2) / 2 };
		case 1: return { (sum_x - dy2) / 2, (sum_y + dx2) / 2 };
		case 2: return { (sum_x + dy2) / 2, (sum_y - dx2) / 2 };
		case 3: return { (sum_x - dx2) / 2, p.Y };
		case 4: return { p.X, (sum_y - dy2) / 2 };
		default: return(p);
	}
}


inline bool Match_Corridor_Transform(CorridorDef const & a, CorridorDef const & b, int sum_x, int sum_y, int mode, bool & out_reverse)
{
	if (a.Kind != b.Kind || a.Nodes.size() != b.Nodes.size() || a.Nodes.empty()) {
		return(false);
	}
	std::size_t const n = a.Nodes.size();
	if (a.Kind == CorridorKind::Mainline) {
		auto check = [&](bool rev) {
			for (std::size_t i = 0; i < n; i++) {
				Point const mapped = Transform_Symmetry(a.Nodes[i], sum_x, sum_y, mode);
				Point const target = b.Nodes[rev ? (n - 1 - i) : i];
				if (Chebyshev(mapped, target) > 1) {
					return(false);
				}
			}
			return(true);
		};
		if (check(false)) {
			out_reverse = false;
			return(true);
		}
		if (check(true)) {
			out_reverse = true;
			return(true);
		}
		return(false);
	}

	// Closed loop: match starting at the node of b nearest Transform_Symmetry(a.Nodes[0]).
	Point const m0 = Transform_Symmetry(a.Nodes[0], sum_x, sum_y, mode);
	for (std::size_t start = 0; start < n; start++) {
		if (Chebyshev(m0, b.Nodes[start]) > 1) {
			continue;
		}
		for (int dir = 0; dir < 2; dir++) {
			bool const rev = (dir == 1);
			bool ok = true;
			for (std::size_t i = 0; i < n; i++) {
				std::size_t const j = rev ? ((start + n - i) % n) : ((start + i) % n);
				if (Chebyshev(Transform_Symmetry(a.Nodes[i], sum_x, sum_y, mode), b.Nodes[j]) > 1) {
					ok = false;
					break;
				}
			}
			if (ok) {
				out_reverse = rev;
				return(true);
			}
		}
	}
	return(false);
}

} // namespace Detail


inline void Detect_Symmetric_Pairs(std::vector<CorridorDef> & corridors, int play_min_x, int play_min_y, int play_max_x, int play_max_y)
{
	int const sum_x = play_min_x + play_max_x;
	int const sum_y = play_min_y + play_max_y;
	int next_group = 0;

	for (std::size_t i = 0; i < corridors.size(); i++) {
		corridors[i].SyncGroup = -1;
		corridors[i].SyncMaster = -1;
		corridors[i].SyncReverse = false;
	}

	for (std::size_t i = 0; i < corridors.size(); i++) {
		if (corridors[i].SyncGroup >= 0) continue;
		std::vector<std::pair<std::size_t, bool>> matches;
		for (std::size_t j = i + 1; j < corridors.size(); j++) {
			if (corridors[j].SyncGroup >= 0) continue;
			for (int mode = 0; mode < 5; mode++) {
				bool rev = false;
				if (Detail::Match_Corridor_Transform(corridors[i], corridors[j], sum_x, sum_y, mode, rev)) {
					matches.push_back({ j, rev });
					break;
				}
			}
		}
		if (!matches.empty()) {
			int const gid = next_group++;
			corridors[i].SyncGroup = gid;
			corridors[i].SyncMaster = static_cast<int>(i);
			corridors[i].SyncReverse = false;
			for (auto const & m : matches) {
				corridors[m.first].SyncGroup = gid;
				corridors[m.first].SyncMaster = static_cast<int>(i);
				corridors[m.first].SyncReverse = m.second;
			}
		}
	}
}


/// Discovers border-to-border mainlines and closed loops directly from the 3D (Cell, Layer)
/// RailNetwork::Graph3D without aborting on Y-switches (26..33), X-crossings (24..25, TRACKS13..16),
/// terminal buffers (34..37), depot spurs, or stacked elevated viaducts over ground rails (R-07).
inline std::vector<CorridorDef> Discover_Corridors(RailNetwork::Graph3D const & graph)
{
	std::vector<CorridorDef> result;
	if (graph.Width <= 0 || graph.Height <= 0) {
		return(result);
	}

	std::size_t const total = graph.Total_Nodes();
	std::vector<std::vector<int>> adj;
	std::vector<RailNetwork::Gauge> gauges;
	RailNetwork::Build_And_Classify(graph, adj, gauges);

	int play_min_x = std::numeric_limits<int>::max();
	int play_min_y = std::numeric_limits<int>::max();
	int play_max_x = std::numeric_limits<int>::min();
	int play_max_y = std::numeric_limits<int>::min();
	for (int y = 0; y < graph.Height; y++) {
		for (int x = 0; x < graph.Width; x++) {
			if ((graph.Flags[graph.Index(x, y, RailNetwork::Layer::Ground)] & CELL_PLAYABLE) != 0u) {
				play_min_x = std::min(play_min_x, x);
				play_min_y = std::min(play_min_y, y);
				play_max_x = std::max(play_max_x, x);
				play_max_y = std::max(play_max_y, y);
			}
		}
	}

	// Per-edge used tracking so perpendicular corridors cleanly share X-crossing cells.
	std::vector<std::uint32_t> used_edge_mask(total, 0u);

	auto adj_slot = [&](int u, int v) -> int {
		auto const & nb = adj[static_cast<std::size_t>(u)];
		for (std::size_t k = 0; k < nb.size() && k < 32u; ++k) {
			if (nb[k] == v) return(static_cast<int>(k));
		}
		return(-1);
	};

	auto is_edge_used = [&](int u, int v) -> bool {
		int const su = adj_slot(u, v);
		if (su < 0) return(true);
		return((used_edge_mask[static_cast<std::size_t>(u)] & (1u << su)) != 0u);
	};

	auto mark_edge_used = [&](int u, int v) {
		int const su = adj_slot(u, v);
		int const sv = adj_slot(v, u);
		if (su >= 0) used_edge_mask[static_cast<std::size_t>(u)] |= (1u << su);
		if (sv >= 0) used_edge_mask[static_cast<std::size_t>(v)] |= (1u << sv);
	};

	auto pick_next = [&](int prev, int curr, std::vector<std::pair<int, int>> const & local_edges) -> int {
		auto const & nb = adj[static_cast<std::size_t>(curr)];
		auto edge_taken = [&](int a, int b) -> bool {
			if (is_edge_used(a, b)) return(true);
			for (auto const & e : local_edges) {
				if ((e.first == a && e.second == b) || (e.first == b && e.second == a)) {
					return(true);
				}
			}
			return(false);
		};

		if (prev < 0) {
			for (int cand : nb) {
				if (!edge_taken(curr, cand)) return(cand);
			}
			return(-1);
		}

		RailNetwork::NodeCoord const pc = graph.Unpack(curr);
		RailNetwork::NodeCoord const pp = graph.Unpack(prev);
		Point const pt_c{ pc.X, pc.Y };
		Point const pt_p{ pp.X, pp.Y };
		bool const came_from_tunnel = (Chebyshev(pt_p, pt_c) > 1);
		int const h_in = came_from_tunnel ? -1 : Heading_Between(pt_p, pt_c);
		bool const is_xcross = (graph.Flags[static_cast<std::size_t>(curr)] & CELL_X_CROSSING) != 0u;

		// X-crossing (24..25, TRACKS13..16): continue strictly straight through along h_in.
		if (is_xcross && !came_from_tunnel) {
			for (int cand : nb) {
				if (cand == prev || edge_taken(curr, cand)) continue;
				RailNetwork::NodeCoord const pn = graph.Unpack(cand);
				Point const pt_n{ pn.X, pn.Y };
				if (Chebyshev(pt_c, pt_n) <= 1 && Heading_Between(pt_c, pt_n) == h_in) {
					return(cand);
				}
			}
			return(-1);
		}

		// Simple degree-2 node: follow the sole remaining edge.
		if (nb.size() <= 2u) {
			for (int cand : nb) {
				if (cand != prev && !edge_taken(curr, cand)) {
					return(cand);
				}
			}
			return(-1);
		}

		// Y-switch / depot spur junction (degree >= 3): choose straightest legal continuation
		// (0 deg trunk over 45 deg branch, preferring continuing tracks over dead-end buffer spurs).
		int best_cand = -1;
		int best_score = std::numeric_limits<int>::max();
		for (int cand : nb) {
			if (cand == prev || edge_taken(curr, cand)) continue;
			RailNetwork::NodeCoord const pn = graph.Unpack(cand);
			Point const pt_n{ pn.X, pn.Y };
			bool const is_tunnel = (Chebyshev(pt_c, pt_n) > 1);
			int delta = 0;
			if (!is_tunnel && !came_from_tunnel) {
				int const h_out = Heading_Between(pt_c, pt_n);
				delta = std::abs(RailNetwork::Turn_Delta(h_in, h_out));
				if (delta > 1) {
					continue;		// Reject sharp >= 90-degree switchbacks at Y-switches.
				}
			}
			bool const is_buffer = (graph.Flags[static_cast<std::size_t>(cand)] & CELL_BUFFER_STOP) != 0u;
			bool const is_interior_deadend = (adj[static_cast<std::size_t>(cand)].size() <= 1u
				&& (graph.Flags[static_cast<std::size_t>(cand)] & CELL_PLAYABLE) != 0u);
			int score = delta * 10 + (is_tunnel ? 2 : 0) + (is_buffer ? 40 : 0) + (is_interior_deadend ? 25 : 0);
			if (score < best_score) {
				best_score = score;
				best_cand = cand;
			}
		}
		return(best_cand);
	};

	auto finalize_corridor = [&](std::vector<int> const & chain, bool is_loop) -> bool {
		if (is_loop && static_cast<int>(chain.size()) < MIN_LOOP_LEN) return(false);
		if (!is_loop && static_cast<int>(chain.size()) < MIN_MAINLINE_LEN) return(false);

		CorridorDef cor;
		cor.Kind = is_loop ? CorridorKind::ClosedLoop : CorridorKind::Mainline;
		cor.Nodes.reserve(chain.size());
		cor.NodeLayers.reserve(chain.size());

		std::vector<int> ordered = chain;
		if (is_loop) {
			std::size_t best = 0;
			for (std::size_t i = 1; i < ordered.size(); ++i) {
				RailNetwork::NodeCoord const ci = graph.Unpack(ordered[i]);
				RailNetwork::NodeCoord const cb = graph.Unpack(ordered[best]);
				if (Detail::Point_Less({ ci.X, ci.Y }, { cb.X, cb.Y })) {
					best = i;
				}
			}
			std::rotate(ordered.begin(), ordered.begin() + static_cast<std::ptrdiff_t>(best), ordered.end());
			if (ordered.size() >= 3u) {
				RailNetwork::NodeCoord const cback = graph.Unpack(ordered.back());
				RailNetwork::NodeCoord const c1 = graph.Unpack(ordered[1]);
				if (Detail::Point_Less({ cback.X, cback.Y }, { c1.X, c1.Y })) {
					std::reverse(ordered.begin() + 1, ordered.end());
				}
			}

			int playable_count = 0;
			for (int id : ordered) {
				if ((graph.Flags[static_cast<std::size_t>(id)] & CELL_PLAYABLE) != 0u) {
					playable_count++;
				}
			}
			if (playable_count < static_cast<int>(ordered.size()) / 2) {
				return(false);
			}
			int const n = static_cast<int>(ordered.size());
			cor.LoopWaypoints = { 0, n / 4, n / 2, (3 * n) / 4 };
			cor.EntryInnerIdx = 0;
			cor.ExitInnerIdx = n - 1;
		} else {
			RailNetwork::NodeCoord const cfront = graph.Unpack(ordered.front());
			RailNetwork::NodeCoord const cback = graph.Unpack(ordered.back());
			if (Detail::Point_Less({ cback.X, cback.Y }, { cfront.X, cfront.Y })) {
				std::reverse(ordered.begin(), ordered.end());
			}
			bool const first_outside = (graph.Flags[static_cast<std::size_t>(ordered.front())] & CELL_PLAYABLE) == 0u;
			bool const last_outside = (graph.Flags[static_cast<std::size_t>(ordered.back())] & CELL_PLAYABLE) == 0u;
			if (!first_outside || !last_outside) {
				return(false);
			}

			int entry_inner = -1;
			int exit_inner = -1;
			for (int i = 0; i < static_cast<int>(ordered.size()); ++i) {
				if ((graph.Flags[static_cast<std::size_t>(ordered[static_cast<std::size_t>(i)])] & CELL_PLAYABLE) != 0u) {
					if (entry_inner < 0) entry_inner = i;
					exit_inner = i;
				}
			}
			if (entry_inner < 0 || exit_inner <= entry_inner) {
				return(false);
			}
			cor.EntryInnerIdx = entry_inner;
			cor.ExitInnerIdx = exit_inner;
		}

		cor.Gauge = RailNetwork::Gauge::TwinRail;
		for (int i = 0; i < static_cast<int>(ordered.size()); ++i) {
			int const id = ordered[static_cast<std::size_t>(i)];
			RailNetwork::NodeCoord const nc = graph.Unpack(id);
			cor.Nodes.push_back({ nc.X, nc.Y });
			cor.NodeLayers.push_back(nc.ZLayer);

			if (gauges[static_cast<std::size_t>(id)] == RailNetwork::Gauge::Monorail) {
				cor.Gauge = RailNetwork::Gauge::Monorail;
			}
			std::uint8_t const f = graph.Flags[static_cast<std::size_t>(id)];
			if ((f & CELL_BRIDGE_DECK) != 0u) {
				cor.BridgeIndices.push_back(i);
			}
			if ((f & CELL_X_CROSSING) != 0u) {
				cor.XCrossings.push_back(i);
			}
			if (nc.ZLayer == RailNetwork::Layer::Ground
				&& (f & CELL_PLAYABLE) != 0u
				&& (f & CELL_STRAIGHT) != 0u
				&& (f & CELL_ROAD_ADJ) != 0u
				&& (f & CELL_BRIDGE_DECK) == 0u) {
				cor.Crossings.push_back(i);
			}
		}

		result.push_back(std::move(cor));
		return(true);
	};

	// 1. Trace border-to-border mainlines from outside-playable degree-1 portals first.
	for (std::size_t start = 0; start < total; ++start) {
		if (adj[start].size() != 1u) continue;
		if ((graph.Flags[start] & CELL_PLAYABLE) != 0u) continue;
		if (is_edge_used(static_cast<int>(start), adj[start][0])) continue;

		std::vector<int> chain;
		std::vector<std::pair<int, int>> local_edges;
		int prev = -1;
		int curr = static_cast<int>(start);
		bool clean = true;
		while (curr >= 0) {
			// Guard against revisiting a non-X-crossing vertex in an open mainline trace.
			if ((graph.Flags[static_cast<std::size_t>(curr)] & CELL_X_CROSSING) == 0u
				&& std::find(chain.begin(), chain.end(), curr) != chain.end()) {
				clean = false;
				break;
			}
			chain.push_back(curr);
			if (chain.size() > 4096u) {
				clean = false;
				break;
			}
			int const next = pick_next(prev, curr, local_edges);
			if (next < 0) {
				break;
			}
			local_edges.push_back({ curr, next });
			prev = curr;
			curr = next;
		}
		if (clean && chain.size() >= 2u && adj[static_cast<std::size_t>(chain.back())].size() == 1u) {
			if (finalize_corridor(chain, false)) {
				for (auto const & e : local_edges) {
					mark_edge_used(e.first, e.second);
				}
			}
		}
	}

	// 2. Trace closed loops from remaining unvisited edges (resilient to Y-switches, X-crossings, and depot spurs).
	for (std::size_t start = 0; start < total; ++start) {
		if (adj[start].size() < 2u) continue;
		if ((graph.Flags[start] & CELL_X_CROSSING) != 0u) continue;

		for (int first_next : adj[start]) {
			if (is_edge_used(static_cast<int>(start), first_next)) continue;

			std::vector<int> chain;
			std::vector<std::pair<int, int>> local_edges;
			chain.push_back(static_cast<int>(start));
			local_edges.push_back({ static_cast<int>(start), first_next });

			int prev = static_cast<int>(start);
			int curr = first_next;
			bool closed = false;
			while (curr >= 0 && chain.size() <= 4096u) {
				if (curr == static_cast<int>(start)) {
					closed = true;
					break;
				}
				if ((graph.Flags[static_cast<std::size_t>(curr)] & CELL_X_CROSSING) == 0u
					&& std::find(chain.begin(), chain.end(), curr) != chain.end()) {
					break;
				}
				chain.push_back(curr);
				int const next = pick_next(prev, curr, local_edges);
				if (next < 0) {
					break;
				}
				local_edges.push_back({ curr, next });
				prev = curr;
				curr = next;
			}
			if (closed && chain.size() >= static_cast<std::size_t>(MIN_LOOP_LEN)) {
				if (finalize_corridor(chain, true)) {
					for (auto const & e : local_edges) {
						mark_edge_used(e.first, e.second);
					}
				}
			}
		}
	}

	if (play_min_x <= play_max_x && play_min_y <= play_max_y) {
		Detect_Symmetric_Pairs(result, play_min_x, play_min_y, play_max_x, play_max_y);
	}
	return(result);
}


/// Backward-compatible 2D TrackGraph overload delegating to the 3D RailNetwork::Graph3D solver.
inline std::vector<CorridorDef> Discover_Corridors(TrackGraph const & graph)
{
	RailNetwork::Graph3D g3;
	g3.Resize(graph.Width, graph.Height);
	for (int y = 0; y < graph.Height; ++y) {
		for (int x = 0; x < graph.Width; ++x) {
			std::size_t const idx = graph.Index(x, y);
			std::uint8_t const f = graph.Flags[idx];
			if ((f & CELL_PLAYABLE) != 0u) {
				g3.Set_Playable(x, y);
			}
			if ((f & (CELL_RAIL | CELL_BRIDGE_DECK)) != 0u) {
				g3.Set_Node(x, y, RailNetwork::Layer::Ground, f, graph.AllowedDirs[idx], 0, false, RailNetwork::AUX_NONE);
			}
		}
	}
	for (TunnelJump const & tj : graph.Tunnels) {
		g3.Tunnels.push_back({
			{ tj.Enter.X, tj.Enter.Y, RailNetwork::Layer::Ground },
			{ tj.Exit.X, tj.Exit.Y, RailNetwork::Layer::Ground }
		});
	}
	return(Discover_Corridors(g3));
}


inline unsigned int Mix_Hash(unsigned int h, unsigned int v)
{
	h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2);
	return(h);
}


inline unsigned int Compute_State_CRC(DirectorState const & state)
{
	if (!state.Active) {
		return(0u);
	}
	unsigned int h = 0x5241494Cu;
	h = Mix_Hash(h, static_cast<unsigned int>(state.Policy));
	h = Mix_Hash(h, static_cast<unsigned int>(state.TickCount));
	h = Mix_Hash(h, static_cast<unsigned int>(state.CratesDropped));
	h = Mix_Hash(h, static_cast<unsigned int>(state.CrateCap));
	h = Mix_Hash(h, static_cast<unsigned int>(state.Corridors.size()));
	for (CorridorRuntime const & cr : state.Corridors) {
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Kind));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Gauge));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Nodes.size()));
		for (Point const & p : cr.Def.Nodes) {
			h = Mix_Hash(h, static_cast<unsigned int>((p.X & 0xFFFF) | ((p.Y & 0xFFFF) << 16)));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.NodeLayers.size()));
		for (RailNetwork::Layer l : cr.Def.NodeLayers) {
			h = Mix_Hash(h, static_cast<unsigned int>(l));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Crossings.size()));
		for (int cx : cr.Def.Crossings) {
			h = Mix_Hash(h, static_cast<unsigned int>(cx));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.BridgeIndices.size()));
		for (int bi : cr.Def.BridgeIndices) {
			h = Mix_Hash(h, static_cast<unsigned int>(bi));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.XCrossings.size()));
		for (int xi : cr.Def.XCrossings) {
			h = Mix_Hash(h, static_cast<unsigned int>(xi));
		}
		for (int wp : cr.Def.LoopWaypoints) {
			h = Mix_Hash(h, static_cast<unsigned int>(wp));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.EntryInnerIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.ExitInnerIdx));
		h = Mix_Hash(h, cr.Suspended ? 1u : 0u);
		h = Mix_Hash(h, cr.NextForward ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(cr.NextDispatchTick));
		h = Mix_Hash(h, cr.LoopInitialized ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.SyncGroup + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.SyncMaster + 1));
		h = Mix_Hash(h, cr.Def.SyncReverse ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(cr.ServiceState));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.DisruptionTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.InspectTrainLocoID + 1));
	}
	h = Mix_Hash(h, static_cast<unsigned int>(state.Trains.size()));
	for (ActiveTrainState const & t : state.Trains) {
		h = Mix_Hash(h, static_cast<unsigned int>(t.Phase));
		h = Mix_Hash(h, static_cast<unsigned int>(t.CorridorIdx + 1));
		h = Mix_Hash(h, t.Forward ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(t.LocoID + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(t.Style));
		h = Mix_Hash(h, static_cast<unsigned int>(t.CarIDs.size()));
		for (int id : t.CarIDs) {
			h = Mix_Hash(h, static_cast<unsigned int>(id + 1));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(t.PlannedCars.size()));
		for (CarKind ck : t.PlannedCars) {
			h = Mix_Hash(h, static_cast<unsigned int>(ck));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(t.NextFeedIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LocoNodeIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.TargetNodeIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LoopWaypointSlot));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LastWarnedCrossingIdx + 1));
		h = Mix_Hash(h, t.IsYielding ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(t.BrakeHornTimer));
		h = Mix_Hash(h, t.HaltedForBridge ? 1u : 0u);
		h = Mix_Hash(h, t.HaltedForSignal ? 1u : 0u);
		h = Mix_Hash(h, t.UnderAttackSkipStop ? 1u : 0u);
		h = Mix_Hash(h, t.IsInspectionRun ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(t.OrphanTimer));
		h = Mix_Hash(h, static_cast<unsigned int>(t.StuckTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(t.YieldTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(t.YieldHornCount));
		h = Mix_Hash(h, static_cast<unsigned int>(t.DwellTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LastStationNodeIdx + 1));
		h = Mix_Hash(h, static_cast<unsigned int>((t.LastLocoCell.X & 0xFFFF) | ((t.LastLocoCell.Y & 0xFFFF) << 16)));
	}
	h = Mix_Hash(h, static_cast<unsigned int>(state.Orphans.size()));
	for (OrphanGroup const & og : state.Orphans) {
		h = Mix_Hash(h, static_cast<unsigned int>(og.CorridorIdx + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(og.RemainingTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(og.CarIDs.size()));
		for (int id : og.CarIDs) {
			h = Mix_Hash(h, static_cast<unsigned int>(id + 1));
		}
	}
	h = Mix_Hash(h, static_cast<unsigned int>(state.Stabled.size()));
	for (StabledTrain const & st : state.Stabled) {
		h = Mix_Hash(h, static_cast<unsigned int>(st.CorridorIdx + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(st.DepotNodeIdx + 1));
		h = Mix_Hash(h, st.Forward ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(st.Style));
		h = Mix_Hash(h, static_cast<unsigned int>(st.ReadyTick));
		h = Mix_Hash(h, static_cast<unsigned int>(st.PlannedCars.size()));
		for (CarKind ck : st.PlannedCars) {
			h = Mix_Hash(h, static_cast<unsigned int>(ck));
		}
	}
	return(h == 0u ? 1u : h);
}


template<typename S>
void Serialize_Point(S & stream, Point & p)
{
	stream.Serialize(p.X);
	stream.Serialize(p.Y);
}


template<typename S>
void Serialize_Int_Vec(S & stream, std::vector<int> & vec, std::uint32_t max_len = 8192u)
{
	std::uint32_t count = static_cast<std::uint32_t>(vec.size());
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		if (count > max_len) {
			vec.clear();
			stream.Fail();
			return;
		}
		vec.resize(count);
	}
	for (std::uint32_t i = 0; i < count; i++) {
		stream.Serialize(vec[i]);
	}
}


template<typename S>
void Serialize_CarKind_Vec(S & stream, std::vector<CarKind> & vec, std::uint32_t max_len = 64u)
{
	std::uint32_t count = static_cast<std::uint32_t>(vec.size());
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		if (count > max_len) {
			vec.clear();
			stream.Fail();
			return;
		}
		vec.resize(count);
	}
	for (std::uint32_t j = 0; j < count; j++) {
		std::uint8_t ck = static_cast<std::uint8_t>(vec[j]);
		stream.Serialize(ck);
		if (stream.Is_Loading()) {
			vec[j] = ck <= static_cast<std::uint8_t>(CarKind::MaintCar)
				? static_cast<CarKind>(ck) : CarKind::TrainCar;
		}
	}
}


/// Serializes full DirectorState. Newly added Stage 2B fields are strictly gated on
/// `include_urban_director` (SaveStamps::Urban_Director = 0x00027A) so saves from
/// SaveStamps::Rail_Traffic..Turns_Posts_Pads load with 100% backward compatibility.
template<typename S>
void Serialize_State(S & stream, DirectorState & state, bool include_urban_director = true)
{
	stream.Serialize(state.Active);
	std::uint8_t policy_u8 = static_cast<std::uint8_t>(state.Policy);
	stream.Serialize(policy_u8);
	if (stream.Is_Loading()) {
		state.Policy = policy_u8 == static_cast<std::uint8_t>(CollisionPolicy::BrakeForHeavy)
			? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush;
	}
	stream.Serialize(state.TickCount);
	stream.Serialize(state.CratesDropped);
	stream.Serialize(state.CrateCap);

	std::uint32_t cor_count = static_cast<std::uint32_t>(state.Corridors.size());
	stream.Serialize(cor_count);
	if (stream.Is_Loading()) {
		if (cor_count > 128u) {
			state.Corridors.clear();
			stream.Fail();
			return;
		}
		state.Corridors.resize(cor_count);
	}
	for (std::uint32_t i = 0; i < cor_count; i++) {
		CorridorRuntime & cr = state.Corridors[i];
		std::uint8_t kind_u8 = static_cast<std::uint8_t>(cr.Def.Kind);
		stream.Serialize(kind_u8);
		if (stream.Is_Loading()) {
			cr.Def.Kind = kind_u8 == static_cast<std::uint8_t>(CorridorKind::ClosedLoop)
				? CorridorKind::ClosedLoop : CorridorKind::Mainline;
		}
		std::uint32_t node_count = static_cast<std::uint32_t>(cr.Def.Nodes.size());
		stream.Serialize(node_count);
		if (stream.Is_Loading()) {
			if (node_count > 4096u) {
				cr.Def.Nodes.clear();
				stream.Fail();
				return;
			}
			cr.Def.Nodes.resize(node_count);
		}
		for (std::uint32_t j = 0; j < node_count; j++) {
			Serialize_Point(stream, cr.Def.Nodes[j]);
		}
		Serialize_Int_Vec(stream, cr.Def.Crossings, 4096u);
		Serialize_Int_Vec(stream, cr.Def.BridgeIndices, 4096u);
		for (int k = 0; k < 4; k++) {
			stream.Serialize(cr.Def.LoopWaypoints[static_cast<std::size_t>(k)]);
		}
		stream.Serialize(cr.Def.EntryInnerIdx);
		stream.Serialize(cr.Def.ExitInnerIdx);
		stream.Serialize(cr.Def.SyncGroup);
		stream.Serialize(cr.Def.SyncMaster);
		stream.Serialize(cr.Def.SyncReverse);
		stream.Serialize(cr.Suspended);
		stream.Serialize(cr.NextForward);
		stream.Serialize(cr.NextDispatchTick);
		stream.Serialize(cr.LoopInitialized);
	}

	std::uint32_t train_count = static_cast<std::uint32_t>(state.Trains.size());
	stream.Serialize(train_count);
	if (stream.Is_Loading()) {
		if (train_count > 256u) {
			state.Trains.clear();
			stream.Fail();
			return;
		}
		state.Trains.resize(train_count);
	}
	for (std::uint32_t i = 0; i < train_count; i++) {
		ActiveTrainState & t = state.Trains[i];
		std::uint8_t phase_u8 = static_cast<std::uint8_t>(t.Phase);
		stream.Serialize(phase_u8);
		if (stream.Is_Loading()) {
			t.Phase = phase_u8 <= static_cast<std::uint8_t>(TrainPhase::Dwelling)
				? static_cast<TrainPhase>(phase_u8) : TrainPhase::Inactive;
		}
		stream.Serialize(t.CorridorIdx);
		stream.Serialize(t.Forward);
		stream.Serialize(t.LocoID);
		Serialize_Int_Vec(stream, t.CarIDs, 64u);
		Serialize_CarKind_Vec(stream, t.PlannedCars, 64u);
		stream.Serialize(t.NextFeedIdx);
		stream.Serialize(t.LocoNodeIdx);
		stream.Serialize(t.TargetNodeIdx);
		stream.Serialize(t.LoopWaypointSlot);
		stream.Serialize(t.LastWarnedCrossingIdx);
		stream.Serialize(t.IsYielding);
		stream.Serialize(t.BrakeHornTimer);
		stream.Serialize(t.HaltedForBridge);
		stream.Serialize(t.OrphanTimer);
		stream.Serialize(t.StuckTicks);
		Serialize_Point(stream, t.LastLocoCell);
	}

	std::uint32_t orphan_count = static_cast<std::uint32_t>(state.Orphans.size());
	stream.Serialize(orphan_count);
	if (stream.Is_Loading()) {
		if (orphan_count > 256u) {
			state.Orphans.clear();
			stream.Fail();
			return;
		}
		state.Orphans.resize(orphan_count);
	}
	for (std::uint32_t i = 0; i < orphan_count; i++) {
		OrphanGroup & og = state.Orphans[i];
		stream.Serialize(og.CorridorIdx);
		stream.Serialize(og.RemainingTicks);
		Serialize_Int_Vec(stream, og.CarIDs, 64u);
	}

	// Stage 2B extension fields strictly gated on SaveStamps::Urban_Director.
	if (!include_urban_director) {
		if (stream.Is_Loading()) {
			for (CorridorRuntime & cr : state.Corridors) {
				cr.Def.Gauge = RailNetwork::Gauge::TwinRail;
				cr.Def.NodeLayers.assign(cr.Def.Nodes.size(), RailNetwork::Layer::Ground);
				cr.Def.XCrossings.clear();
				cr.Def.Stations.clear();
				cr.Def.Depots.clear();
				cr.ServiceState = cr.Suspended ? CorridorServiceState::BridgeOut : CorridorServiceState::Normal;
				cr.DisruptionTicks = 0;
				cr.InspectTrainLocoID = -1;
			}
			for (ActiveTrainState & t : state.Trains) {
				t.Style = Infer_Consist_Style(t.PlannedCars);
				t.HaltedForSignal = false;
				t.UnderAttackSkipStop = false;
				t.IsInspectionRun = false;
				t.YieldTicks = 0;
				t.YieldHornCount = 0;
				t.DwellTicks = 0;
				t.LastStationNodeIdx = -1;
			}
			state.Stabled.clear();
		}
		return;
	}

	for (std::uint32_t i = 0; i < cor_count; i++) {
		CorridorRuntime & cr = state.Corridors[i];
		std::uint8_t gauge_u8 = static_cast<std::uint8_t>(cr.Def.Gauge);
		stream.Serialize(gauge_u8);
		if (stream.Is_Loading()) {
			cr.Def.Gauge = gauge_u8 <= static_cast<std::uint8_t>(RailNetwork::Gauge::Monorail)
				? static_cast<RailNetwork::Gauge>(gauge_u8) : RailNetwork::Gauge::TwinRail;
		}
		std::uint8_t svc_u8 = static_cast<std::uint8_t>(cr.ServiceState);
		stream.Serialize(svc_u8);
		if (stream.Is_Loading()) {
			cr.ServiceState = svc_u8 <= static_cast<std::uint8_t>(CorridorServiceState::InspectPending)
				? static_cast<CorridorServiceState>(svc_u8) : CorridorServiceState::Normal;
		}
		stream.Serialize(cr.DisruptionTicks);
		stream.Serialize(cr.InspectTrainLocoID);

		std::uint32_t layer_count = static_cast<std::uint32_t>(cr.Def.NodeLayers.size());
		stream.Serialize(layer_count);
		if (stream.Is_Loading()) {
			if (layer_count > 4096u) {
				cr.Def.NodeLayers.clear();
				stream.Fail();
				return;
			}
			cr.Def.NodeLayers.resize(layer_count);
		}
		for (std::uint32_t j = 0; j < layer_count; ++j) {
			std::uint8_t l_u8 = static_cast<std::uint8_t>(cr.Def.NodeLayers[j]);
			stream.Serialize(l_u8);
			if (stream.Is_Loading()) {
				cr.Def.NodeLayers[j] = l_u8 <= static_cast<std::uint8_t>(RailNetwork::Layer::Max)
					? static_cast<RailNetwork::Layer>(l_u8) : RailNetwork::Layer::Ground;
			}
		}
		Serialize_Int_Vec(stream, cr.Def.XCrossings, 512u);
	}

	for (std::uint32_t i = 0; i < train_count; i++) {
		ActiveTrainState & t = state.Trains[i];
		std::uint8_t style_u8 = static_cast<std::uint8_t>(t.Style);
		stream.Serialize(style_u8);
		if (stream.Is_Loading()) {
			t.Style = style_u8 <= static_cast<std::uint8_t>(ConsistStyle::TokyoMaint)
				? static_cast<ConsistStyle>(style_u8) : Infer_Consist_Style(t.PlannedCars);
		}
		stream.Serialize(t.HaltedForSignal);
		stream.Serialize(t.UnderAttackSkipStop);
		stream.Serialize(t.IsInspectionRun);
		stream.Serialize(t.YieldTicks);
		stream.Serialize(t.YieldHornCount);
		stream.Serialize(t.DwellTicks);
		stream.Serialize(t.LastStationNodeIdx);
	}

	std::uint32_t stabled_count = static_cast<std::uint32_t>(state.Stabled.size());
	stream.Serialize(stabled_count);
	if (stream.Is_Loading()) {
		if (stabled_count > 128u) {
			state.Stabled.clear();
			stream.Fail();
			return;
		}
		state.Stabled.resize(stabled_count);
	}
	for (std::uint32_t i = 0; i < stabled_count; i++) {
		StabledTrain & st = state.Stabled[i];
		stream.Serialize(st.CorridorIdx);
		stream.Serialize(st.DepotNodeIdx);
		stream.Serialize(st.Forward);
		std::uint8_t style_u8 = static_cast<std::uint8_t>(st.Style);
		stream.Serialize(style_u8);
		if (stream.Is_Loading()) {
			st.Style = style_u8 <= static_cast<std::uint8_t>(ConsistStyle::TokyoMaint)
				? static_cast<ConsistStyle>(style_u8) : ConsistStyle::TokyoCommuter;
		}
		Serialize_CarKind_Vec(stream, st.PlannedCars, 64u);
		stream.Serialize(st.ReadyTick);
	}
}


// ---- Engine Simulation & Lifecycle API (implemented in code/railtraffic.cpp) ----

/// Resets rules-level [RailTraffic] settings before loading rules files.
void Reset_Rules(void);

/// Reads [RailTraffic] BrakeForHeavy= from rules INI.
void Read_Rules(CCINIClass const & ini);

/// Reads [RailTraffic] BrakeForHeavy= from theater INI (e.g. TOKYO.INI).
void Read_Theater(CCINIClass const & ini);

/// Reads [RailTraffic] BrakeForHeavy= from map INI.
void Read_Map(CCINIClass const & ini);

/// Clears all runtime rail traffic state and theater/map overrides at scenario reset.
void Reset(void);

/// Discovers map railway corridors and arms deterministic train dispatch when eligible.
void Init(void);

/// Rebuilds derived non-serialized caches (stations, depots, ABS buffers) cleanly after load.
void Post_Load(void);

/// Captures RailTraffic state for LivePlay mark/restore (keepstate.h).
std::function<void()> Keep(void);

/// Advances rail traffic scheduling, portal feeding, ABS, dwell, waypoints, warnings, braking, and recovery once per tick.
void Tick(void);

/// Under BrakeForHeavy policy, returns true if loco must yield instead of dealing C4 impact on next_cell.
bool Should_Brake_For_Heavy(UnitClass const * loco, Cell const & next_cell, bool is_bridge);

/// Under BrakeForHeavy policy, returns true if train must skip drive.cpp's 10,000 C4 crush damage
/// against a heavy vehicle, MCV, harvester, or cloaked/stealthed unit without revealing cloak early (Rule S1).
bool Should_Avoid_Crush_Damage(UnitClass const * train, TechnoClass const * victim);

/// Returns true iff unit_id is the rearmost car of a managed RailTraffic consist (for twin red tail-markers).
bool Is_Consist_Tail_Car(int unit_id);

/// Returns true iff car is a managed RailTraffic freight car eligible to drop a crate under the match cap.
bool Allow_Cargo_Crate(UnitClass const * car);
bool Is_Managed_Unit(int unit_id);
void On_Train_Damaged(int unit_id, int damage);
int Query_Block_Aspect_At(Cell const & cell); // 0=Green, 1=Amber, 2=Red (local 1-block 3-aspect ABS for JPRC05/05B)

/// Notifies the director when a train unit is destroyed in combat or bridge collapse.
void On_Unit_Destroyed(UnitClass const * unit);

/// Notifies the director when a unit is removed from the game (e.g. off-map exit deletion).
void On_Unit_Removed(UnitClass const * unit);

/// Serializes or loads full RailTraffic state (guarded on SaveStamps::Rail_Traffic & SaveStamps::Urban_Director).
void Serialize(SaveStreamClass & stream);

/// Returns deterministic sync CRC for active RailTraffic state, or 0 when inactive.
unsigned CRC(void);

// ---- Read-Only Presentation & Event Hook API ----

/// True while an active train is approaching or traversing this grade crossing cell.
bool Is_Crossing_Warning_Active(Cell const & cell);

/// Appends every grade crossing cell currently in active warning state to out.
void Collect_Warning_Crossings(std::vector<Cell> & out);

/// Returns the active collision policy for the current match.
CollisionPolicy Active_Policy(void);

/// Registers an optional presentation-only callback for train horn, crossing bell, brake, and station chime events.
void Set_Event_Sink(void (*sink)(EventKind, Coord const &));

} // namespace RailTraffic
